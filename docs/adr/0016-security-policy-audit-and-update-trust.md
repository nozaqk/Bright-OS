# ADR 0016: Security policy, audit and update trust

Status: Proposed (drafted for milestone 0.0.16, roadmap stage 16). Pending review.

## Context

Stage 16 asks for a security policy, permissions, audit, update trust and security interfaces.
Until now each subsystem had its own check: the AI grants of ADR 0014 and the package digests of
ADR 0011. Nothing enforced one policy, and nothing recorded decisions except the AI path.

No signature verifier exists yet, and no key infrastructure. Authenticity of packages has
therefore not been established by anything in the tree (ADR 0011 says so). This ADR does not
change that. It makes the rules that depend on trust explicit and enforced.

## Decision

1. **Policy.** `kernel/security_core.c` (pure, host-tested) holds a table of at most eight
   subjects (applications), each with a grant mask over six operations: fs-read, fs-write,
   AI local query, AI cloud, package install (and remove), and unsigned install. Default deny: an
   unknown subject or an operation without its grant is refused.
2. **Shipped policy** (`security_default_policy`, `kernel/security.c`):

   | Subject | Grants |
   |---|---|
   | terminal | fs-read, fs-write, AI local query |
   | files | fs-read |
   | settings | fs-read, fs-write |
   | monitor | none |
   | installer | package install, unsigned install |

3. **Enforcement points that exist in this build:**
   - Terminal `set` (fs-write) and `ask` / `cloud ask` (AI query and AI cloud, through ADR 0014
     routing, which now takes its grants from the policy instead of a constant).
   - Terminal `get` and `ls`, and the Files window (fs-read).
   - Package install and remove. `pkg_install` takes the subject from `pkg_set_policy`.
     Until a policy is set, every install and removal is refused.
4. **Update trust rules** (`sec_install_decision`), checked in this order after the transport
   and content checks of ADR 0011 have passed:
   - the subject holds the install grant;
   - the content digest matches the catalogue (already checked by ADR 0011 at this point);
   - the candidate version is strictly newer than the installed one, comparing dotted numbers
     component by component (anti-rollback; reinstalling the same version is a no-op, not an
     install);
   - a package without a verified signature needs the unsigned grant. Because no signature
     verifier exists, every package is unsigned, so the installer's unsigned grant is what
     allows installs today. The grant is held by the local installer only, and each install
     is audited as allowed with that reason.
5. **Audit.** `sec_audit_record` writes `app op verdict detail` lines to the volume file `audit`
   (newest 512 bytes kept) and echoes each line to the serial log. Recorded: AI queries, cloud
   requests, fs-write, install and remove, each with allow or deny. Recorded denials for a
   refused install carry the subject that asked.
6. **Interfaces.** The terminal's `get`, `ls` and `set` and the desktop's Files window report
   denials on screen. The policy is fixed in code; it is not yet changeable at run time.

## Not in this stage

- Package signing and signature verification, key storage and rotation. Until then the
  trust rule cannot distinguish a signed package from an unsigned one, and the installer's
  unsigned grant stays in the policy.
- Enforcement in the kernel's system calls or process isolation. Applications are not separate
  subjects at run time yet; the checks are in the subsystems they call.
- Reads are gated but not audited, to keep the log short. Denials of reads are shown, not recorded.
- Persistent or user-editable policy, a permission prompt, and update servers or delivery.

## Consequences

- An application without a grant cannot install, write settings or query AI, and the refusal is
  visible in the audit file and on screen. The boot test checks one such refusal in the kernel
  path, not just in host tests.
- Updates cannot roll back: an older or equal version is refused, even with a valid digest.
- The audit file is capped and is written by a read-modify-write of up to 512 bytes, so it is not
  tamper-evident. Anyone with write access to the volume can change it.
- Nothing in this stage establishes that a package came from Bright. That needs stage 16's
  signature work, which is not done.

## Verification

- `make unit`: policy add, duplicate, capacity and default deny; dotted version comparison,
  malformed input and rollback; install decision order and each denial (58 new host checks
  across the policy and the version rules).
- `make all` with no warnings.
- `tests/qemu/run.sh` at 256 MiB and `QEMU_MEM=2G`: the kernel refuses a reader's install, installs
  and removes hello as the installer, and records each decision; the terminal's cloud request
  is denied and audited.
