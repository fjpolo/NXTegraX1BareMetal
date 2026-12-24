# Module 10: 4-Core SMP FreeRTOS + Maxwell GPU Framework

In Modules 8 and 9, our EL3 RTOS and Maxwell GM20B command framework ran on Cortex-A57 Core 0 alone. In this final module, we upgrade both the **RTOS kernel** and the **GPU submission framework** to run across **all four Cortex-A57 cores simultaneously**.

---

## 1. Upgrading the EL3 RTOS for 4-Core SMP

```text
  BPMP (ARM7TDMI)
    |-- gpu_power_rail_enable()          [MAX77620/621 or MAX77812]
    |-- ccplex_boot_cpu0(entry, false)   [Core 0, lock=false]
    '-- POWER_RAIL_CE1..3 + FLOW_CTLR    [Cores 1..3]
          |
          v
  Cortex-A57 Cores 0..3 (AArch64 EL3)
    |-- start64.S: per-core SP, CPUECTLR_EL1.SMPEN=1, 4x1 GiB MMU (ISH)
    |-- Core 0: SYSCTR0_CNTCR=3, GICD_CTLR=1, IDLE0..3, s_rtos_started=1 + SEV
    '-- All Cores: banked GIC PPI 29 (100 Hz) + LDAXR/STLXR s_rtos_lock
```

1. **Hardware Cache Coherency (`CPUECTLR_EL1.SMPEN`)**: In [start64.S](labs/08-smp-rtos-gpu/start64.S), every core sets `CPUECTLR_EL1` (`S3_1_c15_c2_1`) bit 6 **before** enabling `SCTLR_EL3.C`, and maps DRAM as Normal Write-Back **Inner Shareable** (`0x705`). Without `SMPEN = 1`, Cores 0–3 do not snoop each other's L1 D-caches.
2. **Spinlock-Protected Scheduler (`rtos_spin_lock` / `rtos_spin_unlock`)**: In [rtos64.c](labs/08-smp-rtos-gpu/rtos64.c), AArch64 `LDAXR`/`STLXR` exclusive monitors protect `s_tcbs`, `s_current[4]`, `s_sems`, and `s_ticks`. Each TCB tracks `running_on` (`-1` or `0..3`) so two cores never execute the same task stack concurrently.
3. **Per-Core Banked GIC-400 & Timer**: Core 0 enables `SYSCTR0` and `GICD_CTLR` once, while each core calls `gic_per_core_init()` to enable its banked PPI `29` (`GICD_ISENABLER0`), CPU interface (`GICC_CTLR`), and `CNTPS_TVAL_EL1` 100 Hz tick. Only Core 0 advances `s_ticks` and wakes delayed tasks.
4. **Core Affinity (`xTaskCreatePinnedToCore`)**: Tasks accept a 4-bit `uxCoreMask` (`tskCORE_ANY = 0xF`, or `(1u << core)` to pin to a specific core).

---

## 2. Multi-Core Maxwell GPU Submission (`gpu_fw.c`)

- **`s_gpu_lock` Spinlock**: In [gpu_fw.c](labs/08-smp-rtos-gpu/gpu_fw.c), any core can call `gpu_launch_compute(&desc)` concurrently. `rtos_spin_lock(&s_gpu_lock)` serializes QMD construction, GPFIFO ring writes, `DC CVAC` cache cleans, and per-core launch counters (`s_core_launches[0..3]`).
- **Live 4-Core + GM20B Dashboard ([main64.c](labs/08-smp-rtos-gpu/main64.c))**:
  - **Core 0** runs `task_present_loop` (Priority 2, pinned to `(1 << 0)`), rendering 4 per-core activity bars (Lime/Cyan/Amber/Magenta), `NV_PTIMER_TIME0`, and the 32-bit `NV_PMC_BOOT_0` LED strip for `90` frames before signaling BPMP to reboot to Hekate.
  - **Workers 1–3** (`task_gpu_worker`, Priority 1) continuously build and push `0xB1C0` compute QMDs across the remaining cores.

---

## 3. Hands-On Lab (`labs/08-smp-rtos-gpu`)

### Build & Deploy
```bash
cd course/labs/08-smp-rtos-gpu
./build.sh
./build_ex1.sh
./deploy_sd.sh
```

### Exercises
1. **Dynamic SMP Migration vs. Pinned Cores (`EXERCISE_PINNED_CORES`)**:
   - Baseline (`./build.sh`): Workers 1–3 use `tskCORE_ANY` (`0xF`), allowing the SMP scheduler to migrate them across available cores.
   - Exercise 1 (`./build_ex1.sh`, `-DEXERCISE_PINNED_CORES=1`): Pins `gpu_w1`, `gpu_w2`, and `gpu_w3` strictly to Cores `1`, `2`, and `3` (`1u << 1`, `1u << 2`, `1u << 3`), isolating Core 0 for display presentation and tick accounting.

