/*
 * Bright Boot 0.0.22 — UEFI application.
 *
 * Responsibilities (see docs/interfaces/boot-info-v3.md):
 *   1. Locate \BRIGHT\KERNEL.BIN on the EFI System Partition.
 *   2. Load it at BRIGHT_KERNEL_LOAD_ADDR (2 MiB physical).
 *   3. Allocate a separate kernel stack.
 *   4. Build a normalized physical memory map from the firmware map.
 *   5. Query the GOP framebuffer (if any), fill BrightBootInfo (layout 3),
 *      exit UEFI boot services, jump to the kernel.
 *
 * Integrity validation of the kernel image is NOT implemented (open decision).
 * Secure Boot is not supported.
 *
 * All buffers for the memory map are allocated before the final GetMemoryMap,
 * and nothing allocates between that call and ExitBootServices, so the map key
 * stays valid.
 */

#include <efi.h>
#include <efilib.h>

#include "../common/bootinfo.h"
#include "../common/devpath_core.h"
#include "../common/memmap.h"
#include "../common/serial.h"
#include "../common/version.h"

#define BRIGHT_KERNEL_PATH   L"\\BRIGHT\\KERNEL.BIN"
#define BRIGHT_MAX_KERNEL    (16ULL * 1024ULL * 1024ULL)
#define BRIGHT_STACK_PAGES   (BRIGHT_KERNEL_STACK_SIZE / BRIGHT_PAGE_SIZE)
/* Extra descriptors for allocations made after the size query. */
#define BRIGHT_MAP_SLACK     32

typedef void (__attribute__((sysv_abi)) *BrightKernelEntry)(BrightBootInfo *info);

typedef struct {
    UINTN desc_size;
    UINTN capacity;               /* max descriptors */
    EFI_MEMORY_DESCRIPTOR *map;   /* firmware map buffer, capacity * desc_size bytes */
    BrightMemRange *raw;          /* capacity entries */
    uint64_t *work;               /* 2*capacity+2 entries */
    BrightMemRange *out;          /* 2*capacity+2 entries: normalized map */
    UINTN out_capacity;
} MapBuffers;

static void zero_bytes(void *dst, UINTN count)
{
    volatile uint8_t *p = (volatile uint8_t *)dst;
    while (count--) {
        *p++ = 0;
    }
}

static UINTN align16(UINTN v)
{
    return (v + 15) & ~(UINTN)15;
}

/* Firmware memory type to Bright range type. Only conventional memory is allocatable. */
static uint32_t efi_to_bright_type(UINT32 t)
{
    switch (t) {
    case EfiConventionalMemory:
        return BRIGHT_MEM_USABLE;
    case EfiLoaderCode:
    case EfiLoaderData:
    case EfiBootServicesCode:   /* not reclaimed in 0.0.2: firmware may own paging data */
    case EfiBootServicesData:
        return BRIGHT_MEM_LOADER;
    case EfiACPIReclaimMemory:
        return BRIGHT_MEM_ACPI_RECLAIM;
    case EfiACPIMemoryNVS:
        return BRIGHT_MEM_ACPI_NVS;
    case EfiUnusableMemory:
        return BRIGHT_MEM_BAD;
    default:
        return BRIGHT_MEM_RESERVED;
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

/* Allocates every buffer the final map pass needs. Call before the last GetMemoryMap. */
static EFI_STATUS prepare_map_buffers(MapBuffers *b)
{
    UINTN size = 0;
    UINTN key = 0;
    UINTN desc = 0;
    UINT32 version = 0;
    UINTN cap;
    UINTN out_cap;
    UINTN total;
    VOID *pool = NULL;
    UINT8 *p;
    EFI_STATUS st;

    st = uefi_call_wrapper(BS->GetMemoryMap, 5, &size, NULL, &key, &desc, &version);
    if (st != EFI_BUFFER_TOO_SMALL) {
        return EFI_ERROR(st) ? st : EFI_LOAD_ERROR;
    }
    if (desc < sizeof(EFI_MEMORY_DESCRIPTOR) || size == 0) {
        return EFI_LOAD_ERROR;
    }

    cap = size / desc + BRIGHT_MAP_SLACK;
    out_cap = 2 * cap + 2;
    total = align16(cap * desc) + align16(cap * sizeof(BrightMemRange)) +
            align16(out_cap * sizeof(uint64_t)) + align16(out_cap * sizeof(BrightMemRange));

    st = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData, total, &pool);
    if (EFI_ERROR(st)) return st;

    p = (UINT8 *)pool;
    b->desc_size = desc;
    b->capacity = cap;
    b->map = (EFI_MEMORY_DESCRIPTOR *)p;
    p += align16(cap * desc);
    b->raw = (BrightMemRange *)p;
    p += align16(cap * sizeof(BrightMemRange));
    b->work = (uint64_t *)p;
    p += align16(out_cap * sizeof(uint64_t));
    b->out = (BrightMemRange *)p;
    b->out_capacity = out_cap;
    return EFI_SUCCESS;
}

static EFI_STATUS summarize_and_exit(EFI_HANDLE image, MapBuffers *b, BrightBootInfo *info)
{
    UINTN map_bytes;
    UINTN key;
    UINTN desc;
    UINT32 version;
    EFI_STATUS st;
    int attempt;

    for (attempt = 0; attempt < 4; attempt++) {
        UINTN count;
        UINTN i;
        UINT64 total = 0;
        size_t n_out;

        map_bytes = b->capacity * b->desc_size;
        st = uefi_call_wrapper(BS->GetMemoryMap, 5, &map_bytes, b->map, &key, &desc, &version);
        if (EFI_ERROR(st)) return st;
        if (desc != b->desc_size) return EFI_LOAD_ERROR;

        count = map_bytes / desc;
        if (count > b->capacity) return EFI_BUFFER_TOO_SMALL;

        for (i = 0; i < count; i++) {
            EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)b->map + i * desc);
            b->raw[i].base = d->PhysicalStart;
            b->raw[i].length = d->NumberOfPages * BRIGHT_PAGE_SIZE;
            b->raw[i].type = efi_to_bright_type(d->Type);
            b->raw[i].reserved = 0;
            total += b->raw[i].length;
        }

        n_out = bright_memmap_normalize(b->raw, count, b->work, b->out, b->out_capacity);
        if (n_out == (size_t)-1) return EFI_BUFFER_TOO_SMALL;
        if (bright_memmap_validate(b->out, n_out) != 0) return EFI_LOAD_ERROR;

        info->mem_total_bytes = total;
        info->mem_usable_bytes = bright_memmap_usable_bytes(b->out, n_out);
        info->mem_map_entries = count;
        info->ranges_addr = (uint64_t)(UINTN)b->out;
        info->ranges_count = (uint32_t)n_out;
        info->range_size = (uint32_t)sizeof(BrightMemRange);

        st = uefi_call_wrapper(BS->ExitBootServices, 2, image, key);
        if (!EFI_ERROR(st)) {
            return EFI_SUCCESS;
        }
        /* Map key was stale; loop and fetch the map again. */
    }

    return EFI_LOAD_ERROR;
}

