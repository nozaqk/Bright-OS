# echo: writes its argument followed by a newline (ADR 0010).
# Entry: 0(%rsp) holds the argument pointer, a NUL-terminated string.

    .text
    .globl _start
_start:
    movq (%rsp), %r12              # argument pointer
    xorq %r13, %r13                # length
1:  cmpb $0, (%r12,%r13)
    je 2f
    incq %r13
    jmp 1b
2:  movq $1, %rax                  # SYS_WRITE(argument, length)
    movq %r12, %rdi
    movq %r13, %rsi
    int $0x80
    movq $1, %rax                  # SYS_WRITE(newline, 1)
    leaq nl(%rip), %rdi
    movq $1, %rsi
    int $0x80
    movq $2, %rax                  # SYS_EXIT(0)
    xorq %rdi, %rdi
    int $0x80
3:  jmp 3b

    .section .rodata
nl: .ascii "\n"
