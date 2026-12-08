/*
 * Bright Kernel entry point (milestone 0.0.1).
 * Called by Bright Boot with the BrightBootInfo pointer in %rdi (System V ABI).
 * The loader guarantees stack_top at offset 48 is 16-byte aligned.
 */

    .section .text.boot, "ax", @progbits
    .global _start
    .type _start, @function

_start:
    cli
    testq %rdi, %rdi
    jz 2f                   /* no boot information: halt (kmain cannot report) */
    movq 48(%rdi), %rsp     /* switch to the loader-provided kernel stack */
    xorq %rbp, %rbp
    call kmain              /* kmain(const BrightBootInfo *) never returns */

2:  cli
1:  hlt
    jmp 1b

    .size _start, . - _start
