#include <stdint.h>
#include "rtos64.h"

/* Set to 1 (or pass -DEXERCISE_COOP_ONLY=1) to disable preemptive delays */
#ifndef EXERCISE_COOP_ONLY
#define EXERCISE_COOP_ONLY 0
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

#define TASK_DELAY_TICKS    3u
#define MAX_FRAMES          100u
#define COLOR_BG            0xFF0D131Au
#define COLOR_BAR           0xFF00D4FFu
#define COLOR_HEARTBEAT_A   0xFF00E676u
#define COLOR_HEARTBEAT_B   0xFFFFB300u

typedef struct {
    uint32_t magic;
    uint32_t fb0;
    uint32_t fb1;
    uint32_t stride_bytes;
} LabHandoff;

static SemaphoreHandle_t g_frame_sem = 0;
static volatile uint32_t g_back_fb = 0;
static volatile uint32_t g_front_fb = 0;
static volatile uint32_t g_stride_px = 0;
static volatile uint32_t g_frame_num = 0;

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

/* Task 1 (Priority 1): Draws animated progress bar into back buffer */
static void task_render_bars(void *arg) {
    (void)arg;
    uint32_t frame = 0;
    while (1) {
        uint32_t fb_addr = g_back_fb;
        volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)fb_addr;
        int bar_w = (int)((frame * 16u) % (uint32_t)LANDSCAPE_W);

        for (int ly = 0; ly < LANDSCAPE_H / 2; ly++) {
            for (int lx = 0; lx < LANDSCAPE_W; lx++) {
                uint32_t c = (ly >= 120 && ly < 240 && lx < bar_w) ? COLOR_BAR : COLOR_BG;
                put_px(fb, g_stride_px, lx, ly, c);
            }
        }
        g_frame_num = frame++;
        xSemaphoreGive(g_frame_sem);
#if EXERCISE_COOP_ONLY
        taskYIELD();
#else
        vTaskDelay(TASK_DELAY_TICKS);
#endif
    }
}

/* Task 2 (Priority 2): Waits on semaphore, draws RTOS heartbeat, flips FB */
static void task_present_loop(void *arg) {
    (void)arg;
    for (uint32_t i = 0; i < MAX_FRAMES; i++) {
        xSemaphoreTake(g_frame_sem, portMAX_DELAY);

        uint32_t fb_addr = g_back_fb;
        volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)fb_addr;
        uint32_t sw = uxTaskGetContextSwitches();
        uint32_t hb_color = ((xTaskGetTickCount() / 25u) & 1u) ? COLOR_HEARTBEAT_A : COLOR_HEARTBEAT_B;
        int pulse_w = (int)((sw * 4u) % (uint32_t)LANDSCAPE_W);

        for (int ly = LANDSCAPE_H / 2; ly < LANDSCAPE_H; ly++) {
            for (int lx = 0; lx < LANDSCAPE_W; lx++) {
                uint32_t c = (ly >= 480 && ly < 600 && lx < pulse_w) ? hb_color : COLOR_BG;
                put_px(fb, g_stride_px, lx, ly, c);
            }
        }

        dcache_clean_range((uintptr_t)fb_addr, (uintptr_t)g_stride_px * sizeof(uint32_t) * PANEL_HEIGHT_PX);
        present_fb(fb_addr);

        uint32_t tmp = g_front_fb;
        g_front_fb = g_back_fb;
        g_back_fb = tmp;
    }

    signal_bpmp_reboot();
}

static void rtos_app_init(volatile LabHandoff *h) {
    g_stride_px = h->stride_bytes / sizeof(uint32_t);
    g_front_fb = h->fb0;
    g_back_fb = h->fb1;
    g_frame_sem = xSemaphoreCreateBinary();

    xTaskCreate(task_render_bars, "render", 1024, 0, 1, 0);
    xTaskCreate(task_present_loop, "present", 1024, 0, 2, 0);
}

void kernel64_main(void) {
    volatile LabHandoff *h = (volatile LabHandoff *)(uintptr_t)HANDOFF_ADDR;
    rtos_app_init(h);
    vTaskStartScheduler();
}

