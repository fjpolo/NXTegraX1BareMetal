#include <stdint.h>
#include <stddef.h>
#include <display/di.h>
#include <power/max77620.h>
#include <soc/ccplex.h>
#include <soc/clock.h>
#include <soc/fuse.h>
#include <soc/gpio.h>
#include <soc/i2c.h>
#include <soc/pinmux.h>
#include <soc/t210.h>

#ifndef EXERCISE_DISABLE_CORE2
#define EXERCISE_DISABLE_CORE2 0
#endif

#if EXERCISE_DISABLE_CORE2
#define CPUG_CORES_MASK 0x0Bu
#else
#define CPUG_CORES_MASK 0x0Fu
#endif

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define PMC_SCRATCH0    (PMC_BASE + 0x050u)
#define PMC_SCRATCH49   (PMC_BASE + 0x164u)
#define REBOOT_MAGIC    0xCAFEBEEFu

#define TMRUS_CNTR_1US      0x60005010u

/* CAR */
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
#define FLOW_CPU0_CSR       (FLOW_BASE + 0x008u)
#define FLOW_HALT_CPU1      (FLOW_BASE + 0x014u)
#define FLOW_CPU1_CSR       (FLOW_BASE + 0x018u)
#define FLOW_HALT_CPU2      (FLOW_BASE + 0x01Cu)
#define FLOW_CPU2_CSR       (FLOW_BASE + 0x020u)
#define FLOW_HALT_CPU3      (FLOW_BASE + 0x024u)
#define FLOW_CPU3_CSR       (FLOW_BASE + 0x028u)

/* SB */
#define SB_AA64_RESET_LOW_R  0x6000C230u
#define SB_AA64_RESET_HIGH_R 0x6000C234u

/* PMC */
#define PMC_PWRGATE_TOGGLE  (PMC_BASE + 0x030u)
#define PMC_REMOVE_CLAMPING (PMC_BASE + 0x034u)
#define PMC_PWRGATE_STATUS  (PMC_BASE + 0x038u)
#define PMC_PART_CRAIL      0u
#define PMC_PART_CE0        14u
#define PMC_PART_CE1        9u
#define PMC_PART_CE2        10u
#define PMC_PART_CE3        11u

#define HANDOFF_ADDR        0x80080000u
#define KERNEL64_ADDR       0x80100000u
#define FB0_DEFAULT         0x90000000u
#define FB_STRIDE_BYTES     0x400000u
#define PANEL_WIDTH_PX      720u
#define BACKLIGHT_LEVEL     200u

typedef struct {
    uint32_t magic;
    uint32_t fb0;
    uint32_t fb1;
    uint32_t stride_bytes;
} LabHandoff;

extern const uint8_t _kernel64_embed[];
extern const uint8_t _kernel64_embed_end[];

static void delay_us(uint32_t us) {
    uint32_t start = REG32(TMRUS_CNTR_1US);
    while ((uint32_t)(REG32(TMRUS_CNTR_1US) - start) < us) {
    }
}

static void pmc_power_on(uint32_t part_id) {
    if (REG32(PMC_PWRGATE_STATUS) & (1u << part_id)) return;
    REG32(PMC_PWRGATE_TOGGLE) = (1u << 8) | part_id;
    while (!(REG32(PMC_PWRGATE_STATUS) & (1u << part_id))) {
    }
    delay_us(10);
    REG32(PMC_REMOVE_CLAMPING) = (1u << part_id);
    delay_us(10);
}

