/*
 * Bright Boot 0.0.1 — UEFI application (milestone 0.0.1 kernel bring-up proof).
 *
 * Responsibilities (see docs/interfaces/boot-info-v1.md):
 *   1. Locate \BRIGHT\KERNEL.BIN on the EFI System Partition.
 *   2. Load it at BRIGHT_KERNEL_LOAD_ADDR (2 MiB physical).
 *   3. Allocate a separate kernel stack.
 *   4. Fill a versioned BrightBootInfo structure with memory-map summary.
 *   5. Exit UEFI boot services and transfer control to the kernel.
 *
 * Integrity validation of the kernel image is NOT implemented in 0.0.1
 * (the spec's integrity policy is an open decision). Secure Boot is not supported.
 */

#include <efi.h>
#include <efilib.h>

#include "../common/bootinfo.h"
#include "../common/serial.h"
#include "../common/version.h"

#define BRIGHT_KERNEL_PATH   L"\\BRIGHT\\KERNEL.BIN"
#define BRIGHT_PAGE_SIZE     4096ULL
#define BRIGHT_MAX_KERNEL    (16ULL * 1024ULL * 1024ULL)
#define BRIGHT_STACK_PAGES   (BRIGHT_KERNEL_STACK_SIZE / BRIGHT_PAGE_SIZE)

typedef void (__attribute__((sysv_abi)) *BrightKernelEntry)(BrightBootInfo *info);

static void zero_bytes(void *dst, UINTN count)
{
    volatile uint8_t *p = (volatile uint8_t *)dst;
    while (count--) {
        *p++ = 0;
    }
}

static EFI_STATUS load_kernel(EFI_HANDLE image, UINT64 *size_out)
{
    EFI_LOADED_IMAGE *loaded = NULL;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
    EFI_FILE_HANDLE root = NULL;
    EFI_FILE_HANDLE file = NULL;
    EFI_PHYSICAL_ADDRESS addr = BRIGHT_KERNEL_LOAD_ADDR;
    UINT64 size = 0;
    UINTN read_size;
    UINTN pages;
    EFI_STATUS st;

    st = uefi_call_wrapper(BS->HandleProtocol, 3, image, &LoadedImageProtocol, (void **)&loaded);
    if (EFI_ERROR(st)) return st;

    st = uefi_call_wrapper(BS->HandleProtocol, 3, loaded->DeviceHandle,
                           &gEfiSimpleFileSystemProtocolGuid, (void **)&fs);
    if (EFI_ERROR(st)) return st;

    st = uefi_call_wrapper(fs->OpenVolume, 2, fs, &root);
    if (EFI_ERROR(st)) return st;

    st = uefi_call_wrapper(root->Open, 5, root, &file, BRIGHT_KERNEL_PATH, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(st)) return st;

    /* Seek to end to learn the size, then rewind. */
    st = uefi_call_wrapper(file->SetPosition, 2, file, (UINT64)-1);
    if (EFI_ERROR(st)) return st;
    st = uefi_call_wrapper(file->GetPosition, 2, file, &size);
    if (EFI_ERROR(st)) return st;
    st = uefi_call_wrapper(file->SetPosition, 2, file, 0);
    if (EFI_ERROR(st)) return st;

    if (size == 0 || size > BRIGHT_MAX_KERNEL) {
        return EFI_LOAD_ERROR;
    }

    pages = (UINTN)((size + BRIGHT_PAGE_SIZE - 1) / BRIGHT_PAGE_SIZE);
    st = uefi_call_wrapper(BS->AllocatePages, 4, AllocateAddress, EfiLoaderData, pages, &addr);
    if (EFI_ERROR(st)) return st;

    read_size = (UINTN)size;
    st = uefi_call_wrapper(file->Read, 3, file, &read_size, (void *)(UINTN)addr);
    if (EFI_ERROR(st)) return st;
    if ((UINT64)read_size != size) return EFI_LOAD_ERROR;

    uefi_call_wrapper(file->Close, 1, file);
    uefi_call_wrapper(root->Close, 1, root);

    *size_out = size;
    return EFI_SUCCESS;
}

