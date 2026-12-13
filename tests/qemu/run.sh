#!/bin/sh
# Bright OS 0.0.22 QEMU boot test.
#
# Builds the image, places BOOTX64.EFI and KERNEL.BIN on a FAT ESP, boots it under
# OVMF in QEMU, waits for the kernel's milestone marker on the serial port, then
# checks the serial log. The kernel halts by design, so QEMU is stopped by this script.
#
# Environment overrides: OVMF_CODE, OVMF_VARS_SRC, QEMU_TIMEOUT (seconds), QEMU_MEM (default 256M).

set -eu

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD="$ROOT/build"
OVMF_CODE="${OVMF_CODE:-/usr/share/OVMF/OVMF_CODE_4M.fd}"
OVMF_VARS_SRC="${OVMF_VARS_SRC:-/usr/share/OVMF/OVMF_VARS_4M.fd}"
TIMEOUT="${QEMU_TIMEOUT:-120}"
QEMU_MEM="${QEMU_MEM:-256M}"
ESP="$BUILD/esp.img"
LOG="$BUILD/qemu-serial.log"
DONE_MARKER="controlled halt: milestone 0.0.22 complete"
DISK="$BUILD/disk.img"

for tool in qemu-system-x86_64 mformat mmd mcopy dd make grep python3; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "FAIL: missing tool: $tool" >&2
        exit 2
    fi
done
if [ ! -f "$OVMF_CODE" ] || [ ! -f "$OVMF_VARS_SRC" ]; then
    echo "FAIL: OVMF firmware not found ($OVMF_CODE)" >&2
    exit 2
fi

make -C "$ROOT" --no-print-directory all

rm -f "$ESP" "$LOG" "$DISK" "$BUILD/boot.img" "$BUILD/fat.img"
dd if=/dev/zero of="$ESP" bs=1M count=64 status=none
mformat -i "$ESP" -F -v BRIGHTOS ::
mmd -i "$ESP" ::/EFI ::/EFI/BOOT ::/BRIGHT
mcopy -i "$ESP" "$BUILD/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$ESP" "$BUILD/KERNEL.BIN" ::/BRIGHT/KERNEL.BIN
# The boot medium is a GPT disk with the FAT image as its EFI System partition (ADR 0022).
BOOTDISK="$BUILD/boot.img"
python3 -I "$ROOT/tests/qemu/make_bootdisk.py" "$ESP" "$BOOTDISK"
BOOT_SUM_BEFORE=$(sha256sum "$BOOTDISK" | cut -d' ' -f1)
cp "$OVMF_VARS_SRC" "$BUILD/OVMF_VARS.fd"
# 4 MiB raw disk (8192 sectors) for virtio-blk; created zeroed, so the first boot formats it.
dd if=/dev/zero of="$DISK" bs=512 count=8192 status=none
# 4 MiB SATA disk with a GPT and a BRIGHT-TEST partition (ADR 0019), created fresh each run.
SATA="$BUILD/sata.img"
python3 -I "$ROOT/tests/qemu/make_sata.py" "$SATA"
# Second SATA disk: 2 MiB, zeroed, no partition table. The installer must not touch it (ADR 0021).
SATA2="$BUILD/data.img"
dd if=/dev/zero of="$SATA2" bs=512 count=4096 status=none
# Third SATA disk: a small FAT volume with no partition table (ADR 0021's FAT rule).
FAT="$BUILD/fat.img"
dd if=/dev/zero of="$FAT" bs=512 count=4096 status=none
mformat -i "$FAT" -v BRIGHTFAT ::

rm -f "$BUILD/qemu-monitor.sock"
qemu-system-x86_64 \
    -machine q35 -accel tcg -cpu qemu64 -m "$QEMU_MEM" -display none -no-reboot \
    -device virtio-rng-pci \
    -drive file="$DISK",if=none,id=disk0,format=raw \
    -device virtio-blk-pci,drive=disk0,vectors=0,disable-modern=on \
    -drive file="$SATA",if=none,id=sata0,format=raw \
    -device ahci,id=ahci0 \
    -device ide-hd,drive=sata0,bus=ahci0.0 \
    -drive file="$SATA2",if=none,id=sata1,format=raw \
    -device ide-hd,drive=sata1,bus=ahci0.1 \
    -drive file="$FAT",if=none,id=sata2,format=raw \
    -device ide-hd,drive=sata2,bus=ahci0.2 \
    -netdev user,id=net0 \
    -device virtio-net-pci,netdev=net0,vectors=0,disable-modern=on \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$BUILD/OVMF_VARS.fd" \
    -drive format=raw,file="$BOOTDISK" \
    -monitor unix:"$BUILD/qemu-monitor.sock",server,nowait \
    -serial file:"$LOG" >/dev/null 2>&1 &
