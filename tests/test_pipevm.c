#include "pipevm.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int g_passed = 0;

#define TEST(name) do { \
    printf("  [TEST] %-40s ", #name); \
    test_##name(); \
    printf("PASS\n"); \
    g_passed++; \
} while (0)

static void test_asm_arith_and_cmp(void) {
    uint32_t code[] = {
        PVM_ENCODE(OP_PUSH_IMM, 10),
        PVM_ENCODE(OP_PUSH_IMM, 32),
        PVM_ENCODE(OP_ADD, 0),
        PVM_ENCODE(OP_PUSH_IMM, 2),
        PVM_ENCODE(OP_MUL, 0),
        PVM_ENCODE(OP_PUSH_IMM, 4),
        PVM_ENCODE(OP_SUB, 0),
        PVM_ENCODE(OP_PUSH_IMM, 10),
        PVM_ENCODE(OP_DIV, 0),
        PVM_ENCODE(OP_HALT, 0)
    };
    PipeVmState vm;
    memset(&vm, 0, sizeof(vm));
    vm.code = code;
    vm.code_len = 10;
    int rc = pipevm_exec_asm(&vm);
    assert(rc == 0);
    assert(vm.sp == 1);
    assert(vm.stack[0] == 8); /* ((10+32)*2 - 4) / 10 = 8 */
    assert(vm.insn_count == 10);
}

static void test_asm_div_zero(void) {
    uint32_t code[] = {
        PVM_ENCODE(OP_PUSH_IMM, 5),
        PVM_ENCODE(OP_PUSH_IMM, 0),
        PVM_ENCODE(OP_DIV, 0),
        PVM_ENCODE(OP_HALT, 0)
    };
    PipeVmState vm;
    memset(&vm, 0, sizeof(vm));
    vm.code = code;
    vm.code_len = 4;
    int rc = pipevm_exec_asm(&vm);
    assert(rc == -4);
}

static void test_asm_branching(void) {
    uint32_t code[] = {
        PVM_ENCODE(OP_PUSH_IMM, 1),
        PVM_ENCODE(OP_JNZ, 4),
        PVM_ENCODE(OP_PUSH_IMM, 99),
        PVM_ENCODE(OP_JMP, 5),
        PVM_ENCODE(OP_PUSH_IMM, 42),
        PVM_ENCODE(OP_HALT, 0)
    };
    PipeVmState vm;
    memset(&vm, 0, sizeof(vm));
    vm.code = code;
    vm.code_len = 6;
    int rc = pipevm_exec_asm(&vm);
    assert(rc == 0);
    assert(vm.sp == 1);
    assert(vm.stack[0] == 42);
}

static void test_asm_djb2_hash(void) {
    const char *msg = "pipevm-cache-key";
    uint64_t h1 = pipevm_hash_asm(msg, strlen(msg));
    uint64_t h2 = pipevm_hash_asm(msg, strlen(msg));
    uint64_t h3 = pipevm_hash_asm("pipevm-other-key", 16);
    assert(h1 == h2);
    assert(h1 != h3);
    assert(h1 != 5381);
}

static void test_parse_and_dag_order(void) {
    const char *src =
        "pipeline \"t\" {\n"
        "  stage \"c\" { needs \"b\" cmd \"echo c\" }\n"
        "  stage \"a\" { cmd \"echo a\" }\n"
        "  stage \"b\" { needs \"a\" cmd \"echo b\" }\n"
        "}\n";
    Pipeline p;
    char err[128];
    assert(pipevm_parse_string(src, "t", &p, err, sizeof(err)) == 0);
    assert(p.stage_count == 3);
    assert(p.topo_count == 3);
    assert(strcmp(p.stages[p.topo_order[0]].name, "a") == 0);
    assert(strcmp(p.stages[p.topo_order[1]].name, "b") == 0);
    assert(strcmp(p.stages[p.topo_order[2]].name, "c") == 0);
    assert(p.max_layer == 2);
}

static void test_cycle_detection(void) {
    const char *src =
        "pipeline \"cyc\" {\n"
        "  stage \"a\" { needs \"b\" cmd \"echo a\" }\n"
        "  stage \"b\" { needs \"a\" cmd \"echo b\" }\n"
        "}\n";
    Pipeline p;
    char err[128];
    assert(pipevm_parse_string(src, "cyc", &p, err, sizeof(err)) != 0);
    assert(strstr(err, "Cycle") != NULL);
}

static void test_unknown_dep_error(void) {
    const char *src =
        "pipeline \"bad\" {\n"
        "  stage \"a\" { needs \"ghost\" cmd \"echo a\" }\n"
        "}\n";
    Pipeline p;
    char err[128];
    assert(pipevm_parse_string(src, "bad", &p, err, sizeof(err)) != 0);
    assert(strstr(err, "unknown stage") != NULL);
}

static void test_disasm_and_run_demo(void) {
    Pipeline p;
    char err[128];
    assert(pipevm_load_demo(0, &p, err, sizeof(err)) == 0);
    char buf[4096];
    pipevm_disasm(&p, buf, sizeof(buf));
    assert(strstr(buf, "CALL_STAGE") != NULL);
    assert(strstr(buf, "HALT") != NULL);
    assert(pipevm_run_pipeline(&p, false, false) == 0);
    for (int i = 0; i < p.stage_count; i++) {
        assert(p.stages[i].status == STAGE_PASS);
    }
}

int main(void) {
    printf("Running pipevm test suite (%s backend)...\n", pipevm_backend_name());
    TEST(asm_arith_and_cmp);
    TEST(asm_div_zero);
    TEST(asm_branching);
    TEST(asm_djb2_hash);
    TEST(parse_and_dag_order);
    TEST(cycle_detection);
    TEST(unknown_dep_error);
    TEST(disasm_and_run_demo);
    printf("All %d tests PASSED.\n", g_passed);
    return 0;
}
