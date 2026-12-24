# Tegra X1 (T210) Bare-Metal Course

A hands-on, nine-module bare-metal systems programming course for the **Nintendo Switch (NVIDIA Tegra X1 / T210)**, running directly from **Hekate** with **no Horizon OS**.

## Course Modules

| Module | Document | Lab Project | Topics |
| :--- | :--- | :--- | :--- |
| **00** | [00-syllabus.md](00-syllabus.md) | — | Course overview, hardware prerequisites, toolchain setup, and roadmap |
| **01** | [01-bpmp-and-hekate-chainload.md](01-bpmp-and-hekate-chainload.md) | [labs/01-bpmp-hello](labs/01-bpmp-hello) | RCM/Hekate chainload at `0x40010000`, ARM7TDMI BPMP, `PMC_SCRATCH0` reboot-to-Hekate |
| **02** | [02-display-engine-and-framebuffer.md](02-display-engine-and-framebuffer.md) | [labs/02-display-framebuffer](labs/02-display-framebuffer) | `HOST1X`, `DISPLAY_A`, DSI panel & PWM backlight init, portrait `720×1280` framebuffer, `MAX77620` PMIC reset |
| **03** | [03-ccplex-aarch64-and-mmu.md](03-ccplex-aarch64-and-mmu.md) | [labs/03-ccplex-mmu](labs/03-ccplex-mmu) | `ccplex_boot_cpu0()`, Cortex-A57 AArch64 EL3, `MAIR_EL3` / `TCR_EL3` / `TTBR0_EL3` 1 GiB identity MMU, I/D-cache & NEON |
| **04** | [04-smp-multicore-and-gpio.md](04-smp-multicore-and-gpio.md) | [labs/04-smp-and-gpio](labs/04-smp-and-gpio) | 4-core Cortex-A57 SMP bring-up, `SEV`/`WFE` spinlocks, `PINMUX`/`GPIO` Vol+/Vol- polling |
| **05** | [05-maxwell-gm20b-and-next-steps.md](05-maxwell-gm20b-and-next-steps.md) | [labs/05-maxwell-gpu-probe](labs/05-maxwell-gpu-probe) | Maxwell GM20B power/clock/reset, `GPU_BOOT_0` (`0x12B000A1`), `HOST1X`/PFIFO/GR probe |
| **06** | [06-datasheets-and-register-reference.md](06-datasheets-and-register-reference.md) | — | Tegra X1 TRM, ARMv8-A ARM, Cortex-A57 MPCore TRM, Maxwell Tuning Guide, MAX77620 PMIC |
| **07** | [07-how-hekate-works.md](07-how-hekate-works.md) | — | How Hekate boots, `hw_deinit()`, chainloading, and BDK integration |
| **08** | [08-freertos-on-ccplex.md](08-freertos-on-ccplex.md) | [labs/06-freertos-ccplex](labs/06-freertos-ccplex) | Preemptive EL3 RTOS on Cortex-A57: GIC-400 + ARM Generic Timer PPI 29 (`CNTPS_CTL_EL1`) context switching |
| **09** | [09-maxwell-gpu-framework.md](09-maxwell-gpu-framework.md) | [labs/07-maxwell-gpu-framework](labs/07-maxwell-gpu-framework) | Maxwell GM20B (`0xB1C0`) QMD/GPFIFO compute/render framework integrated with the EL3 RTOS |
| **10** | [10-smp-rtos-and-gpu.md](10-smp-rtos-and-gpu.md) | [labs/08-smp-rtos-gpu](labs/08-smp-rtos-gpu) | 4-core Cortex-A57 SMP EL3 FreeRTOS (`LDAXR`/`STLXR` spinlocks, core affinity) + multi-core GM20B QMD submission |

## Lab Structure & Solved Exercises

Each lab directory under `labs/` is self-contained with:
- `Makefile` & `link.ld` / `link64.ld`
- `build.sh` — builds the baseline lab `build/payload.bin`
- `build_ex*.sh` — builds solved exercise variants controlled via `#ifndef EXERCISE_*` / `-DEXERCISE_*` preprocessor defines
- `deploy_sd.sh` — copies all built `.bin` payloads for that lab to `/Volumes/SWITCH SD/bootloader/payloads/`

### Building with Docker (`devkitpro/devkita64`)
All labs can be built on macOS, Linux, or Windows using `devkitpro/devkita64` (which includes both `arm-none-eabi-gcc` for BPMP and `aarch64-none-elf-gcc` for CCPLEX):
```bash
cd labs/01-bpmp-hello
./build.sh
```
Or manually inside Docker:
```bash
docker run --rm -v "$PWD":/bm -w /bm devkitpro/devkita64 make
```

## Offline Reading & Datasheets
- **EPUB**: [Tegra_X1_Bare_Metal_Course.epub](Tegra_X1_Bare_Metal_Course.epub) (generated via `python3 build_epub.py`)
- **Datasheets**: [datasheets/](datasheets/) contains the ARMv8-A Architecture Reference Manual, Cortex-A57 MPCore TRM, ARM7TDMI TRM, Maxwell Tuning Guide, and MAX77620 PMIC datasheet.

