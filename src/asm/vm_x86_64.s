/*
 * PipeVM Bytecode Virtual Machine — x86-64 Assembly Core (System V ABI)
 * Supports Linux x86-64 and macOS x86-64.
 */

#if defined(__x86_64__) && !defined(_WIN32)

#if defined(__APPLE__)
  #define SYM(name) _##name
  .section __TEXT,__text,regular,pure_instructions
#else
  #define SYM(name) name
  .text
#endif

.p2align 4
.globl SYM(pipevm_exec_asm)
SYM(pipevm_exec_asm):
    pushq %rbp
    movq  %rsp, %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    movq  %rdi, %rbx             /* rbx = vm */
    movq  0(%rbx), %r12          /* r12 = vm->code */
    movl  8(%rbx), %r13d         /* r13d = vm->code_len */
    movl  12(%rbx), %r14d        /* r14d = vm->pc */
    movslq 16(%rbx), %r15        /* r15 = vm->sp */

    testq %r12, %r12
    jz    .Lerr_null

.Lloop:
    cmpl  %r13d, %r14d
    jae   .Ldone_ok

    movl  (%r12, %r14, 4), %eax  /* eax = code[pc] */
    incl  %r14d                  /* pc++ */
    addq  $1, 24(%rbx)           /* vm->insn_count++ */

    movl  %eax, %ecx
    shrl  $24, %ecx              /* ecx = op */
    andl  $0x00FFFFFF, %eax      /* eax = arg */

    testl %ecx, %ecx             /* OP_NOP */
    jz    .Lloop

    cmpl  $0xFF, %ecx            /* OP_HALT */
    je    .Ldone_ok

    cmpl  $0x01, %ecx            /* OP_PUSH_IMM */
    jne   .Lchk_load_str
    cmpq  $64, %r15
    jge   .Lerr_overflow
    shll  $8, %eax
    sarl  $8, %eax
    movslq %eax, %rdx
    movq  %rdx, 48(%rbx, %r15, 8)
    incq  %r15
    jmp   .Lloop

.Lchk_load_str:
    cmpl  $0x02, %ecx            /* OP_LOAD_STR */
    jne   .Lchk_add
    cmpq  $64, %r15
    jge   .Lerr_overflow
    movl  %eax, %eax
    movq  %rax, 48(%rbx, %r15, 8)
    incq  %r15
    jmp   .Lloop

.Lchk_add:
    cmpl  $0x10, %ecx
    jne   .Lchk_sub
    cmpq  $2, %r15
    jl    .Lerr_underflow
    decq  %r15
    movq  48(%rbx, %r15, 8), %rdx
    addq  %rdx, 40(%rbx, %r15, 8)
    jmp   .Lloop

.Lchk_sub:
    cmpl  $0x11, %ecx
    jne   .Lchk_mul
    cmpq  $2, %r15
    jl    .Lerr_underflow
    decq  %r15
    movq  48(%rbx, %r15, 8), %rdx
    subq  %rdx, 40(%rbx, %r15, 8)
    jmp   .Lloop

.Lchk_mul:
    cmpl  $0x12, %ecx
    jne   .Lchk_div
    cmpq  $2, %r15
    jl    .Lerr_underflow
    decq  %r15
    movq  48(%rbx, %r15, 8), %rdx
    imulq 40(%rbx, %r15, 8), %rdx
    movq  %rdx, 40(%rbx, %r15, 8)
    jmp   .Lloop

.Lchk_div:
    cmpl  $0x13, %ecx
    jne   .Lchk_mod
    cmpq  $2, %r15
    jl    .Lerr_underflow
    decq  %r15
    movq  48(%rbx, %r15, 8), %rsi
    testq %rsi, %rsi
    jz    .Lerr_divzero
    movq  40(%rbx, %r15, 8), %rax
    cqto
    idivq %rsi
    movq  %rax, 40(%rbx, %r15, 8)
    jmp   .Lloop

.Lchk_mod:
    cmpl  $0x14, %ecx
    jne   .Lchk_eq
    cmpq  $2, %r15
    jl    .Lerr_underflow
    decq  %r15
    movq  48(%rbx, %r15, 8), %rsi
    testq %rsi, %rsi
    jz    .Lerr_divzero
    movq  40(%rbx, %r15, 8), %rax
    cqto
    idivq %rsi
    movq  %rdx, 40(%rbx, %r15, 8)
    jmp   .Lloop

.Lchk_eq:
    cmpl  $0x15, %ecx
    jne   .Lchk_ne
    cmpq  $2, %r15
    jl    .Lerr_underflow
    decq  %r15
    movq  48(%rbx, %r15, 8), %rdx
    cmpq  %rdx, 40(%rbx, %r15, 8)
    sete  %dl
    movzbq %dl, %rdx
    movq  %rdx, 40(%rbx, %r15, 8)
    jmp   .Lloop

