# ADR 0015: Engineering application catalogue and validation

Status: Proposed (drafted for milestone 0.0.15, roadmap stage 15). Pending review.

## Context

Stage 15 asks to port and validate the initial engineering catalogue: KiCad, FreeCAD,
QElectroTech, GNU Octave, Arduino CLI and ngspice (README section 10.2). Section 10.3 requires
a pipeline for each upstream application: track releases, retrieve sources, verify provenance and
licences, build for Bright OS, package, test, sign and publish.

The OS cannot run any of these applications yet. Bright OS has no C library, no GUI toolkit,
no network transport, no native dependency set and no package signing. A port cannot be
completed in this stage, and this ADR does not claim one.

In this session the upstream project hosts are not reachable. GitHub returns 403 for the
upstream repositories, and they are not repositories attached to this session. Upstream
versions and source digests therefore cannot be recorded from a live source.

## Decision

1. **Catalogue manifest.** `catalog/engineering.txt` has one block per application with the
   keys id, display, purpose, upstream_home, licence, licence_verified, upstream_version,
   status and evidence. The six applications are recorded as `planned`. Licences are the
   projects' commonly published licences and are marked `licence_verified=no`. Upstream versions
   are `unknown`.
2. **Status ladder.** planned, retrieved, reviewed, built, tested, compatible. A status above
   `planned` needs a known upstream version and evidence files that exist. `compatible` needs
   `licence_verified=yes` and a test record (a path under `tests/`) in its evidence. A tool cannot
   reach `compatible` by declaration alone.
3. **Validator.** `tools/catcheck.py` checks structure, unique ids, https homepages, status
   values, evidence files and the rules above. `tests/catalogue/test_catcheck.py` has 26 checks,
   including the rejection cases. `make catalogue` runs both, and `make test` depends on it.
4. **Bright Store.** The catalogue is the input for the future store view, which must show the
   Bright package version separately from the upstream version (README section 10.5). The store
   does not exist yet.

## Not in this stage

- Retrieving any upstream source, building any application, or packaging one. Each needs
  network access, a cross-toolchain, and dependency review that this kernel cannot yet support.
- Signing. Bright package signing is part of the security platform (stage 16).
- A kernel-side store or installer for the catalogue.

## Consequences

- The catalogue is honest: nothing is labelled compatible, and the validator enforces that.
- Each application's next step is the retrieve-and-verify stage of section 10.3, which needs
  access to the upstream hosts.
- The kernel is unchanged in this stage apart from the version number.

## Verification

- `make catalogue`: the manifest validates (six entries) and 26 validator tests pass.
- `make all` and `make unit` remain warning-free and passing.
- `tests/qemu/run.sh` at 256 MiB and `QEMU_MEM=2G` pass with the 0.0.15 markers.
