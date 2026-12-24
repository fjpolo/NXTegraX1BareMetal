ARM_CC  := /opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc
ARM_OC  := /opt/devkitpro/devkitARM/bin/arm-none-eabi-objcopy
A64_CC  := /opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc
A64_OC  := /opt/devkitpro/devkitA64/bin/aarch64-none-elf-objcopy
ROOT    := ../../..

EXTRA_CFLAGS ?=
PAYLOAD_NAME ?= payload
ARM_CFLAGS := -std=gnu11 -march=armv4t -mtune=arm7tdmi -marm -O2 -ffreestanding -nostdlib -Wall -Wextra \
              -I$(ROOT)/bdk -I$(ROOT)/bdk/utils -D__T210__ -DBDK_WATCHDOG_FIQ_ENABLE=0 $(EXTRA_CFLAGS)
A64_CFLAGS := -march=armv8-a -mtune=cortex-a57 -O2 -ffreestanding -nostdlib -mgeneral-regs-only -Wall -Wextra $(EXTRA_CFLAGS)

BDK_SRCS := \
	$(ROOT)/bpmp/bdk_shims.c \
	$(ROOT)/bdk/display/di.c \
	$(ROOT)/bdk/soc/ccplex.c \
	$(ROOT)/bdk/soc/clock.c \
	$(ROOT)/bdk/soc/fuse.c \
	$(ROOT)/bdk/soc/gpio.c \
	$(ROOT)/bdk/soc/i2c.c \
	$(ROOT)/bdk/soc/pinmux.c \
	$(ROOT)/bdk/soc/pmc.c \
	$(ROOT)/bdk/soc/timer.c \
	$(ROOT)/bdk/power/max7762x.c

all: build/$(PAYLOAD_NAME).bin

build:
	mkdir -p build

build/kernel64.elf: start64.S rtos_vectors.S rtos64.c gpu_fw.c main64.c rtos64.h gpu_fw.h link64.ld | build
	$(A64_CC) $(A64_CFLAGS) -T link64.ld start64.S rtos_vectors.S rtos64.c gpu_fw.c main64.c -o $@ -lgcc

build/kernel64.bin: build/kernel64.elf
	$(A64_OC) -O binary $< $@

build/$(PAYLOAD_NAME).elf: bpmp_start.S embed.S bpmp_main.c $(BDK_SRCS) link.ld build/kernel64.bin | build
	$(ARM_CC) $(ARM_CFLAGS) -T link.ld bpmp_start.S embed.S bpmp_main.c $(BDK_SRCS) -o $@ -lgcc

build/$(PAYLOAD_NAME).bin: build/$(PAYLOAD_NAME).elf
	$(ARM_OC) -O binary $< $@
	ls -lh build/kernel64.bin $@

clean:
	rm -rf build

