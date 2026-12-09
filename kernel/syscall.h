#ifndef BRIGHT_SYSCALL_H
#define BRIGHT_SYSCALL_H

/* System-call entry for int 0x80 (ADR 0005, docs/interfaces/syscall-v1.md). */

#include <stdint.h>

#define SYS_WRITE 1
#define SYS_EXIT  2
#define SYS_SEND  3   /* ADR 0006 */
#define SYS_RECV  4   /* ADR 0006 */
#define SYS_FS_LIST 5 /* ADR 0010: index, buffer, capacity -> line length, 0 at end */
#define SYS_FS_READ 6 /* ADR 0010: name, offset, buffer, length -> bytes read, 0 at end */

#define SYS_ERR_FAULT 14   /* EFAULT */
#define SYS_ERR_NOSYS 38   /* ENOSYS */
#define SYS_ERR_NOENT 2    /* ENOENT */
#define SYS_ERR_IO 5       /* EIO */
#define SYS_ERR_INVAL 22   /* EINVAL */

/* Handles a call from ring 3. Returns the frame of the thread to resume. */
uint64_t *syscall_dispatch(uint64_t *frame);

#endif
