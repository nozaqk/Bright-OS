#include "user.h"

#include "kprint.h"
#include "paging.h"
#include "pmm.h"
#include "sched.h"
#include "service.h"

/*
 * User address layout (ADR 0005): slot i occupies 64 KiB at USER_VA_BASE + i * 64 KiB.
 * The first page is code (user, read and execute). The second page is the stack
 * (user, read and write, no execute). The stack top is the end of that page.
 */
#define USER_VA_BASE    0x0000400000000000ULL
#define USER_SLOT_BYTES 0x10000ULL
#define USER_PAGE       4096ULL
#define USER_MAX        32
#define USER_MAGIC      0x5553455250524F43ULL

struct uproc {
    size_t thread;
    uint64_t code_va;
    int service;
    int handles[USER_HANDLES];
};

struct ustate {
    uint64_t magic;
    size_t count;
    struct uproc procs[USER_MAX];
};

/* Non-zero magic keeps this in .data (the kernel must not use .bss). */
static struct ustate g_user = { .magic = USER_MAGIC };

static const int no_handles[USER_HANDLES] = { -1, -1 };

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

#define USER_ARG_SLOT   256u  /* argument string at the top of the stack page */
#define USER_ARG_PTR    8u    /* pointer to it, just below */
#define USER_STACK_TOP_RESERVE (USER_ARG_SLOT + USER_ARG_PTR)

/* Shared by every spawn path. The argument string and its pointer sit at the top of the stack page. */
static size_t spawn(const uint8_t *code, size_t len, uint64_t entry, const int handles[USER_HANDLES],
                    int service, const char *arg)
{
    uint64_t code_pa;
    uint64_t stack_pa;
    uint64_t va;
    uint64_t arg_va;
    uint8_t *page;
    uint8_t *stk;
    size_t i;
    size_t alen = 0;
    size_t thread;
    struct uproc *p;

    if (g_user.count >= USER_MAX || len == 0 || len > USER_PAGE || entry >= len) {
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

    stk = (uint8_t *)(uintptr_t)stack_pa;
    if (arg != NULL) {
        while (alen < USER_ARG_MAX && arg[alen] != 0) {
            alen++;
        }
    }
    for (i = 0; i < USER_ARG_SLOT; i++) {
        stk[USER_PAGE - USER_ARG_SLOT + i] = (i < alen) ? (uint8_t)arg[i] : 0;
    }
    arg_va = va + 2 * USER_PAGE - USER_ARG_SLOT;
    for (i = 0; i < 8; i++) {
        stk[USER_PAGE - USER_STACK_TOP_RESERVE + i] = (uint8_t)(arg_va >> (8 * i));
    }

    thread = sched_spawn_user(va + entry, va + 2 * USER_PAGE - USER_STACK_TOP_RESERVE);
    p = &g_user.procs[g_user.count++];
    p->thread = thread;
    p->code_va = va;
    p->service = service;
    for (i = 0; i < USER_HANDLES; i++) {
        p->handles[i] = handles[i];
    }
    return thread;
}

size_t user_spawn_ex(const uint8_t *code, size_t len, const int handles[USER_HANDLES], int service)
{
    return spawn(code, len, 0, handles, service, NULL);
}

size_t user_spawn_program(const uint8_t *image, size_t len, uint32_t entry, const char *arg)
{
    return spawn(image, len, entry, no_handles, -1, arg);
}

size_t user_spawn(const uint8_t *code, size_t len)
{
    return user_spawn_ex(code, len, no_handles, -1);
}

/* Index of the current thread's process, or -1 if it is not a user process. */
static int current_proc(void)
{
    size_t cur = sched_current();
    size_t i;

    for (i = 0; i < g_user.count; i++) {
        if (g_user.procs[i].thread == cur) {
            return (int)i;
        }
    }
    return -1;
}

int user_current_window(uint64_t *lo, uint64_t *hi)
{
    int idx = current_proc();

    if (idx < 0) {
        return 0;
    }
    *lo = g_user.procs[idx].code_va;
    *hi = g_user.procs[idx].code_va + 2 * USER_PAGE; /* code and stack pages */
    return 1;
}

int user_current_handle(uint64_t handle, size_t *endpoint)
{
    int idx = current_proc();
    int ep;

    if (idx < 0 || handle >= USER_HANDLES) {
        return 0;
    }
    ep = g_user.procs[idx].handles[handle];
    if (ep < 0) {
        return 0;
    }
    *endpoint = (size_t)ep;
    return 1;
}

uint64_t *user_end_current(uint64_t *frame, uint64_t status)
{
    int idx = current_proc();

    if (idx >= 0 && g_user.procs[idx].service >= 0) {
        service_on_exit(g_user.procs[idx].service, status); /* may restart the service */
    }
    return sched_exit_current(frame);
}