static EFI_STATUS summarize_and_exit(EFI_HANDLE image, BrightBootInfo *info)
{
    UINTN map_size = 0;
    UINTN buf_size;
    UINTN map_key = 0;
    UINTN desc_size = 0;
    UINT32 desc_version = 0;
    EFI_MEMORY_DESCRIPTOR *map = NULL;
    EFI_STATUS st;
    int attempt;

    st = uefi_call_wrapper(BS->GetMemoryMap, 5, &map_size, NULL, &map_key, &desc_size, &desc_version);
    if (st != EFI_BUFFER_TOO_SMALL) {
        return EFI_ERROR(st) ? st : EFI_LOAD_ERROR;
    }

    /* Slack for descriptors added by the AllocatePool call itself. */
    buf_size = map_size + 8 * desc_size;
    st = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData, buf_size, (void **)&map);
    if (EFI_ERROR(st)) return st;

    for (attempt = 0; attempt < 4; attempt++) {
        UINTN count;
        UINTN i;
        UINT64 total = 0;
        UINT64 usable = 0;

        map_size = buf_size;
        st = uefi_call_wrapper(BS->GetMemoryMap, 5, &map_size, map, &map_key, &desc_size, &desc_version);
        if (EFI_ERROR(st)) return st;

        count = map_size / desc_size;
        for (i = 0; i < count; i++) {
            EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + i * desc_size);
            UINT64 bytes = d->NumberOfPages * BRIGHT_PAGE_SIZE;
            total += bytes;
            if (d->Type == EfiConventionalMemory ||
                d->Type == EfiBootServicesCode ||
                d->Type == EfiBootServicesData) {
                usable += bytes;
            }
        }

        info->mem_total_bytes = total;
        info->mem_usable_bytes = usable;
        info->mem_map_entries = count;

        st = uefi_call_wrapper(BS->ExitBootServices, 2, image, map_key);
        if (!EFI_ERROR(st)) {
            return EFI_SUCCESS;
        }
        /* Map key was stale; loop and fetch the map again. */
    }

    return EFI_LOAD_ERROR;
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *systab)
{
    BrightBootInfo *info = NULL;
    EFI_PHYSICAL_ADDRESS stack_base = 0;
    UINT64 kernel_size = 0;
    EFI_STATUS st;

    InitializeLib(image, systab);
    bright_serial_init();

    Print(L"Bright Boot %d.%d.%d\r\n", BRIGHT_OS_VERSION_MAJOR,
          BRIGHT_OS_VERSION_MINOR, BRIGHT_OS_VERSION_PATCH);
    bright_serial_puts("Bright Boot 0.0.1: starting\n");

    st = load_kernel(image, &kernel_size);
    if (EFI_ERROR(st)) {
        Print(L"Bright Boot: failed to load \\BRIGHT\\KERNEL.BIN (status %x)\r\n", (UINTN)st);
        bright_serial_puts("Bright Boot: kernel load failed\n");
        return st;
    }
    bright_serial_puts("Bright Boot: kernel loaded at 0x200000\n");

    st = uefi_call_wrapper(BS->AllocatePages, 4, AllocateAnyPages, EfiLoaderData,
                           BRIGHT_STACK_PAGES, &stack_base);
    if (EFI_ERROR(st)) {
        Print(L"Bright Boot: stack allocation failed (status %x)\r\n", (UINTN)st);
        return st;
    }

    st = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData, sizeof(BrightBootInfo),
                           (void **)&info);
    if (EFI_ERROR(st)) {
        Print(L"Bright Boot: boot info allocation failed (status %x)\r\n", (UINTN)st);
        return st;
    }

    zero_bytes(info, sizeof(BrightBootInfo));
    info->magic = BRIGHT_BOOTINFO_MAGIC;
    info->layout = BRIGHT_BOOTINFO_LAYOUT;
    info->size = (uint32_t)sizeof(BrightBootInfo);
    info->os_major = BRIGHT_OS_VERSION_MAJOR;
    info->os_minor = BRIGHT_OS_VERSION_MINOR;
    info->os_patch = BRIGHT_OS_VERSION_PATCH;
    info->kernel_load_addr = BRIGHT_KERNEL_LOAD_ADDR;
    info->kernel_size = kernel_size;
    info->stack_top = (uint64_t)stack_base + BRIGHT_KERNEL_STACK_SIZE;

    bright_serial_puts("Bright Boot: exiting boot services\n");
    st = summarize_and_exit(image, info);
    if (EFI_ERROR(st)) {
        /* Boot services are still active here, so Print is safe. */
        Print(L"Bright Boot: ExitBootServices failed (status %x)\r\n", (UINTN)st);
        return st;
    }

    /* Boot services are gone: no UEFI calls from here on. */
    ((BrightKernelEntry)(UINTN)BRIGHT_KERNEL_LOAD_ADDR)(info);

    for (;;) {
        __asm__ volatile("hlt");
    }
    return EFI_SUCCESS; /* not reached */
}
