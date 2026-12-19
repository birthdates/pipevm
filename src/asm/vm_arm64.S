/*
 * PipeVM Bytecode Virtual Machine — ARM64 (AArch64) Assembly Core
 * Supports macOS Darwin (Mach-O) and Linux (ELF).
 *
 * Exports:
 *   int      pipevm_exec_asm(PipeVmState *vm);
 *   uint64_t pipevm_hash_asm(const void *data, size_t len);
 */

#if defined(__aarch64__)

#if defined(__APPLE__)
  #define SYM(name) _##name
  .section __TEXT,__text,regular,pure_instructions
#else
  #define SYM(name) name
  .text
#endif

.p2align 2
.globl SYM(pipevm_exec_asm)
SYM(pipevm_exec_asm):
    /* Save callee-saved registers */
    stp x29, x30, [sp, #-64]!
    mov x29, sp
    stp x19, x20, [sp, #16]
    stp x21, x22, [sp, #32]
    stp x23, x24, [sp, #48]

    mov x19, x0                  /* x19 = vm pointer */
    ldr x20, [x19, #0]           /* x20 = vm->code */
    ldr w21, [x19, #8]           /* w21 = vm->code_len */
    ldr w22, [x19, #12]          /* w22 = vm->pc */
    ldrsw x23, [x19, #16]        /* x23 = vm->sp */
    ldr x24, [x19, #24]          /* x24 = vm->insn_count */

    cbz x20, .Lerr_null

.Lloop:
    cmp w22, w21
    b.hs .Ldone_ok               /* pc >= code_len -> halt cleanly */

    /* Fetch 32-bit instruction: ins = code[pc++] */
    ldr w9, [x20, x22, lsl #2]
    add w22, w22, #1
    add x24, x24, #1

    /* Decode: w10 = op (bits 31..24), w11 = arg (bits 23..0) */
    lsr w10, w9, #24
    and w11, w9, #0x00FFFFFF

    /* OP_NOP (0x00) */
    cbz w10, .Lloop

    /* OP_HALT (0xFF) */
    cmp w10, #0xFF
    b.eq .Ldone_ok

    /* OP_PUSH_IMM (0x01) */
    cmp w10, #0x01
    b.ne .Lchk_load_str
    cmp x23, #64
    b.ge .Lerr_overflow
    /* sign-extend 24-bit arg to 64-bit */
    lsl w11, w11, #8
    asr w11, w11, #8
    sxtw x12, w11
    add x13, x19, #48
    str x12, [x13, x23, lsl #3]
    add x23, x23, #1
    b .Lloop

.Lchk_load_str:
    /* OP_LOAD_STR (0x02) — push unsigned string index */
    cmp w10, #0x02
    b.ne .Lchk_add
    cmp x23, #64
    b.ge .Lerr_overflow
    uxtw x12, w11
    add x13, x19, #48
    str x12, [x13, x23, lsl #3]
    add x23, x23, #1
    b .Lloop

.Lchk_add:
    /* OP_ADD (0x10) */
    cmp w10, #0x10
    b.ne .Lchk_sub
    cmp x23, #2
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x14, [x13, x23, lsl #3]
    sub x15, x23, #1
    ldr x12, [x13, x15, lsl #3]
    add x12, x12, x14
    str x12, [x13, x15, lsl #3]
    b .Lloop

.Lchk_sub:
    /* OP_SUB (0x11) */
    cmp w10, #0x11
    b.ne .Lchk_mul
    cmp x23, #2
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x14, [x13, x23, lsl #3]
    sub x15, x23, #1
    ldr x12, [x13, x15, lsl #3]
    sub x12, x12, x14
    str x12, [x13, x15, lsl #3]
    b .Lloop

.Lchk_mul:
    /* OP_MUL (0x12) */
    cmp w10, #0x12
    b.ne .Lchk_div
    cmp x23, #2
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x14, [x13, x23, lsl #3]
    sub x15, x23, #1
    ldr x12, [x13, x15, lsl #3]
    mul x12, x12, x14
    str x12, [x13, x15, lsl #3]
    b .Lloop

.Lchk_div:
    /* OP_DIV (0x13) */
    cmp w10, #0x13
    b.ne .Lchk_mod
    cmp x23, #2
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x14, [x13, x23, lsl #3]
    cbz x14, .Lerr_divzero
    sub x15, x23, #1
    ldr x12, [x13, x15, lsl #3]
    sdiv x12, x12, x14
    str x12, [x13, x15, lsl #3]
    b .Lloop

.Lchk_mod:
    /* OP_MOD (0x14) */
    cmp w10, #0x14
    b.ne .Lchk_eq
    cmp x23, #2
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x14, [x13, x23, lsl #3]
    cbz x14, .Lerr_divzero
    sub x15, x23, #1
    ldr x12, [x13, x15, lsl #3]
    sdiv x16, x12, x14
    msub x12, x16, x14, x12
    str x12, [x13, x15, lsl #3]
    b .Lloop

.Lchk_eq:
    cmp w10, #0x15
    b.ne .Lchk_ne
    cmp x23, #2
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x14, [x13, x23, lsl #3]
    sub x15, x23, #1
    ldr x12, [x13, x15, lsl #3]
    cmp x12, x14
    cset x12, eq
    str x12, [x13, x15, lsl #3]
    b .Lloop

.Lchk_ne:
    cmp w10, #0x16
    b.ne .Lchk_lt
    cmp x23, #2
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x14, [x13, x23, lsl #3]
    sub x15, x23, #1
    ldr x12, [x13, x15, lsl #3]
    cmp x12, x14
    cset x12, ne
    str x12, [x13, x15, lsl #3]
    b .Lloop

.Lchk_lt:
    cmp w10, #0x17
    b.ne .Lchk_gt
    cmp x23, #2
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x14, [x13, x23, lsl #3]
    sub x15, x23, #1
    ldr x12, [x13, x15, lsl #3]
    cmp x12, x14
    cset x12, lt
    str x12, [x13, x15, lsl #3]
    b .Lloop

.Lchk_gt:
    cmp w10, #0x18
    b.ne .Lchk_jmp
    cmp x23, #2
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x14, [x13, x23, lsl #3]
    sub x15, x23, #1
    ldr x12, [x13, x15, lsl #3]
    cmp x12, x14
    cset x12, gt
    str x12, [x13, x15, lsl #3]
    b .Lloop

.Lchk_jmp:
    /* OP_JMP (0x20) */
    cmp w10, #0x20
    b.ne .Lchk_jz
    mov w22, w11
    b .Lloop

.Lchk_jz:
    /* OP_JZ (0x21) */
    cmp w10, #0x21
    b.ne .Lchk_jnz
    cmp x23, #1
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x12, [x13, x23, lsl #3]
    cbnz x12, .Lloop
    mov w22, w11
    b .Lloop

.Lchk_jnz:
    /* OP_JNZ (0x22) */
    cmp w10, #0x22
    b.ne .Lchk_host
    cmp x23, #1
    b.lt .Lerr_underflow
    add x13, x19, #48
    sub x23, x23, #1
    ldr x12, [x13, x23, lsl #3]
    cbz x12, .Lloop
    mov w22, w11
    b .Lloop

.Lchk_host:
    /* Host opcodes: 0x30..0x34 */
    cmp w10, #0x30
    b.lo .Lerr_opcode
    cmp w10, #0x34
    b.hi .Lerr_opcode

    ldr x16, [x19, #32]          /* host_call */
    cbz x16, .Lloop              /* if no host callback, treat as no-op */

    /* Prepare io_value on stack top (or local slot) */
    mov x12, #0
    cmp x23, #0
    b.le .Ldo_call
    cmp w10, #0x32               /* OP_SET_STATUS pops value */
    b.ne .Ldo_call
    add x13, x19, #48
    sub x23, x23, #1
    ldr x12, [x13, x23, lsl #3]

.Ldo_call:
    sub sp, sp, #16
    str x12, [sp, #0]
    ldr x0, [x19, #40]           /* arg0: host_ctx */
    mov w1, w10                  /* arg1: op */
    mov w2, w11                  /* arg2: arg */
    mov x3, sp                   /* arg3: &io_value */
    blr x16
    ldr x12, [sp, #0]
    add sp, sp, #16
    cbnz w0, .Lerr_host
    b .Lloop

.Ldone_ok:
    mov w0, #0
    b .Lsave_and_ret

.Lerr_null:
    mov w0, #-1
    b .Lsave_and_ret
.Lerr_overflow:
    mov w0, #-2
    b .Lsave_and_ret
.Lerr_underflow:
    mov w0, #-3
    b .Lsave_and_ret
.Lerr_divzero:
    mov w0, #-4
    b .Lsave_and_ret
.Lerr_opcode:
    mov w0, #-5
    b .Lsave_and_ret
.Lerr_host:
    /* preserve host error code in w0 */
    b .Lsave_and_ret

.Lsave_and_ret:
    str w22, [x19, #12]          /* vm->pc */
    str w23, [x19, #16]          /* vm->sp */
    str w0,  [x19, #20]          /* vm->status */
    str x24, [x19, #24]          /* vm->insn_count */

    ldp x23, x24, [sp, #48]
    ldp x21, x22, [sp, #32]
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #64
    ret

/*
 * Fast 64-bit DJB2 Hash in ARM64 Assembly
 * uint64_t pipevm_hash_asm(const void *data, size_t len);
 */
.p2align 2
.globl SYM(pipevm_hash_asm)
SYM(pipevm_hash_asm):
    movz x9, #0x1505
    movz x10, #0x0000
    mov x2, #5381                /* hash = 5381 */
    cbz x0, .Lhash_done
    cbz x1, .Lhash_done
.Lhash_loop:
    ldrb w3, [x0], #1
    lsl x4, x2, #5               /* hash << 5 */
    add x2, x4, x2               /* hash * 33 */
    add x2, x2, x3               /* + byte */
    subs x1, x1, #1
    b.ne .Lhash_loop
.Lhash_done:
    mov x0, x2
    ret

#endif /* __aarch64__ */
