# ADR 0018: Polled PS/2 keyboard and an interactive shell

Status: Proposed (drafted for milestone 0.0.18, roadmap stage 18, Phase A). Pending review.

## Context

Until now Bright OS ran fixed scripts: the terminal application replayed a script, and the
boot test drove every step from the kernel. Nothing could be typed. Phase A of the
real-operating-system plan asks for keyboard input and a shell that a person can drive.
Interrupt routing (IOAPIC) is not built yet, so the keyboard must be read without IRQs.

## Decision

1. **Keyboard driver** (`kernel/ps2.c`, polled i8042). Both ports are disabled, the output buffer
   is flushed, and the configuration is written with IRQs off and translation to scan code set 1
   on. The controller and port 1 self tests must pass. The keyboard is reset (ACK, then 0xAA) and
   scanning is enabled. If the controller or keyboard does not answer, `shell_run` prints a line
   and returns, and the boot continues. Reads never block: `ps2_poll` takes bytes only while the
   status register reports one ready, and it discards mouse bytes.
2. **Translation and line editing** (`kernel/ps2_core.c`, `kernel/shell_core.c`, pure, unit tested):
   scan code set 1 to US ASCII with shift and caps lock, extended-key prefixes ignored, backspace,
   enter. The line holds at most 127 characters.
3. **Shell** (`kernel/shell.c`). Runs after the desktop, from `kmain`. It prints `shell: ready`,
   echoes what is typed, and runs these commands:
   `help`, `echo`, `ls`, `cat NAME`, `get KEY`, `set KEY VALUE`, `mem`, `uptime`, `ask TEXT`,
   `audit`, `run TOOL [ARG]`, `exit`. `exit` prints `shell: exit` and returns, which lets the
   guard-page test and the completion marker run.
4. **Security.** The shell runs as the `shell` subject of the default policy (ADR 0016): file
   read, file write and local AI query are granted; cloud AI and package installs are not. Every
   settings write and AI query is recorded in the audit file. `run` starts tools with the same
   rules as the boot-time tool runs; it does not add a permission check of its own.
5. **Testing.** Unit tests cover translation and the line editor (`make unit`). The boot test
   (`tests/qemu/run.sh`) starts QEMU with a monitor socket, and `tests/qemu/keys.py` types a
   fixed session once `shell: ready` appears in the serial log. The checks then match each
   command's output. The test types through the emulated keyboard only.

## Not in this stage

- Interrupt-driven keyboard input (needs the IOAPIC, a later stage). The shell polls and sleeps
  one tick between polls.
- Keyboards other than the PS/2 port of the i8042. USB keyboards need a USB host controller driver.
- Caps lock and shift for keys beyond the US letters, digits and common punctuation.
- Editing history, cursor movement inside a line, and job control.
- Tested on physical hardware: none. QEMU only.

## Consequences

- The shell is the first interactive surface; its commands are the same operations the boot
  test already exercises, now reachable by a person in QEMU.
- The boot test now depends on the monitor socket and `python3`. Both are checked before QEMU starts.
