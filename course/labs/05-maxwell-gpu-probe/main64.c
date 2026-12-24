#include <stdint.h>

#ifndef EXERCISE_HOLD_RESET
#define EXERCISE_HOLD_RESET 0
#endif
#ifndef EXERCISE_PROBE_MC_EMEM
#define EXERCISE_PROBE_MC_EMEM 0
#endif

#define MC_EMEM_CFG         0x70019050u
#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define TMRUS_CNTR_1US      0x60005010u
#define CAR_BASE            0x60006000u
#define CAR_CLK_ENB_X_SET   (CAR_BASE + 0x284u)
#define CAR_RST_DEV_X_CLR   (CAR_BASE + 0x294u)
#define CAR_CLK_SRC_GPUBUS  (CAR_BASE + 0x600u)
#define CAR_PLLP_OUTC       (CAR_BASE + 0x67Cu)
#define CAR_GPU_BIT         (1u << 24)
#define CAR_PLLG_REF_BIT    (1u << 29)

#define GPU_NV_PMC_BOOT_0   0x57000000u
#define GM20B_ARCH_MASK     0x1FF00000u
#define GM20B_ARCH_ID       0x12B00000u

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
#define PMC_GPU_RG_CNTRL    (PMC_BASE + 0x2D4u)
#define PMC_SCRATCH0_RCM    0x02u
#define PMC_CNTRL_MAIN_RST  0x10u

#define HANDOFF_ADDR        0x80080000u
#define PANEL_HEIGHT_PX     1280u
#define LANDSCAPE_W         1280
#define LANDSCAPE_H         720
#define CACHE_LINE_BYTES    64u

#define COLOR_PASS_GREEN    0xFF1B5E20u
#define COLOR_WARN_AMBER    0xFFE65100u
#define COLOR_BIT_ONE       0xFF00E676u
#define COLOR_BIT_ZERO      0xFF263238u
#define HOLD_TIME_US        4000000u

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

static void gpu_init(void) {
    /* Enable PLLP_OUT5 (GM20B pwr clock), PLLG_REF, and GPU clock */
    REG32(CAR_PLLP_OUTC) = (REG32(CAR_PLLP_OUTC) & 0x0000FFFFu) |
                           (2u << 24) | (1u << 18) | (1u << 17) | (1u << 16);
    REG32(CAR_CLK_ENB_X_SET) = CAR_GPU_BIT | CAR_PLLG_REF_BIT;
    delay_us(10);
    REG32(PMC_GPU_RG_CNTRL) = 0u;
    delay_us(10);
#if !EXERCISE_HOLD_RESET
    REG32(CAR_RST_DEV_X_CLR) = CAR_GPU_BIT;
#endif
    delay_us(100);
}

static void draw_boot0_status(uint32_t fb_addr, uint32_t stride_px, uint32_t boot0, uint32_t emem_cfg) {
    volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)fb_addr;
    uint32_t bg = ((boot0 & GM20B_ARCH_MASK) == GM20B_ARCH_ID) ? COLOR_PASS_GREEN : COLOR_WARN_AMBER;

    /* Render status background + 32-bit binary LED strip of NV_PMC_BOOT_0 */
    for (int ly = 0; ly < LANDSCAPE_H; ly++) {
        for (int lx = 0; lx < LANDSCAPE_W; lx++) {
            uint32_t c = bg;
            if (ly >= 260 && ly < 380) {
                int bit_idx = 31 - (lx / (LANDSCAPE_W / 32));
                if (bit_idx >= 0 && bit_idx < 32 && (lx % (LANDSCAPE_W / 32)) < 32) {
                    c = (boot0 & (1u << bit_idx)) ? COLOR_BIT_ONE : COLOR_BIT_ZERO;
                }
            }
#if EXERCISE_PROBE_MC_EMEM
            else if (ly >= 440 && ly < 560) {
                int bit_idx = 31 - (lx / (LANDSCAPE_W / 32));
                if (bit_idx >= 0 && bit_idx < 32 && (lx % (LANDSCAPE_W / 32)) < 32) {
                    c = (emem_cfg & (1u << bit_idx)) ? COLOR_BIT_ONE : COLOR_BIT_ZERO;
                }
            }
#else
            (void)emem_cfg;
#endif
            put_px(fb, stride_px, lx, ly, c);
        }
    }
    dcache_clean_range((uintptr_t)fb_addr, (uintptr_t)stride_px * sizeof(uint32_t) * PANEL_HEIGHT_PX);
}

