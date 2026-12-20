# Fallback Makefile (equivalent to CMake + Ninja build)
CROSS   ?= aarch64-linux-gnu-
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
CFLAGS  := -ffreestanding -nostdlib -fno-pie -fno-pic -mcpu=cortex-a72 -mgeneral-regs-only -Wall -Wextra -Werror -O2 -g
LDFLAGS := -nostdlib -no-pie -static -T src/link.ld -Wl,-Map=build/ros_e01.map

.PHONY: all clean

all: build/ros_e01.elf build/ros_e01.bin

build:
	mkdir -p build

build/boot.o: src/boot.S | build
	$(CC) $(CFLAGS) -c $< -o $@

build/main.o: src/main.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/ros_e01.elf: build/boot.o build/main.o src/link.ld
	$(CC) $(LDFLAGS) build/boot.o build/main.o -o $@

build/ros_e01.bin: build/ros_e01.elf
	$(OBJCOPY) -O binary $< $@

clean:
	rm -rf build
