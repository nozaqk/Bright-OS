/*
 * Interactive shell (ADR 0018).
 */

#include "shell.h"

#include "ai_core.h"
#include "apps.h"
#include "apps_core.h"
#include "exec.h"
#include "install_disk.h"
#include "fs.h"
#include "fs_core.h"
#include "kprint.h"
#include "ps2.h"
#include "ps2_core.h"
#include "sched.h"
#include "security.h"
#include "shell_core.h"

#define SHELL_SUBJECT "shell"
#define FILE_CAP      1024u

enum shell_result {
    SHELL_CONTINUE = 0,
    SHELL_EXIT = 1
};

static int streq(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void echo_char(char c)
{
    char s[2];

    s[0] = c;
    s[1] = '\0';
    kputs(s);
}

static void cmd_ls(const struct sec_policy *pol)
{
    uint32_t idx;

    if (!sec_allowed(pol, SHELL_SUBJECT, SEC_OP_FS_READ)) {
        kputs("ls: denied (fs-read)\n");
        return;
    }
    for (idx = 0; ; idx++) {
        char name[17];
        uint32_t size = 0;

        if (bfs_list_entry(idx, name, &size) != 1) {
            break;
        }
        name[16] = '\0';
        kputs("  ");
        kputs(name);
        kputs(" ");
        kput_dec(size);
        kputs("\n");
    }
}

static void cmd_cat(const struct sec_policy *pol, const char *name)
{
    uint8_t buf[FILE_CAP];
    char text[FILE_CAP + 1];
    int n;
    int i;

    if (!sec_allowed(pol, SHELL_SUBJECT, SEC_OP_FS_READ)) {
        kputs("cat: denied (fs-read)\n");
        return;
    }
    n = bfs_read_file(name, buf, FILE_CAP);
    if (n < 0) {
        kputs("cat: ");
        kputs(name);
        kputs(": not readable\n");
        return;
    }
    for (i = 0; i < n; i++) {
        text[i] = (char)buf[i];
    }
    text[n] = '\0';
    kputs(text);
    kputs("\n");
}

static void cmd_get(const struct sec_policy *pol, const struct app_settings *s, const char *key)
{
    const char *v;

    if (!sec_allowed(pol, SHELL_SUBJECT, SEC_OP_FS_READ)) {
        kputs("get: denied (fs-read)\n");
        return;
    }
    v = settings_get(s, key);
    kputs(key);
    if (v != NULL) {
        kputs(" = ");
        kputs(v);
    } else {
        kputs(": not set");
    }
    kputs("\n");
}

static void cmd_set(const struct sec_policy *pol, struct app_settings *s, const char *arg)
{
    char key[SETTINGS_KEY_MAX + 2];
    char val[SETTINGS_VAL_MAX + 2];

    if (!sec_allowed(pol, SHELL_SUBJECT, SEC_OP_FS_WRITE)) {
        (void)sec_audit_record(SHELL_SUBJECT, "fs-write", "deny-permission", "settings");
        kputs("set: denied (fs-write)\n");
        return;
    }
    if (term_split(arg, key, sizeof key, val, sizeof val) != 0 ||
        settings_set(s, key, val) != 0 || apps_save_settings(s) != 0) {
        kputs("set failed\n");
        return;
    }
    (void)sec_audit_record(SHELL_SUBJECT, "fs-write", "allow", "settings");
    kputs("saved ");
    kputs(key);
    kputs("=");
    kputs(val);
    kputs("\n");
}

static void cmd_mem(const BrightPmm *pmm)
{
    struct app_facts f;

    apps_collect_facts(&f, pmm);
    kputs("memory: ");
    kput_dec(f.mem_free_mib);
    kputs(" MiB free of ");
    kput_dec(f.mem_total_mib);
    kputs(" MiB\n");
}

static void cmd_ask(const struct sec_policy *pol, const char *text)
{
    struct ai_provider prov[AI_MAX_PROVIDERS];
    char reply[256];
    size_t n = ai_default_providers(prov, AI_MAX_PROVIDERS);
    uint32_t granted = 0;
    size_t idx = 0;
    enum ai_verdict v;

    (void)text;
    if (sec_allowed(pol, SHELL_SUBJECT, SEC_OP_AI_QUERY)) granted |= AI_PERM_QUERY;
    if (sec_allowed(pol, SHELL_SUBJECT, SEC_OP_AI_CLOUD)) granted |= AI_PERM_CLOUD;
    v = ai_route(prov, n, granted, AI_CAP_TEXT, 0, &idx);
    (void)sec_audit_record(SHELL_SUBJECT, "ai-query", ai_verdict_name(v),
                           v == AI_ALLOW ? prov[idx].name : "-");
    if (v == AI_ALLOW && ai_respond(&prov[idx], reply, sizeof reply) > 0) {
        kputs("ai: ");
        kputs(reply);
        kputs("\n");
    } else {
        kputs("ai: denied (");
        kputs(ai_verdict_name(v));
        kputs(")\n");
    }
}

static void cmd_audit(void)
{
    uint8_t buf[FILE_CAP];
    char text[FILE_CAP + 1];
    int n;
    int i;

    kput_dec(sec_audit_count());
    kputs(" audit entries\n");
    n = bfs_read_file("audit", buf, FILE_CAP);
    if (n <= 0) {
        return;
    }
    for (i = 0; i < n; i++) {
        text[i] = (char)buf[i];
    }
    text[n] = '\0';
    kputs(text);
}

static void cmd_run(const char *arg)
{
    char tool[17];
    char targ[SHELL_LINE_MAX + 1];
    const char *a;
    int t;
    uint64_t spins;

    if (term_split(arg, tool, sizeof tool, targ, sizeof targ) != 0) {
        kputs("usage: run TOOL [ARG]\n");
        return;
    }
    a = targ[0] != '\0' ? targ : NULL;
    t = user_exec(tool, a);
    if (t == -2) {
        kputs("exec: ");
        kputs(tool);
        kputs(": not found\n");
        return;
    }
    if (t < 0) {
        kputs("exec: ");
        kputs(tool);
        kputs(": failed\n");
        return;
    }
    for (spins = 0; sched_thread_state((size_t)t) != SCHED_STATE_EXITED; spins++) {
        if (spins > 100000000ULL) {
            kpanic("shell: tool did not exit");
        }
        sched_yield();
    }
}

static void cmd_install(const struct sec_policy *pol, const char *arg)
{
    if (!sec_allowed(pol, "installer", SEC_OP_DISK_WRITE)) {
        (void)sec_audit_record("installer", "disk-write", "deny-permission", "disk");
        kputs("install: denied (disk-write)\n");
        return;
    }
    (void)installdisk_run(arg);
}

static enum shell_result dispatch(const struct sec_policy *pol, struct app_settings *s,
                                  const BrightPmm *pmm, const char *input)
{
    char cmd[17];
    char arg[SHELL_LINE_MAX + 1];

    if (term_split(input, cmd, sizeof cmd, arg, sizeof arg) != 0) {
        return SHELL_CONTINUE;
    }
    if (streq(cmd, "exit")) {
        return SHELL_EXIT;
    } else if (streq(cmd, "help")) {
        kputs("commands: help echo ls cat get set mem uptime ask audit run disks install exit\n");
    } else if (streq(cmd, "echo")) {
        kputs(arg);
        kputs("\n");
    } else if (streq(cmd, "ls")) {
        cmd_ls(pol);
    } else if (streq(cmd, "cat")) {
        cmd_cat(pol, arg);
    } else if (streq(cmd, "get")) {
        cmd_get(pol, s, arg);
    } else if (streq(cmd, "set")) {
        cmd_set(pol, s, arg);
    } else if (streq(cmd, "mem")) {
        cmd_mem(pmm);
    } else if (streq(cmd, "uptime")) {
        kputs("uptime: ");
        kput_dec(sched_ticks() / 1000u);
        kputs(" s\n");
    } else if (streq(cmd, "ask")) {
        cmd_ask(pol, arg);
    } else if (streq(cmd, "audit")) {
        cmd_audit();
    } else if (streq(cmd, "run")) {
        cmd_run(arg);
    } else if (streq(cmd, "disks")) {
        (void)installdisk_list();
    } else if (streq(cmd, "install")) {
        cmd_install(pol, arg);
    } else {
        kputs("unknown command: ");
        kputs(cmd);
        kputs("\n");
    }
    return SHELL_CONTINUE;
}

void shell_run(const struct sec_policy *pol, const BrightPmm *pmm)
{
    struct ps2_state st;
    struct shell_line line;
    struct app_settings settings;
    char c;
    int done;

    if (ps2_init() != 0) {
        kputs("shell: no keyboard answered, shell not started\n");
        return;
    }
    ps2_state_init(&st);
    apps_load_settings(&settings);
    kputs("shell: ready\n");

    for (;;) {
        shell_line_init(&line);
        kputs("shell> ");
        done = 0;
        while (!done) {
            int changed;

            if (ps2_poll(&st, &c) == 0) {
                sched_sleep(1);
                continue;
            }
            changed = shell_line_key(&line, c, &done);
            if (done) {
                kputs("\n");
            } else if (changed) {
                if (c == '\b') {
                    kputs("\b \b");
                } else {
                    echo_char(c);
                }
            }
        }
        if (dispatch(pol, &settings, pmm, line.buf) == SHELL_EXIT) {
            break;
        }
    }
    kputs("shell: exit\n");
}
