# Client service (ADR 0006): sends one message on handle 0, then exits with status 0.
# Retries while the endpoint is full (-EAGAIN). Built into a read-only blob.

    .text
    .globl _start
_start:
1:  movq $3, %rax              # SYS_SEND(handle 0, message, length)
    xorq %rdi, %rdi
    leaq msg(%rip), %rsi
    movq $(msg_end - msg), %rdx
    int $0x80
    testq %rax, %rax
    js 1b                      # full or busy: try again
    movq $2, %rax              # SYS_EXIT(0)
    xorq %rdi, %rdi
    int $0x80
2:  jmp 2b

    .section .rodata
msg:
    .ascii "hello over ipc\n"
msg_end:
