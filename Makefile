# ByteBandit OS Build System
# Compiles bootloader, kernel, and creates bootable image
# Usage: make all | make clean | make run

# Toolchain configuration
CC = i686-elf-gcc
HOSTCC = gcc
LD = i686-elf-ld
AS = nasm
OBJCOPY = i686-elf-objcopy
OBJDUMP = i686-elf-objdump

# Compiler flags
CFLAGS = -ffreestanding -fno-builtin -Wall -Wextra -pedantic
CFLAGS += -std=c99 -I. -Iinclude -m32 -march=i386

# Assembly flags
ASFLAGS = -f elf32

# Linker flags
LDFLAGS = -T kernel.ld -m elf_i386

# Directories
BUILD = build
BOOT = boot
KERNEL = kernel
DRIVERS = drivers
ARCH = arch/x86

# Target outputs
BOOTLOADER = $(BUILD)/bootloader.bin
KERNEL_ELF = $(BUILD)/kernel.elf
KERNEL_BIN = $(BUILD)/kernel.bin
BOOT_IMAGE = $(BUILD)/bytebandit-boot.img
MKISO = $(BUILD)/mkiso
MKDISK = $(BUILD)/mkdisk
OUTPUT = output
ISO_NAME ?= bytebandit.iso
OS_IMAGE = $(OUTPUT)/$(ISO_NAME)
PERSISTENT_DISK = $(OUTPUT)/bytebandit-data.img
USER_SMOKE = $(OUTPUT)/bytebandit-smoke.elf
SMOKE_DISK = $(OUTPUT)/bytebandit-smoke-data.img

# Source files
KERNEL_ASM_SOURCES = \
    $(KERNEL)/entry.asm \
    $(KERNEL)/syscall_entry.asm \
    $(ARCH)/exceptions.asm \
    $(ARCH)/irq.asm \
	$(ARCH)/usermode.asm

KERNEL_C_SOURCES = \
    $(KERNEL)/main.c \
    $(KERNEL)/panic.c \
	$(KERNEL)/bb_api.c \
	$(KERNEL)/console.c \
    $(KERNEL)/syscall.c \
    $(KERNEL)/scheduler.c \
    $(DRIVERS)/vga.c \
    $(DRIVERS)/serial.c \
    $(DRIVERS)/keyboard.c \
    $(DRIVERS)/mouse.c \
    $(DRIVERS)/framebuffer.c \
	$(DRIVERS)/ata.c \
    $(ARCH)/idt.c \
    $(ARCH)/isr.c \
    $(ARCH)/pic.c \
    $(ARCH)/hwirq.c \
    $(ARCH)/gdt.c \
    $(ARCH)/tss.c \
    $(ARCH)/context.c \
    $(ARCH)/usermode.c \
    $(ARCH)/pit.c \
    mm/pmm.c \
    mm/paging.c \
    mm/vmm.c \
    mm/heap.c \
    $(KERNEL)/task.c \
    fs/elf.c \
	fs/vfs.c \
	fs/registry.c \
    libk/string.c

KERNEL_OBJ = $(patsubst %.c,$(BUILD)/%.o,$(KERNEL_C_SOURCES))
KERNEL_OBJ += $(patsubst %.asm,$(BUILD)/%.o,$(KERNEL_ASM_SOURCES))
KERNEL_OBJ += $(BUILD)/$(ARCH)/context_asm.o

# Default target
all: $(OS_IMAGE) $(PERSISTENT_DISK)

user-smoke: $(USER_SMOKE)

smoke-image: $(MKDISK) $(USER_SMOKE)
	@echo "[DISK] Creating seeded smoke image..."
	rm -f $(SMOKE_DISK)
	truncate -s 8M $(SMOKE_DISK)
	$(MKDISK) $(SMOKE_DISK) $(USER_SMOKE)

test-smoke: all user-smoke smoke-image
	python3 tools/test_smoke.py

