#ifndef BRIGHT_INSTALL_H
#define BRIGHT_INSTALL_H

/* Installer and recovery on the volume (ADR 0017). */

#include "install_core.h"

/*
 * Boot-time check: reads the system record and acts on the plan (install, first boot,
 * normal boot, trial boot, rollback or recovery). Returns the action taken.
 */
enum sys_action install_boot(struct sys_record *r);

/*
 * Stages a candidate release whose payload (hello.bpk) is checked against its catalogue
 * digest, runs its trial boots and shows the rollback. Returns 0 on success, -1 on failure.
 * The candidate is simulated: no update source exists yet.
 */
int install_update_trial_demo(struct sys_record *r);

#endif
