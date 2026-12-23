# Module 4: 4-Core SMP, GPIO Input & RCM Reboot

## 4-Core Cortex-A57 SMP
In [ccplex/start64.S](../ccplex/start64.S), all 4 cores execute the same EL3 MMU/cache setup, then read `MPIDR_EL1 & 3`:
- Each core computes its own 64 KiB stack: `_stack64_top - (core_id << 16)`.
- **Core 0** zeroes `.bss`, sets `g_smp_ready = 1`, executes `sev`, and enters `kernel64_main()`.
- **Cores 1–3** wait in `wfe` until `g_smp_ready == 1`, then enter `secondary_main(core_id)` in [ccplex/main64.c](../ccplex/main64.c).

### Interactive Modes (`TegraBareMetal.bin`) & How to Switch Them
In the full `TegraBareMetal.bin` payload ([ccplex/main64.c](../ccplex/main64.c)), a **"mode"** is simply a state variable (`uint32_t mode`, ranging `0..3`) that selects which of 4 built-in demos/screens Core 0 renders on each frame (unlike `labs/04-smp-and-gpio`, which only renders the 4-core color bars):
- **Mode 0 — 3D Starfield & Lit Cube**: Single-core fixed-point 3D projection of a 64-star starfield and a rotating shaded cube.
- **Mode 1 — Tegra X1 Hardware Telemetry**: Live register readout (`MIDR_EL1`, `APBMISC_GP_HIDREV`, `FUSE_SKU_INFO`, `MC_EMEM_CFG`, `CAR_PLLX_BASE`, `SMP_MASK`, `DC_A_FB0`).
- **Mode 2 — 4-Core SMP Plasma**: Multi-core 2D sine-wave plasma benchmark.
- **Mode 3 — 4-Core SMP Mandelbrot Zoomer**: Multi-core Q12 fixed-point fractal zoomer.

**How to change modes**:
- Each frame, Core 0 polls `GPIO_X_IN` (`0x6000D53C`) and converts the active-low Vol+ (bit 6) and Vol- (bit 7) signals into a 2-bit active-high mask: `btn = ((~gpio_in) >> 6) & 3`.
- **Rising-edge detection** (`(btn & mask) && !(prev_btn & mask)`) prevents holding a button from cycling modes every frame:
  - Press **Vol+** (`btn & 1`): advances to the next mode (`mode = (mode + 1) % 4`).
  - Press **Vol-** (`btn & 2`): steps to the previous mode (`mode = (mode + 3) % 4`).
  - Hold **Vol+ & Vol-** together (`btn == 3`) for 30 frames (~0.5s): calls `reboot_to_rcm()` to return cleanly to Hekate.

### Parallel Frame Rendering (Modes 2 & 3 in `ccplex/main64.c`)
In `TegraBareMetal.bin` ([ccplex/main64.c](../ccplex/main64.c)), Modes 2 and 3 use a **static horizontal strip decomposition** across all 4 Cortex-A57 cores:
- Each frame, Core 0 updates `g_smp_epoch`, issues `dsb sy; sev` to wake Cores 1–3, renders its own strip (`core_id = 0`), and waits via `wfe` until `g_smp_done == 0x0E` (bits 1–3 set by Cores 1–3).
- Each core (`core_id = 0..3`) executes `render_smp_slice()` over `x ∈ [40, 1240)` and a disjoint 145-pixel-tall band `y ∈ [80 + core_id * 145, 80 + (core_id + 1) * 145)` (clamped at `660`), so no two cores ever write to the same pixel and no per-pixel locks are needed:
  - **Mode 2 — 4-Core SMP Plasma**: Evaluates a 2D integer-sine interference pattern in 4×4 pixel blocks (`x += 4, y += 4`):
    - Computes `v = fp_sin(x + frame * 6) + fp_cos(y - frame * 4) + fp_sin((x + y) >> 1)` using a fixed-point lookup/polynomial helper (no floating-point division).
    - Maps `v` directly into RGB channels (`R = (v >> 5) + 128`, `G = (v >> 4) + 64`, `B = 0xA0`) and fills each 4×4 block in the backbuffer.
  - **Mode 3 — 4-Core SMP Mandelbrot Zoomer**: Computes a Q12 fixed-point (`1.0 == 4096`) Mandelbrot fractal zoom in 2×2 pixel blocks (`x += 2, y += 2`):
    - Centers on `(-0.745, +0.110)` (`cx_off = -3050`, `cy_off = 450` in Q12) with `zoom = 140 + (frame & 127) * 6`, cycling through 128 zoom steps.
    - Iterates `z_{n+1} = z_n^2 + c` up to 24 iterations using Q12 integer arithmetic (`zr2 = (zr * zr) >> 12`, `zi2 = (zi * zi) >> 12`, escape when `zr2 + zi2 > (4 << 12)`).
    - Interior points (`iter == 24`) are drawn dark (`0xFF080404`); escaped points map `iter` to a warm-to-cool gradient (`R = iter * 10`, `G = iter * 6`, `B = 255 - iter * 8`).

### How `WFE` and `SEV` Work (ARMv8-A Event Register)
Every Cortex-A57 core has a 1-bit hardware **Event Register** that makes `WFE`/`SEV` race-free without interrupts or OS locks:
- **`WFE` (Wait For Event)**: Checks the core's local Event Register:
  - If **1**, it clears the Event Register to `0` and returns immediately (no sleep).
  - If **0**, it puts the core into a low-power standby state (clock-gated) until an event arrives (such as `SEV`, an exception, or a cache-line monitor clear).
  - Because `WFE` is always wrapped in a condition loop (`while (g_smp_epoch == seen_epoch) wfe;`), spurious wakeups are harmless and a `SEV` that arrives *before* `WFE` still latches the Event Register to `1` so the wakeup is never lost.
