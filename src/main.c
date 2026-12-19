#include "pipevm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void print_usage(void) {
    printf("pipevm v%s — Local CI/CD Pipeline Runner & Bytecode DAG VM (%s)\n\n",
           PIPEVM_VERSION, pipevm_backend_name());
    printf("Usage:\n");
    printf("  pipevm                   Launch interactive TUI dashboard (demo preloaded)\n");
    printf("  pipevm run <file.pipe>   Compile & run pipeline in headless CI mode\n");
    printf("  pipevm disasm <file>     Compile & print annotated PipeVM bytecode\n");
    printf("  pipevm validate <file>   Parse and verify DAG acyclicity\n");
    printf("  pipevm bench             Run Assembly VM throughput benchmark\n");
    printf("  pipevm version           Show version and active VM backend\n");
    printf("  pipevm help              Show this help message\n");
}

static int run_bench(void) {
    printf("PipeVM v%s Benchmark | Backend: %s\n", PIPEVM_VERSION, pipevm_backend_name());
    printf("────────────────────────────────────────────────────────\n");

    /* Tight arithmetic loop in PipeVM bytecode: sum 1..N */
    const int64_t N = 500000;
    uint32_t prog[] = {
        PVM_ENCODE(OP_PUSH_IMM, 0),    /* 0: push 0 (acc) */
        PVM_ENCODE(OP_PUSH_IMM, 1),    /* 1: push 1 */
        PVM_ENCODE(OP_ADD, 0),         /* 2: acc += 1 */
        PVM_ENCODE(OP_PUSH_IMM, 0),    /* 3: dummy pair */
        PVM_ENCODE(OP_ADD, 0),         /* 4: acc += 0 */
        PVM_ENCODE(OP_HALT, 0)         /* 5: halt */
    };

    PipeVmState vm;
    double t0 = now_sec();
    uint64_t total_insns = 0;
    for (int64_t i = 0; i < N; i++) {
        memset(&vm, 0, sizeof(vm));
        vm.code = prog;
        vm.code_len = 6;
        pipevm_exec_asm(&vm);
        total_insns += vm.insn_count;
    }
    double dt = now_sec() - t0;
    double mops = (double)total_insns / dt / 1e6;
    printf("  VM Dispatch : %llu insns in %.3f s  ->  %.1f M insns/sec (%.1f ns/insn)\n",
           (unsigned long long)total_insns, dt, mops, (dt * 1e9) / (double)total_insns);

    /* DJB2 Hash benchmark */
    char buf[4096];
    memset(buf, 'A', sizeof(buf));
    const int iters = 100000;
    volatile uint64_t sink = 0;
    t0 = now_sec();
    for (int i = 0; i < iters; i++) {
        sink ^= pipevm_hash_asm(buf, sizeof(buf));
    }
    dt = now_sec() - t0;
    double mbs = ((double)iters * sizeof(buf)) / dt / (1024.0 * 1024.0);
    printf("  DJB2 Hash   : %.0f MB in %.3f s      ->  %.1f MB/s (checksum=0x%llx)\n",
           ((double)iters * sizeof(buf)) / (1024.0 * 1024.0), dt, mbs, (unsigned long long)sink);
    return 0;
}

int main(int argc, char **argv) {
    char err[256];
    Pipeline p;

    if (argc < 2) {
        if (pipevm_load_demo(0, &p, err, sizeof(err)) != 0) {
            fprintf(stderr, "Error loading demo pipeline: %s\n", err);
            return 1;
        }
        return pipevm_tui_run(&p, 0);
    }

    const char *cmd = argv[1];
    if (strcmp(cmd, "version") == 0 || strcmp(cmd, "--version") == 0 || strcmp(cmd, "-v") == 0) {
        printf("pipevm v%s (%s)\n", PIPEVM_VERSION, pipevm_backend_name());
        return 0;
    }
    if (strcmp(cmd, "help") == 0 || strcmp(cmd, "--help") == 0 || strcmp(cmd, "-h") == 0) {
        print_usage();
        return 0;
    }
    if (strcmp(cmd, "bench") == 0) {
        return run_bench();
    }
    if (strcmp(cmd, "validate") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Usage: pipevm validate <file.pipe>\n");
            return 1;
        }
        if (pipevm_parse_file(argv[2], &p, err, sizeof(err)) != 0) {
            fprintf(stderr, "Validation error: %s\n", err);
            return 1;
        }
        printf("OK: '%s' (%d stages, %d bytecode insns, hash=0x%016llx)\n",
               p.name, p.stage_count, p.code_len, (unsigned long long)p.program_hash);
        return 0;
    }
    if (strcmp(cmd, "disasm") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Usage: pipevm disasm <file.pipe>\n");
            return 1;
        }
        if (pipevm_parse_file(argv[2], &p, err, sizeof(err)) != 0) {
            fprintf(stderr, "Compile error: %s\n", err);
            return 1;
        }
        char buf[16384];
        pipevm_disasm(&p, buf, sizeof(buf));
        printf("%s", buf);
        return 0;
    }
    if (strcmp(cmd, "run") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Usage: pipevm run <file.pipe>\n");
            return 1;
        }
        if (pipevm_parse_file(argv[2], &p, err, sizeof(err)) != 0) {
            fprintf(stderr, "Compile error: %s\n", err);
            return 1;
        }
        return pipevm_run_pipeline(&p, false, true);
    }

    /* Allow passing a pipeline file directly: pipevm my.pipe */
    if (pipevm_parse_file(cmd, &p, err, sizeof(err)) == 0) {
        return pipevm_tui_run(&p, 0);
    }
    fprintf(stderr, "Unknown command or invalid file: %s\n", cmd);
    print_usage();
    return 1;
}
