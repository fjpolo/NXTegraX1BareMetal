#include <stdint.h>
#include <stddef.h>
#include <display/di.h>
#include <soc/i2c.h>
#include <soc/clock.h>
#include <soc/pinmux.h>
#include <soc/gpio.h>
#include <soc/ccplex.h>
#include <storage/sd.h>

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define TMRUS_CNTR_1US      0x60005010u

/* CLK_RST_CONTROLLER (CAR) */
#define CAR_BASE            0x60006000u
#define CAR_CCLK_BURST      (CAR_BASE + 0x020u)
#define CAR_SUPER_CCLK_DIV  (CAR_BASE + 0x024u)
#define CAR_PLLX_BASE       (CAR_BASE + 0x0E0u)
#define CAR_PLLX_MISC       (CAR_BASE + 0x0E4u)
#define CAR_RST_CPUG_SET    (CAR_BASE + 0x450u)
#define CAR_RST_CPUG_CLR    (CAR_BASE + 0x454u)
#define CAR_CLK_CPUG_CLR    (CAR_BASE + 0x45Cu)
#define CAR_PLLX_MISC_3     (CAR_BASE + 0x518u)

/* FLOW_CTLR */
#define FLOW_BASE           0x60007000u
#define FLOW_HALT_CPU0      (FLOW_BASE + 0x000u)
#define FLOW_HALT_COP       (FLOW_BASE + 0x004u)
#define FLOW_CPU0_CSR       (FLOW_BASE + 0x008u)
#define FLOW_HALT_CPU1      (FLOW_BASE + 0x014u)
#define FLOW_CPU1_CSR       (FLOW_BASE + 0x018u)
#define FLOW_HALT_CPU2      (FLOW_BASE + 0x01Cu)
#define FLOW_CPU2_CSR       (FLOW_BASE + 0x020u)
#define FLOW_HALT_CPU3      (FLOW_BASE + 0x024u)
#define FLOW_CPU3_CSR       (FLOW_BASE + 0x028u)

/* SB (System Boot) */
#define MY_SB_AA64_RESET_LOW   0x6000C230u
#define MY_SB_AA64_RESET_HIGH  0x6000C234u

/* PMC */
#define MY_PMC_BASE            0x7000E400u
#define MY_PMC_PWRGATE_TOGGLE  (MY_PMC_BASE + 0x030u)
#define MY_PMC_REMOVE_CLAMPING (MY_PMC_BASE + 0x034u)
#define MY_PMC_PWRGATE_STATUS  (MY_PMC_BASE + 0x038u)

/* DISPLAY_A (from bdk/display/di.h + t210.h) */
#include <soc/t210.h>

/* Shared boot handoff struct in DRAM */
#define HANDOFF_ADDR        0x80080000u
#define KERNEL64_ADDR       0x80100000u
#define FB0_ADDR            0x90000000u
#define FB1_ADDR            0x90400000u

typedef struct {
    uint32_t magic;         /* 0x54454752 'TEGR' */
    uint32_t fb0;
    uint32_t fb1;
    uint32_t win_w;         /* physical panel width (typically 720) */
    uint32_t win_h;         /* physical panel height (typically 1280) */
    uint32_t stride_bytes;  /* bytes per row */
    uint32_t color_depth;   /* DC_WIN_COLOR_DEPTH */
    volatile uint32_t ccplex_alive; /* set to 0xCAFEBABE by AArch64 */
    uint32_t kernel_size;
} BootHandoff;

extern const uint8_t _kernel64_embed[];
extern const uint8_t _kernel64_embed_end[];

static void udelay(uint32_t us) {
    uint32_t start = REG32(TMRUS_CNTR_1US);
    while ((uint32_t)(REG32(TMRUS_CNTR_1US) - start) < us) {}
}

static void pmc_power_on(uint32_t part_id) {
    if (REG32(MY_PMC_PWRGATE_STATUS) & (1u << part_id)) return;
    REG32(MY_PMC_PWRGATE_TOGGLE) = (1u << 8) | part_id;
    uint32_t t0 = REG32(TMRUS_CNTR_1US);
    while (!(REG32(MY_PMC_PWRGATE_STATUS) & (1u << part_id))) {
        if ((uint32_t)(REG32(TMRUS_CNTR_1US) - t0) > 50000u) break;
    }
    REG32(MY_PMC_REMOVE_CLAMPING) = (1u << part_id);
    udelay(10);
}

static char g_log[4096];
static uint32_t g_log_len = 0;
static int g_sd_ok = 0;

static void log_str(const char *s) {
    while (*s && g_log_len < sizeof(g_log) - 1) g_log[g_log_len++] = *s++;
    g_log[g_log_len] = '\0';
}

