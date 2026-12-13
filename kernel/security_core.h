#ifndef BRIGHT_SECURITY_CORE_H
#define BRIGHT_SECURITY_CORE_H

/*
 * Pure security policy (ADR 0016): subjects (applications), operations, default-deny
 * checks, dotted-version comparison and the package install decision. No kernel headers;
 * host unit tests build this file.
 */

#include <stddef.h>
#include <stdint.h>

#define SEC_MAX_SUBJECTS 8

/* Operations, as bits in a grant mask. */
#define SEC_OP_FS_READ      (1u << 0)
#define SEC_OP_FS_WRITE     (1u << 1)
#define SEC_OP_AI_QUERY     (1u << 2)  /* local AI providers */
#define SEC_OP_AI_CLOUD     (1u << 3)  /* cloud AI providers */
#define SEC_OP_PKG_INSTALL  (1u << 4)  /* install or update packages */
#define SEC_OP_PKG_UNSIGNED (1u << 5)  /* install packages without a signature */
#define SEC_OP_DISK_WRITE   (1u << 6)  /* erase and write a disk, after typed confirmation (ADR 0020) */

struct sec_subject {
    char name[16];
    uint32_t grants;
};

struct sec_policy {
    size_t n;
    struct sec_subject s[SEC_MAX_SUBJECTS];
};

enum sec_decision {
    SEC_ALLOW = 0,
    SEC_DENY_PERMISSION = 1,  /* subject lacks a required grant, or is unknown */
    SEC_DENY_DIGEST = 2,      /* content does not match its catalogue digest */
    SEC_DENY_VERSION = 3,     /* not newer than the installed version (rollback) */
    SEC_DENY_TRUST = 4        /* unsigned without the unsigned-install grant */
};

void sec_policy_init(struct sec_policy *p);

/* Adds a subject. Returns 0, or -1 if full, duplicate, or the name is empty or too long. */
int sec_policy_add(struct sec_policy *p, const char *name, uint32_t grants);

/* 1 if the subject exists and holds every bit in op, else 0 (default deny). */
int sec_allowed(const struct sec_policy *p, const char *name, uint32_t op);

/*
 * Compares dotted decimal versions ("1", "1.0", "0.0.15"). Missing components count as 0.
 * Stores -1, 0 or 1 in *out. Returns 0, or -1 if either version is malformed (empty,
 * non-digit, empty component, or a component over 9 digits).
 */
int sec_version_cmp(const char *a, const char *b, int *out);

/* 1 if candidate is strictly newer than installed (NULL or "" means none installed). */
int sec_version_newer(const char *candidate, const char *installed);

const char *sec_decision_name(enum sec_decision d);

/*
 * Decides whether a package may be installed. Checks in order: the subject's install grant,
 * the digest, that candidate is newer than installed, and the trust rule (a package with no
 * verified signature needs the unsigned grant). signature_ok is 0 while no signature
 * verifier exists, so unsigned packages are the only kind yet.
 */
enum sec_decision sec_install_decision(const struct sec_policy *p, const char *subject,
                                       const char *installed, const char *candidate,
                                       int digest_ok, int signature_ok);

#endif