test-keyboard: all
	python3 tools/test_keyboard.py

test-mouse: all
	python3 tools/test_mouse.py

$(USER_SMOKE): user/smoke.asm
	@mkdir -p $(dir $@)
	@echo "[ASM] $<"
	$(AS) -f bin -o $@ $<

# Build bootloader
$(BOOTLOADER): $(BOOT)/boot.asm
	@mkdir -p $(BUILD)
	@echo "[ASM] Building bootloader..."
	$(AS) -f bin -o $@ $<
	@BOOTSIZE=$$(stat -c%s $@ 2>/dev/null || stat -f%z $@ 2>/dev/null); \
	if [ $$BOOTSIZE -le 512 ]; then \
		echo "  Bootloader size: $$BOOTSIZE bytes (OK)"; \
	else \
		echo "  ERROR: Bootloader exceeds 512 bytes! Size: $$BOOTSIZE"; exit 1; \
	fi

# Compile C sources to objects
$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "[CC] $<"
	$(CC) $(CFLAGS) -c -o $@ $<

# Assemble kernel entry
$(BUILD)/$(KERNEL)/entry.o: $(KERNEL)/entry.asm
	@mkdir -p $(dir $@)
	@echo "[ASM] $<"
	$(AS) $(ASFLAGS) -o $@ $<

# Assemble syscall entry
$(BUILD)/$(KERNEL)/syscall_entry.o: $(KERNEL)/syscall_entry.asm
	@mkdir -p $(dir $@)
	@echo "[ASM] $<"
	$(AS) $(ASFLAGS) -o $@ $<

# Assemble CPU exceptions
$(BUILD)/$(ARCH)/exceptions.o: $(ARCH)/exceptions.asm
	@mkdir -p $(dir $@)
	@echo "[ASM] $<"
	$(AS) $(ASFLAGS) -o $@ $<

# Assemble hardware IRQs
$(BUILD)/$(ARCH)/irq.o: $(ARCH)/irq.asm
	@mkdir -p $(dir $@)
	@echo "[ASM] $<"
	$(AS) $(ASFLAGS) -o $@ $<

# Assemble user mode transition
$(BUILD)/$(ARCH)/usermode.o: $(ARCH)/usermode.asm
	@mkdir -p $(dir $@)
	@echo "[ASM] $<"
	$(AS) $(ASFLAGS) -o $@ $<

# Assemble context switching helpers separately from context.c.
$(BUILD)/$(ARCH)/context_asm.o: $(ARCH)/context.asm
	@mkdir -p $(dir $@)
	@echo "[ASM] $<"
	$(AS) $(ASFLAGS) -o $@ $<

# Link kernel ELF
$(KERNEL_ELF): $(KERNEL_OBJ)
	@echo "[LD] Linking kernel..."
	$(LD) $(LDFLAGS) -o $@ $(BUILD)/$(KERNEL)/entry.o $(filter-out $(BUILD)/$(KERNEL)/entry.o,$^)

# Extract kernel binary
$(KERNEL_BIN): $(KERNEL_ELF)
	@echo "[OBJCOPY] Extracting kernel binary..."
	$(OBJCOPY) -O binary -j .text -j .rodata -j .data -j .bss $< $@

# Create a padded 1.44 MB El Torito boot image.
$(BOOT_IMAGE): $(BOOTLOADER) $(KERNEL_BIN)
	@KERNEL_SIZE=$$(stat -c%s $(KERNEL_BIN)); \
	KERNEL_SECTORS=$$((($$KERNEL_SIZE + 511) / 512)); \
	if [ $$KERNEL_SECTORS -gt 200 ]; then \
		echo "ERROR: Kernel needs $$KERNEL_SECTORS sectors, bootloader supports 200"; exit 1; \
	fi
	@mkdir -p $(dir $@)
	truncate -s 1474560 $@
	dd if=$(BOOTLOADER) of=$@ bs=512 count=1 conv=notrunc status=none
	dd if=$(KERNEL_BIN) of=$@ bs=512 seek=1 conv=notrunc status=none