- **`SEV` (Send Event)**: Broadcasts an event pulse to **all** cores in the cluster (including itself), setting every core's Event Register to `1`.
- **Memory ordering (`dsb sy` before `sev`)**: `SEV` does not order memory writes by itself, so Core 0 always executes `dsb sy` after writing `g_smp_ready` or `g_smp_epoch` and before `sev` to guarantee all secondary cores observe the updated value as soon as they wake.

## Bare-Metal GPIO Input & Safe Reboot
- **Vol+ / Vol-** are wired to Tegra **GPIO Port X** (`0x6000D50C` CNF, `0x6000D51C` OE, `0x6000D53C` IN, bits 6 & 7, active-low).
- Pressing **Vol+ & Vol-** together writes `2` to `PMC_SCRATCH0` (`0x7000E450`) and sets `MAIN_RST` (`1 << 4`) in `PMC_CNTRL` (`0x7000E400`), cleanly rebooting back into **RCM / Hekate**.

## Hands-On Lab: 4-Core SMP Rendering & GPIO Reboot (`labs/04-smp-and-gpio`)

### Objective
Power on all 4 Cortex-A57 cores (`CRAIL` + `CE0..CE3`), synchronize Cores 1–3 with `WFE`/`SEV` and atomic bitmasks so all 4 cores render horizontal screen slices in parallel, poll `GPIO_PORT_X` for **Vol+ & Vol-**, and cleanly reboot to RCM/Hekate.

### Project Files (`labs/04-smp-and-gpio/`)
- [bpmp_start.S](labs/04-smp-and-gpio/bpmp_start.S) — 32-bit ARMv4T entry, `.bss` clear, IRAM stack (`0x4003FFF0`)
- [link.ld](labs/04-smp-and-gpio/link.ld) — Links BPMP payload at `0x40010000`
- [embed.S](labs/04-smp-and-gpio/embed.S) — Embeds `build/kernel64.bin` in `.rodata`
- [bpmp_main.c](labs/04-smp-and-gpio/bpmp_main.c) — Initializes display, copies `kernel64.bin` to `0x80100000`, and wakes all 4 Cortex-A57 cores in AArch64 EL3
- [start64.S](labs/04-smp-and-gpio/start64.S) — Per-core 64 KiB stacks, Core 0 MMU setup, `WFE` barrier for Cores 1–3
- [link64.ld](labs/04-smp-and-gpio/link64.ld) — Links `kernel64.bin` at `0x80100000` with 256 KiB total stack space
- [main64.c](labs/04-smp-and-gpio/main64.c) — 4-core parallel slice renderer (Red/Green/Blue/Yellow) + `GPIO_X_IN` Vol+/Vol- combo reboot
- [Makefile](labs/04-smp-and-gpio/Makefile) — Cross-compiles `kernel64.bin` and `payload.bin`
- [build.sh](labs/04-smp-and-gpio/build.sh) — Builds inside `devkitpro/devkita64`
- [deploy_sd.sh](labs/04-smp-and-gpio/deploy_sd.sh) — Copies `build/payload.bin` as `04-smp-and-gpio.bin` to `SWITCH SD/bootloader/payloads/` and ejects
- [build/kernel64.elf](labs/04-smp-and-gpio/build/kernel64.elf) / [build/kernel64.bin](labs/04-smp-and-gpio/build/kernel64.bin) — AArch64 SMP kernel ELF and flat binary (generated by `./build.sh`)
- [build/payload.elf](labs/04-smp-and-gpio/build/payload.elf) / [build/payload.bin](labs/04-smp-and-gpio/build/payload.bin) — Final BPMP+CCPLEX payload ELF and binary (generated by `./build.sh`)

### Step 1: Build & Deploy
Make sure Docker Desktop is running, then run:
```bash
cd course/labs/04-smp-and-gpio
./build.sh
./deploy_sd.sh   # with SWITCH SD mounted
```
Or invoke Docker directly from `course/labs/04-smp-and-gpio`:
```bash
docker run --rm -v "$PWD/../../..":/tb -w /tb/course/labs/04-smp-and-gpio devkitpro/devkita64 make
```

### Step 2: Run on Switch
1. Boot into **Hekate** → **Payloads** → select `04-smp-and-gpio.bin`.
2. Observe: 4 colored horizontal bands (Red = Core 0, Green = Core 1, Blue = Core 2, Yellow = Core 3) with a white pulse sweeping across each band in parallel.
3. Hold **Vol+ & Vol-** together at any time (or wait ~10 seconds) to reboot cleanly back into RCM/Hekate.

### Exercises
1. **Disable Core 2**: In [bpmp_main.c](labs/04-smp-and-gpio/bpmp_main.c), skip `pmc_power_on(PMC_PART_CE2)` and adjust the expected `g_smp_done` mask in [main64.c](labs/04-smp-and-gpio/main64.c) from `0x0Eu` to `0x0Au` to see Core 2's blue band stay unrendered.
2. **Single-button exit**: Modify `vol_combo_pressed()` in [main64.c](labs/04-smp-and-gpio/main64.c) to reboot on **Vol-** alone.