QPID=$!
# Types the shell test commands through the QEMU monitor once the shell reports ready (ADR 0018).
python3 -I "$ROOT/tests/qemu/keys.py" "$LOG" "$BUILD/qemu-monitor.sock" >"$BUILD/keys.txt" 2>&1 &
KPID=$!

waited=0
while [ "$waited" -lt "$TIMEOUT" ]; do
    if [ -f "$LOG" ] && grep -qF "$DONE_MARKER" "$LOG"; then
        break
    fi
    sleep 1
    waited=$((waited + 1))
done
kill "$QPID" 2>/dev/null || true
wait "$QPID" 2>/dev/null || true
kill "$KPID" 2>/dev/null || true
wait "$KPID" 2>/dev/null || true

fail=0
# The installer must have left a valid layout on the disk, checked independently of the kernel.
if ! python3 -I "$ROOT/tests/qemu/check_sata.py" "$SATA" "$SATA2"; then
    fail=1
fi
if [ "$(sha256sum "$BOOTDISK" | cut -d' ' -f1)" = "$BOOT_SUM_BEFORE" ]; then
    echo "PASS: boot disk unchanged by the installer"
else
    echo "FAIL: boot disk unchanged by the installer"
    fail=1
fi
check() {
    if [ -f "$LOG" ] && grep -qF -- "$1" "$LOG"; then
        echo "PASS: $1"
    else
        echo "FAIL: $1"
        fail=1
    fi
}

check_re() {
    if [ -f "$LOG" ] && grep -qE -- "$1" "$LOG"; then
        echo "PASS: /$1/"
    else
        echo "FAIL: /$1/"
        fail=1
    fi
}

echo "--- artifacts"
for f in "$BUILD/BOOTX64.EFI" "$BUILD/KERNEL.BIN"; do
    if [ -s "$f" ]; then echo "PASS: built $(basename "$f")"; else echo "FAIL: missing $f"; fail=1; fi
done

