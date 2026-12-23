ARM_CC := /opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc
ARM_OC := /opt/devkitpro/devkitARM/bin/arm-none-eabi-objcopy
ROOT   := ../../..
EXTRA_CFLAGS ?=
PAYLOAD_NAME ?= payload
CFLAGS := -std=gnu11 -march=armv4t -mtune=arm7tdmi -marm -O2 -ffreestanding -nostdlib -Wall -Wextra \
          -I$(ROOT)/bdk -I$(ROOT)/bdk/utils -D__T210__ -DBDK_WATCHDOG_FIQ_ENABLE=0 $(EXTRA_CFLAGS)

BDK_SRCS := \
	$(ROOT)/bpmp/bdk_shims.c \
	$(ROOT)/bdk/display/di.c \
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

build/$(PAYLOAD_NAME).elf: start.S main.c $(BDK_SRCS) link.ld | build
	$(ARM_CC) $(CFLAGS) -T link.ld start.S main.c $(BDK_SRCS) -o $@ -lgcc

build/$(PAYLOAD_NAME).bin: build/$(PAYLOAD_NAME).elf
	$(ARM_OC) -O binary $< $@
	ls -lh $@

clean:
	rm -rf build