static void present_fb(uint32_t fb_addr) {
    REG32(DC_CMD_WIN_HDR) = WINDOW_A_SELECT;
    REG32(DC_WINBUF_START) = fb_addr;
    REG32(DC_CMD_STATE_CTRL) = GENERAL_UPDATE | WIN_A_UPDATE;
    REG32(DC_CMD_STATE_CTRL) = GENERAL_ACT_REQ | WIN_A_ACT_REQ;
}

static void signal_bpmp_reboot(void) {
    REG32(PMC_BASE + 0x164u) = 0xCAFEBEEFu;
    while (1) {
        __asm__ volatile("wfe");
    }
}

void kernel64_main(void) {
    volatile LabHandoff *h = (volatile LabHandoff *)(uintptr_t)HANDOFF_ADDR;
    uint32_t stride_px = h->stride_bytes / sizeof(uint32_t);

    /* Paint a dark-blue pre-probe frame so we know CCPLEX booted even if GPU MMIO stalls */
    volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)h->fb0;
    for (int ly = 0; ly < LANDSCAPE_H; ly++)
        for (int lx = 0; lx < LANDSCAPE_W; lx++)
            put_px(fb, stride_px, lx, ly, 0xFF0D47A1u);
    dcache_clean_range((uintptr_t)h->fb0, (uintptr_t)stride_px * sizeof(uint32_t) * PANEL_HEIGHT_PX);
    present_fb(h->fb0);

    gpu_init();

    /* Paint purple + 4 diagnostic LED strips (HIDREV, CLK_ENB_X, RST_DEV_X, GPU_RG_CNTRL)
     * before reading 0x57000000 */
    uint32_t diag[4] = {
        REG32(0x70000804u), /* APBMISC_GP_HIDREV */
        REG32(0x60006280u), /* CLK_OUT_ENB_X */
        REG32(0x6000628Cu), /* RST_DEVICES_X */
        REG32(PMC_GPU_RG_CNTRL)
    };
    for (int ly = 0; ly < LANDSCAPE_H; ly++) {
        for (int lx = 0; lx < LANDSCAPE_W; lx++) {
            uint32_t c = 0xFF6A1B9Au;
            for (int r = 0; r < 4; r++) {
                int y0 = 100 + r * 120;
                if (ly >= y0 && ly < y0 + 60) {
                    int bit_idx = 31 - (lx / (LANDSCAPE_W / 32));
                    if (bit_idx >= 0 && bit_idx < 32 && (lx % (LANDSCAPE_W / 32)) < 32)
                        c = (diag[r] & (1u << bit_idx)) ? COLOR_BIT_ONE : COLOR_BIT_ZERO;
                }
            }
            put_px(fb, stride_px, lx, ly, c);
        }
    }
    dcache_clean_range((uintptr_t)h->fb0, (uintptr_t)stride_px * sizeof(uint32_t) * PANEL_HEIGHT_PX);
    present_fb(h->fb0);

#if EXERCISE_HOLD_RESET
    uint32_t boot0 = 0u;
#else
    uint32_t boot0 = REG32(GPU_NV_PMC_BOOT_0);
#endif
    uint32_t emem_cfg = REG32(MC_EMEM_CFG);
    draw_boot0_status(h->fb0, stride_px, boot0, emem_cfg);
    present_fb(h->fb0);
    delay_us(HOLD_TIME_US);
    signal_bpmp_reboot();
}

