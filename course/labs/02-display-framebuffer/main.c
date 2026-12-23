#include <display/di.h>
#include <power/max77620.h>
#include <soc/clock.h>
#include <soc/fuse.h>
#include <soc/gpio.h>
#include <soc/i2c.h>
#include <soc/pinmux.h>
#include <soc/t210.h>
#include <stddef.h>
#include <stdint.h>

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define TMRUS_CNTR_1US 0x60005010u
#define PMC_CNTRL (PMC_BASE + 0x000u)
#define PMC_SCRATCH0 (PMC_BASE + 0x050u)
#define PMC_SCRATCH0_RCM 0x02u
#define PMC_CNTRL_MAIN_RST 0x10u

/* Set to 1 (or pass -DEXERCISE_*=1) to enable each exercise over the vanilla
 * demo */
#ifndef EXERCISE_INSPECT_REGS
#define EXERCISE_INSPECT_REGS 0
#endif
#ifndef EXERCISE_TRIPLE_BUFFER
#define EXERCISE_TRIPLE_BUFFER 0
#endif
#ifndef EXERCISE_COLOR_SWAP
#define EXERCISE_COLOR_SWAP 0
#endif

#define FB0_ADDR 0x90000000u
#define FB1_ADDR 0x90400000u
#define FB2_ADDR 0x90800000u
#define FB_STRIDE_BYTES 0x400000u
#if EXERCISE_TRIPLE_BUFFER
#define FB_COUNT 3
#define FLIP_COUNT 9
#else
#define FB_COUNT 2
#define FLIP_COUNT 8
#endif

#define PANEL_WIDTH_PX 720u
#define PANEL_HEIGHT_PX 1280u
#define PANEL_BPP_BYTES 4u
#define PANEL_STRIDE_BYTES (PANEL_WIDTH_PX * PANEL_BPP_BYTES)
#define WIN_SIZE_H_MASK 0xFFFFu
#define WIN_SIZE_V_SHIFT 16u
#define WIN_SIZE_V_MASK 0xFFFFu
#define WIN_STRIDE_MASK 0xFFFFu

#define COLOR_DEPTH_B8G8R8A8 WIN_COLOR_DEPTH_B8G8R8A8
#define COLOR_DEPTH_R8G8B8A8 WIN_COLOR_DEPTH_R8G8B8A8
#define COLOR_SWAP_FLIP_INDEX 3
#define STATUS_BAR_W 32
#define STATUS_BAR_H 32
#define STATUS_COLOR_OK 0xFF00FF00u
#define STATUS_COLOR_ERR 0xFFFF0000u

#define LANDSCAPE_W 1280
#define LANDSCAPE_H 720
#define BAR_SECTION_H 480
#define NUM_COLOR_BARS 8
#define BAR_WIDTH_PX (LANDSCAPE_W / NUM_COLOR_BARS)
#define GRADIENT_H (LANDSCAPE_H - BAR_SECTION_H)

#define BACKLIGHT_LEVEL 200u
#define FLIP_INTERVAL_US 500000u

static void delay_us(uint32_t us) {
  uint32_t start = REG32(TMRUS_CNTR_1US);
  while ((uint32_t)(REG32(TMRUS_CNTR_1US) - start) < us) {
  }
}

/* Plot a 1280x720 landscape pixel onto the Switch's native 720x1280 portrait
 * panel. */
static inline void put_px(volatile uint32_t *fb, uint32_t stride_px, int lx,
                          int ly, uint32_t argb) {
  int px = ly;
  int py = (int)(PANEL_HEIGHT_PX - 1u) - lx;
  fb[(uint32_t)py * stride_px + (uint32_t)px] = argb;
}

static void draw_test_pattern(uint32_t fb_addr, uint32_t stride_px, int phase) {
  volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)fb_addr;
  static const uint32_t bars[NUM_COLOR_BARS] = {
      0xFFFFFFFFu, /* White */
      0xFFFFFF00u, /* Yellow */
      0xFF00FFFFu, /* Cyan */
      0xFF00FF00u, /* Green */
      0xFFFF00FFu, /* Magenta */
      0xFFFF0000u, /* Red */
      0xFF0000FFu, /* Blue */
      0xFF101820u  /* Dark slate */
  };

  for (int ly = 0; ly < LANDSCAPE_H; ly++) {
    for (int lx = 0; lx < LANDSCAPE_W; lx++) {
      uint32_t color;
      if (ly < BAR_SECTION_H) {
        int bar =
            ((lx + phase * BAR_WIDTH_PX) / BAR_WIDTH_PX) & (NUM_COLOR_BARS - 1);
        color = bars[bar];
      } else {
        uint32_t r = (uint32_t)((lx * 255) / (LANDSCAPE_W - 1));
        uint32_t g =
            (uint32_t)(((ly - BAR_SECTION_H) * 255) / (GRADIENT_H - 1));
        uint32_t b = phase ? 0xFFu : 0x40u;
        color = 0xFF000000u | (r << 16) | (g << 8) | b;
      }
      put_px(fb, stride_px, lx, ly, color);
    }
  }
}

#if EXERCISE_INSPECT_REGS
static void draw_status_badge(uint32_t fb_addr, uint32_t stride_px,
                              uint32_t color) {
  volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)fb_addr;
  for (int ly = 0; ly < STATUS_BAR_H; ly++) {
    for (int lx = 0; lx < STATUS_BAR_W; lx++) {
      put_px(fb, stride_px, lx, ly, color);
    }
  }
}
#endif