echo "--- boot log ($LOG, QEMU memory $QEMU_MEM)"
check "Bright Boot 0.0.22: starting"
check "Bright Boot: kernel loaded at 0x200000"
check "Bright OS 0.0.22 kernel"
check "boot info: OK (layout 4, loader 0.0.22)"
check "kernel image: loaded at 0x0000000000200000"
check_re "cpu vendor: [A-Za-z]{12}"
check_re "cpu brand: [^ ].*"
check_re "memory map: [1-9][0-9]* ranges"
check_re "frames: usable [0-9]+ MiB, free [0-9]+ MiB, bitmap [0-9]+ bytes at 0x[0-9a-f]+"
check_re "pmm: self-test PASS \([0-9]+ frames\)"
check "paging: kernel tables active"
check "paging: read/write check PASS"
check_re "lapic: timer calibrated, [0-9]+ counts per 10 ms, base 0x[0-9a-f]+"
check "sched: threads ready (4)"
check "sched: sleep 50 ticks PASS"
check_re "sched: round robin PASS \\(threads 2 and 3, counts [0-9]+ and [0-9]+\\)"
check_re "timer: [0-9]+ ticks at 1 kHz"
check_re "paging: write to guard page faulted at 0x[0-9a-f]+ \\(error 0x0*2\\)"
check "paging: guard page fault PASS"
check "gdt: kernel and user segments, TSS loaded"
check "process: exit 0"
check "user: hello from ring 3"
check_re "process: killed by vector 14 at rip 0x[0-9a-f]+, cr2 0x0000000000200000, error 0x0000000000000007"
check "user: processes finished"
check "service: started logger"
check "service: started client"
check "service: started flaky"
check "hello over ipc"
check "service: client exited with status 0"
check "service: restarting flaky (restart 1 of 2)"
check "service: restarting flaky (restart 2 of 2)"
check "service: flaky failed: restart limit (2) reached"
check "services: client delivered, flaky restart limit enforced"
check_re "pci: [0-9]+ functions on bus 0"
check_re "pci: bus 0 dev [0-9]+ fn [0-9]+ vendor 0x0*1af4 device 0x0*1005"
check_re "driver: virtio-rng bound to bus 0 dev [0-9]+ fn 0"
check "virtio-rng: PASS (32 bytes, two reads differ)"
check_re "memory: total [0-9]+ MiB, usable [0-9]+ MiB, map entries [0-9]+"
check_re "driver: virtio-blk bound to bus 0 dev [0-9]+ fn 0"
check_re "block: capacity 8192 sectors"
check_re "fs: (formatted new volume, generation 1|mounted generation [0-9]+)"
check "fs: uncommitted write invisible after remount: PASS"
check_re "fs: recovered generation [0-9]+ after corrupt newest superblock: PASS"
check_re "fs: round trip PASS \\(delta, 700 bytes, generation [0-9]+\\)"
check_re "driver: virtio-net bound to bus 0 dev [0-9]+ fn 0"
check_re "net: mac ([0-9a-f]{2}:){5}[0-9a-f]{2} ip 10\\.0\\.2\\.15"
check_re "arp: 10\\.0\\.2\\.2 is at ([0-9a-f]{2}:){5}[0-9a-f]{2}"
check "net: ARP resolution PASS"
check "tools: installed 3 BRX1 images"
check "hello from bright"
check "alpha 23"
check "delta 700"
check "alpha: committed state"
check "cat: error"
check "exec: nosuch: not found"
check "repo: published 2 files"
check "pkg: tampered repository file rejected: PASS"
check "pkg: installed hello 1.0 (2 files)"
check "hello from package"
check "hello 1.0 hello.txt"
check "hello package 1.0 file"
check "pkg: removed hello 1.0 (2 files)"
check "exec: hello: not found"
check_re "desktop: framebuffer [0-9]+x[0-9]+ 32bpp, (BGR|RGB), stride [0-9]+ pixels"
check "wm: raise PASS (focus 1, 4 windows)"
check "gfx: pixel readback PASS"
check_re "text: glyph 'F' readback PASS \\([0-9]+ pixels\\)"
check_re "app files: settings +24 B"
check "app terminal: > get theme"
check "app terminal: theme = light"
check "app terminal: saved theme=dark"
check "app terminal: theme = dark"
check "app terminal: unknown command: nosuch"
check "app settings: theme = dark"
check_re "app monitor: memory: [0-9]+ MiB free"
check "terminal: script ran, theme set to dark"
check "desktop: session ready, taskbar and 4 windows drawn"
check "app terminal: > ask what is bright"
check "app terminal: ai: test provider: no model loaded"
check "app terminal: > cloud ask what is bright"
check "app terminal: ai: denied (deny-permission)"
check_re "[0-9]+ audit entries"
check "audit: terminal query allow local-test"
check "audit: terminal cloud deny-permission -"
check "audit: terminal fs-write allow settings"
check "security: install denied (deny-permission): hello"
check "audit: reader install deny-permission hello"
check "audit: installer install allow hello"
check "audit: installer remove allow hello"
check "installer: fresh volume, installed 0.0.22"
check "first boot: setup complete"
check "update: staged 0.0.23 (payload hello.bpk matches its catalogue digest, simulated release)"
check "update: trial boot 0.0.23"
check "update: attempt 1 of 3"
check "update: attempt 3 of 3"
check "recovery: staged 0.0.23 failed its trial boots, rolled back to 0.0.22"
check "update: rollback restored 0.0.22 PASS"
check "shell: ready"
check "shell> echo shell-ok"
check_re "^shell-ok.?$"
check "unknown command: bogus"
check "saved theme=dark"
check_re "^theme = dark.?$"
check_re "^memory: [0-9]+ MiB free of [0-9]+ MiB.?$"
check_re "^uptime: [0-9]+ s.?$"
check "ai: test provider: no model loaded"
check "shell ai-query allow local-test"
check_re "^tool-ok.?$"
check "shell: exit"
check "sata: disk 0 QEMU HARDDISK, capacity 8192 sectors"
check "sata: disk 1 QEMU HARDDISK, capacity 4096 sectors"
check "sata: no valid partition table, self-test skipped"
check "gpt: disk 0 partition BRIGHT-TEST lba 2048..4095"
check "sata: test partition marker ok"
check "sata: write to LBA 0 refused (outside BRIGHT-TEST)"
check "sata: write test PASS at lba 2049"
check "disk 0: QEMU HARDDISK, 8192 sectors"
check "disk 1: QEMU HARDDISK, 4096 sectors"
check "disk 2: QEMU HARDDISK, 4096 sectors"
check "  1 BRIGHT-TEST 2048..4095"
check "  no valid partition table"
check "  holds a FAT volume: not erasable by this installer"
check "install: disk 2 holds a FAT volume and cannot be erased by this installer"
check "disk 3: QEMU HARDDISK, 133154 sectors, boot disk"
check "  1 BOOT-ESP 2048..133119"
check "boot device: sata, pci 31.2 port 0"
check "install: disk 3 is the boot disk and cannot be erased"
check "install: choose a disk with: install N (see disks)"
check "install: disk 1 QEMU HARDDISK, 4096 sectors. Erasing it removes:"
check "install: to erase it, type: install erase disk 1 QEMU HARDDISK 4096"
check "install: confirmation does not match, nothing was written"
check "install: partitions written and verified"
check "  1 BRIGHT-ESP 2048..4095"
check "  2 BRIGHT-VOL 4096..8158"
check "installer disk-write allow disk0"
check "$DONE_MARKER"


if [ -f "$LOG" ] && grep -qF "KERNEL PANIC" "$LOG"; then
    echo "FAIL: kernel panic present in log"
    fail=1
fi

if [ "$fail" -eq 0 ]; then
    echo "RESULT: PASS (QEMU+OVMF boot, milestone 0.0.22, memory $QEMU_MEM)"
else
    echo "RESULT: FAIL — see $LOG"
fi
exit "$fail"
