#ifndef BRIGHT_SECURITY_H
#define BRIGHT_SECURITY_H

/*
 * Kernel side of the security platform (ADR 0016): the default policy and the audit
 * trail. The decisions themselves are in security_core.c.
 */

#include <stdint.h>

#include "security_core.h"

/* The policy shipped with this build: which applications may do what. Default deny. */
void security_default_policy(struct sec_policy *p);

/*
 * Records one decision: appends "app op verdict detail" to the audit file on the volume and
 * echoes the line to the serial log. Returns 0, or -1 if the audit file could not be stored.
 */
int sec_audit_record(const char *app, const char *op, const char *verdict, const char *detail);

/* Number of decisions in the audit file. */
uint32_t sec_audit_count(void);

#endif