static void present_fb(uint32_t fb_addr, uint32_t color_depth) {
  DISPLAY_A(DC_CMD_DISPLAY_WINDOW_HEADER) =
      WINDOW_A_SELECT; /* Select Window A so the following window register write
                          applies to Window A */
#if EXERCISE_COLOR_SWAP
  DISPLAY_A(DC_WIN_COLOR_DEPTH) =
      color_depth; /* Configure pixel channel order (BGRA vs RGBA) */
#else
  (void)color_depth;
#endif
  DISPLAY_A(DC_WINBUF_START_ADDR) =
      fb_addr; /* Set the start address of the frame buffer */
  DISPLAY_A(DC_CMD_STATE_CONTROL) =
      GENERAL_UPDATE | WIN_A_UPDATE; /* Update the display */
  DISPLAY_A(DC_CMD_STATE_CONTROL) =
      GENERAL_ACT_REQ | WIN_A_ACT_REQ; /* Activate the display */
}

static u32 *tegra_display_init(uint32_t *out_stride_bytes) {
  /* Un-gate HOST1X/I2C5 and bring up DSI + DISPLAY_A + PWM backlight */
  clock_enable_fuse(true); /* Enable fuses */
  clock_enable_host1x();   /* Enable display controller clock */
  gpio_direction_input(
      GPIO_PORT_X,
      GPIO_PIN_6 | GPIO_PIN_7); /* Configure pins 6 and 7 of Port X as input */
  pinmux_config_i2c(I2C_5);     /* Configure I2C5 pins */
  clock_enable_i2c(I2C_5);      /* Enable I2C5 clock */
  i2c_init(I2C_5);              /* Initialize I2C5 */

  display_init(); /* Initialize display */
  u32 *bdk_fb = display_init_window_a_pitch();
  display_backlight_pwm_init();
  display_backlight_brightness(BACKLIGHT_LEVEL, 0);

  DISPLAY_A(DC_CMD_STATE_ACCESS) = 0;
  DISPLAY_A(DC_CMD_DISPLAY_WINDOW_HEADER) = WINDOW_A_SELECT;
  if (out_stride_bytes) {
    *out_stride_bytes = DISPLAY_A(DC_WIN_LINE_STRIDE) & WIN_STRIDE_MASK;
  }
  return bdk_fb;
}

static void reboot_to_hekate(void) {
  REG32(PMC_SCRATCH0) = 0u;
  uint8_t onoff2 =
      i2c_recv_byte(I2C_5, MAX77620_I2C_ADDR, MAX77620_REG_ONOFFCNFG2);
  onoff2 |= MAX77620_ONOFFCNFG2_SFT_RST_WK;
  i2c_send_byte(I2C_5, MAX77620_I2C_ADDR, MAX77620_REG_ONOFFCNFG2, onoff2);
  i2c_send_byte(I2C_5, MAX77620_I2C_ADDR, MAX77620_REG_ONOFFCNFG1,
                MAX77620_ONOFFCNFG1_SFT_RST);
  while (1) {
  }
}

void bpmp_main(void) {
  /* 1. Initialize clocks, I2C5, DISPLAY_A, and PWM backlight */
  uint32_t stride_bytes = 0;
  u32 *bdk_fb = tegra_display_init(&stride_bytes);
  uint32_t stride_px =
      stride_bytes ? (stride_bytes / PANEL_BPP_BYTES) : PANEL_WIDTH_PX;

#if EXERCISE_INSPECT_REGS
  /* Exercise 1: Inspect panel registers (DC_WIN_SIZE and DC_WIN_LINE_STRIDE) */
  uint32_t win_size = DISPLAY_A(DC_WIN_SIZE);
  uint32_t win_w = win_size & WIN_SIZE_H_MASK;
  uint32_t win_h = (win_size >> WIN_SIZE_V_SHIFT) & WIN_SIZE_V_MASK;
  uint32_t panel_ok = (win_w == PANEL_WIDTH_PX) && (win_h == PANEL_HEIGHT_PX) &&
                      (stride_bytes == PANEL_STRIDE_BYTES);
  uint32_t status_color = panel_ok ? STATUS_COLOR_OK : STATUS_COLOR_ERR;
#endif

  /* Exercise 2: Double buffering (FB_COUNT=2) or Triple buffering (FB_COUNT=3) */
  uint32_t fbs[FB_COUNT];
  fbs[0] = bdk_fb ? (uint32_t)(uintptr_t)bdk_fb : FB0_ADDR;
  fbs[1] = (fbs[0] == FB0_ADDR) ? FB1_ADDR : (fbs[0] + FB_STRIDE_BYTES);
#if EXERCISE_TRIPLE_BUFFER
  fbs[2] = (fbs[0] == FB0_ADDR) ? FB2_ADDR : (fbs[1] + FB_STRIDE_BYTES);
#endif

  for (int phase = 0; phase < FB_COUNT; phase++) {
    draw_test_pattern(fbs[phase], stride_px, phase);
#if EXERCISE_INSPECT_REGS
    draw_status_badge(fbs[phase], stride_px, status_color);
#endif
  }

  /* Exercise 3: Cycle framebuffers and optionally swap BGRA <-> RGBA */
  for (int i = 0; i < FLIP_COUNT; i++) {
#if EXERCISE_COLOR_SWAP
    uint32_t depth = (i >= COLOR_SWAP_FLIP_INDEX && (i & 1))
                         ? COLOR_DEPTH_R8G8B8A8
                         : COLOR_DEPTH_B8G8R8A8;
#else
    uint32_t depth = COLOR_DEPTH_B8G8R8A8;
#endif
    present_fb(fbs[i % FB_COUNT], depth);
    delay_us(FLIP_INTERVAL_US);
  }

  /* 3. Cleanly reboot back to Hekate via MAX77620 PMIC soft-reset with wake */
  reboot_to_hekate();
}
