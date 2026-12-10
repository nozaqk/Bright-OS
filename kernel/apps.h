#ifndef BRIGHT_APPS_H
#define BRIGHT_APPS_H

/*
 * Core applications (ADR 0013): Files, Settings, Monitor and Terminal. Each produces
 * a few lines of text from kernel state; the desktop draws them into windows.
 */

#include <stdint.h>

#include "ai_core.h"
#include "apps_core.h"
#include "pmm.h"

#define APP_LINES     9    /* lines visible in a window body */
#define APP_LINE_MAX  40   /* characters per line, including the terminator */

struct app_text {
    uint32_t count;
    char line[APP_LINES][APP_LINE_MAX];
};

struct app_facts {
    uint64_t mem_total_mib;
    uint64_t mem_free_mib;
    uint64_t frames_free;
    uint32_t threads_used;
    uint32_t threads_ready;
    uint32_t threads_sleeping;
    uint64_t uptime_ticks;
    uint64_t fs_generation;
    uint32_t fs_files;
};

/* Reads the settings file, or writes defaults if it is absent. */
void apps_load_settings(struct app_settings *s);

/* Writes the settings file. Returns 0, or -1 if it could not be stored. */
int apps_save_settings(const struct app_settings *s);

/* Snapshot of kernel state for the Monitor and the terminal's commands. */
void apps_collect_facts(struct app_facts *f, const BrightPmm *pmm);

void apps_files(struct app_text *out);
void apps_settings_view(const struct app_settings *s, struct app_text *out);
void apps_monitor(const struct app_facts *f, struct app_text *out);

/* Appends a decision to the audit file (ADR 0014). Keeps the newest 512 bytes. */
void apps_audit_record(const char *app, const char *capability, enum ai_verdict v, const char *provider);

/* Number of decisions in the audit file. */
uint32_t apps_audit_count(void);

/* Runs the fixed terminal script (no keyboard yet) and keeps the last lines. */
void apps_terminal(struct app_settings *s, const struct app_facts *f, struct app_text *out);

#endif