/*
 * Reads the GOP framebuffer description. Only 32-bit pixel formats are reported;
 * anything else (bit masks, BLT-only) leaves the framebuffer fields zero.
 */
/*
 * Records the SATA port the image was loaded from (ADR 0022), read from the device path of the
 * image's device handle. Anything the firmware does not describe leaves the kind UNKNOWN.
 */
static void query_boot_device(EFI_HANDLE image, BrightBootInfo *info)
{
    EFI_LOADED_IMAGE *li = NULL;
    EFI_DEVICE_PATH *dp = NULL;
    EFI_DEVICE_PATH *node;
    struct bootdev bd;
    UINTN len = 0;
    EFI_STATUS st;

    info->boot_device_kind = BRIGHT_BOOTDEV_UNKNOWN;
    st = uefi_call_wrapper(BS->HandleProtocol, 3, image, &LoadedImageProtocol, (void **)&li);
    if (EFI_ERROR(st) || li == NULL) return;
    st = uefi_call_wrapper(BS->HandleProtocol, 3, li->DeviceHandle, &DevicePathProtocol, (void **)&dp);
    if (EFI_ERROR(st) || dp == NULL) return;

    node = dp;
    while (!IsDevicePathEnd(node)) {
        len += DevicePathNodeLength(node);
        node = NextDevicePathNode(node);
    }
    len += DevicePathNodeLength(node);   /* the end node itself */

    if (devpath_boot_device((const uint8_t *)dp, (size_t)len, &bd) != 0) return;
    info->boot_device_kind = bd.kind;
    info->boot_pci_dev = bd.pci_dev;
    info->boot_pci_fn = bd.pci_fn;
    info->boot_sata_port = bd.sata_port;
}

static void query_framebuffer(BrightBootInfo *info)
{
    EFI_GUID gop_guid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
    EFI_STATUS st;

    st = uefi_call_wrapper(BS->LocateProtocol, 3, &gop_guid, NULL, (void **)&gop);
    if (EFI_ERROR(st) || gop == NULL || gop->Mode == NULL || gop->Mode->Info == NULL) {
        bright_serial_puts("Bright Boot: no graphics framebuffer\n");
        return;
    }
    if (gop->Mode->FrameBufferBase == 0 || gop->Mode->FrameBufferSize == 0) {
        bright_serial_puts("Bright Boot: graphics framebuffer has no base\n");
        return;
    }

    switch (gop->Mode->Info->PixelFormat) {
    case PixelRedGreenBlueReserved8BitPerColor:
        info->fb_format = BRIGHT_FB_RGB32;
        break;
    case PixelBlueGreenRedReserved8BitPerColor:
        info->fb_format = BRIGHT_FB_BGR32;
        break;
    default:
        bright_serial_puts("Bright Boot: framebuffer pixel format not supported\n");
        return;
    }

    info->fb_base = (uint64_t)gop->Mode->FrameBufferBase;
    info->fb_size = (uint64_t)gop->Mode->FrameBufferSize;
    info->fb_width = gop->Mode->Info->HorizontalResolution;
    info->fb_height = gop->Mode->Info->VerticalResolution;
    info->fb_pitch = gop->Mode->Info->PixelsPerScanLine * 4u;
    bright_serial_puts("Bright Boot: framebuffer described\n");
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *systab)
{
    BrightBootInfo *info = NULL;
    MapBuffers buffers;
    EFI_PHYSICAL_ADDRESS stack_base = 0;
    UINT64 kernel_size = 0;
    EFI_STATUS st;

    InitializeLib(image, systab);
    bright_serial_init();

    Print(L"Bright Boot %d.%d.%d\r\n", BRIGHT_OS_VERSION_MAJOR,
          BRIGHT_OS_VERSION_MINOR, BRIGHT_OS_VERSION_PATCH);
    bright_serial_puts("Bright Boot 0.0.22: starting\n");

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

    st = prepare_map_buffers(&buffers);
    if (EFI_ERROR(st)) {
        Print(L"Bright Boot: memory map buffer allocation failed (status %x)\r\n", (UINTN)st);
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
    query_framebuffer(info);
    query_boot_device(image, info);

    bright_serial_puts("Bright Boot: exiting boot services\n");
    st = summarize_and_exit(image, &buffers, info);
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
