# Module 8: Preemptive RTOS (FreeRTOS-Style) on Cortex-A57 EL3

In Modules 3–5 we ran bare-metal single-loop code and static SMP worker loops on the Cortex-A57 cores. In this module we build a **preemptive, FreeRTOS-API-compatible RTOS kernel** running natively in **AArch64 EL3** on Tegra X1, complete with:

- **GIC-400 Interrupt Controller** (`0x50041000` Distributor / `0x50042000` CPU Interface)
- **ARM Generic Timer** (`CNTPS_TVAL_EL1` / `CNTPS_CTL_EL1`, PPI `29` at `19.2 MHz`) generating a `100 Hz` (`10 ms`) preemptive tick
- **Task Control Blocks (TCBs)** with 272-byte context frames (`x0..x30`, `ELR_EL3`, `SPSR_EL3`)
- **FreeRTOS-compatible API**: `xTaskCreate`, `vTaskStartScheduler`, `vTaskDelay`, `taskYIELD`, `xSemaphoreCreateBinary`, `xSemaphoreTake`, `xSemaphoreGive`

---

## 1. How Preemptive Context Switching Works on AArch64 EL3

```text
  Timer PPI 29 (10 ms)           VBAR_EL3 + 0x280 (IRQ)
  ------------------->  [SAVE_CONTEXT: x0..x30, ELR_EL3, SPSR_EL3]
                                 |
                                 v
                        rtos_on_irq(cur_sp)
                          - GICC_IAR -> ack PPI 29
                          - s_ticks++, wake delayed tasks
                          - GICC_EOIR -> end of interrupt
                          - pick_next_task() -> next TCB->sp
                                 |
                                 v
                        [RESTORE_CONTEXT + ERET] ---> Next Task resumes!
```

1. **`SAVE_CONTEXT` / `RESTORE_CONTEXT`** ([rtos_vectors.S](labs/06-freertos-ccplex/rtos_vectors.S)): Saves all 31 general-purpose registers plus `ELR_EL3` and `SPSR_EL3` onto the current task's stack, passes `sp` to C (`rtos_on_irq` or `rtos_on_yield`), switches `sp` to the selected task's saved stack pointer, restores registers, and executes `eret`.
2. **Initial Task Stack** ([rtos64.c](labs/06-freertos-ccplex/rtos64.c)): `xTaskCreate()` pre-populates a fake exception frame at the top of the task's stack with `x0 = pvParameters`, `ELR_EL3 = pxTaskCode`, and `SPSR_EL3 = 0x0D` (`EL3h` with `SP_EL3` and IRQs unmasked). When `rtos_start_first_task()` runs `RESTORE_CONTEXT + eret`, the CPU jumps straight into the task function.
3. **GIC-400 & EL3 Timer**: Setting `SCR_EL3.IRQ = 1` routes physical IRQs to `VBAR_EL3`. Enabling Group 0 PPI `29` in `GICD_ISENABLER0` (`0x50041100`) and arming `CNTPS_TVAL_EL1 = 19200000 / 100` fires a `10 ms` tick interrupt.

---

## 2. Hands-On Lab: Two-Task Producer/Consumer Renderer (`labs/06-freertos-ccplex`)

### Project Files (`labs/06-freertos-ccplex/`)
- [bpmp_main.c](labs/06-freertos-ccplex/bpmp_main.c) — Initializes `DISPLAY_A`, handoff struct, loads `kernel64.bin`, wakes Cortex-A57 Core 0 via `ccplex_boot_cpu0()`, and reboots to Hekate on `REBOOT_MAGIC`
- [start64.S](labs/06-freertos-ccplex/start64.S) — AArch64 EL3 startup, BSS clear, 4×1 GiB MMU + I/D-cache enable
- [rtos64.h](labs/06-freertos-ccplex/rtos64.h) — FreeRTOS-compatible API declarations
- [rtos_vectors.S](labs/06-freertos-ccplex/rtos_vectors.S) — `VBAR_EL3` vector table, `SVC` yield trap, `IRQ` handler, `SAVE_CONTEXT` / `RESTORE_CONTEXT`
- [rtos64.c](labs/06-freertos-ccplex/rtos64.c) — TCBs, GIC-400 + PPI 29 timer setup, round-robin priority scheduler, binary semaphores
- [main64.c](labs/06-freertos-ccplex/main64.c) — `task_render_bars` (Priority 1, draws cyan bar + `xSemaphoreGive`) and `task_present_loop` (Priority 2, `xSemaphoreTake` + draws context-switch heartbeat bar + flips `FB0`/`FB1`)
- [Makefile](labs/06-freertos-ccplex/Makefile), [build.sh](labs/06-freertos-ccplex/build.sh), [build_ex1.sh](labs/06-freertos-ccplex/build_ex1.sh), [deploy_sd.sh](labs/06-freertos-ccplex/deploy_sd.sh)

### Build & Run
```bash
cd course/labs/06-freertos-ccplex
./build.sh
./deploy_sd.sh
```

### Exercises
1. **Cooperative vs. Preemptive (`EXERCISE_COOP_ONLY`)**: Run `./build_ex1.sh` (`-DEXERCISE_COOP_ONLY=1`), which replaces `vTaskDelay(3)` with `taskYIELD()` so `task_render_bars` runs at full speed via synchronous `SVC #0` traps without waiting for timer ticks.

