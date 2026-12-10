#!/usr/bin/env python3
"""Negative and positive tests for tools/catcheck.py (ADR 0015). Run: python3 tests/catalogue/test_catcheck.py"""
import importlib.util
import os
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
spec = importlib.util.spec_from_file_location("catcheck", os.path.join(ROOT, "tools", "catcheck.py"))
cc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cc)

BASE = {
    "id": "demo",
    "display": "Demo",
    "purpose": "Test entry.",
    "upstream_home": "https://example.org/",
    "licence": "MIT",
    "licence_verified": "no",
    "upstream_version": "unknown",
    "status": "planned",
    "evidence": "none",
}

failures = 0
checks = 0


def block(**over):
    d = dict(BASE)
    d.update(over)
    return "\n".join("%s=%s" % (k, v) for k, v in d.items()) + "\n"


def expect(name, text, ok):
    global failures, checks
    checks += 1
    _, errors = cc.check_text(text)
    passed = (not errors) == ok
    if not passed:
        failures += 1
        print("FAIL %s: errors=%r" % (name, errors))
    else:
        print("PASS %s" % name)


# Positive cases.
expect("valid planned entry", block(), True)
expect("two valid entries", block() + "\n" + block(id="other"), True)
expect("comments and blank lines ignored", "# note\n\n" + block(), True)

# Structure.
expect("missing key", "\n".join(l for l in block().splitlines() if not l.startswith("licence=")) + "\n", False)
expect("unknown key", block() + "extra=1\n", False)
expect("duplicate key", block() + "licence=MIT\n", False)
expect("duplicate id", block() + "\n" + block(), False)
expect("bad id characters", block(id="Bad_Id"), False)
expect("id too long", block(id="a" * 33), False)
expect("http home", block(upstream_home="http://example.org/"), False)
expect("empty purpose", block(purpose="  "), False)
expect("bad licence_verified", block(licence_verified="maybe"), False)
expect("unknown status", block(status="shipped"), False)
expect("empty catalogue", "# nothing\n", False)
expect("line without equals", block() + "oops\n", False)

# Progression rules.
expect("retrieved without version", block(status="retrieved", evidence="catalog/engineering.txt"), False)
expect("retrieved without evidence", block(status="retrieved", upstream_version="1.0"), False)
expect("retrieved with evidence and version", block(status="retrieved", upstream_version="1.0",
                                                    evidence="catalog/engineering.txt"), True)
expect("evidence file missing", block(status="retrieved", upstream_version="1.0",
                                      evidence="does/not/exist.txt"), False)
expect("compatible without licence verification", block(status="compatible", upstream_version="1.0",
                                                        evidence="tests/catalogue/test_catcheck.py",
                                                        licence_verified="no"), False)
expect("compatible without a test record", block(status="compatible", upstream_version="1.0",
                                                 evidence="catalog/engineering.txt",
                                                 licence_verified="yes"), False)
expect("compatible with test record", block(status="compatible", upstream_version="1.0",
                                            evidence="tests/catalogue/test_catcheck.py",
                                            licence_verified="yes"), True)
expect("compatible with missing test record", block(status="compatible", upstream_version="1.0",
                                                    evidence="tests/catalogue/missing.py",
                                                    licence_verified="yes"), False)
expect("tested with full evidence", block(status="tested", upstream_version="1.0",
                                          evidence="catalog/engineering.txt", licence_verified="yes"), True)

# main(): the real catalogue passes, and a bad file gives exit status 1.
checks += 1
if cc.main(["catcheck", os.path.join(ROOT, "catalog", "engineering.txt")]) != 0:
    failures += 1
    print("FAIL real catalogue")
else:
    print("PASS real catalogue")
with tempfile.TemporaryDirectory() as d:
    bad = os.path.join(d, "bad.txt")
    with open(bad, "w") as f:
        f.write(block(status="compatible"))
    checks += 1
    if cc.main(["catcheck", bad]) != 1:
        failures += 1
        print("FAIL bad file exit status")
    else:
        print("PASS bad file exit status")

print("catalogue tests: %d checks, %d failures" % (checks, failures))
sys.exit(1 if failures else 0)
