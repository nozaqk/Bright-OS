#include "exceptions.h"

#include "arch.h"
#include "kprint.h"
#include "sched.h"
#include "user.h"

extern const uint64_t exc_table[BRIGHT_EXCEPTION_VECTORS];
extern const uint64_t irq_table[BRIGHT_IDT_VECTORS - BRIGHT_EXCEPTION_VECTORS];

#define GATE_TYPE_INTERRUPT      0x8E  /* present, DPL 0, 64-bit interrupt gate */
#define GATE_TYPE_USER_INTERRUPT 0xEE  /* present, DPL 3: callable from ring 3 */
#define PF_VECTOR                14
#define PF_ERR_PRESENT           (1ULL << 0)
#define PF_ERR_WRITE             (1ULL << 1)
#define RPL_MASK                 3ULL

/* Saved-frame indices (exceptions.S): 15 registers, then vector, error, rip, cs. */
#define FRAME_VECTOR 15
#define FRAME_ERROR  16
#define FRAME_RIP    17
#define FRAME_CS     18

struct idt_gate {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t reserved;
} __attribute__((packed));

struct idtr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

_Static_assert(sizeof(struct idt_gate) == 16, "IDT gate must be 16 bytes");
_Static_assert(BRIGHT_IDT_VECTORS * sizeof(struct idt_gate) == 4096, "IDT must fill one frame");

/*
 * Called from exc_common with the saved frame. Returns the frame to resume when a
 * ring-3 process faulted (that process is ended and another thread runs). Kernel
 * faults never return: the guard-page test halts, anything else panics.
 */
uint64_t *exception_dispatch(uint64_t *frame)
{
    uint64_t vector = frame[FRAME_VECTOR];
    uint64_t error = frame[FRAME_ERROR];
    uint64_t rip = frame[FRAME_RIP];
    uint64_t cs = frame[FRAME_CS];
    uint64_t cr2 = read_cr2();
    int from_user = (cs & RPL_MASK) == RPL_MASK;

    /* The guard-page test (ADR 0004): a supervisor write to a not-present guard page. */
    if (!from_user && vector == PF_VECTOR && !(error & PF_ERR_PRESENT) &&
        (error & PF_ERR_WRITE) && g_kstate.guard_lo != 0 &&
        cr2 >= g_kstate.guard_lo && cr2 < g_kstate.guard_hi) {
        kputs("paging: write to guard page faulted at ");
        kput_hex(cr2);
        kputs(" (error ");
        kput_hex(error);
        kputs(")\n");
        kputs("paging: guard page fault PASS\n");
        kputs("controlled halt: milestone 0.0.17 complete\n");
        halt_forever();
    }

    if (from_user) {
        kputs("process: killed by vector ");
        kput_dec(vector);
        kputs(" at rip ");
        kput_hex(rip);
        kputs(", cr2 ");
        kput_hex(cr2);
        kputs(", error ");
        kput_hex(error);
        kputs("\n");
        return user_end_current(frame, 128 + vector); /* status as a shell would report it */
    }

    kputs("exception: vector ");
    kput_dec(vector);
    kputs(" rip ");
    kput_hex(rip);
    kputs(" error ");
    kput_hex(error);
    kputs(" cr2 ");
    kput_hex(cr2);
    kputs("\n");
    kpanic("unexpected exception");
}

void bright_exceptions_install(uint64_t idt_phys, uint64_t idtr_phys)
{
    struct idt_gate *idt = (struct idt_gate *)(uintptr_t)idt_phys;
    struct idtr *idtr = (struct idtr *)(uintptr_t)idtr_phys;
    uint16_t cs = read_cs();
    uint64_t handler;
    unsigned i;

    for (i = 0; i < BRIGHT_IDT_VECTORS; i++) {
        handler = (i < BRIGHT_EXCEPTION_VECTORS) ? exc_table[i]
                                                 : irq_table[i - BRIGHT_EXCEPTION_VECTORS];
        idt[i].offset_low = (uint16_t)(handler & 0xFFFF);
        idt[i].selector = cs;
        idt[i].ist = 0;
        idt[i].type_attr = GATE_TYPE_INTERRUPT;
        idt[i].offset_mid = (uint16_t)((handler >> 16) & 0xFFFF);
        idt[i].offset_high = (uint32_t)(handler >> 32);
        idt[i].reserved = 0;
    }
    idt[BRIGHT_SYSCALL_VECTOR].type_attr = GATE_TYPE_USER_INTERRUPT;

    idtr->limit = (uint16_t)(BRIGHT_IDT_VECTORS * sizeof(struct idt_gate) - 1);
    idtr->base = idt_phys;
    __asm__ volatile("lidt %0" : : "m"(*idtr));
}
