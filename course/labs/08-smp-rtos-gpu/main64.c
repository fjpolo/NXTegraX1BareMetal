#include <stdint.h>
#include "rtos64.h"
#include "gpu_fw.h"

/* Set to 1 (or pass -DEXERCISE_PINNED_CORES=1) to pin each GPU worker to a dedicated core */
#ifndef EXERCISE_PINNED_CORES
#define EXERCISE_PINNED_CORES 0
#endif

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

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
#define PMC_SCRATCH49       (PMC_BASE + 0x164u)
#define REBOOT_MAGIC        0xCAFEBEEFu

#define HANDOFF_ADDR        0x80080000u
#define PANEL_HEIGHT_PX     1280u
#define LANDSCAPE_W         1280
#define LANDSCAPE_H         720
#define CACHE_LINE_BYTES    64u

#define MAX_FRAMES          90u
#define FRAME_DELAY_TICKS   3u
#define COLOR_OK_BG         0xFF0B2918u
#define COLOR_WARN_BG       0xFF332005u
#define COLOR_PTIMER_BAR    0xFF00E5FFu
#define COLOR_LED_ON        0xFFFFD600u
#define COLOR_LED_OFF       0xFF1F2A38u

typedef struct {
    uint32_t magic;
    uint32_t fb0;
    uint32_t fb1;
    uint32_t stride_bytes;
} LabHandoff;

static volatile uint32_t g_front_fb = 0;
static volatile uint32_t g_back_fb = 0;
static volatile uint32_t g_stride_px = 0;

static const uint32_t k_core_colors[RTOS_MAX_CORES] = {
    0xFF76FF03u, /* Core 0: Lime */
    0xFF00E5FFu, /* Core 1: Cyan */
    0xFFFFAB00u, /* Core 2: Amber */
    0xFFE040FBu  /* Core 3: Magenta */
};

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

static void present_fb(uint32_t fb_addr) {
    REG32(DC_CMD_WIN_HDR) = WINDOW_A_SELECT;
    REG32(DC_WINBUF_START) = fb_addr;
    REG32(DC_CMD_STATE_CTRL) = GENERAL_UPDATE | WIN_A_UPDATE;
    REG32(DC_CMD_STATE_CTRL) = GENERAL_ACT_REQ | WIN_A_ACT_REQ;
}

static void signal_bpmp_reboot(void) {
    REG32(PMC_SCRATCH49) = REBOOT_MAGIC;
    while (1) {
        __asm__ volatile("wfe");
    }
}

static void render_smp_gpu_dashboard(uint32_t fb_addr, const GpuStatus *st) {
    volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)fb_addr;
    uint32_t bg = st->gm20b_ok ? COLOR_OK_BG : COLOR_WARN_BG;
    int core_w[RTOS_MAX_CORES];
    for (uint32_t c = 0; c < RTOS_MAX_CORES; c++) {
        uint32_t activity = st->core_launches[c] * 12u + uxTaskGetCoreContextSwitches(c) * 2u;
        core_w[c] = (int)(activity % (uint32_t)LANDSCAPE_W);
    }
    int timer_bar_w = (int)((st->ptimer_lo >> 16) % (uint32_t)LANDSCAPE_W);

    for (int ly = 0; ly < LANDSCAPE_H; ly++) {
        for (int lx = 0; lx < LANDSCAPE_W; lx++) {
            uint32_t c = bg;
            if (ly >= 60 && ly < 110 && lx < core_w[0]) {
                c = k_core_colors[0];
            } else if (ly >= 130 && ly < 180 && lx < core_w[1]) {
                c = k_core_colors[1];
            } else if (ly >= 200 && ly < 250 && lx < core_w[2]) {
                c = k_core_colors[2];
            } else if (ly >= 270 && ly < 320 && lx < core_w[3]) {
                c = k_core_colors[3];
            } else if (ly >= 360 && ly < 420 && lx < timer_bar_w) {
                c = COLOR_PTIMER_BAR;
            } else if (ly >= 470 && ly < 570) {
                int bit = 31 - (lx / (LANDSCAPE_W / 32));
                if (bit >= 0 && bit < 32 && (lx % (LANDSCAPE_W / 32)) < 32) {
                    c = (st->boot0 & (1u << bit)) ? COLOR_LED_ON : COLOR_LED_OFF;
                }
            }
            put_px(fb, g_stride_px, lx, ly, c);
        }
    }
    dcache_clean_range((uintptr_t)fb_addr, (uintptr_t)g_stride_px * sizeof(uint32_t) * PANEL_HEIGHT_PX);
}

static void task_gpu_worker(void *arg) {
    uint32_t worker_id = (uint32_t)(uintptr_t)arg;
    GpuLaunchDesc desc;
    desc.grid_x = 16u + worker_id;
    desc.grid_y = 9u;
    desc.grid_z = 1u;
    desc.block_x = 16u;
    desc.block_y = 16u;
    desc.block_z = 1u;
    desc.shader_addr = 0x80200000ULL + (uint64_t)worker_id * 0x1000ULL;
    desc.shared_mem_bytes = 4096u;
    desc.const_buf_addr_lo = 0x80210000u;
    desc.const_buf_addr_hi = 0u;
    desc.const_buf_size = 256u;

    while (1) {
        desc.grid_x++;
        gpu_launch_compute(&desc);
        vTaskDelay(1u + (worker_id & 1u));
    }
}

static void task_present_loop(void *arg) {
    (void)arg;
    for (uint32_t i = 0; i < MAX_FRAMES; i++) {
        GpuStatus st;
        gpu_get_status(&st);
        render_smp_gpu_dashboard(g_back_fb, &st);
        present_fb(g_back_fb);

        uint32_t tmp = g_front_fb;
        g_front_fb = g_back_fb;
        g_back_fb = tmp;

        vTaskDelay(FRAME_DELAY_TICKS);
    }
    signal_bpmp_reboot();
}

static void app_init(volatile LabHandoff *h) {
    g_stride_px = h->stride_bytes / sizeof(uint32_t);
    g_front_fb = h->fb0;
    g_back_fb = h->fb1;
    gpu_fw_init();

    /* Core 0 presents frames; Workers 1..3 submit QMD jobs across Cores 1..3 (or any core) */
    xTaskCreatePinnedToCore(task_present_loop, "present", 1024, 0, 2, 0, (1u << 0));
#if EXERCISE_PINNED_CORES
    xTaskCreatePinnedToCore(task_gpu_worker, "gpu_w1", 1024, (void *)1, 1, 0, (1u << 1));
    xTaskCreatePinnedToCore(task_gpu_worker, "gpu_w2", 1024, (void *)2, 1, 0, (1u << 2));
    xTaskCreatePinnedToCore(task_gpu_worker, "gpu_w3", 1024, (void *)3, 1, 0, (1u << 3));
#else
    xTaskCreatePinnedToCore(task_gpu_worker, "gpu_w1", 1024, (void *)1, 1, 0, tskCORE_ANY);
    xTaskCreatePinnedToCore(task_gpu_worker, "gpu_w2", 1024, (void *)2, 1, 0, tskCORE_ANY);
    xTaskCreatePinnedToCore(task_gpu_worker, "gpu_w3", 1024, (void *)3, 1, 0, tskCORE_ANY);
#endif
}

void kernel64_main(void) {
    volatile LabHandoff *h = (volatile LabHandoff *)(uintptr_t)HANDOFF_ADDR;
    app_init(h);
    vTaskStartScheduler();
}

