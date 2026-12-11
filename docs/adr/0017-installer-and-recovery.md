# ADR 0017: Installer, first boot, trial boots and recovery

Status: Proposed (drafted for milestone 0.0.17, roadmap stage 17). Pending review.

## Context

Stage 17 asks for an installer, first boot, updates and recovery. Bright OS has no installer
for real disks yet. The boot partition is built by `tests/qemu/run.sh` with `mformat`, and the
volume is created by the kernel on first boot of a blank virtio disk (ADR 0008). No update
source, signature verifier (ADR 0016) or second kernel slot exists. Destructive disk writes
need explicit confirmation, so this stage does not format any disk it did not create.

## Decision

1. **System record.** A small text file, `system`, on the volume records the release in use
   (`version`), the release to return to (`previous`), a staged `candidate` and its trial count.
   Its states are `fresh` (installed, first boot pending), `ready`, and `staged`. The format and its
   parser are in `kernel/install_core.c`. The parser rejects missing or repeated keys, unknown keys
   and inconsistent combinations (a staged record needs a candidate and a previous release).
2. **Boot plan** (`sys_plan_boot`, pure):
   - no record: install a fresh record for the running release;
   - unreadable record: recovery, which changes nothing on the volume;
   - `fresh`: first-boot setup, then `ready`;
   - `staged` with fewer than three trials: another trial boot;
   - `staged` with three trials or more: roll back to `previous`;
   - `ready`: normal boot.
3. **Installer** (`kernel/install.c`). Runs after the storage mount, so it applies only to the
   volume that holds the system record. A fresh volume is installed and first boot runs in the
   same boot. A record that cannot be read or stored stops the installer from changing anything.
4. **Updates.** A candidate release is staged only when it is strictly newer (ADR 0016's version
   comparison), no update is already staged, and its payload digest verifies. The demo checks the
   payload, `hello.bpk`, against its catalogue digest, which is real verification of real data.
   The candidate release number (the next patch) is simulated: there is no update source.
5. **Trial boots and rollback.** Each boot of a staged candidate counts a trial. After three, the
   next boot rolls back. Rollback restores the recorded release and drops the candidate. A
   successful trial is committed (`sys_commit`), which is tested in host unit tests but not run
   at boot, because the boot test has no second boot to commit in.

## Not in this stage

- Installing to real disks, partitioning, and an installer UI. Only the volume's record and first boot are implemented.
- Updating the kernel or the boot partition. The kernel is on the ESP, and no second kernel slot
  exists, so rollback here covers only the volume's release record. The packages on the volume
  are not rolled back.
- A real update source, and signed update packages (ADR 0016: no signature verifier yet).
- A recovery environment or repair tools. Recovery mode only means "read-only for this boot".
- Committing a successful trial at boot. This needs a second boot in the test; it is unit-tested only.

## Consequences

- A fresh disk always takes the install path, because the test disk is recreated each run.
- A corrupt `system` record boots in recovery mode, with the record left as it is. Nothing
  overwrites it automatically, so a human has to decide what to do.
- The trial and rollback lines in the boot log come from a simulated candidate. They show the
  code path runs with real volume writes, not that a real update was applied.

## Verification

- `make unit`: record parsing (valid states, 15 rejection cases), serialisation round trip and
  buffer limits, boot plan for each state, staging rules, trial counting, commit and rollback
  (53 new host checks).
- `make all` with no warnings.
- `tests/qemu/run.sh` at 256 MiB and `QEMU_MEM=2G`: fresh install, first boot, three trial boots,
  rollback, and the restored release, all in one boot.
