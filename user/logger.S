# Logger service (ADR 0006): receives messages on handle 0 and writes each one.
# Position-independent; built by the Makefile into a read-only blob.
# Syscalls: int 0x80, rax = number, rdi/rsi/rdx = arguments (docs/interfaces/syscall-v1.md).

    .text
    .globl _start
_start:
1:  movq $4, %rax              # SYS_RECV(handle 0, buffer, 64)
    xorq %rdi, %rdi
    leaq -128(%rsp), %rsi      # buffer in the stack page
    movq $64, %rdx
    int $0x80
    testq %rax, %rax
    js 2f                      # negative: error
    movq %rax, %rcx            # message length
    movq $1, %rax              # SYS_WRITE(buffer, length)
    leaq -128(%rsp), %rdi
    movq %rcx, %rsi
    int $0x80
    jmp 1b
2:  movq $2, %rax              # SYS_EXIT(1)
    movq $1, %rdi
    int $0x80
3:  jmp 3b