static void log_hex(uint32_t v) {
    static const char hx[] = "0123456789ABCDEF";
    char b[11]; b[0]='0'; b[1]='x';
    for (int i = 0; i < 8; i++) b[2 + i] = hx[(v >> ((7 - i) * 4)) & 0xF];
    b[10] = '\0';
    log_str(b);
}

static void log_flush(void) {
    if (!g_sd_ok) {
        if (sd_mount() == 0) g_sd_ok = 1;
    }
    if (g_sd_ok) {
        sd_save_to_file(g_log, g_log_len, "tegra_baremetal.log");
    }
}

static void init_display_handoff(BootHandoff *h) {
    log_str("[1] bpmp_main start\n"); log_flush();

    /* Re-init Switch DSI panel, DISPLAY_A Window A, and PWM backlight (Hekate called display_end()) */
    clock_enable_fuse(true);
    clock_enable_host1x();
    gpio_direction_input(GPIO_PORT_X, GPIO_PIN_6 | GPIO_PIN_7);
    pinmux_config_i2c(I2C_5);
    clock_enable_i2c(I2C_5);
    i2c_init(I2C_5);
    log_str("[2] i2c5_init ok\n"); log_flush();

    display_init();
    log_str("[3] display_init ok\n"); log_flush();

    u32 *bdk_fb = display_init_window_a_pitch();
    display_backlight_pwm_init();
    display_backlight_brightness(200, 0);
    log_str("[4] bdk_fb="); log_hex((uint32_t)(uintptr_t)bdk_fb);
    log_str(" clkL="); log_hex(CLOCK(CLK_RST_CONTROLLER_CLK_OUT_ENB_L));
    log_str(" rstL="); log_hex(CLOCK(CLK_RST_CONTROLLER_RST_DEVICES_L));
    log_str(" winOpt="); log_hex(DISPLAY_A(DC_WIN_WIN_OPTIONS));
    log_str(" winSz="); log_hex(DISPLAY_A(DC_WIN_SIZE));
    log_str(" pwm0="); log_hex(PWM(PWM_CONTROLLER_PWM_CSR_0));
    log_str(" hidrev="); log_hex(APB_MISC(APB_MISC_GP_HIDREV));
    log_str("\n"); log_flush();

    DISPLAY_A(DC_CMD_STATE_ACCESS) = 0; /* assembly/active */
    DISPLAY_A(DC_CMD_DISPLAY_WINDOW_HEADER) = WINDOW_A_SELECT;

    uint32_t win_sz = DISPLAY_A(DC_WIN_SIZE);
    uint32_t w = win_sz & 0xFFFFu;
    uint32_t h_px = (win_sz >> 16) & 0xFFFFu;
    uint32_t stride = DISPLAY_A(DC_WIN_LINE_STRIDE) & 0xFFFFu;
    uint32_t depth = DISPLAY_A(DC_WIN_COLOR_DEPTH);

    if (w == 0 || h_px == 0) { w = 720; h_px = 1280; }
    if (stride == 0) stride = w * 4u;

    uint32_t fb0 = bdk_fb ? (uint32_t)(uintptr_t)bdk_fb : FB0_ADDR;
    h->magic = 0x54454752u;
    h->fb0 = fb0;
    h->fb1 = (fb0 == FB0_ADDR) ? FB1_ADDR : (fb0 + 0x400000u);
    h->win_w = w;
    h->win_h = h_px;
    h->stride_bytes = stride;
    h->color_depth = depth;
    h->ccplex_alive = 0;
    uint32_t ksz = (uint32_t)((uintptr_t)_kernel64_embed_end - (uintptr_t)_kernel64_embed);
    h->kernel_size = ksz;

    /* Clear FB0 to visible teal-blue + white top bar so we immediately confirm Display + Backlight work */
    volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)h->fb0;
    uint32_t words = (stride * h_px) / 4u;
    for (uint32_t i = 0; i < words; i++) {
        fb[i] = (i < w * 40u) ? 0xFFFFFFFFu : 0xFFAA5500u;
    }

    /* Point DISPLAY_A Window A to FB0 */
    DISPLAY_A(DC_CMD_DISPLAY_WINDOW_HEADER) = WINDOW_A_SELECT;
    DISPLAY_A(DC_WINBUF_START_ADDR) = h->fb0;
    DISPLAY_A(DC_CMD_STATE_CONTROL) = GENERAL_UPDATE | WIN_A_UPDATE;
    DISPLAY_A(DC_CMD_STATE_CONTROL) = GENERAL_ACT_REQ | WIN_A_ACT_REQ;
    udelay(500000); /* Hold 0.5s so BPMP display is clearly visible before CCPLEX takes over */
}

