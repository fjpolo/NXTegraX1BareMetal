ARM_CC  := /opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc
ARM_OC  := /opt/devkitpro/devkitARM/bin/arm-none-eabi-objcopy
A64_CC  := /opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc
A64_OC  := /opt/devkitpro/devkitA64/bin/aarch64-none-elf-objcopy

ARM_CFLAGS := -std=gnu11 -march=armv4t -mtune=arm7tdmi -marm -O2 -ffreestanding -nostdlib -Wall -Ibdk -Ibdk/utils -D__T210__ -DBDK_WATCHDOG_FIQ_ENABLE=0
A64_CFLAGS := -march=armv8-a -mtune=cortex-a57 -O2 -ffreestanding -nostdlib -mgeneral-regs-only -Wall -Wextra

BDK_SRCS := \
	bpmp/bdk_shims.c \
	bdk/display/di.c \
	bdk/soc/ccplex.c \
	bdk/soc/clock.c \
	bdk/soc/fuse.c \
	bdk/soc/gpio.c \
	bdk/soc/i2c.c \
	bdk/soc/pinmux.c \
	bdk/soc/pmc.c \
	bdk/soc/timer.c \
	bdk/power/max7762x.c \
	bdk/storage/sd.c \
	bdk/storage/sdmmc.c \
	bdk/storage/sdmmc_driver.c \
	bdk/libs/fatfs/ff.c \
	bdk/libs/fatfs/diskio.c \
	bdk/libs/fatfs/ffsystem.c \
	bdk/libs/fatfs/ffunicode.c

.PHONY: all clean

all: build/payload.bin

build:
	mkdir -p build

build/kernel64.elf: ccplex/start64.S ccplex/main64.c ccplex/link64.ld | build
	$(A64_CC) $(A64_CFLAGS) -T ccplex/link64.ld ccplex/start64.S ccplex/main64.c -o $@ -lgcc

build/kernel64.bin: build/kernel64.elf
	$(A64_OC) -O binary $< $@

build/bpmp.elf: bpmp/start.S bpmp/embed.S bpmp/main.c $(BDK_SRCS) bpmp/link.ld build/kernel64.bin | build
	$(ARM_CC) $(ARM_CFLAGS) -T bpmp/link.ld bpmp/start.S bpmp/embed.S bpmp/main.c $(BDK_SRCS) -o $@ -lgcc

build/bpmp.bin: build/bpmp.elf
	$(ARM_OC) -O binary $< $@

build/payload.bin: build/bpmp.bin
	cp build/bpmp.bin $@
	ls -lh build/bpmp.bin build/kernel64.bin $@

clean:
	rm -rf build

