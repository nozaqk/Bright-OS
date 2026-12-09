#ifndef BRIGHT_GDT_H
#define BRIGHT_GDT_H

#include <stdint.h>

#define BRIGHT_GDT_CODE64      0x08  /* kernel 64-bit code */
#define BRIGHT_GDT_DATA        0x10  /* kernel data */
#define BRIGHT_GDT_USER_CODE   0x1B  /* user 64-bit code, RPL 3 */
#define BRIGHT_GDT_USER_DATA   0x23  /* user data, RPL 3 */
#define BRIGHT_GDT_TSS         0x28  /* 64-bit TSS (two GDT slots) */

/* Loads the GDT and TSS, reloads the segments. Call before interrupts are enabled. */
void bright_gdt_install(void);

/* Sets the stack the CPU switches to when a ring-3 interrupt enters the kernel (TSS rsp0). */
void bright_gdt_set_kernel_stack(uint64_t top);

#endif
