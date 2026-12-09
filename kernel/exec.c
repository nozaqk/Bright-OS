#include "exec.h"

#include "exec_core.h"
#include "fs.h"
#include "fs_core.h"
#include "user.h"

#define EXEC_ENOENT  2
#define EXEC_EIO     5
#define EXEC_E2BIG   7
#define EXEC_ENOEXEC 8
#define EXEC_EINVAL  22

/* Non-zero magic keeps this object in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    uint8_t buf[BRX_HEADER_BYTES + BRX_IMAGE_MAX];
} g_exec = { .magic = 0x4558454300000001ULL };

int user_exec(const char *name, const char *arg)
{
    struct brx_info info;
    int size;
    size_t alen = 0;

    if (!bfs_name_valid(name)) return -EXEC_EINVAL;
    size = bfs_file_size(name);
    if (size == BFS_E_NOTFOUND) return -EXEC_ENOENT;
    if (size < 0 || (uint64_t)size > sizeof(g_exec.buf)) return -EXEC_ENOEXEC;
    if (bfs_read_at(name, 0, g_exec.buf, (uint32_t)size) != size) return -EXEC_EIO;
    if (brx_parse(g_exec.buf, (size_t)size, &info) != 0) return -EXEC_ENOEXEC;

    if (arg != NULL) {
        while (arg[alen] != 0) {
            if (alen >= USER_ARG_MAX) return -EXEC_E2BIG;
            alen++;
        }
    }
    return (int)user_spawn_program(g_exec.buf + BRX_HEADER_BYTES, info.image_len, info.entry, arg);
}
