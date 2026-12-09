# ls: prints "NAME SIZE" for each file on the volume (ADR 0010).
# SYS_FS_LIST(index, buffer, capacity) returns the line length, 0 after the last entry, or -errno.

    .text
    .globl _start
_start:
    xorq %r12, %r12                # entry index
1:  movq $5, %rax                  # SYS_FS_LIST(index, buffer, 128)
    movq %r12, %rdi
    leaq -128(%rsp), %rsi          # buffer below the argument slot
    movq $128, %rdx
    int $0x80
    testq %rax, %rax
    js 3f                          # error
    jz 2f                          # no more entries
    movq %rax, %r13                # line length
    movq $1, %rax                  # SYS_WRITE(buffer, length)
    leaq -128(%rsp), %rdi
    movq %r13, %rsi
    int $0x80
    incq %r12
    jmp 1b
2:  movq $2, %rax                  # SYS_EXIT(0)
    xorq %rdi, %rdi
    int $0x80
3:  movq $2, %rax                  # SYS_EXIT(1)
    movq $1, %rdi
    int $0x80
4:  jmp 4b
