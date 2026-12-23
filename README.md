# TegraBareMetalNX (`TegraBareMetal.bin`)

A bare-metal **NVIDIA Tegra X1 (T210)** bootloader and 64-bit AArch64 kernel for the Nintendo Switch, launched directly from **Hekate** with **no Horizon OS**.

## Features
- **Two-Stage Heterogeneous Boot**:
  - **Stage 1 (`BPMP` ARM7TDMI @ `0x40010000`)**: Re-initializes `HOST1X`, `FUSE`, `I2C5`, `DISPLAY_A`, DSI panel, and PWM backlight (since Hekate's `hw_deinit()` disables them before chainloading), relocates the embedded 64-bit kernel to DRAM (`0x80100000`), powers on the Cortex-A57 cluster via Hekate BDK's `ccplex_boot_cpu0()`, and logs boot milestones to `sdmc:/tegra_baremetal.log`.
  - **Stage 2 (`CCPLEX` Cortex-A57 @ `0x80100000`, EL3)**: Configures a 4× 1 GiB identity MMU (`0x00000000..0x7FFFFFFF` Device-nGnRnE MMIO, `0x80000000..0xFFFFFFFF` Normal Write-Back Cacheable DRAM), enables I/D-caches and FP/NEON, and drives a 60 FPS double-buffered `1280×720` landscape renderer rotated onto the Switch's `720×1280` portrait LCD.
- **4 Interactive Modes (Vol+ / Vol-)**:
  - **Mode 0**: 64-star 3D starfield + rotating lit cube.
  - **Mode 1**: Tegra X1 hardware telemetry (`MIDR_EL1`, `APBMISC_GP_HIDREV`, `FUSE_SKU_INFO`, `MC_EMEM_CFG`, `CAR_PLLX_BASE`, `SMP_MASK`, `DC_A_FB0`).
  - **Mode 2**: Multi-core plasma benchmark.
  - **Mode 3**: Multi-core fixed-point Mandelbrot zoomer.
- **Clean Exit**: Hold **Vol+ & Vol-** together for ~0.5s to reboot cleanly back into **RCM / Hekate** (`PMC_SCRATCH0 = 2`, `PMC_CNTRL_MAIN_RST`).

## Memory Map
| Address | Region | Owner | Purpose |
| :--- | :--- | :--- | :--- |
| `0x40010000` | IRAM | BPMP | Hekate chainload entry (`bpmp.bin` + `.rodata` embedded `kernel64.bin`) |
| `0x4003FFF0` | IRAM | BPMP | BPMP Supervisor stack (grows down) |
| `0x80080000` | DRAM | Shared | `BootHandoff` struct (`magic`, `fb0`, `fb1`, `win_w`, `win_h`, `stride_bytes`, `ccplex_alive`, `stage64`) |
| `0x80100000` | DRAM | CCPLEX | 64-bit AArch64 kernel (`kernel64.bin`) + per-core 64 KiB stacks |
| `0xF5A00000` | DRAM | Display | Active double-buffered `720×1280` `B8G8R8A8` framebuffers (`FB0` / `FB1`) |

## Building
Requires `devkitARM` (`arm-none-eabi-gcc`) and `devkitA64` (`aarch64-none-elf-gcc`):
```bash
make
```
Output: `build/payload.bin` (~84 KB).

## Installing & Testing
1. Copy `build/payload.bin` to `sdmc:/bootloader/payloads/TegraBareMetal.bin`.
2. Boot your Switch into **Hekate**.
3. Tap **Payloads** → **`TegraBareMetal.bin`**.
4. Use **Vol+ / Vol-** to switch modes, or hold **Vol+ & Vol-** for ~0.5s to reboot back to Hekate/RCM.
5. Boot diagnostics are written to `sdmc:/tegra_baremetal.log`.

## Course & Reference
This repository includes a complete 9-module bare-metal Tegra X1 course under [`course/`](course/README.md) with 7 hands-on lab projects (`labs/01-bpmp-hello` through `labs/07-maxwell-gpu-framework`), solved exercise build scripts (`build_ex*.sh`), SD deployment scripts (`deploy_sd.sh`), an EPUB edition (`course/Tegra_X1_Bare_Metal_Course.epub`), and reference datasheets (`course/datasheets/`).

- [Course README](course/README.md)
- [Syllabus](course/00-syllabus.md)
- [Datasheets & Register Reference](course/06-datasheets-and-register-reference.md)

