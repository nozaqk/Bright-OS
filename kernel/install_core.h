#ifndef BRIGHT_INSTALL_CORE_H
#define BRIGHT_INSTALL_CORE_H

/*
 * Pure system record and boot plan (ADR 0017): what the volume says about the installed
 * release, first boot, staged updates with trial boots, and rollback. No kernel headers;
 * host unit tests build this file.
 */

#include <stddef.h>
#include <stdint.h>

#define SYS_VERSION_MAX   16
#define SYS_TRIALS_MAX    3   /* trial boots before a staged update is rolled back */

enum sys_state {
    SYS_STATE_NONE = 0,
    SYS_STATE_FRESH = 1,    /* installed; first boot not yet completed */
    SYS_STATE_READY = 2,    /* normal operation */
    SYS_STATE_STAGED = 3    /* an update is on trial */
};

struct sys_record {
    uint32_t state;
    char version[SYS_VERSION_MAX];    /* the release in use */
    char previous[SYS_VERSION_MAX];   /* the release to return to on rollback */
    char candidate[SYS_VERSION_MAX];  /* the staged release while STAGED */
    uint32_t trials;                  /* trial boots of the candidate so far */
};

enum sys_action {
    SYS_ACT_INSTALL = 0,      /* no record: write a fresh one */
    SYS_ACT_FIRST_BOOT = 1,   /* complete first-boot setup */
    SYS_ACT_READY = 2,        /* normal boot */
    SYS_ACT_TRIAL = 3,        /* boot the staged candidate once more */
    SYS_ACT_ROLLBACK = 4,     /* candidate failed its trials: return to previous */
    SYS_ACT_RECOVERY = 5      /* record unreadable: boot read-only, change nothing */
};

/* Parses "key=value" lines. Returns 0 if the record is complete and valid, else -1. */
int sys_record_parse(struct sys_record *r, const char *text, size_t n);

/* Writes the record. Returns its length, or 0 if buf is too small. */
size_t sys_record_serialize(const struct sys_record *r, char *buf, size_t cap);

/*
 * Decides what this boot does. present: a record was read; valid: it parsed. A
 * staged record with no trials left is rolled back.
 */
enum sys_action sys_plan_boot(const struct sys_record *r, int present, int valid);

/* Fresh record for a new install of release. */
void sys_record_fresh(struct sys_record *r, const char *release);

/*
 * Stages candidate for trial. Requires that candidate is newer than the current version
 * (sec_version_newer), digest_ok, and that no update is already staged. Returns 0 or -1.
 */
int sys_stage(struct sys_record *r, const char *candidate, int digest_ok);

/* Counts one trial boot of the staged candidate. Returns the new count. */
uint32_t sys_trial(struct sys_record *r);

/* Makes the staged candidate the running release. Returns 0, or -1 if nothing is staged. */
int sys_commit(struct sys_record *r);

/* Returns to the previous release and drops the staged candidate. Returns 0 or -1. */
int sys_rollback(struct sys_record *r);

const char *sys_action_name(enum sys_action a);

#endif
