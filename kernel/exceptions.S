/*
 * CPU exception and interrupt entry stubs for Bright Kernel 0.0.5 (ADR 0004, ADR 0005).
 * Every stub ends in exc_common or irq_common, which push the same frame:
 *   frame[0..14] = r15 .. rax (saved registers), frame[15] = vector,
 *   frame[16] = error code (0 if the CPU pushes none),
 *   frame[17..21] = rip, cs, rflags, rsp, ss (pushed by the CPU).
 * The handler returns the frame to resume, which is how a thread switch happens.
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
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %rbx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, %rdi
    andq $-16, %rsp
    call exception_dispatch
    movq %rax, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rbx
    popq %rdx
    popq %rcx
    popq %rax
    addq $16, %rsp
    iretq

    .size exc_common, . - exc_common

    .section .rodata, "a", @progbits
    .global exc_table
    .align 8
exc_table:
    .quad exc_0,  exc_1,  exc_2,  exc_3,  exc_4,  exc_5,  exc_6,  exc_7
    .quad exc_8,  exc_9,  exc_10, exc_11, exc_12, exc_13, exc_14, exc_15
    .quad exc_16, exc_17, exc_18, exc_19, exc_20, exc_21, exc_22, exc_23
    .quad exc_24, exc_25, exc_26, exc_27, exc_28, exc_29, exc_30, exc_31

/* ---- External interrupts and software vectors 32..255 (ADR 0004) ----
 * Stub frame: 15 general-purpose registers (pushed here), then vector, error (0),
 * and the CPU's rip, cs, rflags. irq_dispatch(frame) returns the frame to resume,
 * which is how a thread switch happens. */

    .macro IRQ_STUB n
    .global irq_\n
    .type irq_\n, @function
irq_\n:
    pushq $0
    pushq $\n
    jmp irq_common
    .endm

    .section .text, "ax", @progbits
    IRQ_STUB 32
    IRQ_STUB 33
    IRQ_STUB 34
    IRQ_STUB 35
    IRQ_STUB 36
    IRQ_STUB 37
    IRQ_STUB 38
    IRQ_STUB 39
    IRQ_STUB 40
    IRQ_STUB 41
    IRQ_STUB 42
    IRQ_STUB 43
    IRQ_STUB 44
    IRQ_STUB 45
    IRQ_STUB 46
    IRQ_STUB 47
    IRQ_STUB 48
    IRQ_STUB 49
    IRQ_STUB 50
    IRQ_STUB 51
    IRQ_STUB 52
    IRQ_STUB 53
    IRQ_STUB 54
    IRQ_STUB 55
    IRQ_STUB 56
    IRQ_STUB 57
    IRQ_STUB 58
    IRQ_STUB 59
    IRQ_STUB 60
    IRQ_STUB 61
    IRQ_STUB 62
    IRQ_STUB 63
    IRQ_STUB 64
    IRQ_STUB 65
    IRQ_STUB 66
    IRQ_STUB 67
    IRQ_STUB 68
    IRQ_STUB 69
    IRQ_STUB 70
    IRQ_STUB 71
    IRQ_STUB 72
    IRQ_STUB 73
    IRQ_STUB 74
    IRQ_STUB 75
    IRQ_STUB 76
    IRQ_STUB 77
    IRQ_STUB 78
    IRQ_STUB 79
    IRQ_STUB 80
    IRQ_STUB 81
    IRQ_STUB 82
    IRQ_STUB 83
    IRQ_STUB 84
    IRQ_STUB 85
    IRQ_STUB 86
    IRQ_STUB 87
    IRQ_STUB 88
    IRQ_STUB 89
    IRQ_STUB 90
    IRQ_STUB 91
    IRQ_STUB 92
    IRQ_STUB 93
    IRQ_STUB 94
    IRQ_STUB 95
    IRQ_STUB 96
    IRQ_STUB 97
    IRQ_STUB 98
    IRQ_STUB 99
    IRQ_STUB 100
    IRQ_STUB 101
    IRQ_STUB 102
    IRQ_STUB 103
    IRQ_STUB 104
    IRQ_STUB 105
    IRQ_STUB 106
    IRQ_STUB 107
    IRQ_STUB 108
    IRQ_STUB 109
    IRQ_STUB 110
    IRQ_STUB 111
    IRQ_STUB 112
    IRQ_STUB 113
    IRQ_STUB 114
    IRQ_STUB 115
    IRQ_STUB 116
    IRQ_STUB 117
    IRQ_STUB 118
    IRQ_STUB 119
    IRQ_STUB 120
    IRQ_STUB 121
    IRQ_STUB 122
    IRQ_STUB 123
    IRQ_STUB 124
    IRQ_STUB 125
    IRQ_STUB 126
    IRQ_STUB 127
    IRQ_STUB 128
    IRQ_STUB 129
    IRQ_STUB 130
    IRQ_STUB 131
    IRQ_STUB 132
    IRQ_STUB 133
    IRQ_STUB 134
    IRQ_STUB 135
    IRQ_STUB 136
    IRQ_STUB 137
    IRQ_STUB 138
    IRQ_STUB 139
    IRQ_STUB 140
    IRQ_STUB 141
    IRQ_STUB 142
    IRQ_STUB 143
    IRQ_STUB 144
    IRQ_STUB 145
    IRQ_STUB 146
    IRQ_STUB 147
    IRQ_STUB 148
    IRQ_STUB 149
    IRQ_STUB 150
    IRQ_STUB 151
    IRQ_STUB 152
    IRQ_STUB 153
    IRQ_STUB 154
    IRQ_STUB 155
    IRQ_STUB 156
    IRQ_STUB 157
    IRQ_STUB 158
    IRQ_STUB 159
    IRQ_STUB 160
    IRQ_STUB 161
    IRQ_STUB 162
    IRQ_STUB 163
    IRQ_STUB 164
    IRQ_STUB 165
    IRQ_STUB 166
    IRQ_STUB 167
    IRQ_STUB 168
    IRQ_STUB 169
    IRQ_STUB 170
    IRQ_STUB 171
    IRQ_STUB 172
    IRQ_STUB 173
    IRQ_STUB 174
    IRQ_STUB 175
    IRQ_STUB 176
    IRQ_STUB 177
    IRQ_STUB 178
    IRQ_STUB 179
    IRQ_STUB 180
    IRQ_STUB 181
    IRQ_STUB 182
    IRQ_STUB 183
    IRQ_STUB 184
    IRQ_STUB 185
    IRQ_STUB 186
    IRQ_STUB 187
    IRQ_STUB 188
    IRQ_STUB 189
    IRQ_STUB 190
    IRQ_STUB 191
    IRQ_STUB 192
    IRQ_STUB 193
    IRQ_STUB 194
    IRQ_STUB 195
    IRQ_STUB 196
    IRQ_STUB 197
    IRQ_STUB 198
    IRQ_STUB 199
    IRQ_STUB 200
    IRQ_STUB 201
    IRQ_STUB 202
    IRQ_STUB 203
    IRQ_STUB 204
    IRQ_STUB 205
    IRQ_STUB 206
    IRQ_STUB 207
    IRQ_STUB 208
    IRQ_STUB 209
    IRQ_STUB 210
    IRQ_STUB 211
    IRQ_STUB 212
    IRQ_STUB 213
    IRQ_STUB 214
    IRQ_STUB 215
    IRQ_STUB 216
    IRQ_STUB 217
    IRQ_STUB 218
    IRQ_STUB 219
    IRQ_STUB 220
    IRQ_STUB 221
    IRQ_STUB 222
    IRQ_STUB 223
    IRQ_STUB 224
    IRQ_STUB 225
    IRQ_STUB 226
    IRQ_STUB 227
    IRQ_STUB 228
    IRQ_STUB 229
    IRQ_STUB 230
    IRQ_STUB 231
    IRQ_STUB 232
    IRQ_STUB 233
    IRQ_STUB 234
    IRQ_STUB 235
    IRQ_STUB 236
    IRQ_STUB 237
    IRQ_STUB 238
    IRQ_STUB 239
    IRQ_STUB 240
    IRQ_STUB 241
    IRQ_STUB 242
    IRQ_STUB 243
    IRQ_STUB 244
    IRQ_STUB 245
    IRQ_STUB 246
    IRQ_STUB 247
    IRQ_STUB 248
    IRQ_STUB 249
    IRQ_STUB 250
    IRQ_STUB 251
    IRQ_STUB 252
    IRQ_STUB 253
    IRQ_STUB 254
    IRQ_STUB 255

    .section .text, "ax", @progbits