static u32 *tegra_display_init(uint32_t *out_stride) {
    clock_enable_fuse(true);
    clock_enable_host1x();
    gpio_direction_input(GPIO_PORT_X, GPIO_PIN_6 | GPIO_PIN_7);
    pinmux_config_i2c(I2C_5);
    clock_enable_i2c(I2C_5);
    i2c_init(I2C_5);

    display_init();
    u32 *bdk_fb = display_init_window_a_pitch();
    display_backlight_pwm_init();
    display_backlight_brightness(BACKLIGHT_LEVEL, 0);

    DISPLAY_A(DC_CMD_STATE_ACCESS) = 0;
    DISPLAY_A(DC_CMD_DISPLAY_WINDOW_HEADER) = WINDOW_A_SELECT;

    uint32_t stride = DISPLAY_A(DC_WIN_LINE_STRIDE) & 0xFFFFu;
    if (!stride) stride = PANEL_WIDTH_PX * 4u;
    if (out_stride) *out_stride = stride;
    return bdk_fb;
}

static void handoff_init(u32 *bdk_fb, uint32_t stride) {
    LabHandoff *h = (LabHandoff *)(uintptr_t)HANDOFF_ADDR;
    h->magic = 0x54454752u;
    h->fb0 = bdk_fb ? (uint32_t)(uintptr_t)bdk_fb : FB0_DEFAULT;
    h->fb1 = h->fb0 + FB_STRIDE_BYTES;
    h->stride_bytes = stride;
}

static void load_kernel64(uint32_t dst_addr) {
    uint32_t ksz = (uint32_t)((uintptr_t)_kernel64_embed_end - (uintptr_t)_kernel64_embed);
    volatile uint8_t *dst = (volatile uint8_t *)(uintptr_t)dst_addr;
    for (uint32_t i = 0; i < ksz; i++) dst[i] = _kernel64_embed[i];
}

static void wake_ccplex_smp(uint32_t entry_addr) {
    /* Wake Cortex-A57 Core 0 via BDK (powers MAX77621 CPU rail), then release Cores 1..3 */
    REG32(PMC_SCRATCH49) = 0u;
    ccplex_boot_cpu0(entry_addr, false);

    pmc_power_on(PMC_PART_CE1);
#if !EXERCISE_DISABLE_CORE2
    pmc_power_on(PMC_PART_CE2);
#endif
    pmc_power_on(PMC_PART_CE3);

    REG32(FLOW_CPU1_CSR) = 0u; REG32(FLOW_HALT_CPU1) = 0u;
#if !EXERCISE_DISABLE_CORE2
    REG32(FLOW_CPU2_CSR) = 0u; REG32(FLOW_HALT_CPU2) = 0u;
#endif
    REG32(FLOW_CPU3_CSR) = 0u; REG32(FLOW_HALT_CPU3) = 0u;
    REG32(CAR_CLK_CPUG_CLR) = (CPUG_CORES_MASK << 24) | CPUG_CORES_MASK;
    delay_us(10);
    REG32(CAR_RST_CPUG_CLR) = (CPUG_CORES_MASK << 24) | (CPUG_CORES_MASK << 16) | CPUG_CORES_MASK;
}

static void reboot_to_hekate(void) {
    REG32(PMC_SCRATCH0) = 0u;
    uint8_t onoff2 = i2c_recv_byte(I2C_5, MAX77620_I2C_ADDR, MAX77620_REG_ONOFFCNFG2);
    onoff2 |= MAX77620_ONOFFCNFG2_SFT_RST_WK;
    i2c_send_byte(I2C_5, MAX77620_I2C_ADDR, MAX77620_REG_ONOFFCNFG2, onoff2);
    i2c_send_byte(I2C_5, MAX77620_I2C_ADDR, MAX77620_REG_ONOFFCNFG1, MAX77620_ONOFFCNFG1_SFT_RST);
    while (1) {
    }
}

void bpmp_main(void) {
    uint32_t stride = 0;
    u32 *bdk_fb = tegra_display_init(&stride);
    handoff_init(bdk_fb, stride);
    load_kernel64(KERNEL64_ADDR);
    wake_ccplex_smp(KERNEL64_ADDR);

    while (REG32(PMC_SCRATCH49) != REBOOT_MAGIC) {
        delay_us(50000u);
    }

    reboot_to_hekate();
}

