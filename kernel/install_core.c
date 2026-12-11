/*
 * Pure system record and boot plan (ADR 0017). See install_core.h.
 */

#include "install_core.h"
#include "security_core.h"

static size_t slen(const char *s)
{
    size_t n = 0;
    while (s[n] != '\0') n++;
    return n;
}

static void scopy(char *dst, size_t cap, const char *src)
{
    size_t i = 0;
    while (src[i] != '\0' && i + 1 < cap) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int seq(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

static int parse_u32(const char *v, size_t n, uint32_t *out)
{
    uint32_t value = 0;
    size_t i;

    if (n == 0 || n > 9) return -1;
    for (i = 0; i < n; i++) {
        if (v[i] < '0' || v[i] > '9') return -1;
        value = value * 10u + (uint32_t)(v[i] - '0');
    }
    *out = value;
    return 0;
}

int sys_record_parse(struct sys_record *r, const char *text, size_t n)
{
    /* Every key must appear exactly once. */
    unsigned seen = 0;
    size_t pos = 0;

    r->state = SYS_STATE_NONE;
    r->version[0] = '\0';
    r->previous[0] = '\0';
    r->candidate[0] = '\0';
    r->trials = 0;

    while (pos < n) {
        size_t line = pos;
        size_t eq = 0;
        size_t end;
        size_t klen;
        const char *key;
        const char *val;
        size_t vlen;

        while (pos < n && text[pos] != '\n') pos++;
        end = pos;
        if (pos < n) pos++;
        if (end == line) continue;

        while (line + eq < end && text[line + eq] != '=') eq++;
        if (line + eq >= end) return -1;
        key = text + line;
        klen = eq;
        val = text + line + eq + 1;
        vlen = end - (line + eq + 1);

        if (klen == 5 && seq(key, "state", 5)) {
            uint32_t s;
            if (vlen == 5 && seq(val, "fresh", 5)) s = SYS_STATE_FRESH;
            else if (vlen == 5 && seq(val, "ready", 5)) s = SYS_STATE_READY;
            else if (vlen == 6 && seq(val, "staged", 6)) s = SYS_STATE_STAGED;
            else return -1;
            if (seen & 1u) return -1;
            seen |= 1u;
            r->state = s;
        } else if (klen == 7 && seq(key, "version", 7)) {
            if (vlen == 0 || vlen >= SYS_VERSION_MAX || (seen & 2u)) return -1;
            seen |= 2u;
            scopy(r->version, sizeof r->version, "");
            { size_t i; for (i = 0; i < vlen; i++) r->version[i] = val[i]; r->version[vlen] = '\0'; }
        } else if (klen == 8 && seq(key, "previous", 8)) {
            if (vlen >= SYS_VERSION_MAX || (seen & 4u)) return -1;
            seen |= 4u;
            { size_t i; for (i = 0; i < vlen; i++) r->previous[i] = val[i]; r->previous[vlen] = '\0'; }
        } else if (klen == 9 && seq(key, "candidate", 9)) {
            if (vlen >= SYS_VERSION_MAX || (seen & 8u)) return -1;
            seen |= 8u;
            { size_t i; for (i = 0; i < vlen; i++) r->candidate[i] = val[i]; r->candidate[vlen] = '\0'; }
        } else if (klen == 6 && seq(key, "trials", 6)) {
            if ((seen & 16u) || parse_u32(val, vlen, &r->trials) != 0) return -1;
            seen |= 16u;
        } else {
            return -1;
        }
    }

    /* Required: state and version. A staged record also needs previous and candidate. */
    if (r->state == SYS_STATE_NONE || !(seen & 2u)) return -1;
    if (r->state == SYS_STATE_STAGED && (r->candidate[0] == '\0' || r->previous[0] == '\0')) return -1;
    if (r->state != SYS_STATE_STAGED && r->candidate[0] != '\0') return -1;
    return 0;
}

static size_t put(char *buf, size_t cap, size_t at, const char *s, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (at + 1 >= cap) return 0;
        buf[at++] = s[i];
    }
    return at;
}

size_t sys_record_serialize(const struct sys_record *r, char *buf, size_t cap)
{
    char num[12];
    size_t at = 0;
    const char *state =
        r->state == SYS_STATE_FRESH ? "fresh" : r->state == SYS_STATE_READY ? "ready" : "staged";
    uint32_t t = r->trials;
    size_t nl = 0;

    if (cap == 0) return 0;
    do {
        num[nl++] = (char)('0' + t % 10);
        t /= 10;
    } while (t != 0);

    at = put(buf, cap, at, "state=", 6); if (!at) return 0;
    at = put(buf, cap, at, state, slen(state)); if (!at) return 0;
    at = put(buf, cap, at, "\n", 1); if (!at) return 0;
    at = put(buf, cap, at, "version=", 8); if (!at) return 0;
    at = put(buf, cap, at, r->version, slen(r->version)); if (!at) return 0;
    at = put(buf, cap, at, "\n", 1); if (!at) return 0;
    if (r->previous[0] != '\0') {
        at = put(buf, cap, at, "previous=", 9); if (!at) return 0;
        at = put(buf, cap, at, r->previous, slen(r->previous)); if (!at) return 0;
        at = put(buf, cap, at, "\n", 1); if (!at) return 0;
    }
    if (r->candidate[0] != '\0') {
        at = put(buf, cap, at, "candidate=", 10); if (!at) return 0;
        at = put(buf, cap, at, r->candidate, slen(r->candidate)); if (!at) return 0;
        at = put(buf, cap, at, "\n", 1); if (!at) return 0;
    }
    if (r->trials != 0) {
        at = put(buf, cap, at, "trials=", 7); if (!at) return 0;
        while (nl > 0) {
            at = put(buf, cap, at, &num[--nl], 1);
            if (!at) return 0;
        }
        at = put(buf, cap, at, "\n", 1); if (!at) return 0;
    }
    buf[at] = '\0';
    return at;
}

enum sys_action sys_plan_boot(const struct sys_record *r, int present, int valid)
{
    if (!present) return SYS_ACT_INSTALL;
    if (!valid) return SYS_ACT_RECOVERY;
    switch (r->state) {
    case SYS_STATE_FRESH:
        return SYS_ACT_FIRST_BOOT;
    case SYS_STATE_STAGED:
        return r->trials >= SYS_TRIALS_MAX ? SYS_ACT_ROLLBACK : SYS_ACT_TRIAL;
    case SYS_STATE_READY:
        return SYS_ACT_READY;
    }
    return SYS_ACT_RECOVERY;
}

void sys_record_fresh(struct sys_record *r, const char *release)
{
    r->state = SYS_STATE_FRESH;
    scopy(r->version, sizeof r->version, release);
    r->previous[0] = '\0';
    r->candidate[0] = '\0';
    r->trials = 0;
}

int sys_stage(struct sys_record *r, const char *candidate, int digest_ok)
{
    if (r->state == SYS_STATE_STAGED || !digest_ok) return -1;
    if (!sec_version_newer(candidate, r->version)) return -1;
    if (slen(candidate) == 0 || slen(candidate) >= SYS_VERSION_MAX) return -1;
    scopy(r->previous, sizeof r->previous, r->version);
    scopy(r->candidate, sizeof r->candidate, candidate);
    r->state = SYS_STATE_STAGED;
    r->trials = 0;
    return 0;
}

uint32_t sys_trial(struct sys_record *r)
{
    if (r->state == SYS_STATE_STAGED) r->trials++;
    return r->trials;
}

int sys_commit(struct sys_record *r)
{
    if (r->state != SYS_STATE_STAGED) return -1;
    scopy(r->version, sizeof r->version, r->candidate);
    r->candidate[0] = '\0';
    r->state = SYS_STATE_READY;
    r->trials = 0;
    return 0;
}

int sys_rollback(struct sys_record *r)
{
    if (r->state != SYS_STATE_STAGED) return -1;
    r->candidate[0] = '\0';
    r->state = SYS_STATE_READY;
    r->trials = 0;
    return 0;
}

const char *sys_action_name(enum sys_action a)
{
    switch (a) {
    case SYS_ACT_INSTALL: return "install";
    case SYS_ACT_FIRST_BOOT: return "first-boot";
    case SYS_ACT_READY: return "ready";
    case SYS_ACT_TRIAL: return "trial";
    case SYS_ACT_ROLLBACK: return "rollback";
    case SYS_ACT_RECOVERY: return "recovery";
    }
    return "unknown";
}