irq_common:
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %rbx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, %rdi
    andq $-16, %rsp
    call irq_dispatch
    movq %rax, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rbx
    popq %rdx
    popq %rcx
    popq %rax
    addq $16, %rsp
    iretq

    .section .rodata, "a", @progbits
    .global irq_table
    .align 8
irq_table:
    .quad irq_32, irq_33, irq_34, irq_35, irq_36, irq_37, irq_38, irq_39
    .quad irq_40, irq_41, irq_42, irq_43, irq_44, irq_45, irq_46, irq_47
    .quad irq_48, irq_49, irq_50, irq_51, irq_52, irq_53, irq_54, irq_55
    .quad irq_56, irq_57, irq_58, irq_59, irq_60, irq_61, irq_62, irq_63
    .quad irq_64, irq_65, irq_66, irq_67, irq_68, irq_69, irq_70, irq_71
    .quad irq_72, irq_73, irq_74, irq_75, irq_76, irq_77, irq_78, irq_79
    .quad irq_80, irq_81, irq_82, irq_83, irq_84, irq_85, irq_86, irq_87
    .quad irq_88, irq_89, irq_90, irq_91, irq_92, irq_93, irq_94, irq_95
    .quad irq_96, irq_97, irq_98, irq_99, irq_100, irq_101, irq_102, irq_103
    .quad irq_104, irq_105, irq_106, irq_107, irq_108, irq_109, irq_110, irq_111
    .quad irq_112, irq_113, irq_114, irq_115, irq_116, irq_117, irq_118, irq_119
    .quad irq_120, irq_121, irq_122, irq_123, irq_124, irq_125, irq_126, irq_127
    .quad irq_128, irq_129, irq_130, irq_131, irq_132, irq_133, irq_134, irq_135
    .quad irq_136, irq_137, irq_138, irq_139, irq_140, irq_141, irq_142, irq_143
    .quad irq_144, irq_145, irq_146, irq_147, irq_148, irq_149, irq_150, irq_151
    .quad irq_152, irq_153, irq_154, irq_155, irq_156, irq_157, irq_158, irq_159
    .quad irq_160, irq_161, irq_162, irq_163, irq_164, irq_165, irq_166, irq_167
    .quad irq_168, irq_169, irq_170, irq_171, irq_172, irq_173, irq_174, irq_175
    .quad irq_176, irq_177, irq_178, irq_179, irq_180, irq_181, irq_182, irq_183
    .quad irq_184, irq_185, irq_186, irq_187, irq_188, irq_189, irq_190, irq_191
    .quad irq_192, irq_193, irq_194, irq_195, irq_196, irq_197, irq_198, irq_199
    .quad irq_200, irq_201, irq_202, irq_203, irq_204, irq_205, irq_206, irq_207
    .quad irq_208, irq_209, irq_210, irq_211, irq_212, irq_213, irq_214, irq_215
    .quad irq_216, irq_217, irq_218, irq_219, irq_220, irq_221, irq_222, irq_223
    .quad irq_224, irq_225, irq_226, irq_227, irq_228, irq_229, irq_230, irq_231
    .quad irq_232, irq_233, irq_234, irq_235, irq_236, irq_237, irq_238, irq_239
    .quad irq_240, irq_241, irq_242, irq_243, irq_244, irq_245, irq_246, irq_247
    .quad irq_248, irq_249, irq_250, irq_251, irq_252, irq_253, irq_254, irq_255

    .section .note.GNU-stack, "", @progbits
