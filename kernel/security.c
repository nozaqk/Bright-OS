/*
 * Kernel side of the security platform (ADR 0016).
 */

#include "security.h"
#include "apps_core.h"
#include "fs.h"
#include "fs_core.h"
#include "kprint.h"

#define AUDIT_FILE  "audit"
#define AUDIT_KEEP  512u
#define AUDIT_BUF   (AUDIT_KEEP + 160u)

void security_default_policy(struct sec_policy *p)
{
    sec_policy_init(p);
    (void)sec_policy_add(p, "terminal", SEC_OP_FS_READ | SEC_OP_FS_WRITE | SEC_OP_AI_QUERY);
    (void)sec_policy_add(p, "files", SEC_OP_FS_READ);
    (void)sec_policy_add(p, "settings", SEC_OP_FS_READ | SEC_OP_FS_WRITE);
    (void)sec_policy_add(p, "monitor", 0);
    (void)sec_policy_add(p, "installer", SEC_OP_PKG_INSTALL | SEC_OP_PKG_UNSIGNED | SEC_OP_DISK_WRITE);
    (void)sec_policy_add(p, "shell", SEC_OP_FS_READ | SEC_OP_FS_WRITE | SEC_OP_AI_QUERY);
}

static size_t put(char *dst, size_t cap, size_t at, const char *s)
{
    while (*s != '\0' && at + 1 < cap) {
        dst[at++] = *s++;
    }
    dst[at] = '\0';
    return at;
}

int sec_audit_record(const char *app, const char *op, const char *verdict, const char *detail)
{
    uint8_t data[AUDIT_BUF];
    char line[128];
    size_t ll;
    int n;
    size_t total;
    size_t start;

    {
        size_t at = 0;
        at = put(line, sizeof line, at, app);
        at = put(line, sizeof line, at, " ");
        at = put(line, sizeof line, at, op);
        at = put(line, sizeof line, at, " ");
        at = put(line, sizeof line, at, verdict);
        at = put(line, sizeof line, at, " ");
        at = put(line, sizeof line, at, detail != NULL ? detail : "-");
        at = put(line, sizeof line, at, "\n");
        ll = at;
    }

    kputs("audit: ");
    kputs(line);

    n = bfs_read_file(AUDIT_FILE, data, AUDIT_KEEP);
    if (n < 0) {
        n = 0;
    }
    {
        size_t i;
        for (i = 0; i < ll; i++) {
            data[(size_t)n + i] = (uint8_t)line[i];
        }
    }
    total = (size_t)n + ll;
    start = 0;
    if (total > AUDIT_KEEP) {
        start = total - AUDIT_KEEP;
        while (start < total && data[start - 1] != '\n') {
            start++;
        }
    }
    return bfs_write_file(AUDIT_FILE, data + start, (uint32_t)(total - start)) == BFS_OK ? 0 : -1;
}

uint32_t sec_audit_count(void)
{
    uint8_t data[AUDIT_KEEP];
    int n = bfs_read_file(AUDIT_FILE, data, sizeof data);
    uint32_t lines = 0;
    int i;

    for (i = 0; i < n; i++) {
        if (data[i] == '\n') {
            lines++;
        }
    }
    return lines;
}
