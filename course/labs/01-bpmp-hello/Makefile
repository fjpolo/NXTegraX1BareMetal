ARM_CC := /opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc
ARM_OC := /opt/devkitpro/devkitARM/bin/arm-none-eabi-objcopy
EXTRA_CFLAGS ?=
PAYLOAD_NAME ?= payload
CFLAGS := -std=gnu11 -march=armv4t -mtune=arm7tdmi -marm -O2 -ffreestanding -nostdlib -Wall -Wextra $(EXTRA_CFLAGS)

all: build/$(PAYLOAD_NAME).bin

build:
	mkdir -p build

build/$(PAYLOAD_NAME).elf: start.S main.c link.ld | build
	$(ARM_CC) $(CFLAGS) -T link.ld start.S main.c -o $@ -lgcc

build/$(PAYLOAD_NAME).bin: build/$(PAYLOAD_NAME).elf
	$(ARM_OC) -O binary $< $@
	ls -lh $@

clean:
	rm -rf build

