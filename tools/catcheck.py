#!/usr/bin/env python3
"""
Validates the engineering application catalogue (ADR 0015).

Usage: python3 tools/catcheck.py [catalog/engineering.txt]
Exit status 0 when every block is valid, 1 otherwise. Paths in "evidence" are resolved
relative to the repository root (the parent of tools/).

Rules:
  - Every block has exactly the required keys, no duplicates and no unknown keys.
  - id is unique and matches [a-z0-9-]{1,32}; upstream_home is an https URL.
  - status is one of the six stages; licence_verified is yes or no.
  - Any status after "planned" needs a known upstream_version and evidence.
  - "compatible" needs licence_verified yes and a test record (a path under tests/) in evidence.
  - Evidence other than "none" must name existing files.
"""
import os
import re
import sys

REQUIRED = ["id", "display", "purpose", "upstream_home", "licence", "licence_verified",
            "upstream_version", "status", "evidence"]
STATUSES = ["planned", "retrieved", "reviewed", "built", "tested", "compatible"]
ID_RE = re.compile(r"^[a-z0-9-]{1,32}$")
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def parse(text):
    """Returns (blocks, errors). Each block is a dict of key -> value plus '_line'."""
    blocks, errors = [], []
    current, start = {}, 0
    for lineno, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if line.startswith("#"):
            continue
        if line == "":
            if current:
                blocks.append((start, current))
                current = {}
            continue
        if "=" not in line:
            errors.append("line %d: expected key=value" % lineno)
            continue
        key, value = line.split("=", 1)
        if not current:
            start = lineno
        if key in current:
            errors.append("line %d: duplicate key '%s'" % (lineno, key))
            continue
        current[key] = value
    if current:
        blocks.append((start, current))
    return blocks, errors


def check_block(start, b, seen_ids):
    errors = []
    where = "block at line %d" % start
    for k in REQUIRED:
        if k not in b:
            errors.append("%s: missing key '%s'" % (where, k))
    for k in b:
        if k not in REQUIRED:
            errors.append("%s: unknown key '%s'" % (where, k))
    if errors:
        return errors

    ident = b["id"]
    where = "'%s'" % ident
    if not ID_RE.match(ident):
        errors.append("%s: invalid id" % where)
    if ident in seen_ids:
        errors.append("%s: duplicate id" % where)
    seen_ids.add(ident)
    if not b["purpose"].strip():
        errors.append("%s: empty purpose" % where)
    if not b["upstream_home"].startswith("https://"):
        errors.append("%s: upstream_home must be an https URL" % where)
    if b["licence_verified"] not in ("yes", "no"):
        errors.append("%s: licence_verified must be yes or no" % where)
    if b["status"] not in STATUSES:
        errors.append("%s: unknown status '%s'" % (where, b["status"]))
        return errors

    has_version = b["upstream_version"] not in ("", "unknown")
    evidence = [] if b["evidence"] == "none" else [p.strip() for p in b["evidence"].split(",")]
    for path in evidence:
        if not path or not os.path.isfile(os.path.join(ROOT, path)):
            errors.append("%s: evidence file missing: '%s'" % (where, path))

    rank = STATUSES.index(b["status"])
    if rank >= 1 and not has_version:
        errors.append("%s: status '%s' needs a known upstream_version" % (where, b["status"]))
    if rank >= 1 and not evidence:
        errors.append("%s: status '%s' needs evidence" % (where, b["status"]))
    if b["status"] == "compatible":
        if b["licence_verified"] != "yes":
            errors.append("%s: compatible needs licence_verified yes" % where)
        if not any(p.startswith("tests/") for p in evidence):
            errors.append("%s: compatible needs a test record under tests/ in evidence" % where)
    return errors


def check_text(text):
    """Returns (summary rows, errors)."""
    blocks, errors = parse(text)
    rows, seen = [], set()
    for start, b in blocks:
        errs = check_block(start, b, seen)
        errors.extend(errs)
        rows.append((b.get("id", "?"), b.get("status", "?"), b.get("upstream_version", "?")))
    if not blocks and not errors:
        errors.append("catalogue has no entries")
    return rows, errors


def main(argv):
    path = argv[1] if len(argv) > 1 else os.path.join(ROOT, "catalog", "engineering.txt")
    with open(path, encoding="utf-8") as f:
        rows, errors = check_text(f.read())
    if errors:
        for e in errors:
            print("catalogue error: " + e)
        print("catalogue: %d error(s)" % len(errors))
        return 1
    print("catalogue: %d entries valid" % len(rows))
    for ident, status, version in rows:
        print("  %-12s %-10s upstream %s" % (ident, status, version))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