static void boot_ccplex_smp(uint32_t entry_addr) {
    /* Put all 4 CPU cores in reset */
    REG32(CAR_RST_CPUG_SET) = 0x0F0F000Fu;

    /* Ensure PLLX is enabled & locked (if not already) */
    if (!(REG32(CAR_PLLX_BASE) & (1u << 30))) {
        REG32(CAR_PLLX_MISC_3) &= ~(1u << 3);
        udelay(2);
        REG32(CAR_PLLX_BASE) = (1u << 30) | (0x53u << 8) | 0x4u; /* ~1.0 GHz */
        REG32(CAR_PLLX_MISC) |= (1u << 18);
        uint32_t t0 = REG32(TMRUS_CNTR_1US);
        while (!(REG32(CAR_PLLX_BASE) & (1u << 27))) {
            if ((uint32_t)(REG32(TMRUS_CNTR_1US) - t0) > 10000u) break;
        }
    }

    /* Select PLLX as CCLK source */
    REG32(CAR_CCLK_BURST) = 0x20008888u;
    REG32(CAR_SUPER_CCLK_DIV) = 0x80000000u;

    /* Set AArch64 reset vector (bit 0 = 1 -> AArch64) */
    REG32(MY_SB_AA64_RESET_LOW)  = entry_addr | 1u;
    REG32(MY_SB_AA64_RESET_HIGH) = 0u;

    /* Power on CRAIL (0) and all 4 Cortex-A57 cores: CE0=14, CE1=9, CE2=10, CE3=11 */
    pmc_power_on(0);
    pmc_power_on(14);
    pmc_power_on(9);
    pmc_power_on(10);
    pmc_power_on(11);

    /* Clear halt & CSR for all 4 cores, enable clocks, release resets */
    REG32(FLOW_CPU0_CSR) = 0u; REG32(FLOW_HALT_CPU0) = 0u;
    REG32(FLOW_CPU1_CSR) = 0u; REG32(FLOW_HALT_CPU1) = 0u;
    REG32(FLOW_CPU2_CSR) = 0u; REG32(FLOW_HALT_CPU2) = 0u;
    REG32(FLOW_CPU3_CSR) = 0u; REG32(FLOW_HALT_CPU3) = 0u;
    REG32(CAR_CLK_CPUG_CLR) = 0x0F00000Fu;
    udelay(10);
    REG32(CAR_RST_CPUG_CLR) = 0x0F0F000Fu;
}

void bpmp_main(void) {
    BootHandoff *h = (BootHandoff *)(uintptr_t)HANDOFF_ADDR;
    init_display_handoff(h);

    /* Copy embedded AArch64 kernel from IRAM to DRAM 0x80100000 */
    const uint32_t *src = (const uint32_t *)(uintptr_t)_kernel64_embed;
    volatile uint32_t *dst = (volatile uint32_t *)(uintptr_t)KERNEL64_ADDR;
    uint32_t kwords = (h->kernel_size + 3u) / 4u;
    for (uint32_t i = 0; i < kwords; i++) {
        dst[i] = src[i];
    }

    /* Power on Maxwell GM20B GPU partition (part 1) so AArch64 can probe NV_PMC_BOOT_0 */
    pmc_power_on(1);

    log_str("[5] booting ccplex cpu0...\n"); log_flush();
    /* Boot Cortex-A57 Core 0 via Hekate BDK (supports both Erista and Mariko) */
    ccplex_boot_cpu0(KERNEL64_ADDR, true);

    /* Wait up to 2s for CCPLEX heartbeat; if alive, BPMP halts cleanly */
    uint32_t t0 = REG32(TMRUS_CNTR_1US);
    while (h->ccplex_alive != 0xCAFEBABEu) {
        if ((uint32_t)(REG32(TMRUS_CNTR_1US) - t0) > 2000000u) {
            log_str("[6] TIMEOUT waiting for ccplex_alive!\n"); log_flush();
            /* Visual fallback indicator (amber bar at top) if CCPLEX failed to start */
            volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)h->fb0;
            for (uint32_t i = 0; i < h->win_w * 32u; i++) fb[i] = 0xFF00AAFFu;
            break;
        }
    }
    if (h->ccplex_alive == 0xCAFEBABEu) {
        udelay(500000);
        log_str("[6] ccplex_alive=0xCAFEBABE! stage64=");
        log_hex(h->kernel_size);
        log_str("\n");
        log_flush();
    }
    if (g_sd_ok) sd_unmount();

    while (1) {
        REG32(FLOW_HALT_COP) = (2u << 29); /* FLOW_MODE_STOP */
    }
}

