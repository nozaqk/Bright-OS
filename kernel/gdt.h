#ifndef BRIGHT_GDT_H
#define BRIGHT_GDT_H

#define BRIGHT_GDT_CODE64 0x08  /* 64-bit kernel code segment */
#define BRIGHT_GDT_DATA   0x10  /* kernel data segment */

/* Loads the kernel's own GDT and reloads CS, DS, ES, SS, FS and GS. Call before interrupts are enabled. */
void bright_gdt_install(void);

#endif
