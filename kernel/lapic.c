#include "lapic.h"

#include "arch.h"
#include "kprint.h"

#define LAPIC_ID        0x020
#define LAPIC_EOI_REG   0x0B0
#define LAPIC_SVR       0x0F0
#define LAPIC_LVT_TIMER 0x320
#define LAPIC_TIMER_INIT 0x380
#define LAPIC_TIMER_CUR 0x390
#define LAPIC_TIMER_DIV 0x3E0

#define APIC_BASE_MSR   0x1B
#define APIC_BASE_ENABLE (1ULL << 11)
#define SVR_ENABLE      (1u << 8)
#define LVT_MASKED      (1u << 16)
#define LVT_PERIODIC    (1u << 17)

#define PIT_CH2_DATA    0x42
#define PIT_CMD         0x43
#define PIT_GATE        0x61
#define PIT_GATE_SPK    (1u << 1)
#define PIT_GATE_GATE2  (1u << 0)
#define PIT_GATE_OUT2   (1u << 5)
#define PIT_10MS_COUNT  11932u   /* 1193182 Hz * 10 ms */

static void outb(uint16_t port, uint8_t v)
{
    __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port));
}

static uint8_t inb(uint16_t port)
{
    uint8_t v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static void reg_write(uint64_t base, uint32_t off, uint32_t v)
{
    *(volatile uint32_t *)(uintptr_t)(base + off) = v;
}

static uint32_t reg_read(uint64_t base, uint32_t off)
{
    return *(volatile uint32_t *)(uintptr_t)(base + off);
}

void lapic_mask_legacy_pic(void)
{
    outb(0x21, 0xFF); /* master PIC data: all lines masked */
    outb(0xA1, 0xFF); /* slave PIC data: all lines masked */
}

uint64_t lapic_base_address(void)
{
    return read_msr(APIC_BASE_MSR) & 0xFFFFF000ULL;
}

void lapic_enable(uint64_t base)
{
    write_msr(APIC_BASE_MSR, read_msr(APIC_BASE_MSR) | APIC_BASE_ENABLE);
    reg_write(base, LAPIC_SVR, SVR_ENABLE | BRIGHT_SPURIOUS_VECTOR);
    (void)reg_read(base, LAPIC_ID);
}

void lapic_eoi(uint64_t base)
{
    reg_write(base, LAPIC_EOI_REG, 0);
}

uint32_t lapic_calibrate_10ms(uint64_t base)
{
    uint8_t gate;
    uint32_t spins = 0;
    uint32_t cur;

    /* PIT channel 2, mode 0 (interrupt on terminal count), lobyte/hibyte, binary. */
    gate = inb(PIT_GATE);
    outb(PIT_GATE, (uint8_t)((gate & ~PIT_GATE_SPK) & ~PIT_GATE_GATE2));
    outb(PIT_CMD, 0xB0);
    outb(PIT_CH2_DATA, (uint8_t)(PIT_10MS_COUNT & 0xFF));
    outb(PIT_CH2_DATA, (uint8_t)(PIT_10MS_COUNT >> 8));

    /* Timer divide by 16, masked one-shot, start from the maximum count. */
    reg_write(base, LAPIC_TIMER_DIV, 0x3);
    reg_write(base, LAPIC_LVT_TIMER, LVT_MASKED);
    reg_write(base, LAPIC_TIMER_INIT, 0xFFFFFFFFu);

    outb(PIT_GATE, (uint8_t)((inb(PIT_GATE) & ~PIT_GATE_SPK) | PIT_GATE_GATE2));

    /* OUT2 starts low after the count is loaded, then goes high at terminal count. */
    while (inb(PIT_GATE) & PIT_GATE_OUT2) {
        if (++spins > 100000000u) kpanic("lapic calibration: PIT did not start");
    }
    spins = 0;
    while (!(inb(PIT_GATE) & PIT_GATE_OUT2)) {
        if (++spins > 100000000u) kpanic("lapic calibration: PIT did not finish");
    }

    cur = reg_read(base, LAPIC_TIMER_CUR);
    return 0xFFFFFFFFu - cur;
}

void lapic_start_periodic(uint64_t base, uint32_t count)
{
    reg_write(base, LAPIC_TIMER_DIV, 0x3);
    reg_write(base, LAPIC_LVT_TIMER, LVT_PERIODIC | BRIGHT_TIMER_VECTOR);
    reg_write(base, LAPIC_TIMER_INIT, count);
}
