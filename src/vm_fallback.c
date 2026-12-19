#include "pipevm.h"

#if defined(PIPEVM_NO_ASM) || (!defined(__aarch64__) && (!defined(__x86_64__) || defined(_WIN32)))

const char *pipevm_backend_name(void) {
    return "C11-FALLBACK";
}

uint64_t pipevm_hash_asm(const void *data, size_t len) {
    uint64_t hash = 5381;
    const uint8_t *p = (const uint8_t *)data;
    if (!p || !len) return hash;
    for (size_t i = 0; i < len; i++) {
        hash = ((hash << 5) + hash) + p[i];
    }
    return hash;
}

int pipevm_exec_asm(PipeVmState *vm) {
    if (!vm || !vm->code) {
        if (vm) vm->status = -1;
        return -1;
    }
    while (vm->pc < vm->code_len) {
        uint32_t ins = vm->code[vm->pc++];
        vm->insn_count++;
        uint32_t op = PVM_OP(ins);
        uint32_t arg = PVM_ARG(ins);

        switch (op) {
            case OP_NOP: break;
            case OP_HALT: vm->status = 0; return 0;
            case OP_PUSH_IMM: {
                if (vm->sp >= PIPEVM_MAX_STACK) { vm->status = -2; return -2; }
                int32_t s = (int32_t)(arg << 8) >> 8;
                vm->stack[vm->sp++] = (int64_t)s;
                break;
            }
            case OP_LOAD_STR:
                if (vm->sp >= PIPEVM_MAX_STACK) { vm->status = -2; return -2; }
                vm->stack[vm->sp++] = (int64_t)arg;
                break;
            case OP_ADD:
                if (vm->sp < 2) { vm->status = -3; return -3; }
                vm->stack[vm->sp - 2] += vm->stack[vm->sp - 1];
                vm->sp--;
                break;
            case OP_SUB:
                if (vm->sp < 2) { vm->status = -3; return -3; }
                vm->stack[vm->sp - 2] -= vm->stack[vm->sp - 1];
                vm->sp--;
                break;
            case OP_MUL:
                if (vm->sp < 2) { vm->status = -3; return -3; }
                vm->stack[vm->sp - 2] *= vm->stack[vm->sp - 1];
                vm->sp--;
                break;
            case OP_DIV:
                if (vm->sp < 2) { vm->status = -3; return -3; }
                if (vm->stack[vm->sp - 1] == 0) { vm->status = -4; return -4; }
                vm->stack[vm->sp - 2] /= vm->stack[vm->sp - 1];
                vm->sp--;
                break;
            case OP_MOD:
                if (vm->sp < 2) { vm->status = -3; return -3; }
                if (vm->stack[vm->sp - 1] == 0) { vm->status = -4; return -4; }
                vm->stack[vm->sp - 2] %= vm->stack[vm->sp - 1];
                vm->sp--;
                break;
            case OP_EQ:
                if (vm->sp < 2) { vm->status = -3; return -3; }
                vm->stack[vm->sp - 2] = (vm->stack[vm->sp - 2] == vm->stack[vm->sp - 1]);
                vm->sp--;
                break;
            case OP_NE:
                if (vm->sp < 2) { vm->status = -3; return -3; }
                vm->stack[vm->sp - 2] = (vm->stack[vm->sp - 2] != vm->stack[vm->sp - 1]);
                vm->sp--;
                break;
            case OP_LT:
                if (vm->sp < 2) { vm->status = -3; return -3; }
                vm->stack[vm->sp - 2] = (vm->stack[vm->sp - 2] < vm->stack[vm->sp - 1]);
                vm->sp--;
                break;
            case OP_GT:
                if (vm->sp < 2) { vm->status = -3; return -3; }
                vm->stack[vm->sp - 2] = (vm->stack[vm->sp - 2] > vm->stack[vm->sp - 1]);
                vm->sp--;
                break;
            case OP_JMP:
                vm->pc = arg;
                break;
            case OP_JZ:
                if (vm->sp < 1) { vm->status = -3; return -3; }
                if (vm->stack[--vm->sp] == 0) vm->pc = arg;
                break;
            case OP_JNZ:
                if (vm->sp < 1) { vm->status = -3; return -3; }
                if (vm->stack[--vm->sp] != 0) vm->pc = arg;
                break;
            case OP_CALL_STAGE:
            case OP_WAIT_STAGE:
            case OP_SET_STATUS:
            case OP_HASH_STAGE:
            case OP_LOG_STR: {
                if (!vm->host_call) break;
                int64_t val = 0;
                if (op == OP_SET_STATUS && vm->sp > 0) val = vm->stack[--vm->sp];
                int rc = vm->host_call(vm->host_ctx, op, arg, &val);
                if (rc != 0) { vm->status = rc; return rc; }
                break;
            }
            default:
                vm->status = -5;
                return -5;
        }
    }
    vm->status = 0;
    return 0;
}

#else

const char *pipevm_backend_name(void) {
#if defined(__aarch64__)
    return "ARM64-ASM";
#elif defined(__x86_64__)
    return "x86_64-ASM";
#else
    return "C11-FALLBACK";
#endif
}

#endif
