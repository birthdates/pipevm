#include "pipevm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void stage_add_log(PipelineStage *st, const char *line) {
    if (st->log_count >= PIPEVM_MAX_LOG_LINES) {
        memmove(st->logs[0], st->logs[1],
                (PIPEVM_MAX_LOG_LINES - 1) * PIPEVM_MAX_LOG_LINE);
        st->log_count = PIPEVM_MAX_LOG_LINES - 1;
    }
    snprintf(st->logs[st->log_count], PIPEVM_MAX_LOG_LINE, "%s", line);
    /* strip trailing newline */
    size_t len = strlen(st->logs[st->log_count]);
    while (len > 0 && (st->logs[st->log_count][len - 1] == '\n' ||
                       st->logs[st->log_count][len - 1] == '\r')) {
        st->logs[st->log_count][--len] = '\0';
    }
    st->log_count++;
}

int pipevm_run_single_stage(Pipeline *p, int stage_idx) {
    if (!p || stage_idx < 0 || stage_idx >= p->stage_count) return -1;
    PipelineStage *st = &p->stages[stage_idx];

    /* Check dependencies */
    for (int d = 0; d < st->dep_count; d++) {
        int dep_idx = st->deps[d];
        if (p->stages[dep_idx].status == STAGE_FAIL || p->stages[dep_idx].status == STAGE_SKIP) {
            st->status = STAGE_SKIP;
            st->exit_code = -1;
            st->duration_ms = 0.0;
            stage_add_log(st, "Skipped because upstream dependency did not pass.");
            return 0;
        }
    }

    st->status = STAGE_RUNNING;
    st->log_count = 0;
    double t0 = now_ms();

    if (st->cmd[0] == '\0') {
        st->status = STAGE_PASS;
        st->exit_code = 0;
        st->duration_ms = now_ms() - t0;
        stage_add_log(st, "(no-op stage completed)");
        return 0;
    }

    int attempts = st->retries + 1;
    int rc = 0;
    for (int a = 0; a < attempts; a++) {
        char wrapped[PIPEVM_MAX_CMD + 16];
        snprintf(wrapped, sizeof(wrapped), "%s 2>&1", st->cmd);
        FILE *fp = popen(wrapped, "r");
        if (!fp) {
            stage_add_log(st, "Failed to spawn command shell.");
            rc = -1;
            continue;
        }
        char line[PIPEVM_MAX_LOG_LINE];
        while (fgets(line, sizeof(line), fp)) {
            stage_add_log(st, line);
        }
        rc = pclose(fp);
        if (rc == 0) break;
        if (a + 1 < attempts) {
            char msg[80];
            snprintf(msg, sizeof(msg), "Retry %d/%d after exit code %d...", a + 1, st->retries, rc);
            stage_add_log(st, msg);
        }
    }

    st->duration_ms = now_ms() - t0;
    st->exit_code = rc;
    st->status = (rc == 0) ? STAGE_PASS : STAGE_FAIL;
    return 0;
}

typedef struct {
    Pipeline *pipeline;
    bool verbose;
} HostRunnerCtx;

static int host_dispatch(void *ctx, uint32_t op, uint32_t arg, int64_t *io_value) {
    (void)io_value;
    HostRunnerCtx *h = (HostRunnerCtx *)ctx;
    Pipeline *p = h->pipeline;

    switch (op) {
        case OP_LOG_STR:
            if (h->verbose && (int)arg < p->string_count) {
                printf("[pipevm] %s\n", p->strings[arg]);
            }
            return 0;

        case OP_HASH_STAGE:
            if ((int)arg < p->stage_count) {
                PipelineStage *st = &p->stages[arg];
                st->cache_hash = pipevm_hash_asm(st->cmd, strlen(st->cmd)) ^
                                 pipevm_hash_asm(st->name, strlen(st->name));
            }
            return 0;

        case OP_WAIT_STAGE:
            if ((int)arg < p->stage_count) {
                PipelineStage *st = &p->stages[arg];
                for (int d = 0; d < st->dep_count; d++) {
                    if (p->stages[st->deps[d]].status == STAGE_FAIL ||
                        p->stages[st->deps[d]].status == STAGE_SKIP) {
                        st->status = STAGE_SKIP;
                        stage_add_log(st, "Skipped (upstream dependency failed).");
                        break;
                    }
                }
            }
            return 0;

        case OP_CALL_STAGE:
            if ((int)arg < p->stage_count) {
                PipelineStage *st = &p->stages[arg];
                if (st->status == STAGE_SKIP) {
                    if (h->verbose) printf("  [SKIP] %s\n", st->name);
                    return 0;
                }
                pipevm_run_single_stage(p, (int)arg);
                if (h->verbose) {
                    printf("  [%s] %-18s (%.1f ms)\n",
                           pipevm_status_name(st->status), st->name, st->duration_ms);
                }
            }
            return 0;

        default:
            return 0;
    }
}

void pipevm_reset_pipeline(Pipeline *p) {
    if (!p) return;
    for (int i = 0; i < p->stage_count; i++) {
        p->stages[i].status = STAGE_PENDING;
        p->stages[i].exit_code = 0;
        p->stages[i].duration_ms = 0.0;
        p->stages[i].log_count = 0;
    }
}

int pipevm_run_pipeline(Pipeline *p, bool simulate_if_empty, bool verbose) {
    (void)simulate_if_empty;
    if (!p) return -1;
    pipevm_reset_pipeline(p);

    HostRunnerCtx ctx = { .pipeline = p, .verbose = verbose };
    PipeVmState vm;
    memset(&vm, 0, sizeof(vm));
    vm.code = p->code;
    vm.code_len = (uint32_t)p->code_len;
    vm.host_call = host_dispatch;
    vm.host_ctx = &ctx;

    double t0 = now_ms();
    int rc = pipevm_exec_asm(&vm);
    double total_ms = now_ms() - t0;

    pipevm_store_append_history(p, vm.insn_count, total_ms);
    pipevm_cache_save(p);

    int failed = 0;
    for (int i = 0; i < p->stage_count; i++) {
        if (p->stages[i].status == STAGE_FAIL) failed++;
    }
    if (verbose) {
        printf("[pipevm] Executed %llu VM instructions (%s) in %.1f ms | %s\n",
               (unsigned long long)vm.insn_count,
               pipevm_backend_name(),
               total_ms,
               (rc == 0 && failed == 0) ? "SUCCESS" : "FAILED");
    }
    return (rc == 0 && failed == 0) ? 0 : 1;
}
