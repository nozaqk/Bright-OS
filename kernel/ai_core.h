#ifndef BRIGHT_AI_CORE_H
#define BRIGHT_AI_CORE_H

/*
 * Pure AI platform logic (ADR 0014): provider table, permission routing, the test
 * responder and audit line formatting. No kernel headers; host unit tests build this file.
 */

#include <stddef.h>
#include <stdint.h>

#define AI_MAX_PROVIDERS 4

#define AI_KIND_TEST   1u   /* built-in responder for exercising the path; not a model */
#define AI_KIND_LOCAL  2u   /* on-device model */
#define AI_KIND_CLOUD  3u   /* remote API */

#define AI_CAP_TEXT    1u   /* text completion */

#define AI_PERM_QUERY  1u   /* may use local providers */
#define AI_PERM_CLOUD  2u   /* may use cloud providers */

struct ai_provider {
    const char *name;
    uint32_t kind;
    uint32_t caps;        /* AI_CAP_* */
    uint32_t available;   /* 1 if usable now, 0 otherwise */
};

enum ai_verdict {
    AI_ALLOW = 0,
    AI_DENY_PERMISSION = 1,
    AI_DENY_NO_PROVIDER = 2
};

/* Fills p with the built-in providers. Returns the number filled. */
size_t ai_default_providers(struct ai_provider *p, size_t cap);

/*
 * Chooses a provider for a request. granted is an AI_PERM_* mask, cap an AI_CAP_* bit,
 * and cloud is 1 for a cloud request. On AI_ALLOW, *chosen is the provider index.
 * Local requests prefer LOCAL over TEST providers and never use CLOUD ones.
 */
enum ai_verdict ai_route(const struct ai_provider *p, size_t n, uint32_t granted,
                         uint32_t cap, int cloud, size_t *chosen);

/* Writes the response of a provider to a prompt. Returns the length, or 0 if it does not fit. */
size_t ai_respond(const struct ai_provider *p, char *out, size_t cap);

const char *ai_verdict_name(enum ai_verdict v);

/*
 * Writes "app capability verdict provider\n" (provider "-" if none). Returns the length,
 * or 0 if buf is too small.
 */
size_t ai_audit_line(const char *app, const char *capability, enum ai_verdict v,
                     const char *provider, char *buf, size_t cap);

#endif
