#ifndef BRIGHT_LAPIC_H
#define BRIGHT_LAPIC_H

#include <stdint.h>

#define BRIGHT_TIMER_VECTOR    32
#define BRIGHT_YIELD_VECTOR    33
#define BRIGHT_SPURIOUS_VECTOR 255

/* Masks both legacy 8259 PICs so only the local APIC delivers interrupts. */
void lapic_mask_legacy_pic(void);

/* Returns the LAPIC MMIO base from IA32_APIC_BASE (normally 0xFEE00000). */
uint64_t lapic_base_address(void);

/* Software-enables the LAPIC with the spurious vector. */
void lapic_enable(uint64_t base);

void lapic_eoi(uint64_t base);

/*
 * Measures the LAPIC timer against PIT channel 2 over 10 ms.
 * Returns the number of LAPIC timer counts in 10 ms at divide-by-16.
 */
uint32_t lapic_calibrate_10ms(uint64_t base);

/* Starts periodic timer interrupts on BRIGHT_TIMER_VECTOR, one per `count` timer counts. */
void lapic_start_periodic(uint64_t base, uint32_t count);

#endif
