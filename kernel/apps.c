/*
 * Core applications (ADR 0013). See apps.h.
 */

#include "apps.h"
#include "kprint.h"
#include "fs.h"
#include "fs_core.h"
#include "sched.h"
#include "sched_core.h"

#define SETTINGS_FILE   "settings"
#define SETTINGS_BYTES  512

#define AUDIT_FILE      "audit"
#define AUDIT_KEEP      512u
#define AUDIT_BUF       (AUDIT_KEEP + 128u)

static void memcpy_local(uint8_t *dst, const char *src, size_t n);

/* Permissions granted to the Terminal (ADR 0014): local queries only. */
#define TERMINAL_GRANTS AI_PERM_QUERY

/* Appends text to a line buffer, truncating at its capacity. */
struct line_builder {
    char *p;
    size_t cap;
    size_t n;
};

static void lb_str(struct line_builder *b, const char *s)
{
    while (*s != '\0' && b->n + 1 < b->cap) {
        b->p[b->n++] = *s++;
    }
    b->p[b->n] = '\0';
}

static void lb_dec(struct line_builder *b, uint64_t v)
{
    char tmp[24];

    fmt_dec(v, tmp, sizeof tmp);
    lb_str(b, tmp);
}

static void text_add(struct app_text *t, struct line_builder *b)
{
    if (t->count == APP_LINES) {
        uint32_t i;
        for (i = 1; i < APP_LINES; i++) {
            fmt_copy(t->line[i - 1], APP_LINE_MAX, t->line[i]);
        }
        t->count = APP_LINES - 1;
    }
    fmt_copy(t->line[t->count], APP_LINE_MAX, b->p);
    t->count++;
}

static void add_line(struct app_text *t, const char *s)
{
    char buf[APP_LINE_MAX];
    struct line_builder b = { buf, sizeof buf, 0 };

    lb_str(&b, s);
    text_add(t, &b);
}

void apps_load_settings(struct app_settings *s)
{
    static const char defaults[] = "theme=light\nhost=bright\n";
    uint8_t buf[SETTINGS_BYTES];
    int n;

    settings_init(s);
    n = bfs_read_file(SETTINGS_FILE, buf, sizeof buf);
    if (n > 0) {
        settings_parse(s, (const char *)buf, (size_t)n);
        return;
    }
    settings_parse(s, defaults, sizeof defaults - 1);
    (void)apps_save_settings(s);
}

int apps_save_settings(const struct app_settings *s)
{
    char buf[SETTINGS_BYTES];
    size_t n = settings_serialize(s, buf, sizeof buf);

    if (n == 0) {
        return -1;
    }
    return bfs_write_file(SETTINGS_FILE, (const uint8_t *)buf, (uint32_t)n) == BFS_OK ? 0 : -1;
}

void apps_audit_record(const char *app, const char *capability, enum ai_verdict v, const char *provider)
{
    uint8_t data[AUDIT_BUF];
    char line[96];
    int n;
    size_t ll;
    size_t total;
    size_t start;

    ll = ai_audit_line(app, capability, v, provider, line, sizeof line);
    if (ll == 0) {
        return;
    }
    n = bfs_read_file(AUDIT_FILE, data, AUDIT_KEEP);
    if (n < 0) {
        n = 0;
    }
    memcpy_local(data + n, line, ll);
    total = (size_t)n + ll;
    start = 0;
    if (total > AUDIT_KEEP) {
        start = total - AUDIT_KEEP;
        while (start < total && data[start - 1] != '\n') {
            start++;
        }
    }
    (void)bfs_write_file(AUDIT_FILE, data + start, (uint32_t)(total - start));
}

uint32_t apps_audit_count(void)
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

void apps_collect_facts(struct app_facts *f, const BrightPmm *pmm)
{
    BrightPmmStats st;
    size_t i;
    uint32_t idx;

    bright_pmm_stats(pmm, &st);
    f->mem_total_mib = (st.usable_frames * 4096ULL) >> 20;
    f->mem_free_mib = (st.free_frames * 4096ULL) >> 20;
    f->frames_free = st.free_frames;

    f->threads_used = 0;
    f->threads_ready = 0;
    f->threads_sleeping = 0;
    for (i = 0; i < sched_slots(); i++) {
        uint32_t state = sched_thread_state(i);
        if (state != SCHED_STATE_UNUSED) {
            f->threads_used++;
        }
        if (state == SCHED_STATE_READY) {
            f->threads_ready++;
        }
        if (state == SCHED_STATE_SLEEPING) {
            f->threads_sleeping++;
        }
    }

    f->uptime_ticks = sched_ticks();
    f->fs_generation = bfs_generation();
    f->fs_files = 0;
    for (idx = 0; ; idx++) {
        char name[17];
        uint32_t size;
        if (bfs_list_entry(idx, name, &size) != 1) {
            break;
        }
        f->fs_files++;
    }
}

