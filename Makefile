# Bright OS 0.0.22 build (UEFI boot, physical memory, page tables, interrupts, scheduling, processes, IPC, services, drivers, storage, packages, desktop).
# Host build tools only. See docs/adr/0001-toolchain-for-milestone-0.0.1.md
# and docs/adr/0002-physical-memory-management.md.
#
#   make          build build/BOOTX64.EFI and build/KERNEL.BIN
#   make unit     build and run host unit tests (memmap, pmm, paging, scheduler core, PCI, virtio layout, filesystem core, ARP, executable format, packages, window stack)
#   make catalogue validate the engineering catalogue and its tests (ADR 0015)
#   make test     unit tests, catalogue checks, then boot in QEMU+OVMF and check the serial log
#   make clean
#
# Larger memory test: QEMU_MEM=2G make test

CC      ?= gcc
LD      ?= ld
OBJCOPY ?= objcopy
AS      ?= as
HOSTCC  ?= gcc

BUILD   := build
EFI_INC := /usr/include/efi
EFI_LIB := /usr/lib
EFI_CRT := $(EFI_LIB)/crt0-efi-x86_64.o
EFI_LDS := $(EFI_LIB)/elf_x86_64_efi.lds

BOOT_CFLAGS := -I$(EFI_INC) -I$(EFI_INC)/x86_64 -DEFI_FUNCTION_WRAPPER \
	-ffreestanding -fno-stack-protector -fno-common -fpic -fshort-wchar \
	-mno-red-zone -fno-tree-loop-distribute-patterns -O2 -Wall -Wextra

KERNEL_CFLAGS := -ffreestanding -fno-stack-protector -fno-common -fno-pic -fno-pie \
	-fno-asynchronous-unwind-tables -mno-red-zone -mno-sse -mno-mmx -mno-80387 \
	-fno-tree-loop-distribute-patterns -O2 -Wall -Wextra

.PHONY: all unit catalogue test clean

all: $(BUILD)/BOOTX64.EFI $(BUILD)/KERNEL.BIN

# --- Bright Boot (UEFI application, gnu-efi) ---------------------------------

$(BUILD)/boot/%.o: boot/%.c common/bootinfo.h common/memmap.h common/serial.h common/version.h
	@mkdir -p $(dir $@)
	$(CC) $(BOOT_CFLAGS) -c $< -o $@

$(BUILD)/boot/memmap.o: common/memmap.c common/memmap.h
	@mkdir -p $(dir $@)
	$(CC) $(BOOT_CFLAGS) -c $< -o $@

$(BUILD)/boot/devpath_core.o: common/devpath_core.c common/devpath_core.h
	@mkdir -p $(dir $@)
	$(CC) $(BOOT_CFLAGS) -c $< -o $@

$(BUILD)/bootx64.so: $(BUILD)/boot/bright-boot.o $(BUILD)/boot/memmap.o $(BUILD)/boot/devpath_core.o
	$(LD) -nostdlib -znocombreloc -T $(EFI_LDS) -shared -Bsymbolic -L$(EFI_LIB) \
		$(EFI_CRT) $(BUILD)/boot/bright-boot.o $(BUILD)/boot/memmap.o $(BUILD)/boot/devpath_core.o -lgnuefi -lefi -o $@

$(BUILD)/BOOTX64.EFI: $(BUILD)/bootx64.so
	$(OBJCOPY) -j .text -j .sdata -j .data -j .dynamic -j .dynsym -j .rel -j .rela \
		-j .rel.* -j .reloc --target=efi-app-x86_64 $< $@

# --- Bright Kernel (freestanding x86-64) -------------------------------------

$(BUILD)/kernel/%.o: kernel/%.c common/bootinfo.h common/memmap.h common/serial.h common/version.h kernel/pmm.h
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) -c $< -o $@

$(BUILD)/kernel/%.o: kernel/%.S
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) -c $< -o $@

$(BUILD)/kernel/memmap.o: common/memmap.c common/memmap.h
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) -c $< -o $@

# Service programs: assembled from user/*.S, linked flat at 0, embedded as read-only blobs.
USER_BLOBS := $(BUILD)/user/logger.blob.o $(BUILD)/user/client.blob.o $(BUILD)/user/flaky.blob.o \
	$(BUILD)/user/echo.blob.o $(BUILD)/user/ls.blob.o $(BUILD)/user/cat.blob.o \
	$(BUILD)/repo/hello.bpk.blob.o $(BUILD)/repo/catalog.txt.blob.o

