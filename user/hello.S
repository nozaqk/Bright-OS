# hello: the sample package's program (ADR 0011). Prints one line and exits 0.

    .text
    .globl _start
_start:
    movq $1, %rax                  # SYS_WRITE(message, length)
    leaq msg(%rip), %rdi
    movq $(msg_end - msg), %rsi
    int $0x80
    movq $2, %rax                  # SYS_EXIT(0)
    xorq %rdi, %rdi
    int $0x80
1:  jmp 1b

    .section .rodata
msg:
    .ascii "hello from package\n"
msg_end:
