#ifndef GPU_FW_H
#define GPU_FW_H

#include <stdint.h>
#include "rtos64.h"

typedef struct {
    uint32_t words[64];
} __attribute__((aligned(256))) MaxwellQmd;

typedef struct {
    uint64_t shader_addr;
    uint32_t grid_x;
    uint32_t grid_y;
    uint32_t grid_z;
    uint32_t block_x;
    uint32_t block_y;
    uint32_t block_z;
    uint32_t shared_mem_bytes;
    uint32_t const_buf_addr_lo;
    uint32_t const_buf_addr_hi;
    uint32_t const_buf_size;
} GpuLaunchDesc;

typedef struct {
    uint32_t boot0;
    uint32_t pgraph_status;
    uint32_t ptimer_lo;
    uint32_t gpfifo_entries;
    uint32_t push_words;
    uint32_t launches;
    uint32_t core_launches[RTOS_MAX_CORES];
    uint32_t gm20b_ok;
} GpuStatus;

void gpu_fw_init(void);
void gpu_build_qmd(MaxwellQmd *qmd, const GpuLaunchDesc *desc);
void gpu_launch_compute(const GpuLaunchDesc *desc);
void gpu_get_status(GpuStatus *out);

#endif

