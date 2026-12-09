#ifndef BRIGHT_SERVICE_H
#define BRIGHT_SERVICE_H

/* Kernel service manager (ADR 0006): starts built-in services and restarts them on failure. */

#include <stdint.h>

/* Indices into the static service table (service.c). */
#define SVC_LOGGER 0
#define SVC_CLIENT 1
#define SVC_FLAKY  2

#define SVC_STATUS_STOPPED 0
#define SVC_STATUS_RUNNING 1
#define SVC_STATUS_DONE    2   /* exited with status 0 */
#define SVC_STATUS_FAILED  3   /* exited non-zero and the restart limit was reached */

/* Starts every service in the table. */
void service_start_all(void);

/* Called when a process started for service idx exits with status. May restart it. */
void service_on_exit(int idx, uint64_t status);

uint32_t service_status(int idx);
unsigned service_restarts(int idx);

#endif
