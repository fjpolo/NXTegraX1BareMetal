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
#include <soc/t210.h>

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

/* SB */
#define SB_AA64_RESET_LOW_R  0x6000C230u
#define SB_AA64_RESET_HIGH_R 0x6000C234u

/* PMC */
#define PMC_PWRGATE_TOGGLE  (PMC_BASE + 0x030u)
#define PMC_REMOVE_CLAMPING (PMC_BASE + 0x034u)
#define PMC_PWRGATE_STATUS  (PMC_BASE + 0x038u)
#define PMC_PART_CRAIL      0u
#define PMC_PART_GPU_3D     1u
#define PMC_PART_CE0        14u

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

static void wake_ccplex_core0(uint32_t entry_addr) {
    /* Wake Cortex-A57 Core 0 in AArch64 EL3 via BDK (powers MAX77621 CPU rail) */
    REG32(PMC_SCRATCH49) = 0u;
    ccplex_boot_cpu0(entry_addr, true);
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

    /* Power on GM20B GPU rail (MAX77620/621 or MAX77812) before waking CCPLEX */
    gpu_power_rail_enable();
    wake_ccplex_core0(KERNEL64_ADDR);

    while (REG32(PMC_SCRATCH49) != REBOOT_MAGIC) {
        delay_us(50000u);
    }

    reboot_to_hekate();
}

