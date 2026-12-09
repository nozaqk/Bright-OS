# Flaky service (ADR 0006): writes one line and exits with status 3, so the service
# manager restarts it until the limit is reached. Built into a read-only blob.

    .text
    .globl _start
_start:
    movq $1, %rax              # SYS_WRITE(message, length)
    leaq msg(%rip), %rdi
    movq $(msg_end - msg), %rsi
    int $0x80
    movq $2, %rax              # SYS_EXIT(3)
    movq $3, %rdi
    int $0x80
1:  jmp 1b

    .section .rodata
msg:
    .ascii "flaky: starting\n"
msg_end:
