#include "gpu_fw.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define TMRUS_CNTR_1US      0x60005010u
#define CAR_BASE            0x60006000u
#define CAR_CLK_ENB_X_SET   (CAR_BASE + 0x284u)
#define CAR_RST_DEV_X_CLR   (CAR_BASE + 0x294u)
#define CAR_PLLP_OUTC       (CAR_BASE + 0x67Cu)
#define CAR_GPU_BIT         (1u << 24)
#define CAR_PLLG_REF_BIT    (1u << 29)
#define PMC_GPU_RG_CNTRL    0x7000E6D4u

/* Maxwell GM20B MMIO */
#define GPU_BASE            0x57000000u
#define GPU_NV_PMC_BOOT_0   (GPU_BASE + 0x000000u)
#define GPU_NV_PTIMER_TIME0 (GPU_BASE + 0x009400u)
#define GPU_NV_PGRAPH_STAT  (GPU_BASE + 0x400700u)
#define GM20B_ARCH_MASK     0xFFF00000u
#define GM20B_ARCH_ID       0x12B00000u

/* Maxwell Compute Class 0xB1C0 methods */
#define SUBCH_COMPUTE       1u
#define NVB1C0_SET_OBJECT   0x0000u
#define NVB1C0_SEND_PCAS_A  0x02B4u
#define NVB1C0_SEND_PCAS_B  0x02B8u
#define MAXWELL_COMPUTE_B1C0 0xB1C0u

#define PUSHBUF_MAX_WORDS   256u
#define GPFIFO_MAX_ENTRIES  32u
#define CACHE_LINE_BYTES    64u

static uint32_t s_pushbuf[PUSHBUF_MAX_WORDS] __attribute__((aligned(64)));
static uint64_t s_gpfifo[GPFIFO_MAX_ENTRIES] __attribute__((aligned(64)));
static MaxwellQmd s_qmd;

static volatile uint32_t s_push_words = 0;
static volatile uint32_t s_gpfifo_put = 0;
static volatile uint32_t s_launches = 0;
static uint32_t s_boot0 = 0;

static SemaphoreHandle_t s_job_sem = 0;
static SemaphoreHandle_t s_done_sem = 0;
static GpuLaunchDesc s_pending_desc;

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

static inline uint32_t gpfifo_incr_hdr(uint32_t subch, uint32_t method, uint32_t count) {
    return (1u << 29) | ((count & 0x1FFFu) << 16) | ((subch & 0x7u) << 13) | ((method >> 2) & 0xFFFu);
}

static void push_method(uint32_t subch, uint32_t method, uint32_t data) {
    if (s_push_words + 2u > PUSHBUF_MAX_WORDS) return;
    s_pushbuf[s_push_words++] = gpfifo_incr_hdr(subch, method, 1u);
    s_pushbuf[s_push_words++] = data;
}

static void push_gpfifo_entry(uint64_t pb_addr, uint32_t words) {
    uint32_t idx = s_gpfifo_put % GPFIFO_MAX_ENTRIES;
    uint64_t entry = (pb_addr & 0xFFFFFFFFFFULL) | (((uint64_t)(words * 4u) & 0x1FFFFFULL) << 42);
    s_gpfifo[idx] = entry;
    s_gpfifo_put++;
    dcache_clean_range((uintptr_t)s_pushbuf, (uintptr_t)words * 4u);
    dcache_clean_range((uintptr_t)&s_gpfifo[idx], sizeof(uint64_t));
}

void gpu_build_qmd(MaxwellQmd *qmd, const GpuLaunchDesc *desc) {
    for (uint32_t i = 0; i < 64u; i++) qmd->words[i] = 0u;
    /* Key Maxwell QMD v1 fields (matching Class 0xB1C0 layout) */
    qmd->words[0]  = 0x00000001u; /* QMD_MAJOR_VERSION=1 */
    qmd->words[8]  = (uint32_t)(desc->shader_addr & 0xFFFFFFFFu);
    qmd->words[9]  = (uint32_t)((desc->shader_addr >> 32) & 0xFFu);
    qmd->words[12] = desc->grid_x;
    qmd->words[13] = ((desc->grid_y & 0xFFFFu) << 0) | ((desc->grid_z & 0xFFFFu) << 16);
    qmd->words[17] = desc->shared_mem_bytes;
    qmd->words[18] = ((desc->block_x & 0xFFFFu) << 0) | ((desc->block_y & 0xFFFFu) << 16);
    qmd->words[19] = (desc->block_z & 0xFFFFu);
    qmd->words[20] = desc->const_buf_addr_lo;
    qmd->words[21] = (desc->const_buf_addr_hi & 0xFFu) | ((desc->const_buf_size & 0x1FFFFu) << 14);
    dcache_clean_range((uintptr_t)qmd, sizeof(MaxwellQmd));
}

static void task_gpu_worker(void *arg) {
    (void)arg;
    while (1) {
        xSemaphoreTake(s_job_sem, portMAX_DELAY);

        s_push_words = 0u;
        gpu_build_qmd(&s_qmd, &s_pending_desc);
        push_method(SUBCH_COMPUTE, NVB1C0_SET_OBJECT, MAXWELL_COMPUTE_B1C0);
        push_method(SUBCH_COMPUTE, NVB1C0_SEND_PCAS_A, (uint32_t)((uintptr_t)&s_qmd >> 8));
        push_method(SUBCH_COMPUTE, NVB1C0_SEND_PCAS_B, 0x00000001u); /* SCHEDULE=1 */
        push_gpfifo_entry((uint64_t)(uintptr_t)s_pushbuf, s_push_words);
        s_launches++;

        xSemaphoreGive(s_done_sem);
    }
}

void gpu_fw_init(void) {
    /* Enable PLLP_OUT5 (GM20B pwr clock), PLLG_REF, and GPU clock, unclamp, and release reset */
    REG32(CAR_PLLP_OUTC) = (REG32(CAR_PLLP_OUTC) & 0x0000FFFFu) |
                           (2u << 24) | (1u << 18) | (1u << 17) | (1u << 16);
    REG32(CAR_CLK_ENB_X_SET) = CAR_GPU_BIT | CAR_PLLG_REF_BIT;
    delay_us(10);
    REG32(PMC_GPU_RG_CNTRL) = 0u;
    delay_us(10);
    REG32(CAR_RST_DEV_X_CLR) = CAR_GPU_BIT;
    delay_us(100);

    s_boot0 = REG32(GPU_NV_PMC_BOOT_0);
    s_job_sem = xSemaphoreCreateBinary();
    s_done_sem = xSemaphoreCreateBinary();
    xTaskCreate(task_gpu_worker, "gpu_drv", 1024, 0, 2, 0);
}

void gpu_launch_compute(const GpuLaunchDesc *desc) {
    if (!desc || !s_job_sem || !s_done_sem) return;
    s_pending_desc = *desc;
    xSemaphoreGive(s_job_sem);
    xSemaphoreTake(s_done_sem, portMAX_DELAY);
}

void gpu_get_status(GpuStatus *out) {
    if (!out) return;
    out->boot0 = s_boot0;
    out->pgraph_status = REG32(GPU_NV_PGRAPH_STAT);
    out->ptimer_lo = REG32(GPU_NV_PTIMER_TIME0);
    out->gpfifo_entries = s_gpfifo_put;
    out->push_words = s_push_words;
    out->launches = s_launches;
    out->gm20b_ok = ((s_boot0 & GM20B_ARCH_MASK) == GM20B_ARCH_ID) ? 1u : 0u;
}

const MaxwellQmd *gpu_get_last_qmd(void) {
    return &s_qmd;
}

const uint32_t *gpu_get_last_pushbuf(uint32_t *out_words) {
    if (out_words) *out_words = s_push_words;
    return s_pushbuf;
}

