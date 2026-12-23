# Module 6: Tegra X1 Datasheets, Theory & Register Reference

## Official Reference Manuals
- **NVIDIA Tegra X1 Mobile Processor Technical Reference Manual (TRM)** (`DP-07225-001`): Covers T210 memory map, `CAR` (Clock and Reset), `PMC`, `FLOW_CTLR`, `MC`/`EMC`, `HOST1X`, `DISPLAY_A`, `DSI`, `I2C`, `GPIO`, and `PWM`.
- **ARM Architecture Reference Manual (ARMv8-A, DDI 0487)**: Covers AArch64 `EL3` system registers (`SCTLR_EL3`, `TCR_EL3`, `MAIR_EL3`, `TTBR0_EL3`, `MPIDR_EL1`, `MIDR_EL1`), VMSAv8-64 4 KB granule 1 GiB block descriptors, and `DC CVAC` / `DSB` / `ISB` cache & barrier semantics.
- **ARM7TDMI Technical Reference Manual (DDI 0210)**: Covers the ARMv4T BPMP processor, `CPSR` modes (`0xD3` = Supervisor, IRQ+FIQ masked), and exception vectors.
- **Switchbrew Wiki (`switchbrew.org`)**: Switch-specific T210 pinmux, `GPIO_PORT_X` (Vol+/Vol-), `MAX77620`/`MAX77621` PMIC regulators, and `PMC_SCRATCH0` RCM reboot flags.

---

## Core Architectural Theory

### 1. Heterogeneous Boot & Bus Fabric (`BPMP` vs `CCPLEX` & `MSELECT`)
- The **BPMP** (ARM7TDMI) sits on the low-power **AVP/COP** bus with direct access to IRAM (`0x40000000`), `CAR`, `PMC`, `FUSE`, and `HOST1X`.
- The **CCPLEX** (4× Cortex-A57) reaches `0x50000000..0x7FFFFFFF` peripherals through the **`MSELECT`** bridge (`0x50060000`). If `MSELECT` is held in reset or its clock is disabled in `CAR`, any AArch64 peripheral access stalls the bus.
- **`HOST1X` Gating**: `DISPLAY_A` (`0x54200000`) is a `HOST1X` client. When `CLK_L_HOST1X` (bit 28 of `CLK_OUT_ENB_L`) is `0` or `RST_DEVICES_L` bit 28 is `1`, all writes to `DISPLAY_A` are silently dropped and all reads return `0x00000000`.

### 2. AArch64 EL3 Virtual Memory & Cache Coherency
- **VMSAv8-64 1 GiB L1 Block Descriptors** (4 KB granule, `T0SZ = 32` → 4 GiB VA):
  - Bit `[1:0]` = `0b01` (Block descriptor)
  - Bits `[4:2]` = `AttrIdx` (index into `MAIR_EL3`)
  - Bits `[9:8]` = `SH` (`0b11` = Inner Shareable)
  - Bit `[10]` = `AF` (`1` = Access Flag)
  - `0x0000000000000401`: Device-nGnRnE (`AttrIdx=0`, `MAIR` byte 0 = `0x00`) — prevents speculative reads, write-combining, and reordering on MMIO registers.
  - `0x0000000000000705`: Normal Memory Write-Back Cacheable, Inner Shareable (`AttrIdx=1`, `MAIR` byte 1 = `0xFF`).
- **BSS Ordering Rule**: Never clear `.bss` *after* enabling the MMU if `mmu_l1_table` lives in `.bss`; zeroing the active translation table causes an immediate translation fault on the next TLB miss.
- **DMA Coherency (`DC CVAC`)**: `DISPLAY_A` reads physical DRAM directly without snooping Cortex-A57 L1/L2 caches. Every frame written to cacheable DRAM must be cleaned to Point of Coherency (`dc cvac` per 64-byte cache line + `dsb sy`) before latching `DC_WINBUF_START_ADDR`.

### 3. Binary Embedding (`objcopy -O binary` vs `.bss`)
`arm-none-eabi-objcopy -O binary` strips `SHT_NOBITS` (`.bss`) from the flat output binary. Concatenating a secondary payload (`cat bpmp.bin kernel64.bin`) places `kernel64.bin` at `__bss_start`, causing `_start`'s BSS-clear loop to overwrite it. Embedding `kernel64.bin` via `.incbin` inside `.rodata` (before `.bss`) guarantees exact placement.

---

## Tegra T210 MMIO & Bitfield Reference

| Block | Base Address | Key Offsets / Bits |
| :--- | :--- | :--- |
| **`DISPLAY_A`** | `0x54200000` | `0x040*4` `STATE_ACCESS`, `0x041*4` `STATE_CONTROL` (`GENERAL_UPDATE\|WIN_A_UPDATE` = `0x300`, `ACT_REQ` = `0x3`), `0x042*4` `WIN_HDR` (`1<<4` = Win A), `0x700*4` `WIN_OPTIONS` (`1<<30` = `WIN_ENABLE`), `0x703*4` `COLOR_DEPTH` (`12` = `B8G8R8A8`), `0x705*4` `WIN_SIZE`, `0x70A*4` `LINE_STRIDE`, `0x800*4` `WINBUF_START_ADDR` |
| **`GM20B` GPU** | `0x57000000` | `0x0000` `NV_PMC_BOOT_0` (requires `PMC` part `1` + `CAR` GPU clock/reset before access) |
| **`TMRUS`** | `0x60005000` | `0x010` `CNTR_1US` (always-running 1 MHz counter; safe in EL3 without `CNTCR`) |
| **`CAR`** | `0x60006000` | `0x004`/`0x010` `RST_DEVICES_L`/`CLK_OUT_ENB_L` (bit `27` = `DISP1`, bit `28` = `HOST1X`), `0x0E0` `PLLX_BASE`, `0x450`/`0x454`/`0x45C` `CPUG` reset/clock |
| **`FLOW_CTLR`** | `0x60007000` | `0x000` `HALT_CPU0_EVENTS`, `0x004` `HALT_COP_EVENTS`, `0x008` `CPU0_CSR` |
| **`SB`** | `0x6000C200` | `0x030` `SB_AA64_RESET_LOW` (`entry \| 1`), `0x034` `SB_AA64_RESET_HIGH` |
| **`GPIO` Port X** | `0x6000D500` | Bank 5, Port 3 (`+0x0C`): `0x6000D50C` `CNF`, `0x6000D51C` `OE`, `0x6000D53C` `IN` (bit `6` = Vol+, bit `7` = Vol-, active low) |
| **`APBMISC`** | `0x70000800` | `0x004` `GP_HIDREV` (`[7:4]` = MajorRev: `1` T210 Erista, `2` T210B01 Mariko; `[15:8]` = ChipID `0x21`) |
| **`PWM0`** | `0x7000A000` | `0x000` `PWM_CSR_0` (`(1<<31)` enable \| `(duty << 16)` 0..255) |
| **`PMC`** | `0x7000E400` | `0x000` `CNTRL` (`1<<4` = `MAIN_RST`), `0x030` `PWRGATE_TOGGLE`, `0x034` `REMOVE_CLAMPING`, `0x038` `PWRGATE_STATUS`, `0x050` `SCRATCH0` (`2` = RCM) |
| **`FUSE`** | `0x7000F800` | `0x110` (`0x7000F910`) `FUSE_SKU_INFO` |
| **`MC`** | `0x70019000` | `0x050` (`0x70019050`) `MC_EMEM_CFG` (DRAM size in MiB) |

