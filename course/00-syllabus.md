# Tegra X1 Bare-Metal Engineering Course

A hands-on, code-first course built around [TegraBareMetalNX](../Makefile) — running directly on Nintendo Switch hardware via Hekate with **no Horizon OS**.

## Hardware Architecture (Tegra T210)
```text
+-------------------------------------------------------------------+
|                        NVIDIA Tegra X1 (T210)                     |
|                                                                   |
|  +-----------------+       +-----------------------------------+  |
|  | BPMP (ARM7TDMI) | ----> | CCPLEX (4x Cortex-A57 @ 64-bit)   |  |
|  | 32-bit ARMv4T   | wakes | EL3 -> MMU + Caches + NEON + SMP  |  |
|  | IRAM 0x40010000 |       | DRAM 0x80100000                   |  |
|  +-----------------+       +-----------------------------------+  |
|           |                                   |                   |
|           v                                   v                   |
|  +-----------------+       +-----------------------------------+  |
|  | DISPLAY_A (DC)  |       | Maxwell GM20B GPU (256 CUDA cores)|  |
|  | 0x54200000      |       | 0x57000000 (NV_PMC_BOOT_0)        |  |
|  | 720x1280 Panel  |       | PMC Part 1 + CAR Bit 24           |  |
|  +-----------------+       +-----------------------------------+  |
+-------------------------------------------------------------------+
```

## Memory Map Used in Labs
| Address | Size | Region | Purpose |
| :--- | :--- | :--- | :--- |
| `0x40010000` | 256 KiB | IRAM | Hekate chainload entry (`bpmp.bin` + embedded `kernel64.bin`) |
| `0x54200000` | — | MMIO | `DISPLAY_A` display controller |
| `0x57000000` | — | MMIO | Maxwell GM20B GPU (`NV_PMC_BOOT_0`) |
| `0x60005000` | — | MMIO | `TMRUS` 1 µs free-running counter |
| `0x60006000` | — | MMIO | `CAR` (Clock and Reset Controller) |
| `0x60007000` | — | MMIO | `FLOW_CTLR` (CPU/COP halt & CSR) |
| `0x6000C200` | — | MMIO | `SB` (`SB_AA64_RESET_LOW/HIGH`) |
| `0x6000D500` | — | MMIO | `GPIO` Port X (Vol+ / Vol- buttons) |
| `0x7000E400` | — | MMIO | `PMC` (Power Management Controller) |
| `0x80080000` | 4 KiB | DRAM | `BootHandoff` struct (BPMP ↔ CCPLEX) |
| `0x80100000` | 256 KiB | DRAM | 64-bit AArch64 Kernel (`kernel64.bin`) |
| `0x90000000` | 4 MiB | DRAM | Framebuffer 0 (`FB0`) |
| `0x90400000` | 4 MiB | DRAM | Framebuffer 1 (`FB1`) |

## Lessons
1. [Module 1: BPMP & Hekate Chainloading](01-bpmp-and-hekate-chainload.md)
2. [Module 2: Tegra Display Engine (`DISPLAY_A`) & Framebuffers](02-display-engine-and-framebuffer.md)
3. [Module 3: Booting Cortex-A57 (AArch64 EL3), MMU & Caches](03-ccplex-aarch64-and-mmu.md)
4. [Module 4: 4-Core SMP, GPIO Input & RCM Reboot](04-smp-multicore-and-gpio.md)
5. [Module 5: Maxwell GM20B GPU Power-On & Next Steps](05-maxwell-gm20b-and-next-steps.md)
6. [Module 6: Tegra X1 Datasheets, Theory & Register Reference](06-datasheets-and-register-reference.md)
7. [Module 7: How Hekate Works Under the Hood](07-how-hekate-works.md)
8. [Module 8: Preemptive RTOS (FreeRTOS-Style) on Cortex-A57 EL3](08-freertos-on-ccplex.md)
9. [Module 9: Maxwell GM20B GPU Framework & RTOS Integration](09-maxwell-gpu-framework.md)

## Hands-On Labs
| Lab | Module | Output Payload | Focus |
| :--- | :--- | :--- | :--- |
| [01-bpmp-hello](labs/01-bpmp-hello/main.c) | Module 1 | `01-bpmp-hello.bin` | Minimal ARM7TDMI IRAM payload, `TMRUS_CNTR_1US`, RCM reboot |
| [02-display-framebuffer](labs/02-display-framebuffer/main.c) | Module 2 | `02-display-framebuffer.bin` | `HOST1X`/`I2C5`/DSI/`DISPLAY_A`, portrait-to-landscape, double-buffer flip |
| [03-ccplex-mmu](labs/03-ccplex-mmu/main64.c) | Module 3 | `03-ccplex-mmu.bin` | Booting Cortex-A57 EL3, 4×1 GiB MMU, I/D-caches, `DC CVAC` coherency |
| [04-smp-and-gpio](labs/04-smp-and-gpio/main64.c) | Module 4 | `04-smp-and-gpio.bin` | 4-core SMP `WFE`/`SEV` slice rendering + `GPIO_PORT_X` Vol+/Vol- |
| [05-maxwell-gpu-probe](labs/05-maxwell-gpu-probe/main64.c) | Module 5 | `05-maxwell-gpu-probe.bin` | `PMC` 3D rail + `CAR` GPU clock/reset + `NV_PMC_BOOT_0` GM20B probe |
| [06-freertos-ccplex](labs/06-freertos-ccplex/main64.c) | Module 8 | `06-freertos-ccplex.bin` | FreeRTOS-style preemptive EL3 scheduler, GIC-400 + PPI 29 timer, semaphores |
| [07-maxwell-gpu-framework](labs/07-maxwell-gpu-framework/main64.c) | Module 9 | `07-maxwell-gpu-framework.bin` | Maxwell GM20B QMD/GPFIFO command framework + RTOS worker task & `NV_PTIMER` |

