#ifndef BRIGHT_EXCEPTIONS_H
#define BRIGHT_EXCEPTIONS_H

#include <stdint.h>

#define BRIGHT_EXCEPTION_VECTORS 32

/*
 * Installs an IDT covering CPU exception vectors 0..31 in the 4 KiB frame at
 * frame_phys (identity-addressable, not used for anything else). All vectors
 * route to exception_dispatch(), which never returns.
 */
void bright_exceptions_install(uint64_t frame_phys);

#endif