# Build the host-side El Torito ISO writer.
$(MKISO): tools/mkiso.c
	@mkdir -p $(dir $@)
	@echo "[HOSTCC] $<"
	$(HOSTCC) -std=c99 -Wall -Wextra -pedantic -O2 -o $@ $<

# Create a VirtualBox-compatible ISO with a floppy-emulation boot catalog.
$(OS_IMAGE): $(BOOT_IMAGE) $(MKISO)
	@echo "[BUILD] Creating OS image..."
	@mkdir -p $(OUTPUT)
	$(MKISO) $(BOOT_IMAGE) $@
	@SIZE=$$(stat -c%s $@ 2>/dev/null || stat -f%z $@ 2>/dev/null); \
	echo "  Image size: $$SIZE bytes"

# Create the writable disk used by the persistent ByteFS backend.
$(MKDISK): tools/mkdisk.c
	@mkdir -p $(dir $@)
	@echo "[HOSTCC] $<"
	$(HOSTCC) -std=c99 -Wall -Wextra -pedantic -O2 -o $@ $<

$(PERSISTENT_DISK): $(MKDISK)
	@mkdir -p $(OUTPUT)
	@if [ ! -f $@ ]; then \
		echo "[DISK] Creating persistent ByteFS disk..."; \
		truncate -s 8M $@; \
	fi
	$(MKDISK) $@

# Run in QEMU
run: $(OS_IMAGE) $(PERSISTENT_DISK)
	@echo "[QEMU] Starting emulator..."
	qemu-system-i386 -boot order=d -cdrom $(OS_IMAGE) -drive format=raw,file=$(PERSISTENT_DISK) -serial stdio

# Run with GDB debugging
debug: $(OS_IMAGE) $(PERSISTENT_DISK)
	@echo "[QEMU] Starting with GDB debugging..."
	qemu-system-i386 -boot order=d -cdrom $(OS_IMAGE) -drive format=raw,file=$(PERSISTENT_DISK) -serial stdio -s -S

# Generate disassembly
disasm: $(KERNEL_ELF)
	@echo "[OBJDUMP] Generating disassembly..."
	$(OBJDUMP) -d -S $(KERNEL_ELF) > $(BUILD)/kernel.asm
	@echo "  Saved to $(BUILD)/kernel.asm"

# Clean build artifacts
clean:
	@echo "[CLEAN] Removing build artifacts..."
	rm -rf $(BUILD)

# Print build info
info:
	@echo "ByteBandit OS Build System"
	@echo "  Bootloader: $(BOOTLOADER)"
	@echo "  Kernel ELF: $(KERNEL_ELF)"
	@echo "  Kernel BIN: $(KERNEL_BIN)"
	@echo "  Boot Image: $(BOOT_IMAGE)"
	@echo "  Persistent Disk: $(PERSISTENT_DISK)"
	@echo "  Smoke Disk: $(SMOKE_DISK)"
	@echo "  OS Image: $(OS_IMAGE)"
	@echo ""
	@echo "Targets:"
	@echo "  make all    - Build complete OS image"
	@echo "  make run    - Build and boot in QEMU with persistent disk"
	@echo "  make debug  - Run with GDB debugging enabled"
	@echo "  make disasm - Generate kernel disassembly"
	@echo "  make smoke-image - Create a ByteFS image containing /bin/smoke"
	@echo "  make test-smoke - Validate spawn argv, wait status, and console return"
	@echo "  make test-keyboard - Validate PS/2 IRQ1 keyboard input"
	@echo "  make test-mouse - Validate PS/2 IRQ12 mouse initialization"
	@echo "  make clean  - Remove build artifacts"

.PHONY: all run debug disasm smoke-image test-smoke test-keyboard test-mouse clean info user-smoke
