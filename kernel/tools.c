#include "tools.h"

#include "exec_core.h"
#include "fs.h"
#include "fs_core.h"
#include "kprint.h"

/* Images embedded from the user programs in user/ (see the Makefile). */
extern const uint8_t _binary_echo_bin_start[];
extern const uint8_t _binary_echo_bin_end[];
extern const uint8_t _binary_ls_bin_start[];
extern const uint8_t _binary_ls_bin_end[];
extern const uint8_t _binary_cat_bin_start[];
extern const uint8_t _binary_cat_bin_end[];

struct tool {
    const char *name;
    const uint8_t *start;
    const uint8_t *end;
};

static const struct tool g_tools[] = {
    { "echo", _binary_echo_bin_start, _binary_echo_bin_end },
    { "ls",   _binary_ls_bin_start,   _binary_ls_bin_end },
    { "cat",  _binary_cat_bin_start,  _binary_cat_bin_end },
};

#define TOOL_COUNT (sizeof(g_tools) / sizeof(g_tools[0]))

/* Non-zero magic keeps this object in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    uint8_t buf[BRX_HEADER_BYTES + BRX_IMAGE_MAX];
} g_tool_buf = { .magic = 0x544F4F4C00000001ULL };

void tools_install(void)
{
    size_t i;
    size_t installed = 0;

    for (i = 0; i < TOOL_COUNT; i++) {
        const struct tool *t = &g_tools[i];
        size_t image_len = (size_t)(t->end - t->start);
        size_t total = brx_build(g_tool_buf.buf, sizeof(g_tool_buf.buf), t->start, image_len, 0);

        if (total == 0) {
            kpanic("tools: image does not fit the executable format");
        }
        if (bfs_write_file(t->name, g_tool_buf.buf, (uint32_t)total) != BFS_OK) {
            kpanic("tools: install failed");
        }
        installed++;
    }
    kputs("tools: installed ");
    kput_dec(installed);
    kputs(" BRX1 images\n");
}
