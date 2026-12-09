#ifndef BRIGHT_SYSCALL_H
#define BRIGHT_SYSCALL_H

/* System-call entry for int 0x80 (ADR 0005, docs/interfaces/syscall-v1.md). */

#include <stdint.h>

#define SYS_WRITE 1
#define SYS_EXIT  2
#define SYS_SEND  3   /* ADR 0006 */
#define SYS_RECV  4   /* ADR 0006 */

#define SYS_ERR_FAULT 14   /* EFAULT */
#define SYS_ERR_NOSYS 38   /* ENOSYS */

/* Handles a call from ring 3. Returns the frame of the thread to resume. */
uint64_t *syscall_dispatch(uint64_t *frame);

#endif