void apps_files(struct app_text *out)
{
    uint32_t idx;
    struct line_builder b;
    char buf[APP_LINE_MAX];

    out->count = 0;
    for (idx = 0; ; idx++) {
        char name[17];
        uint32_t size = 0;

        if (bfs_list_entry(idx, name, &size) != 1) {
            break;
        }
        name[16] = '\0';
        b.p = buf;
        b.cap = sizeof buf;
        b.n = 0;
        lb_str(&b, name);
        while (b.n < 18) {
            lb_str(&b, " ");
        }
        lb_dec(&b, size);
        lb_str(&b, " B");
        text_add(out, &b);
    }
    if (out->count == 0) {
        add_line(out, "no files");
    }
}

void apps_settings_view(const struct app_settings *s, struct app_text *out)
{
    uint32_t i;
    char buf[APP_LINE_MAX];
    struct line_builder b;

    out->count = 0;
    for (i = 0; i < s->count; i++) {
        b.p = buf;
        b.cap = sizeof buf;
        b.n = 0;
        lb_str(&b, s->item[i].key);
        lb_str(&b, " = ");
        lb_str(&b, s->item[i].val);
        text_add(out, &b);
    }
    b.p = buf;
    b.cap = sizeof buf;
    b.n = 0;
    lb_dec(&b, s->count);
    lb_str(&b, " of ");
    lb_dec(&b, SETTINGS_MAX);
    lb_str(&b, " settings used");
    text_add(out, &b);
}

void apps_monitor(const struct app_facts *f, struct app_text *out)
{
    char buf[APP_LINE_MAX];
    struct line_builder b;

    out->count = 0;

#define MON_LINE(...) do { b.p = buf; b.cap = sizeof buf; b.n = 0; __VA_ARGS__; text_add(out, &b); } while (0)
    MON_LINE(lb_str(&b, "memory: "); lb_dec(&b, f->mem_free_mib); lb_str(&b, " MiB free"));
    MON_LINE(lb_str(&b, "of: "); lb_dec(&b, f->mem_total_mib); lb_str(&b, " MiB usable"));
    MON_LINE(lb_str(&b, "frames free: "); lb_dec(&b, f->frames_free));
    MON_LINE(lb_str(&b, "threads: "); lb_dec(&b, f->threads_used);
             lb_str(&b, " ready "); lb_dec(&b, f->threads_ready);
             lb_str(&b, " sleeping "); lb_dec(&b, f->threads_sleeping));
    MON_LINE(lb_str(&b, "uptime: "); lb_dec(&b, f->uptime_ticks / 1000); lb_str(&b, " s"));
    MON_LINE(lb_str(&b, "fs generation: "); lb_dec(&b, f->fs_generation));
    MON_LINE(lb_str(&b, "fs files: "); lb_dec(&b, f->fs_files));
#undef MON_LINE
}

/* Terminal script: one command per entry. No keyboard driver yet (ADR 0013). */
static const char *const g_script[] = {
    "help",
    "get theme",
    "set theme dark",
    "get theme",
    "ls",
    "mem",
    "uptime",
    "ask what is bright",
    "cloud ask what is bright",
    "nosuch",
};

static int streq(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void line_set(struct line_builder *b, char *buf)
{
    b->p = buf;
    b->cap = APP_LINE_MAX;
    b->n = 0;
}

static void memcpy_local(uint8_t *dst, const char *src, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        dst[i] = (uint8_t)src[i];
    }
}

