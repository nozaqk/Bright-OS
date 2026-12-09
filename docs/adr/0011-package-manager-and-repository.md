# ADR 0011: Package format, repository and transactional installs

Status: Proposed (drafted for milestone 0.0.11, roadmap stage 11). Pending review.

## Context

Stage 11 requires a verified package format, installation transactions and catalogue
metadata. The kernel can now load executables from the volume (ADR 0010) and has a
crash-safe filesystem with copy-on-write commits (ADR 0008). It has no network
transport that can fetch packages, and no signing key infrastructure. Trust therefore
has to rest on digests, and authenticity is deferred to the security platform (stage 16).

## Decision

1. **Package format BPK1.** An 80-byte header (magic, format version, package name,
   version, file count, payload length, SHA-256 of the payload), then the payload: for
   each file, a 16-byte name, a 32-bit size and the data. Names are 1 to 15 printable
   characters. Up to 8 files and 12 KiB of payload per package. The parser rejects
   bad structure, duplicate names, length mismatches and wrong payload digests.
2. **Catalogue.** Text, one line per package: `NAME VERSION SHA256 SIZE`. The digest
   and size cover the whole package file, so the catalogue checks what was transported.
3. **Registry.** Text, one line per installed file: `PACKAGE VERSION FILE`, stored on the
   volume as `installed`. The registry is the only record of ownership.
4. **Verified install.** The kernel reads the catalogue entry, then the package file. It
   checks the whole-file digest and size against the catalogue, then parses the package
   and checks its payload digest, name and version. Only after both checks does it
   change anything.
5. **Transactions.** `bfs_txn_commit` (ADR 0008 extension) places all new file data in
   free space, then commits one superblock that applies every removal and write. A
   power loss before the commit leaves the old state. Install writes the package's
   files and the new registry in one commit. An upgrade also removes files the new
   version no longer has. Removal deletes a package's files and its registry lines in
   one commit.
6. **Ownership.** A new file may not replace a file owned by another package or by the
   user. The registry filename is reserved.
7. **Host packer.** `bpk` (host tool, `tools/bpk.c`) builds BRX1 images, packages and
   the catalogue, using the same pure modules as the kernel. The Makefile runs it at
   build time. The sample package `hello` contains a program and a text file.
8. **Repository.** Packages and the catalogue are embedded in the kernel image at build
   time and published to the volume at boot. There is no network fetch yet.

## Consequences

- The installed state can be checked at any time with `cat installed`, and changes
  are all-or-nothing.
- Transport integrity is checked against the catalogue. Authenticity is not: anyone who
  can change both the package and the catalogue passes every check. This is stated in
  the README.
- Dependency resolution, versions ranges and upgrade policy beyond "same name replaces
  the old files" are not implemented.

## Security implications

- SHA-256 is implemented in the kernel and checked against the standard test vectors
  on the host. A corrupted or tampered package is rejected before any file is written.
- Package content is parsed as untrusted input. Sizes are bounded before any copy, and
  file names are validated before they reach the filesystem.
- Ownership checks stop a package from overwriting the user's files or another package.
- Signatures are the missing piece. Without them, a compromised repository can
  distribute any software that passes its own digests. Signing keys and their
  verification belong to the security platform (stage 16), and this stage does not
  claim authenticity.
- Installed programs run with the same ring-3 limits as any user program. Nothing is
  granted beyond ADR 0010.

## Open questions

1. Public-key signatures on the catalogue and on packages (stage 16).
2. A network fetch path, using the virtio-net driver and a transport.
3. Dependency resolution and version constraints.
4. Upgrading and removal of packages whose files are open or running.
5. Larger packages than one 12 KiB payload.

## Validation plan

- Host unit tests: SHA-256 known-answer vectors (empty, "abc", the 448-bit two-block
  message, and an incremental update), package build and parse round trip, every
  rejection case (magic, version, name, length, payload digest, duplicate names, empty
  package), catalogue lookup and malformed lines, and registry iteration.
- QEMU boot test: publishes the repository, corrupts one byte of the package and
  checks that install refuses it, republishes, installs `hello`, runs it, reads the
  registry, removes the package, and checks that the program is gone.
