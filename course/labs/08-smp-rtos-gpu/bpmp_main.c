#include <stdint.h>
#include <stddef.h>
#include <display/di.h>
#include <power/max77620.h>
#include <power/max7762x.h>
#include <power/max77812.h>
#include <soc/ccplex.h>
#include <soc/hw_init.h>
#include <soc/clock.h>
#include <soc/fuse.h>
#include <soc/gpio.h>
#include <soc/i2c.h>
#include <soc/pinmux.h>
#include <soc/pmc.h>
#include <soc/t210.h>

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define PMC_SCRATCH0    (PMC_BASE + 0x050u)
#define PMC_SCRATCH49   (PMC_BASE + 0x164u)
#define REBOOT_MAGIC    0xCAFEBEEFu

#define TMRUS_CNTR_1US      0x60005010u

/* CAR */
#define CAR_BASE            0x60006000u
#define CAR_RST_CPUG_CLR    (CAR_BASE + 0x454u)
#define CAR_CLK_CPUG_SET    (CAR_BASE + 0x458u)
#define CPUG_CORES_MASK     0xFu

/* FLOW_CTLR */
#define FLOW_BASE           0x60007000u
#define FLOW_HALT_CPU1      (FLOW_BASE + 0x014u)
#define FLOW_CPU1_CSR       (FLOW_BASE + 0x018u)
#define FLOW_HALT_CPU2      (FLOW_BASE + 0x01Cu)
#define FLOW_CPU2_CSR       (FLOW_BASE + 0x020u)
#define FLOW_HALT_CPU3      (FLOW_BASE + 0x024u)
#define FLOW_CPU3_CSR       (FLOW_BASE + 0x028u)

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

static void gpu_power_rail_enable(void) {
    if (hw_get_chip_id() == GP_HIDREV_MAJOR_T210) {
        /* Erista (T210): MAX77620 GPIO6 + MAX77621 GPU regulator (0.85V) */
        max77620_config_gpio(6, MAX77620_GPIO_OUTPUT_ENABLE);
        max77621_config_default(REGULATOR_GPU0, MAX77621_CTRL_HOS_CFG);
        max7762x_regulator_set_voltage(REGULATOR_GPU0, 850000);
        max7762x_regulator_enable(REGULATOR_GPU0, true);
    } else {
        /* Mariko (T210B01): MAX77812 Phase M1 GPU regulator (0.80V) */
        u8 addr = !(FUSE(FUSE_RESERVED_ODM28_B01) & 1) ? MAX77812_PHASE31_CPU_I2C_ADDR : MAX77812_PHASE211_CPU_I2C_ADDR;
        i2c_send_byte(I2C_5, addr, MAX77812_REG_M1_VOUT, (800000 - 250000) / 5000);
        u8 en = i2c_recv_byte(I2C_5, addr, MAX77812_REG_EN_CTRL);
        i2c_send_byte(I2C_5, addr, MAX77812_REG_EN_CTRL, en | MAX77812_EN_CTRL_EN_M1_MASK);
    }
    delay_us(2000);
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
    /* Wake Cortex-A57 Core 0 via BDK (lock=false), then power & release Cores 1..3 */
    REG32(PMC_SCRATCH49) = 0u;
    ccplex_boot_cpu0(entry_addr, false);

    pmc_domain_pwrgate_set(POWER_RAIL_CE1, ENABLE);
    pmc_domain_pwrgate_set(POWER_RAIL_CE2, ENABLE);
    pmc_domain_pwrgate_set(POWER_RAIL_CE3, ENABLE);

    REG32(FLOW_CPU1_CSR) = 0u;
    REG32(FLOW_HALT_CPU1) = 0u;
    REG32(FLOW_CPU2_CSR) = 0u;
    REG32(FLOW_HALT_CPU2) = 0u;
    REG32(FLOW_CPU3_CSR) = 0u;
    REG32(FLOW_HALT_CPU3) = 0u;

    uint32_t sec_mask = CPUG_CORES_MASK & ~1u;
    REG32(CAR_CLK_CPUG_SET) = (sec_mask << 24) | sec_mask;
    delay_us(10);
    REG32(CAR_RST_CPUG_CLR) = (sec_mask << 24) | (sec_mask << 16) | sec_mask;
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

    gpu_power_rail_enable();
    wake_ccplex_smp(KERNEL64_ADDR);

    while (REG32(PMC_SCRATCH49) != REBOOT_MAGIC) {
        delay_us(50000u);
    }
    reboot_to_hekate();
}