/* ask <text> (local) and cloud ask <text> (cloud), routed and audited (ADR 0014). */
static void run_ai(struct app_text *out, struct line_builder *b, char *buf,
                   const char *cmd, const char *arg, int cloud)
{
    struct ai_provider prov[AI_MAX_PROVIDERS];
    size_t n = ai_default_providers(prov, AI_MAX_PROVIDERS);
    size_t idx = 0;
    enum ai_verdict v;
    char reply[APP_LINE_MAX];
    const char *capname = cloud ? "cloud" : "query";

    (void)cmd;
    (void)arg;
    v = ai_route(prov, n, TERMINAL_GRANTS, AI_CAP_TEXT, cloud, &idx);
    apps_audit_record("terminal", capname, v, v == AI_ALLOW ? prov[idx].name : NULL);
    if (v == AI_ALLOW && ai_respond(&prov[idx], reply, sizeof reply) > 0) {
        line_set(b, buf);
        lb_str(b, "ai: ");
        lb_str(b, reply);
    } else {
        line_set(b, buf);
        lb_str(b, "ai: denied (");
        lb_str(b, ai_verdict_name(v));
        lb_str(b, ")");
    }
    text_add(out, b);
}

static void run_command(struct app_settings *s, const struct app_facts *f, struct app_text *out,
                        const char *input)
{
    char cmd[16];
    char arg[APP_LINE_MAX];
    char key[SETTINGS_KEY_MAX + 2];
    char val[SETTINGS_VAL_MAX + 2];
    char buf[APP_LINE_MAX];
    struct line_builder b;
    const char *v;

    line_set(&b, buf);
    lb_str(&b, "> ");
    lb_str(&b, input);
    text_add(out, &b);

    if (term_split(input, cmd, sizeof cmd, arg, sizeof arg) != 0) {
        add_line(out, "empty command");
        return;
    }

    if (streq(cmd, "help")) {
        add_line(out, "commands: help ls get set mem uptime");
    } else if (streq(cmd, "ls")) {
        uint32_t idx;
        for (idx = 0; ; idx++) {
            char name[17];
            uint32_t size = 0;
            if (bfs_list_entry(idx, name, &size) != 1) {
                break;
            }
            name[16] = '\0';
            line_set(&b, buf);
            lb_str(&b, "  ");
            lb_str(&b, name);
            text_add(out, &b);
        }
    } else if (streq(cmd, "get")) {
        line_set(&b, buf);
        v = settings_get(s, arg);
        lb_str(&b, arg);
        lb_str(&b, v != NULL ? " = " : ": not set");
        if (v != NULL) {
            lb_str(&b, v);
        }
        text_add(out, &b);
    } else if (streq(cmd, "set")) {
        if (term_split(arg, key, sizeof key, val, sizeof val) != 0 ||
            settings_set(s, key, val) != 0 || apps_save_settings(s) != 0) {
            add_line(out, "set failed");
        } else {
            line_set(&b, buf);
            lb_str(&b, "saved ");
            lb_str(&b, key);
            lb_str(&b, "=");
            lb_str(&b, val);
            text_add(out, &b);
        }
    } else if (streq(cmd, "mem")) {
        line_set(&b, buf);
        lb_str(&b, "memory: ");
        lb_dec(&b, f->mem_free_mib);
        lb_str(&b, " MiB free of ");
        lb_dec(&b, f->mem_total_mib);
        text_add(out, &b);
    } else if (streq(cmd, "uptime")) {
        line_set(&b, buf);
        lb_str(&b, "uptime: ");
        lb_dec(&b, f->uptime_ticks / 1000);
        lb_str(&b, " s");
        text_add(out, &b);
    } else if (streq(cmd, "ask")) {
        run_ai(out, &b, buf, cmd, arg, 0);
    } else if (streq(cmd, "cloud")) {
        char sub[8];
        char text[APP_LINE_MAX];
        if (term_split(arg, sub, sizeof sub, text, sizeof text) == 0 && streq(sub, "ask")) {
            run_ai(out, &b, buf, cmd, text, 1);
        } else {
            add_line(out, "usage: cloud ask <text>");
        }
    } else {
        line_set(&b, buf);
        lb_str(&b, "unknown command: ");
        lb_str(&b, cmd);
        text_add(out, &b);
    }
}

void apps_terminal(struct app_settings *s, const struct app_facts *f, struct app_text *out)
{
    size_t k;
    uint32_t i;

    out->count = 0;
    for (k = 0; k < sizeof g_script / sizeof g_script[0]; k++) {
        struct app_text local;

        /* Each command's output goes to the serial log in full, not only the visible lines. */
        local.count = 0;
        run_command(s, f, &local, g_script[k]);
        for (i = 0; i < local.count; i++) {
            kputs("app terminal: ");
            kputs(local.line[i]);
            kputs("\n");
            add_line(out, local.line[i]);
        }
    }
    kput_dec(apps_audit_count());
    kputs(" audit entries\n");
}
