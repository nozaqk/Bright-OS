#include "exceptions.h"

#include "arch.h"
#include "kprint.h"

/* Symbols from kernel.ld: the kernel text section bounds. */
extern char __image_start[];
extern char __text_end[];

extern const uint64_t exc_table[BRIGHT_EXCEPTION_VECTORS];

#define GATE_TYPE_INTERRUPT 0x8E  /* present, DPL 0, 64-bit interrupt gate */
#define PF_VECTOR           14
#define PF_ERR_PRESENT      (1ULL << 0)
#define PF_ERR_WRITE        (1ULL << 1)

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

/* Called from exc_common with the frame described in exceptions.S. Never returns. */
__attribute__((noreturn)) void exception_dispatch(uint64_t *frame)
{
    uint64_t vector = frame[0];
    uint64_t error = frame[1];
    uint64_t rip = frame[2];
    uint64_t cr2 = read_cr2();
    uintptr_t text_start = (uintptr_t)__image_start;
    uintptr_t text_end = (uintptr_t)__text_end;

    /* The paging fault test expects exactly one fault: a supervisor write to kernel text. */
    if (vector == PF_VECTOR && (error & PF_ERR_PRESENT) && (error & PF_ERR_WRITE) &&
        cr2 >= text_start && cr2 < text_end) {
        kputs("paging: write to kernel text faulted at ");
        kput_hex(cr2);
        kputs(" (error ");
        kput_hex(error);
        kputs(")\n");
        kputs("paging: fault test PASS\n");
        kputs("controlled halt: milestone 0.0.3 complete\n");
        halt_forever();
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

void bright_exceptions_install(uint64_t frame_phys)
{
    struct idt_gate *idt = (struct idt_gate *)(uintptr_t)frame_phys;
    struct idtr *idtr = (struct idtr *)(uintptr_t)(frame_phys + 512);
    uint16_t cs = read_cs();
    uint64_t handler;
    unsigned i;

    for (i = 0; i < BRIGHT_EXCEPTION_VECTORS; i++) {
        handler = exc_table[i];
        idt[i].offset_low = (uint16_t)(handler & 0xFFFF);
        idt[i].selector = cs;
        idt[i].ist = 0;
        idt[i].type_attr = GATE_TYPE_INTERRUPT;
        idt[i].offset_mid = (uint16_t)((handler >> 16) & 0xFFFF);
        idt[i].offset_high = (uint32_t)(handler >> 32);
        idt[i].reserved = 0;
    }
    idtr->limit = (uint16_t)(BRIGHT_EXCEPTION_VECTORS * sizeof(struct idt_gate) - 1);
    idtr->base = frame_phys;
    __asm__ volatile("lidt %0" : : "m"(*idtr));
}
