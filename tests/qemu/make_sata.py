#!/usr/bin/env python3
"""Creates the SATA test disk for the boot test (ADR 0019).

A 4 MiB raw image with a protective MBR, a primary and backup GUID Partition Table, and one
partition named BRIGHT-TEST (sectors 2048..4095) whose first sector carries a marker. The
kernel writes only inside a partition with that name. Usage: make_sata.py OUTPUT
"""

import struct
import sys
import zlib

SECTORS = 8192
SECTOR = 512
ENTRIES = 128
ENTRY_SIZE = 128
ENTRY_SECTORS = ENTRIES * ENTRY_SIZE // SECTOR
FIRST_USABLE = 2 + ENTRY_SECTORS
LAST_USABLE = SECTORS - 1 - ENTRY_SECTORS - 1
TYPE_GUID = bytes.fromhex("42524947485454455354000000000001")
UNIQUE_GUID = bytes.fromhex("0102030405060708090a0b0c0d0e0f10")
MARKER = b"BRIGHT-SATA-TEST\n"


def entries_bytes():
    out = bytearray(ENTRIES * ENTRY_SIZE)
    name = "BRIGHT-TEST".encode("utf-16-le").ljust(72, b"\x00")
    entry = TYPE_GUID + UNIQUE_GUID + struct.pack("<QQQ", 2048, 4095, 0) + name
    out[0:len(entry)] = entry
    return bytes(out)


def header(my_lba, alt_lba, entries_lba, entries_crc):
    h = bytearray(92)
    h[0:8] = b"EFI PART"
    struct.pack_into("<IIIIQQQQ16sQIII", h, 8,
                     0x00010000, 92, 0, 0,
                     my_lba, alt_lba, FIRST_USABLE, LAST_USABLE,
                     bytes(range(16)), entries_lba, ENTRIES, ENTRY_SIZE, entries_crc)
    struct.pack_into("<I", h, 16, zlib.crc32(bytes(h)) & 0xFFFFFFFF)
    return bytes(h)


def protective_mbr():
    mbr = bytearray(SECTOR)
    entry = struct.pack("<B3sB3sII", 0x00, b"\x00\x02\x00", 0xEE, b"\xff\xff\xff", 1, SECTORS - 1)
    mbr[0x1BE:0x1BE + 16] = entry
    mbr[510:512] = b"\x55\xaa"
    return bytes(mbr)


def main():
    if len(sys.argv) != 2:
        print("usage: make_sata.py OUTPUT", file=sys.stderr)
        return 2
    img = bytearray(SECTORS * SECTOR)
    ents = entries_bytes()
    crc = zlib.crc32(ents) & 0xFFFFFFFF
    img[0:SECTOR] = protective_mbr()
    img[SECTOR:2 * SECTOR] = header(1, SECTORS - 1, 2, crc).ljust(SECTOR, b"\x00")
    img[2 * SECTOR:(2 + ENTRY_SECTORS) * SECTOR] = ents
    backup_entries_lba = SECTORS - 1 - ENTRY_SECTORS
    img[backup_entries_lba * SECTOR:(backup_entries_lba + ENTRY_SECTORS) * SECTOR] = ents
    img[(SECTORS - 1) * SECTOR:SECTORS * SECTOR] = header(SECTORS - 1, 1, backup_entries_lba, crc).ljust(SECTOR, b"\x00")
    img[2048 * SECTOR:2048 * SECTOR + len(MARKER)] = MARKER
    with open(sys.argv[1], "wb") as f:
        f.write(img)
    return 0


if __name__ == "__main__":
    sys.exit(main())
