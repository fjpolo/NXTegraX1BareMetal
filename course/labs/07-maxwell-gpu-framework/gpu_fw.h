#ifndef GPU_FW_H
#define GPU_FW_H

#include <stdint.h>
#include "rtos64.h"

/* Maxwell GM20B Compute Class (0xB1C0) Queue Meta Data (QMD v1, 256 bytes) */
typedef struct __attribute__((aligned(256))) {
    uint32_t words[64];
} MaxwellQmd;

typedef struct {
    uint32_t grid_x, grid_y, grid_z;
    uint32_t block_x, block_y, block_z;
    uint64_t shader_addr;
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
    uint32_t gm20b_ok;
} GpuStatus;

void gpu_fw_init(void);
void gpu_build_qmd(MaxwellQmd *qmd, const GpuLaunchDesc *desc);
void gpu_launch_compute(const GpuLaunchDesc *desc);
void gpu_get_status(GpuStatus *out);
const MaxwellQmd *gpu_get_last_qmd(void);
const uint32_t *gpu_get_last_pushbuf(uint32_t *out_words);

#endif /* GPU_FW_H */

