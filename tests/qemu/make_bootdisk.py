#!/usr/bin/env python3
"""Wraps the FAT boot image in a GUID Partition Table disk, as a real machine boots (ADR 0022).

The boot image becomes one partition, an EFI System partition named BOOT-ESP, starting at sector
2048. The disk has a protective MBR and a primary and backup GPT, so its first sector is not a FAT
boot sector. Usage: make_bootdisk.py FAT_IMAGE OUTPUT
"""

import struct
import sys
import zlib

SECTOR = 512
FIRST_LBA = 2048
ENTRIES = 128
ENTRY_SIZE = 128
ENTRY_SECTORS = ENTRIES * ENTRY_SIZE // SECTOR
TYPE_ESP = bytes([0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
                  0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B])
UNIQUE = bytes(range(0x90, 0xA0))


def header(sectors, my, alt, entries_lba, entries_crc):
    h = bytearray(92)
    h[0:8] = b"EFI PART"
    struct.pack_into("<IIII", h, 8, 0x00010000, 92, 0, 0)
    struct.pack_into("<QQQQ", h, 24, my, alt, 2 + ENTRY_SECTORS, sectors - 1 - ENTRY_SECTORS - 1)
    h[56:72] = bytes(range(0x30, 0x40))
    struct.pack_into("<QIII", h, 72, entries_lba, ENTRIES, ENTRY_SIZE, entries_crc)
    struct.pack_into("<I", h, 16, zlib.crc32(bytes(h)) & 0xFFFFFFFF)
    return bytes(h).ljust(SECTOR, b"\x00")


def main():
    if len(sys.argv) != 3:
        print("usage: make_bootdisk.py FAT_IMAGE OUTPUT", file=sys.stderr)
        return 2
    with open(sys.argv[1], "rb") as f:
        fat = f.read()
    if len(fat) % SECTOR != 0:
        print("FAT image is not a whole number of sectors", file=sys.stderr)
        return 2
    fat_sectors = len(fat) // SECTOR
    sectors = FIRST_LBA + fat_sectors + ENTRY_SECTORS + 2

    entry = bytearray(ENTRY_SIZE)
    entry[0:16] = TYPE_ESP
    entry[16:32] = UNIQUE
    struct.pack_into("<QQQ", entry, 32, FIRST_LBA, FIRST_LBA + fat_sectors - 1, 0)
    entry[56:56 + 2 * 8] = "BOOT-ESP".encode("utf-16-le")
    ents = bytes(entry) + bytes(ENTRIES * ENTRY_SIZE - ENTRY_SIZE)
    crc = zlib.crc32(ents) & 0xFFFFFFFF

    mbr = bytearray(SECTOR)
    mbr[0x1BE:0x1BE + 16] = struct.pack("<B3sB3sII", 0x00, b"\x00\x02\x00", 0xEE, b"\xff\xff\xff", 1,
                                       sectors - 1)
    mbr[510:512] = b"\x55\xaa"

    img = bytearray(sectors * SECTOR)
    img[0:SECTOR] = mbr
    img[SECTOR:2 * SECTOR] = header(sectors, 1, sectors - 1, 2, crc)
    img[2 * SECTOR:(2 + ENTRY_SECTORS) * SECTOR] = ents
    backup = sectors - 1 - ENTRY_SECTORS
    img[backup * SECTOR:(backup + ENTRY_SECTORS) * SECTOR] = ents
    img[(sectors - 1) * SECTOR:sectors * SECTOR] = header(sectors, sectors - 1, 1, backup, crc)
    img[FIRST_LBA * SECTOR:FIRST_LBA * SECTOR + len(fat)] = fat
    with open(sys.argv[2], "wb") as f:
        f.write(img)
    print("boot disk: %d sectors" % sectors)
    return 0


if __name__ == "__main__":
    sys.exit(main())
