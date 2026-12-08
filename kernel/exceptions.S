/*
 * CPU exception entry stubs (vectors 0..31) for Bright Kernel 0.0.3.
 * Each stub builds the same frame for exception_dispatch(uint64_t *frame):
 *   frame[0] = vector, frame[1] = error code (0 if the CPU pushes none),
 *   frame[2] = rip, frame[3] = cs, frame[4] = rflags.
 */

    .section .text, "ax", @progbits

    .macro EXC_NOERR n
    .global exc_\n
    .type exc_\n, @function
exc_\n:
    pushq $0
    pushq $\n
    jmp exc_common
    .endm

    .macro EXC_ERR n
    .global exc_\n
    .type exc_\n, @function
exc_\n:
    pushq $\n
    jmp exc_common
    .endm

    EXC_NOERR 0
    EXC_NOERR 1
    EXC_NOERR 2
    EXC_NOERR 3
    EXC_NOERR 4
    EXC_NOERR 5
    EXC_NOERR 6
    EXC_NOERR 7
    EXC_ERR   8
    EXC_NOERR 9
    EXC_ERR   10
    EXC_ERR   11
    EXC_ERR   12
    EXC_ERR   13
    EXC_ERR   14
    EXC_NOERR 15
    EXC_NOERR 16
    EXC_ERR   17
    EXC_NOERR 18
    EXC_NOERR 19
    EXC_NOERR 20
    EXC_ERR   21
    EXC_NOERR 22
    EXC_NOERR 23
    EXC_NOERR 24
    EXC_NOERR 25
    EXC_NOERR 26
    EXC_NOERR 27
    EXC_NOERR 28
    EXC_NOERR 29
    EXC_ERR   30
    EXC_NOERR 31

exc_common:
    movq %rsp, %rdi
    andq $-16, %rsp
    call exception_dispatch
1:  cli
    hlt
    jmp 1b

    .size exc_common, . - exc_common

    .section .rodata, "a", @progbits
    .global exc_table
    .align 8
exc_table:
    .quad exc_0,  exc_1,  exc_2,  exc_3,  exc_4,  exc_5,  exc_6,  exc_7
    .quad exc_8,  exc_9,  exc_10, exc_11, exc_12, exc_13, exc_14, exc_15
    .quad exc_16, exc_17, exc_18, exc_19, exc_20, exc_21, exc_22, exc_23
    .quad exc_24, exc_25, exc_26, exc_27, exc_28, exc_29, exc_30, exc_31

    .section .note.GNU-stack, "", @progbits