KERNEL_OBJ_FILES := $(BUILD)/kernel/entry.o $(BUILD)/kernel/kmain.o $(BUILD)/kernel/pmm.o \
		$(BUILD)/kernel/paging.o $(BUILD)/kernel/kprint.o $(BUILD)/kernel/exceptions.o \
		$(BUILD)/kernel/exceptions_asm.o $(BUILD)/kernel/memmap.o \
		$(BUILD)/kernel/lapic.o $(BUILD)/kernel/irq.o $(BUILD)/kernel/sched.o \
		$(BUILD)/kernel/sched_core.o $(BUILD)/kernel/gdt.o \
		$(BUILD)/kernel/syscall.o $(BUILD)/kernel/syscall_core.o $(BUILD)/kernel/user.o \
		$(BUILD)/kernel/ipc.o $(BUILD)/kernel/ipc_core.o $(BUILD)/kernel/service.o \
		$(BUILD)/kernel/pci.o $(BUILD)/kernel/pci_core.o $(BUILD)/kernel/hal.o \
		$(BUILD)/kernel/virtio_core.o $(BUILD)/kernel/virtio.o \
		$(BUILD)/kernel/virtio_rng.o $(BUILD)/kernel/virtio_blk.o \
		$(BUILD)/kernel/block.o $(BUILD)/kernel/fs_core.o $(BUILD)/kernel/fs.o \
		$(BUILD)/kernel/virtio_net.o $(BUILD)/kernel/net_core.o $(BUILD)/kernel/net.o \
		$(BUILD)/kernel/exec_core.o $(BUILD)/kernel/exec.o $(BUILD)/kernel/tools.o \
		$(BUILD)/kernel/sha256.o $(BUILD)/kernel/bpk_core.o $(BUILD)/kernel/pkg.o \
		$(BUILD)/kernel/gfx_core.o $(BUILD)/kernel/gfx.o $(BUILD)/kernel/desktop.o \
		$(BUILD)/kernel/text.o $(BUILD)/kernel/font8x16.o $(BUILD)/kernel/apps_core.o \
		$(BUILD)/kernel/apps.o $(BUILD)/kernel/ai_core.o \
		$(BUILD)/kernel/security_core.o $(BUILD)/kernel/security.o \
		$(BUILD)/kernel/install_core.o $(BUILD)/kernel/install.o \
		$(BUILD)/kernel/ps2_core.o $(BUILD)/kernel/ps2.o \
		$(BUILD)/kernel/shell_core.o $(BUILD)/kernel/shell.o \
		$(BUILD)/kernel/ahci.o $(BUILD)/kernel/gpt_core.o $(BUILD)/kernel/gpt.o \
		$(BUILD)/kernel/disk_core.o $(BUILD)/kernel/install_disk.o \
		$(USER_BLOBS)

$(BUILD)/kernel/exceptions_asm.o: kernel/exceptions.S
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) -c $< -o $@

$(BUILD)/kernel.elf: $(KERNEL_OBJ_FILES) kernel/kernel.ld
	$(LD) -nostdlib -z noexecstack -T kernel/kernel.ld -o $@ $(KERNEL_OBJ_FILES)

$(BUILD)/KERNEL.BIN: $(BUILD)/kernel.elf
	$(OBJCOPY) -O binary $< $@

# --- User programs (ADR 0006): assembled, linked flat, embedded as blobs --------

$(BUILD)/user/%.o: user/%.S
	@mkdir -p $(dir $@)
	$(AS) --64 -o $@ $<

$(BUILD)/user/%.elf: $(BUILD)/user/%.o
	$(LD) -nostdlib -z noseparate-code -Ttext=0 -e _start -o $@ $<

$(BUILD)/user/%.bin: $(BUILD)/user/%.elf
	$(OBJCOPY) -O binary $< $@

# The blob's symbols are named after the file, so the kernel refers to
# _binary_<name>_bin_start and _binary_<name>_bin_end.
$(BUILD)/user/%.blob.o: $(BUILD)/user/%.bin
	cd $(BUILD)/user && $(OBJCOPY) -I binary -O elf64-x86-64 -B i386:x86-64 \
		--rename-section .data=.rodata,alloc,load,readonly,data,contents $*.bin $*.blob.o

