#include <stdint.h>
#include <stddef.h>

#include "rom_data.h"
#include "nes_cpu.h"
#include "famicom_kbd.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define TMRUS_CNTR_1US      0x60005010u
#define PMC_CNTRL           0x7000E400u
#define PMC_SCRATCH0        0x7000E450u
#define GPIO_X_IN           0x6000D53Cu

#define DC_A_BASE           0x54200000u
#define DC_CMD_STATE_CTRL   (DC_A_BASE + 0x041u * 4u)
#define DC_CMD_WIN_HDR      (DC_A_BASE + 0x042u * 4u)
#define DC_WINBUF_START     (DC_A_BASE + 0x800u * 4u)
#define HANDOFF_ADDR        0x80080000u

typedef struct {
    uint32_t magic;
    uint32_t fb0;
    uint32_t fb1;
    uint32_t win_w;
    uint32_t win_h;
    uint32_t stride_bytes;
    uint32_t color_depth;
    volatile uint32_t ccplex_alive;
    uint32_t kernel_size;
} BootHandoff;

volatile uint32_t g_smp_ready = 0;

static NesCPU g_cpu;
static int16_t g_audio[2048];

static void dcache_clean_range(uintptr_t start, size_t size) {
    uintptr_t end = start + size;
    for (uintptr_t p = start & ~63ULL; p < end; p += 64) {
        __asm__ volatile("dc cvac, %0" :: "r"(p));
    }
    __asm__ volatile("dsb sy");
}

static void reboot_to_rcm(void) {
    REG32(PMC_SCRATCH0) = 2u;
    REG32(PMC_CNTRL) |= (1u << 4);
    while (1) {}
}

void secondary_main(uint64_t core_id) {
    (void)core_id;
    while (1) { __asm__ volatile("wfe"); }
}

void kernel64_main(void) {
    BootHandoff *h = (BootHandoff *)(uintptr_t)HANDOFF_ADDR;
    h->ccplex_alive = 0xCAFEBABEu;
    dcache_clean_range((uintptr_t)h, sizeof(*h));

    uint32_t win_w = h->win_w ? h->win_w : 720u;
    uint32_t win_h = h->win_h ? h->win_h : 1280u;
    uint32_t stride_px = (h->stride_bytes ? h->stride_bytes : win_w * 4u) / 4u;
    uint32_t fb_addrs[2] = { h->fb0, h->fb1 };

    nes_cpu_init(&g_cpu, ROM_PRG_DATA, ROM_CHR_DATA, ROM_CHR_SIZE, ROM_MIRRORING);

    uint32_t frame = 0, prev_btn = 3u, rcm_hold = 0;
    while (1) {
        uint32_t t0 = REG32(TMRUS_CNTR_1US);
        uint32_t cur_fb = fb_addrs[frame & 1u];
        uint32_t *fb = (uint32_t *)(uintptr_t)cur_fb;

        if (frame > 0) {
            uint32_t btn = ((~REG32(GPIO_X_IN)) >> 6) & 3u;
            if (btn == 3u) {
                if (++rcm_hold >= 30u) reboot_to_rcm();
            } else {
                rcm_hold = 0;
            }
            /* Vol+ sends RETURN (selects BASIC mode at title), Vol- resets NES */
            famicom_input_clear_keys(&g_cpu.input);
            if (btn & 1u) famicom_input_set_key(&g_cpu.input, FC_KEY_RETURN, true);
            if ((btn & 2u) && !(prev_btn & 2u)) nes_cpu_reset(&g_cpu);
            prev_btn = btn;
        }

        int nsamples = 0;
        nes_cpu_run_frame(&g_cpu, g_audio, &nsamples, 2048);

        /* Clear border + 3x upscale 256x240 -> 768x720 centered at (256, 0) rotated for 720x1280 panel */
        uint32_t total_words = stride_px * win_h;
        for (uint32_t i = 0; i < total_words; i++) fb[i] = 0xFF0A0A0Au;

        for (int ny = 0; ny < 240; ny++) {
            const uint32_t *src_row = &g_cpu.ppu.fb[ny * 256];
            int ly0 = ny * 3;
            for (int nx = 0; nx < 256; nx++) {
                /* Convert ABGR/RGBA to BGRA for DISPLAY_A WIN_COLOR_DEPTH_B8G8R8A8 */
                uint32_t c = src_row[nx];
                uint32_t bgra = 0xFF000000u | ((c & 0xFFu) << 16) | (c & 0xFF00u) | ((c >> 16) & 0xFFu);
                int lx0 = 256 + nx * 3;
                for (int dy = 0; dy < 3; dy++) {
                    int px = ly0 + dy;
                    for (int dx = 0; dx < 3; dx++) {
                        int py = 1279 - (lx0 + dx);
                        fb[(uint32_t)py * stride_px + (uint32_t)px] = bgra;
                    }
                }
            }
        }

        dcache_clean_range((uintptr_t)cur_fb, (size_t)stride_px * win_h * 4u);
        REG32(DC_CMD_WIN_HDR) = (1u << 4);
        REG32(DC_WINBUF_START) = cur_fb;
        REG32(DC_CMD_STATE_CTRL) = (1u << 8) | (1u << 9);
        REG32(DC_CMD_STATE_CTRL) = (1u << 0) | (1u << 1);

        while ((uint32_t)(REG32(TMRUS_CNTR_1US) - t0) < 16666u) {}
        frame++;
    }
}

