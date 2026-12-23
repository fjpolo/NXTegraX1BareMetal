#include <stdint.h>

/* Set to 1 (or pass -DEXERCISE_*=1) to enable each exercise */
#ifndef EXERCISE_DISABLE_CORE2
#define EXERCISE_DISABLE_CORE2 0
#endif
#ifndef EXERCISE_VOLDOWN_EXIT
#define EXERCISE_VOLDOWN_EXIT 0
#endif

#if EXERCISE_DISABLE_CORE2
#define SMP_DONE_MASK 0x0Au
#else
#define SMP_DONE_MASK 0x0Eu
#endif

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define TMRUS_CNTR_1US 0x60005010u
#define DISPLAY_A_BASE 0x54200000u
#define DC_CMD_STATE_CTRL (DISPLAY_A_BASE + 0x041u * 4u)
#define DC_CMD_WIN_HDR (DISPLAY_A_BASE + 0x042u * 4u)
#define DC_WINBUF_START (DISPLAY_A_BASE + 0x800u * 4u)

#define WINDOW_A_SELECT (1u << 4)
#define GENERAL_UPDATE (1u << 8)
#define WIN_A_UPDATE (1u << 9)
#define GENERAL_ACT_REQ (1u << 0)
#define WIN_A_ACT_REQ (1u << 1)

/* Tegra GPIO Port X (Bank 5, Port 3): Vol+ = bit 6, Vol- = bit 7 (active low)
 */
#define GPIO_X_CNF 0x6000D50Cu
#define GPIO_X_OE 0x6000D51Cu
#define GPIO_X_IN 0x6000D53Cu
#define GPIO_VOL_UP_BIT (1u << 6)
#define GPIO_VOL_DOWN_BIT (1u << 7)

#define PMC_BASE 0x7000E400u
#define PMC_CNTRL (PMC_BASE + 0x000u)
#define PMC_SCRATCH0 (PMC_BASE + 0x050u)
#define PMC_SCRATCH0_RCM 0x02u
#define PMC_CNTRL_MAIN_RST 0x10u

#define HANDOFF_ADDR 0x80080000u
#define PANEL_HEIGHT_PX 1280u
#define LANDSCAPE_W 1280
#define LANDSCAPE_H 720
#define NUM_CORES 4
#define SLICE_H (LANDSCAPE_H / NUM_CORES)
#define CACHE_LINE_BYTES 64u

#define MAX_FRAMES 300
#define FRAME_DELAY_US 33333u

typedef struct {
  uint32_t magic;
  uint32_t fb0;
  uint32_t fb1;
  uint32_t stride_bytes;
} LabHandoff;

volatile uint32_t g_smp_ready = 0;
volatile uint32_t g_smp_epoch = 0;
volatile uint32_t g_smp_done = 0;
static volatile uint32_t g_cur_fb = 0;
static volatile uint32_t g_stride_px = 0;
static volatile uint32_t g_frame_idx = 0;

static void delay_us(uint32_t us) {
  uint32_t t0 = REG32(TMRUS_CNTR_1US);
  while ((uint32_t)(REG32(TMRUS_CNTR_1US) - t0) < us) {
  }
}

static void dcache_clean_range(uintptr_t start, uintptr_t size) {
  uintptr_t p = start & ~(uintptr_t)(CACHE_LINE_BYTES - 1u);
  uintptr_t end = start + size;
  for (; p < end; p += CACHE_LINE_BYTES) {
    __asm__ volatile("dc cvac, %0" ::"r"(p) : "memory");
  }
  __asm__ volatile("dsb sy" ::: "memory");
}

static inline void put_px(volatile uint32_t *fb, uint32_t stride_px, int lx,
                          int ly, uint32_t argb) {
  int px = ly;
  int py = (int)(PANEL_HEIGHT_PX - 1u) - lx;
  fb[(uint32_t)py * stride_px + (uint32_t)px] = argb;
}

static void render_slice(uint32_t core_id, uint32_t fb_addr, uint32_t stride_px,
                         uint32_t frame) {
  static const uint32_t core_base[NUM_CORES] = {
      0xFFE53935u, /* Core 0: Red */
      0xFF43A047u, /* Core 1: Green */
      0xFF1E88E5u, /* Core 2: Blue */
      0xFFFDD835u  /* Core 3: Yellow */
  };
  volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)fb_addr;
  int y0 = (int)(core_id * SLICE_H);
  int y1 = y0 + SLICE_H;
  int pulse_x = (int)((frame * 16u + core_id * 160u) % (uint32_t)LANDSCAPE_W);

  for (int ly = y0; ly < y1; ly++) {
    for (int lx = 0; lx < LANDSCAPE_W; lx++) {
      uint32_t c = (lx >= pulse_x && lx < pulse_x + 80) ? 0xFFFFFFFFu
                                                        : core_base[core_id];
      put_px(fb, stride_px, lx, ly, c);
    }
  }
}
/*
 * Entry point for Cortex-A57 secondary cores (core_id = 1..3), called from
 * start64.S after each secondary core enables its MMU/caches and waits for
 * g_smp_ready.
 *
 * Each iteration sleeps in WFE until Core 0 increments g_smp_epoch and issues
 * SEV, renders this core's horizontal 180-pixel slice (Green/Blue/Yellow) into
 * the active backbuffer g_cur_fb, atomically sets its completion bit in
 * g_smp_done (with release semantics), and wakes Core 0 with SEV.
 */
