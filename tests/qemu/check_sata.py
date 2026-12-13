#!/usr/bin/env python3
"""Host-side check of the SATA disk image after the boot test (ADR 0020).

Parses the image's GUID Partition Table independently of the kernel: the primary header and
entries must verify, the partitions must be BRIGHT-ESP at 2048 and BRIGHT-VOL at 4096, the
test partition must be gone, and the volume marker must be on disk. Usage: check_sata.py IMAGE DATA_IMAGE
The second image is the disk the installer must not touch: it must still be all zeros.
Exits 1 if any check fails.
"""

import struct
import sys
import zlib

SECTOR = 512


def read_sector(img, lba):
    return img[lba * SECTOR:(lba + 1) * SECTOR]


def main():
    if len(sys.argv) != 3:
        print("usage: check_sata.py IMAGE DATA_IMAGE", file=sys.stderr)
        return 2
    with open(sys.argv[1], "rb") as f:
        img = f.read()
    with open(sys.argv[2], "rb") as f:
        other = f.read()
    ok = True

    def check(cond, label):
        nonlocal ok
        print(("PASS: " if cond else "FAIL: ") + label)
        ok = ok and cond

    hdr = read_sector(img, 1)
    check(hdr[0:8] == b"EFI PART", "host: primary GPT signature")
    hsize = struct.unpack_from("<I", hdr, 12)[0]
    want = struct.unpack_from("<I", hdr, 16)[0]
    raw = bytearray(hdr[:hsize])
    raw[16:20] = b"\x00\x00\x00\x00"
    check(zlib.crc32(bytes(raw)) & 0xFFFFFFFF == want, "host: primary header CRC")
    count, esize, ecrc = struct.unpack_from("<III", hdr, 80)
    entries = img[2 * SECTOR:2 * SECTOR + count * esize]
    check(zlib.crc32(entries) & 0xFFFFFFFF == ecrc, "host: entry array CRC")

    names = []
    for k in range(count):
        e = entries[k * esize:(k + 1) * esize]
        if e[0:16] == b"\x00" * 16:
            continue
        first, last = struct.unpack_from("<QQ", e, 32)
        name = e[56:128].decode("utf-16-le").rstrip("\x00")
        names.append((name, first, last))
    print("host: partitions %s" % ", ".join("%s %d..%d" % n for n in names))
    check(names == [("BRIGHT-ESP", 2048, 4095), ("BRIGHT-VOL", 4096, 8158)],
          "host: partition table is BRIGHT-ESP and BRIGHT-VOL")

    backup = read_sector(img, len(img) // SECTOR - 1)
    check(backup[0:8] == b"EFI PART", "host: backup GPT header in the last sector")
    check(read_sector(img, 4096)[0:15] == b"BRIGHT-INSTALL\n"[:15], "host: volume marker at lba 4096")
    check(all(n[0] != "BRIGHT-TEST" for n in names), "host: test partition removed")
    check(img[510:512] == b"\x55\xaa", "host: protective MBR signature")
    check(other == bytes(len(other)), "host: second disk untouched (all zeros)")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
