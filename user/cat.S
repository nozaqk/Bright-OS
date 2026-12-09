# cat NAME: prints a file's contents (ADR 0010). Entry: 0(%rsp) holds the name pointer.
# SYS_FS_READ(name, offset, buffer, length) returns the bytes read, 0 at end of file, or -errno.

    .text
    .globl _start
_start:
    movq (%rsp), %r12              # name pointer
    xorq %r13, %r13                # file offset
1:  movq $6, %rax                  # SYS_FS_READ(name, offset, buffer, 128)
    movq %r12, %rdi
    movq %r13, %rsi
    leaq -256(%rsp), %rdx
    movq $128, %r10
    int $0x80
    testq %rax, %rax
    js 3f                          # error
    jz 2f                          # end of file
    movq %rax, %r14                # bytes read
    movq $1, %rax                  # SYS_WRITE(buffer, count)
    leaq -256(%rsp), %rdi
    movq %r14, %rsi
    int $0x80
    addq %r14, %r13
    jmp 1b
2:  movq $2, %rax                  # SYS_EXIT(0)
    xorq %rdi, %rdi
    int $0x80
3:  movq $1, %rax                  # SYS_WRITE(message, length)
    leaq msg(%rip), %rdi
    movq $(msg_end - msg), %rsi
    int $0x80
    movq $2, %rax                  # SYS_EXIT(1)
    movq $1, %rdi
    int $0x80
4:  jmp 4b

    .section .rodata
msg:
    .ascii "cat: error\n"
msg_end:
