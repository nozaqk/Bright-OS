/*
 * Pure security policy (ADR 0016). See security_core.h.
 */

#include "security_core.h"

void sec_policy_init(struct sec_policy *p)
{
    p->n = 0;
}

static size_t str_len(const char *s)
{
    size_t n = 0;
    while (s[n] != '\0') n++;
    return n;
}

static int str_eq(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static int find(const struct sec_policy *p, const char *name)
{
    size_t i;

    for (i = 0; i < p->n; i++) {
        if (str_eq(p->s[i].name, name)) {
            return (int)i;
        }
    }
    return -1;
}

int sec_policy_add(struct sec_policy *p, const char *name, uint32_t grants)
{
    size_t len = str_len(name);
    size_t i;

    if (len == 0 || len >= sizeof p->s[0].name || p->n >= SEC_MAX_SUBJECTS || find(p, name) >= 0) {
        return -1;
    }
    for (i = 0; i <= len; i++) {
        p->s[p->n].name[i] = name[i];
    }
    p->s[p->n].grants = grants;
    p->n++;
    return 0;
}

int sec_allowed(const struct sec_policy *p, const char *name, uint32_t op)
{
    int at = find(p, name);

    if (at < 0 || op == 0) {
        return 0;
    }
    return (p->s[at].grants & op) == op;
}

/* Parses one dotted version into up to 8 components. Returns the count, or -1 if malformed. */
static int parse_version(const char *v, uint32_t parts[8])
{
    int count = 0;
    size_t i = 0;

    if (v[0] == '\0') return -1;
    for (;;) {
        uint32_t value = 0;
        size_t digits = 0;

        while (v[i] >= '0' && v[i] <= '9') {
            value = value * 10u + (uint32_t)(v[i] - '0');
            digits++;
            i++;
        }
        if (digits == 0 || digits > 9 || count >= 8) return -1;
        parts[count++] = value;
        if (v[i] == '\0') return count;
        if (v[i] != '.') return -1;
        i++;
    }
}

int sec_version_cmp(const char *a, const char *b, int *out)
{
    uint32_t pa[8] = {0};
    uint32_t pb[8] = {0};
    int na = parse_version(a, pa);
    int nb = parse_version(b, pb);
    int i;

    if (na < 0 || nb < 0) return -1;
    for (i = 0; i < 8; i++) {
        if (pa[i] != pb[i]) {
            *out = pa[i] > pb[i] ? 1 : -1;
            return 0;
        }
    }
    *out = 0;
    return 0;
}

int sec_version_newer(const char *candidate, const char *installed)
{
    int c;

    if (installed == NULL || installed[0] == '\0') {
        uint32_t parts[8];
        return parse_version(candidate, parts) >= 0;
    }
    if (sec_version_cmp(candidate, installed, &c) != 0) return 0;
    return c > 0;
}

const char *sec_decision_name(enum sec_decision d)
{
    switch (d) {
    case SEC_ALLOW:
        return "allow";
    case SEC_DENY_PERMISSION:
        return "deny-permission";
    case SEC_DENY_DIGEST:
        return "deny-digest";
    case SEC_DENY_VERSION:
        return "deny-version";
    case SEC_DENY_TRUST:
        return "deny-trust";
    }
    return "unknown";
}

enum sec_decision sec_install_decision(const struct sec_policy *p, const char *subject,
                                       const char *installed, const char *candidate,
                                       int digest_ok, int signature_ok)
{
    if (!sec_allowed(p, subject, SEC_OP_PKG_INSTALL)) {
        return SEC_DENY_PERMISSION;
    }
    if (!digest_ok) {
        return SEC_DENY_DIGEST;
    }
    if (!sec_version_newer(candidate, installed)) {
        return SEC_DENY_VERSION;
    }
    if (!signature_ok && !sec_allowed(p, subject, SEC_OP_PKG_UNSIGNED)) {
        return SEC_DENY_TRUST;
    }
    return SEC_ALLOW;
}
