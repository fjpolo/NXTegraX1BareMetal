# Module 9: Maxwell GM20B GPU Framework & RTOS Integration

Can we run `nvcc` CUDA directly on bare metal? **Not directly** — `nvcc` compiles PTX/SASS for NVIDIA's closed-source `libcuda` user-space runtime and the Horizon `nvgpu` / Linux `nouveau` kernel driver. However, we **can** build the exact host-side **Maxwell GPU Command Framework** that sits underneath a CUDA/Vulkan driver and integrate it with our Module 8 RTOS!

---

## 1. How a GPU Driver Works Under CUDA / Vulkan

```text
  RTOS Task (task_compute_client)
        |  gpu_launch_compute(&desc)   [xSemaphoreGive(s_job_sem)]
        v
  RTOS GPU Driver Task (task_gpu_worker, Priority 2)
        |  1. Build 256-byte Compute QMD (Class 0xB1C0: grid/block/shader)
        |  2. Encode GPFIFO INCR packets (NVB1C0_SET_OBJECT, SEND_PCAS_A/B)
        |  3. DC CVAC cache clean -> push GPFIFO entry
        |  4. Signal completion [xSemaphoreGive(s_done_sem)]
        v
  GM20B Hardware (0x57000000)
        - NV_PMC_BOOT_0 (0x57000000) = 0x12Bxxxxx
        - NV_PTIMER_TIME0 (0x57009400) = GPU nanosecond timer
        - NV_PGRAPH_STATUS (0x57400700)
```

1. **Queue Meta Data (QMD)**: On Maxwell GM20B (`Compute Class 0xB1C0`), launching a compute kernel (equivalent to `cuLaunchKernel`) means filling a 256-byte, 256-byte-aligned **QMD** struct with `gridDim`, `blockDim`, shader address, shared memory size, and constant buffer descriptors.
2. **GPFIFO Pushbuffer**: Commands are encoded as 32-bit `INCR` packets (`(1 << 29) | (count << 16) | (subch << 13) | (method >> 2)`) pointing to the QMD (`NVB1C0_SEND_PCAS_A/B`).
3. **RTOS Synchronization**: `gpu_fw_init()` spawns a dedicated high-priority `task_gpu_worker` that serializes GPU submissions and wakes callers via binary semaphores (`s_job_sem` / `s_done_sem`), while `task_compute_client` renders a live dashboard of `NV_PMC_BOOT_0`, `NV_PTIMER`, and launch count.

---

## 2. Hands-On Lab: Maxwell GPU Framework + RTOS (`labs/07-maxwell-gpu-framework`)

### Project Files (`labs/07-maxwell-gpu-framework/`)
- [gpu_fw.h](labs/07-maxwell-gpu-framework/gpu_fw.h), [gpu_fw.c](labs/07-maxwell-gpu-framework/gpu_fw.c) — `gpu_fw_init()`, `gpu_build_qmd()`, `gpu_launch_compute()`, `gpu_get_status()`, `task_gpu_worker`
- [rtos64.h](labs/07-maxwell-gpu-framework/rtos64.h), [rtos64.c](labs/07-maxwell-gpu-framework/rtos64.c), [rtos_vectors.S](labs/07-maxwell-gpu-framework/rtos_vectors.S) — Preemptive EL3 RTOS kernel
- [main64.c](labs/07-maxwell-gpu-framework/main64.c) — `task_compute_client` dispatching 90 compute QMD jobs and rendering the live GM20B + `NV_PTIMER` dashboard
- [bpmp_main.c](labs/07-maxwell-gpu-framework/bpmp_main.c) — Powers on `PMC_PART_GPU_3D`, initializes `DISPLAY_A`, wakes Cortex-A57, and reboots to Hekate on completion
- [Makefile](labs/07-maxwell-gpu-framework/Makefile), [build.sh](labs/07-maxwell-gpu-framework/build.sh), [build_ex1.sh](labs/07-maxwell-gpu-framework/build_ex1.sh), [deploy_sd.sh](labs/07-maxwell-gpu-framework/deploy_sd.sh)

### Exercises
1. **Inspect QMD Words (`EXERCISE_DUMP_QMD`)**: Run `./build_ex1.sh` (`-DEXERCISE_DUMP_QMD=1`) to display the constructed `QMD` block-dimension word (`block_x | (block_y << 16)`) instead of `NV_PMC_BOOT_0` on the 32-bit LED strip.

