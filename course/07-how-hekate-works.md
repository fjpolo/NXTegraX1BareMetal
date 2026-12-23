# Module 7: How Hekate Works Under the Hood

## 1. Entry Point: BootROM, RCM, and `fusée-gelée`
Every Nintendo Switch boot begins on the **BPMP** (**Boot and Power Management Processor**), a 32-bit `ARM7TDMI` (`ARMv4T`) core running the immutable Tegra X1 **BootROM (IROM)**.

- **Normal boot**: BootROM initializes eMMC, verifies the BCT (Boot Configuration Table) and Package1/Package2 signatures, and hands off to Horizon OS.
- **RCM (Recovery Mode)**: Triggered by holding **Vol+** with **Home/RCM jig** (or AutoRCM / modchip). BootROM opens a USB endpoint and accepts a signed RCM payload into IRAM.
- **`fusée-gelée` exploit**: A USB `GET_STATUS` control transfer with an unchecked `wLength` overflows the BootROM's USB DMA buffer into the BPMP stack in IRAM, redirecting execution to our unsigned payload (`hekate_ctcaer.bin`) at **`0x40010000`**.

---

## 2. What Hekate Initializes (Stage-by-Stage)
Once Hekate starts on the BPMP at `0x40010000`, it brings up the Tegra X1 SoC step by step using its **BDK (Bootloader Development Kit)**:

1. **Clocks, Reset, and Timers (`CAR` + `TMRUS`)**:
   - Configures PLLs and peripheral clocks (`0x60006000`).
   - Uses the 1 MHz hardware counter `TMRUS_CNTR_1US` (`0x60005010`) for microsecond delays.
2. **Power Management (`I2C_5` + `MAX77620`/`MAX77621`)**:
   - Initializes `I2C_5` (`0x7000D000`) to talk to the `MAX77620` PMIC and `MAX77621` CPU/GPU regulators so SDRAM, eMMC, SD, and display rails are powered.
3. **External Memory (`EMC` / `MC`)**:
   - Trains and enables **4 GiB LPDDR4 SDRAM** mapped at **`0x80000000+`**, which gives Hekate (and chainloaded payloads) gigabytes of DRAM beyond the 256 KiB IRAM (`0x40000000..0x4003FFFF`).
4. **Storage (`SDMMC` + `FatFS`)**:
   - Brings up `SDMMC1` (`sd.c`, `sdmmc.c`) and mounts `sdmc:/` via `FatFS` to load `bootloader/hekate_ipl.ini`, `bootloader/payloads/*.bin`, and **Nyx** (Hekate's LVGL graphical UI).
5. **Display (`HOST1X` + `DISPLAY_A` + `DSI` + `PWM`)**:
   - Un-gates `HOST1X` (`CLK_OUT_ENB_L` / `RST_DEVICES_L` bit 28), initializes the Switch's native **720×1280 portrait DSI panel**, configures `DISPLAY_A` (`0x54200000`) Window A, and turns on the PWM backlight.

---

## 3. How Hekate Chainloads a Payload (`payload.bin`)
When you pick a `.bin` file under **Payloads** in Hekate/Nyx, Hekate executes `launch_payload()`:

1. **Load into DRAM**: Reads `payload.bin` from `bootloader/payloads/` into SDRAM (typically `0xC0000094`).
2. **Install Relocator Stub**: Copies a tiny position-independent ARMv4T relocator stub into upper IRAM (above `0x40030000` so it won't overwrite `0x40010000`).
3. **Hardware De-init (`hw_deinit(false)`)**:
   - Calls `display_end()` — turns off the DSI panel, disables `DISPLAY_A`, and **gates/resets `HOST1X`** (bit 28).
   - Shuts down SDMMC, I2C, timers/interrupts, and USB.
   - **Leaves SDRAM (`0x80000000+`) and PMIC power rails active.**
4. **Relocate & Jump**: Branches to the relocator stub, which copies `payload.bin` from DRAM (`0xC0000094`) to **`0x40010000`** and jumps to `0x40010000` in **32-bit ARM Supervisor mode** with IRQ/FIQ masked (`CPSR = 0xD3`).

---

## 4. Payload Contract: Inherited vs. Re-Initialized
| Subsystem | State at `0x40010000` Entry | What Your Payload Must Do |
|---|---|---|
| **BPMP CPU** | ARMv4T, ARM mode, IRQ/FIQ off | Mask/set stack (`sp = 0x4003FFF0`), zero `.bss` |
| **SDRAM (`0x80000000+`)** | **Initialized & active** | Use directly for framebuffers, stacks, and `kernel64.bin` |
| **PMIC Rails** | **Powered** | Ready (optionally adjust CPU rail for higher CCPLEX clocks) |
| **`HOST1X` & `DISPLAY_A`** | **Gated / Reset / Off** | Call `clock_enable_host1x()`, `i2c_init(I2C_5)`, `display_init()`, backlight PWM |
| **SD Card (`SDMMC1`)** | **De-initialized** | Call `sd_mount()` before reading/writing files |
| **CCPLEX (`Cortex-A57`)** | **Powered off / In reset** | Configure `PLLX`, `SB_AA64_RESET_LOW`, `PMC` powergate, `FLOW_CTLR`, and `CAR` |

---

## 5. Returning to Hekate / RCM
To hand control back to Hekate (or RCM) from bare metal without holding the power button:
```c
#define PMC_CNTRL           (*(volatile uint32_t *)0x7000E400u)
#define PMC_SCRATCH0        (*(volatile uint32_t *)0x7000E450u)

PMC_SCRATCH0 = 0x02u;   /* Request RCM on reset */
PMC_CNTRL   |= 0x10u;   /* MAIN_RST: trigger warm SoC reset */
while (1) {}
```
This is the exact mechanism used in [labs/01-bpmp-hello](labs/01-bpmp-hello/main.c) and [labs/02-display-framebuffer](labs/02-display-framebuffer/main.c).

