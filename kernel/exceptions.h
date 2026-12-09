#ifndef BRIGHT_EXCEPTIONS_H
#define BRIGHT_EXCEPTIONS_H

#include <stdint.h>

#define BRIGHT_EXCEPTION_VECTORS 32   /* CPU exceptions: vectors 0..31 */
#define BRIGHT_IDT_VECTORS       256  /* exceptions plus external and software vectors */

/*
 * Installs an IDT covering vectors 0..255. The 256 gates (4 KiB) fill the frame
 * at idt_phys; the IDTR lives in the separate frame at idtr_phys. Both must be
 * identity-addressable frames used for nothing else. Exceptions go to
 * exception_dispatch(), vectors 32..255 to irq_dispatch() (sched.c / irq.c).
 */
void bright_exceptions_install(uint64_t idt_phys, uint64_t idtr_phys);

#endif
