/*
 * Pure AI platform logic (ADR 0014). See ai_core.h.
 */

#include "ai_core.h"
#include "apps_core.h"

size_t ai_default_providers(struct ai_provider *p, size_t cap)
{
    size_t n = 0;

    if (cap < 3) {
        return 0;
    }
    p[n].name = "local-test";
    p[n].kind = AI_KIND_TEST;
    p[n].caps = AI_CAP_TEXT;
    p[n].available = 1;
    n++;
    p[n].name = "local-model";
    p[n].kind = AI_KIND_LOCAL;
    p[n].caps = AI_CAP_TEXT;
    p[n].available = 0; /* no model is in the image */
    n++;
    p[n].name = "cloud-api";
    p[n].kind = AI_KIND_CLOUD;
    p[n].caps = AI_CAP_TEXT;
    p[n].available = 0; /* no network transport beyond ARP */
    n++;
    return n;
}

static int usable(const struct ai_provider *p, uint32_t cap, uint32_t kind)
{
    return p->available && (p->caps & cap) != 0 && p->kind == kind;
}

enum ai_verdict ai_route(const struct ai_provider *p, size_t n, uint32_t granted,
                         uint32_t cap, int cloud, size_t *chosen)
{
    size_t i;

    if (cloud) {
        if ((granted & AI_PERM_CLOUD) == 0) {
            return AI_DENY_PERMISSION;
        }
        for (i = 0; i < n; i++) {
            if (usable(&p[i], cap, AI_KIND_CLOUD)) {
                *chosen = i;
                return AI_ALLOW;
            }
        }
        return AI_DENY_NO_PROVIDER;
    }

    if ((granted & AI_PERM_QUERY) == 0) {
        return AI_DENY_PERMISSION;
    }
    for (i = 0; i < n; i++) {
        if (usable(&p[i], cap, AI_KIND_LOCAL)) {
            *chosen = i;
            return AI_ALLOW;
        }
    }
    for (i = 0; i < n; i++) {
        if (usable(&p[i], cap, AI_KIND_TEST)) {
            *chosen = i;
            return AI_ALLOW;
        }
    }
    return AI_DENY_NO_PROVIDER;
}

size_t ai_respond(const struct ai_provider *p, char *out, size_t cap)
{
    static const char test_text[] = "test provider: no model loaded";

    if (p->kind != AI_KIND_TEST) {
        return 0;
    }
    if (cap < sizeof test_text) {
        return 0;
    }
    fmt_copy(out, cap, test_text);
    return sizeof test_text - 1;
}

const char *ai_verdict_name(enum ai_verdict v)
{
    switch (v) {
    case AI_ALLOW:
        return "allow";
    case AI_DENY_PERMISSION:
        return "deny-permission";
    case AI_DENY_NO_PROVIDER:
        return "deny-no-provider";
    }
    return "unknown";
}

/* Appends s to buf at *pos, keeping the terminator. Returns 0 if it does not fit. */
static int put(char *buf, size_t cap, size_t *pos, const char *s)
{
    while (*s != '\0') {
        if (*pos + 1 >= cap) {
            return 0;
        }
        buf[(*pos)++] = *s++;
    }
    buf[*pos] = '\0';
    return 1;
}

size_t ai_audit_line(const char *app, const char *capability, enum ai_verdict v,
                     const char *provider, char *buf, size_t cap)
{
    size_t pos = 0;

    if (cap == 0) {
        return 0;
    }
    buf[0] = '\0';
    if (!put(buf, cap, &pos, app) || !put(buf, cap, &pos, " ") ||
        !put(buf, cap, &pos, capability) || !put(buf, cap, &pos, " ") ||
        !put(buf, cap, &pos, ai_verdict_name(v)) || !put(buf, cap, &pos, " ") ||
        !put(buf, cap, &pos, provider != NULL ? provider : "-") || !put(buf, cap, &pos, "\n")) {
        return 0;
    }
    return pos;
}
