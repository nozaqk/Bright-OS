# Bright OS 0.0.1 build (UEFI kernel bring-up proof).
# Host build tools only. See docs/adr/0001-toolchain-0.0.1.md.
#
#   make          build build/BOOTX64.EFI and build/KERNEL.BIN
#   make test     build, then boot in QEMU+OVMF and check the serial log
#   make clean

CC      ?= gcc
LD      ?= ld
OBJCOPY ?= objcopy

BUILD   := build
EFI_INC := /usr/include/efi
EFI_LIB := /usr/lib
EFI_CRT := $(EFI_LIB)/crt0-efi-x86_64.o
EFI_LDS := $(EFI_LIB)/elf_x86_64_efi.lds

BOOT_CFLAGS := -I$(EFI_INC) -I$(EFI_INC)/x86_64 -DEFI_FUNCTION_WRAPPER \
	-ffreestanding -fno-stack-protector -fno-common -fpic -fshort-wchar \
	-mno-red-zone -O2 -Wall -Wextra

KERNEL_CFLAGS := -ffreestanding -fno-stack-protector -fno-common -fno-pic -fno-pie \
	-fno-asynchronous-unwind-tables -mno-red-zone -mno-sse -mno-mmx -mno-80387 \
	-O2 -Wall -Wextra

.PHONY: all test clean

all: $(BUILD)/BOOTX64.EFI $(BUILD)/KERNEL.BIN

# --- Bright Boot (UEFI application, gnu-efi) ---------------------------------

$(BUILD)/boot/%.o: boot/%.c common/bootinfo.h common/serial.h common/version.h
	@mkdir -p $(dir $@)
	$(CC) $(BOOT_CFLAGS) -c $< -o $@

$(BUILD)/bootx64.so: $(BUILD)/boot/bright-boot.o
	$(LD) -nostdlib -znocombreloc -T $(EFI_LDS) -shared -Bsymbolic -L$(EFI_LIB) \
		$(EFI_CRT) $< -lgnuefi -lefi -o $@

$(BUILD)/BOOTX64.EFI: $(BUILD)/bootx64.so
	$(OBJCOPY) -j .text -j .sdata -j .data -j .dynamic -j .dynsym -j .rel -j .rela \
		-j .rel.* -j .reloc --target=efi-app-x86_64 $< $@

# --- Bright Kernel (freestanding x86-64) -------------------------------------

$(BUILD)/kernel/%.o: kernel/%.c common/bootinfo.h common/serial.h common/version.h
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) -c $< -o $@

$(BUILD)/kernel/%.o: kernel/%.S
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) -c $< -o $@

$(BUILD)/kernel.elf: $(BUILD)/kernel/entry.o $(BUILD)/kernel/kmain.o kernel/kernel.ld
	$(LD) -nostdlib -z noexecstack -T kernel/kernel.ld -o $@ $(BUILD)/kernel/entry.o $(BUILD)/kernel/kmain.o

$(BUILD)/KERNEL.BIN: $(BUILD)/kernel.elf
	$(OBJCOPY) -O binary $< $@

# --- Test ----------------------------------------------------------------------

test: all
	sh tests/qemu/run.sh

clean:
	rm -rf $(BUILD)
