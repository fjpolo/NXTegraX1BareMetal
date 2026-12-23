#include <stdint.h>

/* Set to 1 (or pass -DEXERCISE_SKIP_DCACHE_CLEAN=1) for Exercise 1 */
#ifndef EXERCISE_SKIP_DCACHE_CLEAN
#define EXERCISE_SKIP_DCACHE_CLEAN 0
#endif

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define TMRUS_CNTR_1US      0x60005010u
#define DISPLAY_A_BASE      0x54200000u
#define DC_CMD_STATE_CTRL   (DISPLAY_A_BASE + 0x041u * 4u)
#define DC_CMD_WIN_HDR      (DISPLAY_A_BASE + 0x042u * 4u)
#define DC_WINBUF_START     (DISPLAY_A_BASE + 0x800u * 4u)

#define WINDOW_A_SELECT     (1u << 4)
#define GENERAL_UPDATE      (1u << 8)
#define WIN_A_UPDATE        (1u << 9)
#define GENERAL_ACT_REQ     (1u << 0)
#define WIN_A_ACT_REQ       (1u << 1)

#define PMC_BASE            0x7000E400u
#define PMC_CNTRL           (PMC_BASE + 0x000u)
#define PMC_SCRATCH0        (PMC_BASE + 0x050u)
#define PMC_SCRATCH0_RCM    0x02u
#define PMC_CNTRL_MAIN_RST  0x10u

#define HANDOFF_ADDR        0x80080000u
#define PANEL_HEIGHT_PX     1280u
#define LANDSCAPE_W         1280
#define LANDSCAPE_H         720
#define CACHE_LINE_BYTES    64u

#define BAR_W               160
#define FRAME_COUNT         120
#define FRAME_DELAY_US      33333u
#define BG_COLOR            0xFF102030u
#define BAR_COLOR           0xFF00E5FFu

typedef struct {
    uint32_t magic;
    uint32_t fb0;
    uint32_t fb1;
    uint32_t stride_bytes;
} LabHandoff;

static void delay_us(uint32_t us) {
    uint32_t t0 = REG32(TMRUS_CNTR_1US);
    while ((uint32_t)(REG32(TMRUS_CNTR_1US) - t0) < us) {
    }
}

static void dcache_clean_range(uintptr_t start, uintptr_t size) {
    uintptr_t p = start & ~(uintptr_t)(CACHE_LINE_BYTES - 1u);
    uintptr_t end = start + size;
    for (; p < end; p += CACHE_LINE_BYTES) {
        __asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

static inline void put_px(volatile uint32_t *fb, uint32_t stride_px, int lx, int ly, uint32_t argb) {
    int px = ly;
    int py = (int)(PANEL_HEIGHT_PX - 1u) - lx;
    fb[(uint32_t)py * stride_px + (uint32_t)px] = argb;
}

static void draw_frame(uint32_t fb_addr, uint32_t stride_px, int bar_x) {
    volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)fb_addr;
    for (int ly = 0; ly < LANDSCAPE_H; ly++) {
        for (int lx = 0; lx < LANDSCAPE_W; lx++) {
            uint32_t c = (lx >= bar_x && lx < bar_x + BAR_W) ? BAR_COLOR : BG_COLOR;
            put_px(fb, stride_px, lx, ly, c);
        }
    }
#if !EXERCISE_SKIP_DCACHE_CLEAN
    dcache_clean_range((uintptr_t)fb_addr, (uintptr_t)stride_px * sizeof(uint32_t) * PANEL_HEIGHT_PX);
#endif
}

static void present_fb(uint32_t fb_addr) {
    REG32(DC_CMD_WIN_HDR) = WINDOW_A_SELECT;
    REG32(DC_WINBUF_START) = fb_addr;
    REG32(DC_CMD_STATE_CTRL) = GENERAL_UPDATE | WIN_A_UPDATE;
    REG32(DC_CMD_STATE_CTRL) = GENERAL_ACT_REQ | WIN_A_ACT_REQ;
}

static void run_animation(volatile LabHandoff *h) {
    uint32_t stride_px = h->stride_bytes / sizeof(uint32_t);
    for (int f = 0; f < FRAME_COUNT; f++) {
        uint32_t fb = (f & 1) ? h->fb1 : h->fb0;
        int bar_x = (f * 16) % (LANDSCAPE_W - BAR_W);
        draw_frame(fb, stride_px, bar_x);
        present_fb(fb);
        delay_us(FRAME_DELAY_US);
    }
}

static void signal_bpmp_reboot(void) {
    REG32(PMC_BASE + 0x164u) = 0xCAFEBEEFu;
    while (1) {
        __asm__ volatile("wfe");
    }
}

void kernel64_main(void) {
    volatile LabHandoff *h = (volatile LabHandoff *)(uintptr_t)HANDOFF_ADDR;
    run_animation(h);
    signal_bpmp_reboot();
}