void secondary_main(uint32_t core_id) {
  uint32_t seen_epoch = 0;
  while (1) {
    /* Sleep in low-power WFE until Core 0 publishes a new frame epoch */
    while (g_smp_epoch == seen_epoch) {
      __asm__ volatile("wfe"); //
    }
    seen_epoch = g_smp_epoch;

    /* Render this core's 1280x180 slice into the current backbuffer */
    render_slice(core_id, g_cur_fb, g_stride_px, g_frame_idx);

    /* Publish completion bit (1 << core_id) and wake Core 0 */
    __atomic_fetch_or(&g_smp_done, (1u << core_id), __ATOMIC_RELEASE);
    __asm__ volatile("sev");
  }
}

static void present_fb(uint32_t fb_addr) {
  REG32(DC_CMD_WIN_HDR) = WINDOW_A_SELECT;
  REG32(DC_WINBUF_START) = fb_addr;
  REG32(DC_CMD_STATE_CTRL) = GENERAL_UPDATE | WIN_A_UPDATE;
  REG32(DC_CMD_STATE_CTRL) = GENERAL_ACT_REQ | WIN_A_ACT_REQ;
}

static int vol_combo_pressed(void) {
  uint32_t in = REG32(GPIO_X_IN);
#if EXERCISE_VOLDOWN_EXIT
  return (in & GPIO_VOL_DOWN_BIT) == 0u;
#else
  return ((in & GPIO_VOL_UP_BIT) == 0u) && ((in & GPIO_VOL_DOWN_BIT) == 0u);
#endif
}

static void gpio_vol_init(void) {
  /* Configure Vol+ / Vol- GPIO Port X bits 6 & 7 as inputs */
  REG32(GPIO_X_CNF) |= (GPIO_VOL_UP_BIT | GPIO_VOL_DOWN_BIT);
  REG32(GPIO_X_OE) &= ~(GPIO_VOL_UP_BIT | GPIO_VOL_DOWN_BIT);
}

static void smp_release_secondaries(void) {
  g_smp_ready = 1;
  /* Cores 1..3 poll g_smp_ready in start64.S with D-cache OFF; clean to DRAM */
  dcache_clean_range((uintptr_t)&g_smp_ready, sizeof(g_smp_ready));
  __asm__ volatile("dsb sy; sev" ::: "memory");
}

static void run_smp_frames(volatile LabHandoff *h) {
  for (uint32_t f = 0; f < MAX_FRAMES; f++) {
    uint32_t fb = (f & 1u) ? h->fb1 : h->fb0;
    g_cur_fb = fb;
    g_frame_idx = f;
    g_smp_done = 0;
    __asm__ volatile("dmb sy" ::: "memory");
    g_smp_epoch++;
    __asm__ volatile("dsb sy; sev" ::: "memory");

    render_slice(0u, fb, g_stride_px, f);
    while (__atomic_load_n(&g_smp_done, __ATOMIC_ACQUIRE) != SMP_DONE_MASK) {
      __asm__ volatile("wfe");
    }

    dcache_clean_range((uintptr_t)fb, (uintptr_t)g_stride_px *
                                          sizeof(uint32_t) * PANEL_HEIGHT_PX);
    present_fb(fb);

    if (vol_combo_pressed())
      break;
    delay_us(FRAME_DELAY_US);
  }
}

static void signal_bpmp_reboot(void) {
  REG32(PMC_BASE + 0x164u) = 0xCAFEBEEFu;
  while (1) {
    __asm__ volatile("wfe");
  }
}

/*
 * Entry point for Cortex-A57 Core 0 (primary core) in AArch64 EL3, called from
 * start64.S after the identity MMU and I/D-caches are enabled.
 *
 * 1. Reads the shared LabHandoff struct from DRAM (0x80080000) to obtain the
 *    double-buffered framebuffer addresses and stride.
 * 2. Configures Tegra GPIO Port X (Vol+ / Vol-) as inputs for exit polling.
 * 3. Releases secondary cores 1..3 from their WFE spin-wait by setting
 *    g_smp_ready = 1 and issuing DSB SY + SEV.
 *    - WFE (Wait For Event): puts a core into a low-power standby state if its
 *      1-bit local Event Register is 0; if the Event Register is 1, WFE clears
 *      it and continues immediately (preventing missed-wakeup races when paired
 *      with a condition check loop).
 *    - SEV (Send Event): broadcasts an event signal to ALL cores in the
 *      cluster, setting each core's Event Register to 1 so any core sleeping in
 *      WFE wakes up and re-checks its condition (g_smp_ready, g_smp_epoch, or
 *      g_smp_done). DSB SY before SEV ensures the shared-memory store is
 *      visible to all cores before they wake.
 * 4. Runs up to MAX_FRAMES (300) at ~30 FPS, coordinating all 4 cores per frame
 *    with SEV/WFE, cleaning the D-cache for the active framebuffer, flipping
 *    DISPLAY_A, and breaking early if the Vol+/Vol- exit combo is pressed.
 * 5. Signals the BPMP (PMC_SCRATCH0x164 = 0xCAFEBEEF) to perform a clean
 *    MAX77620 PMIC reboot back to Hekate, then parks Core 0 in WFE.
 */
void kernel64_main(void) {
  /* Read framebuffer addresses and stride passed by BPMP Stage 1 */
  volatile LabHandoff *h = (volatile LabHandoff *)(uintptr_t)HANDOFF_ADDR;
  g_stride_px = h->stride_bytes / sizeof(uint32_t);

  /* Initialize Vol+ / Vol- GPIO inputs, then wake secondary cores 1..3 */
  gpio_vol_init();
  smp_release_secondaries();

  /* Render and present double-buffered SMP frames until exit or MAX_FRAMES */
  run_smp_frames(h);

  /* Ask BPMP to reboot back into Hekate and park Core 0 */
  signal_bpmp_reboot();
}
