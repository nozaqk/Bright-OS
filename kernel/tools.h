#ifndef BRIGHT_TOOLS_H
#define BRIGHT_TOOLS_H

/* Built-in tools (ADR 0010): installs their images on the volume as BRX1 files. */

/* Writes each tool's BRX1 image to the mounted volume, replacing older copies. Halts on failure. */
void tools_install(void);

#endif