# --- Repository (ADR 0011): host packer builds BRX1 images, packages and the catalogue --

BPK_TOOL := $(BUILD)/bpk

$(BPK_TOOL): tools/bpk.c kernel/bpk_core.c kernel/sha256.c kernel/exec_core.c kernel/bpk_core.h kernel/sha256.h kernel/exec_core.h
	@mkdir -p $(dir $@)
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -O2 -I. -o $@ tools/bpk.c kernel/bpk_core.c kernel/sha256.c kernel/exec_core.c

$(BUILD)/repo/hello.brx: $(BUILD)/user/hello.bin $(BPK_TOOL)
	@mkdir -p $(dir $@)
	$(BPK_TOOL) brx $(BUILD)/user/hello.bin $@

$(BUILD)/repo/hello.txt: packages/hello/hello.txt
	@mkdir -p $(dir $@)
	cp $< $@

$(BUILD)/repo/hello.bpk: $(BUILD)/repo/hello.brx $(BUILD)/repo/hello.txt $(BPK_TOOL)
	$(BPK_TOOL) pack hello 1.0 $@ hello=$(BUILD)/repo/hello.brx hello.txt=$(BUILD)/repo/hello.txt

$(BUILD)/repo/catalog.txt: $(BUILD)/repo/hello.bpk $(BPK_TOOL)
	$(BPK_TOOL) index $@ $(BUILD)/repo/hello.bpk

$(BUILD)/repo/hello.bpk.blob.o: $(BUILD)/repo/hello.bpk
	cd $(BUILD)/repo && $(OBJCOPY) -I binary -O elf64-x86-64 -B i386:x86-64 \
		--rename-section .data=.rodata,alloc,load,readonly,data,contents hello.bpk hello.bpk.blob.o

$(BUILD)/repo/catalog.txt.blob.o: $(BUILD)/repo/catalog.txt
	cd $(BUILD)/repo && $(OBJCOPY) -I binary -O elf64-x86-64 -B i386:x86-64 \
		--rename-section .data=.rodata,alloc,load,readonly,data,contents catalog.txt catalog.txt.blob.o

# --- Host unit tests (not part of the kernel image) --------------------------

$(BUILD)/unit: tests/unit/test_main.c common/memmap.c kernel/pmm.c kernel/paging.c kernel/sched_core.c kernel/syscall_core.c kernel/ipc_core.c kernel/pci_core.c kernel/virtio_core.c kernel/fs_core.c kernel/net_core.c kernel/exec_core.c kernel/sha256.c kernel/bpk_core.c kernel/gfx_core.c kernel/apps_core.c kernel/ai_core.c kernel/security_core.c kernel/install_core.c kernel/ps2_core.c kernel/shell_core.c kernel/gpt_core.c kernel/disk_core.c common/devpath_core.c common/memmap.h kernel/pmm.h kernel/paging.h kernel/sched_core.h kernel/syscall_core.h kernel/ipc_core.h kernel/pci_core.h kernel/virtio_core.h kernel/fs_core.h kernel/net_core.h kernel/exec_core.h kernel/sha256.h kernel/bpk_core.h kernel/gfx_core.h kernel/apps_core.h kernel/ai_core.h kernel/security_core.h kernel/install_core.h kernel/ps2_core.h kernel/shell_core.h kernel/gpt_core.h kernel/disk_core.h common/devpath_core.h
	@mkdir -p $(dir $@)
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -O1 -g -I. -o $@ \
		tests/unit/test_main.c common/memmap.c kernel/pmm.c kernel/paging.c kernel/sched_core.c kernel/syscall_core.c kernel/ipc_core.c kernel/pci_core.c kernel/virtio_core.c kernel/fs_core.c kernel/net_core.c kernel/exec_core.c kernel/sha256.c kernel/bpk_core.c kernel/gfx_core.c kernel/apps_core.c kernel/ai_core.c kernel/security_core.c kernel/install_core.c kernel/ps2_core.c kernel/shell_core.c kernel/gpt_core.c kernel/disk_core.c common/devpath_core.c

unit: $(BUILD)/unit
	./$(BUILD)/unit

# --- Test ----------------------------------------------------------------------

catalogue:
	python3 tools/catcheck.py
	python3 tests/catalogue/test_catcheck.py

# --- Test ----------------------------------------------------------------------

test: all unit catalogue
	sh tests/qemu/run.sh

clean:
	rm -rf $(BUILD)
