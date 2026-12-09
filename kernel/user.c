#include "user.h"

#include "gdt.h"
#include "kprint.h"
#include "paging.h"
#include "pmm.h"
#include "sched.h"

/*
 * User address layout (ADR 0005): slot i occupies 64 KiB at USER_VA_BASE + i * 64 KiB.
 * The first page is code (user, read and execute). The second page is the stack
 * (user, read and write, no execute). The stack top is the end of that page.
 */
#define USER_VA_BASE    0x0000400000000000ULL
#define USER_SLOT_BYTES 0x10000ULL
#define USER_PAGE       4096ULL
#define USER_MAX        4
#define USER_MAGIC      0x5553455250524F43ULL

struct uproc {
    size_t thread;
    uint64_t code_va;
    uint64_t stack_top;
};

struct ustate {
    uint64_t magic;
    size_t count;
    struct uproc procs[USER_MAX];
};

/* Non-zero magic keeps this in .data (the kernel must not use .bss). */
static struct ustate g_user = { .magic = USER_MAGIC };

/*
 * Test programs. Code is position-independent: the message sits right after the
 * code, and lea reaches it with a rip-relative displacement of 33 - 7 = 26.
 */
const uint8_t user_prog_hello[] = {
    0x48, 0x8d, 0x3d, 0x1a, 0x00, 0x00, 0x00,   /* lea rdi, [rip+26]  (message) */
    0xbe, 0x18, 0x00, 0x00, 0x00,               /* mov esi, 24        (length) */
    0xb8, 0x01, 0x00, 0x00, 0x00,               /* mov eax, SYS_WRITE */
    0xcd, 0x80,                                 /* int 0x80 */
    0xbf, 0x00, 0x00, 0x00, 0x00,               /* mov edi, 0         (status) */
    0xb8, 0x02, 0x00, 0x00, 0x00,               /* mov eax, SYS_EXIT */
    0xcd, 0x80,                                 /* int 0x80 */
    0xeb, 0xfe,                                 /* jmp $ (not reached) */
    'u', 's', 'e', 'r', ':', ' ', 'h', 'e', 'l', 'l', 'o', ' ',
    'f', 'r', 'o', 'm', ' ', 'r', 'i', 'n', 'g', ' ', '3', '\n'
};
const size_t user_prog_hello_len = sizeof(user_prog_hello);

/* Writes to kernel text (0x200000). Must fault: the page is supervisor-only. */
const uint8_t user_prog_fault[] = {
    0xb8, 0x00, 0x00, 0x20, 0x00,   /* mov eax, 0x200000 */
    0xc6, 0x00, 0x00,               /* mov byte [rax], 0 */
    0xeb, 0xfe                      /* jmp $ */
};
const size_t user_prog_fault_len = sizeof(user_prog_fault);

size_t user_spawn(const uint8_t *code, size_t len)
{
    uint64_t code_pa;
    uint64_t stack_pa;
    uint64_t va;
    uint8_t *page;
    size_t i;
    size_t thread;
    struct uproc *p;

    if (g_user.count >= USER_MAX || len == 0 || len > USER_PAGE) {
        kpanic("user: cannot create process");
    }
    if (bright_pmm_alloc_frame(g_kstate.pmm, &code_pa) != BRIGHT_PMM_OK ||
        bright_pmm_alloc_frame(g_kstate.pmm, &stack_pa) != BRIGHT_PMM_OK) {
        kpanic("user: no frames for process");
    }

    /* Frames are reached through the kernel's identity map before the user mapping exists. */
    page = (uint8_t *)(uintptr_t)code_pa;
    for (i = 0; i < USER_PAGE; i++) {
        page[i] = (i < len) ? code[i] : 0;
    }

    va = USER_VA_BASE + (uint64_t)g_user.count * USER_SLOT_BYTES;
    if (bright_paging_map(g_kstate.pt, va, code_pa, USER_PAGE, BRIGHT_PTE_USER) != BRIGHT_PAGING_OK ||
        bright_paging_map(g_kstate.pt, va + USER_PAGE, stack_pa, USER_PAGE,
                          BRIGHT_PTE_USER | BRIGHT_PTE_WRITE | BRIGHT_PTE_NX) != BRIGHT_PAGING_OK) {
        kpanic("user: page mapping failed");
    }

    thread = sched_spawn_user(va, va + 2 * USER_PAGE);
    p = &g_user.procs[g_user.count++];
    p->thread = thread;
    p->code_va = va;
    p->stack_top = va + 2 * USER_PAGE;
    return thread;
}

int user_current_window(uint64_t *code_lo)
{
    size_t cur = sched_current();
    size_t i;

    for (i = 0; i < g_user.count; i++) {
        if (g_user.procs[i].thread == cur) {
            *code_lo = g_user.procs[i].code_va;
            return 1;
        }
    }
    return 0;
}