.Lchk_ne:
    cmpl  $0x16, %ecx
    jne   .Lchk_lt
    cmpq  $2, %r15
    jl    .Lerr_underflow
    decq  %r15
    movq  48(%rbx, %r15, 8), %rdx
    cmpq  %rdx, 40(%rbx, %r15, 8)
    setne %dl
    movzbq %dl, %rdx
    movq  %rdx, 40(%rbx, %r15, 8)
    jmp   .Lloop

.Lchk_lt:
    cmpl  $0x17, %ecx
    jne   .Lchk_gt
    cmpq  $2, %r15
    jl    .Lerr_underflow
    decq  %r15
    movq  48(%rbx, %r15, 8), %rdx
    cmpq  %rdx, 40(%rbx, %r15, 8)
    setl  %dl
    movzbq %dl, %rdx
    movq  %rdx, 40(%rbx, %r15, 8)
    jmp   .Lloop

.Lchk_gt:
    cmpl  $0x18, %ecx
    jne   .Lchk_jmp
    cmpq  $2, %r15
    jl    .Lerr_underflow
    decq  %r15
    movq  48(%rbx, %r15, 8), %rdx
    cmpq  %rdx, 40(%rbx, %r15, 8)
    setg  %dl
    movzbq %dl, %rdx
    movq  %rdx, 40(%rbx, %r15, 8)
    jmp   .Lloop

.Lchk_jmp:
    cmpl  $0x20, %ecx
    jne   .Lchk_jz
    movl  %eax, %r14d
    jmp   .Lloop

.Lchk_jz:
    cmpl  $0x21, %ecx
    jne   .Lchk_jnz
    cmpq  $1, %r15
    jl    .Lerr_underflow
    decq  %r15
    cmpq  $0, 48(%rbx, %r15, 8)
    jne   .Lloop
    movl  %eax, %r14d
    jmp   .Lloop

.Lchk_jnz:
    cmpl  $0x22, %ecx
    jne   .Lchk_host
    cmpq  $1, %r15
    jl    .Lerr_underflow
    decq  %r15
    cmpq  $0, 48(%rbx, %r15, 8)
    je    .Lloop
    movl  %eax, %r14d
    jmp   .Lloop

.Lchk_host:
    cmpl  $0x30, %ecx
    jb    .Lerr_opcode
    cmpl  $0x34, %ecx
    ja    .Lerr_opcode
    movq  32(%rbx), %r8          /* host_call */
    testq %r8, %r8
    jz    .Lloop

    xorq  %r9, %r9
    cmpl  $0x32, %ecx
    jne   .Ldo_call
    cmpq  $1, %r15
    jl    .Ldo_call
    decq  %r15
    movq  48(%rbx, %r15, 8), %r9

.Ldo_call:
    subq  $16, %rsp
    movq  %r9, 0(%rsp)
    movq  40(%rbx), %rdi         /* host_ctx */
    movl  %ecx, %esi             /* op */
    movl  %eax, %edx             /* arg */
    movq  %rsp, %rcx             /* &io_value */
    call  *%r8
    addq  $16, %rsp
    testl %eax, %eax
    jnz   .Lsave_and_ret
    jmp   .Lloop

.Ldone_ok:
    xorl  %eax, %eax
    jmp   .Lsave_and_ret
.Lerr_null:
    movl  $-1, %eax
    jmp   .Lsave_and_ret
.Lerr_overflow:
    movl  $-2, %eax
    jmp   .Lsave_and_ret
.Lerr_underflow:
    movl  $-3, %eax
    jmp   .Lsave_and_ret
.Lerr_divzero:
    movl  $-4, %eax
    jmp   .Lsave_and_ret
.Lerr_opcode:
    movl  $-5, %eax
    jmp   .Lsave_and_ret

.Lsave_and_ret:
    movl  %r14d, 12(%rbx)
    movl  %r15d, 16(%rbx)
    movl  %eax, 20(%rbx)

    popq  %r15
    popq  %r14
    popq  %r13
    popq  %r12
    popq  %rbx
    popq  %rbp
    ret

.p2align 4
.globl SYM(pipevm_hash_asm)
SYM(pipevm_hash_asm):
    movq  $5381, %rax
    testq %rdi, %rdi
    jz    .Lhash_done
    testq %rsi, %rsi
    jz    .Lhash_done
.Lhash_loop:
    movzbq (%rdi), %rdx
    incq  %rdi
    movq  %rax, %rcx
    shlq  $5, %rcx
    addq  %rcx, %rax
    addq  %rdx, %rax
    decq  %rsi
    jnz   .Lhash_loop
.Lhash_done:
    ret

#endif /* __x86_64__ && !_WIN32 */
