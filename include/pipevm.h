#ifndef PIPEVM_H
#define PIPEVM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define PIPEVM_VERSION "0.1.0"
#define PIPEVM_MAX_STAGES 64
#define PIPEVM_MAX_DEPS 16
#define PIPEVM_MAX_NAME 64
#define PIPEVM_MAX_CMD 256
#define PIPEVM_MAX_TAGS 128
#define PIPEVM_MAX_CODE 1024
#define PIPEVM_MAX_STACK 64
#define PIPEVM_MAX_STRINGS 128
#define PIPEVM_MAX_STR_LEN 128
#define PIPEVM_MAX_LOG_LINE 256
#define PIPEVM_MAX_LOG_LINES 32

/* PipeVM Bytecode Opcodes (32-bit fixed-width instruction: [op:8][arg:24]) */
typedef enum {
    OP_NOP        = 0x00,
    OP_PUSH_IMM   = 0x01, /* push signed 24-bit immediate */
    OP_LOAD_STR   = 0x02, /* push string table index */
    OP_ADD        = 0x10,
    OP_SUB        = 0x11,
    OP_MUL        = 0x12,
    OP_DIV        = 0x13,
    OP_MOD        = 0x14,
    OP_EQ         = 0x15,
    OP_NE         = 0x16,
    OP_LT         = 0x17,
    OP_GT         = 0x18,
    OP_JMP        = 0x20, /* pc = arg */
    OP_JZ         = 0x21, /* pop; if 0 pc = arg */
    OP_JNZ        = 0x22, /* pop; if != 0 pc = arg */
    OP_CALL_STAGE = 0x30, /* host callback: run stage arg */
    OP_WAIT_STAGE = 0x31, /* verify deps of stage arg passed */
    OP_SET_STATUS = 0x32, /* pop status; mark stage arg */
    OP_HASH_STAGE = 0x33, /* compute cache key hash for stage arg */
    OP_LOG_STR    = 0x34, /* log string table index arg */
    OP_HALT       = 0xFF
} PipeOp;

#define PVM_ENCODE(op, arg) ((((uint32_t)(op) & 0xFFu) << 24) | ((uint32_t)(arg) & 0x00FFFFFFu))
#define PVM_OP(ins)         (((ins) >> 24) & 0xFFu)
#define PVM_ARG(ins)        ((ins) & 0x00FFFFFFu)

typedef enum {
    STAGE_PENDING = 0,
    STAGE_RUNNING = 1,
    STAGE_PASS    = 2,
    STAGE_FAIL    = 3,
    STAGE_SKIP    = 4,
    STAGE_CACHED  = 5
} StageStatus;

typedef struct {
    char name[PIPEVM_MAX_NAME];
    char cmd[PIPEVM_MAX_CMD];
    char tags[PIPEVM_MAX_TAGS];
    int  deps[PIPEVM_MAX_DEPS];
    char dep_names[PIPEVM_MAX_DEPS][PIPEVM_MAX_NAME];
    int  dep_count;
    int  timeout_sec;
    int  retries;
    int  layer;          /* topological depth (0 = root) */
    StageStatus status;
    int  exit_code;
    double duration_ms;
    uint64_t cache_hash;
    char logs[PIPEVM_MAX_LOG_LINES][PIPEVM_MAX_LOG_LINE];
    int  log_count;
} PipelineStage;

typedef struct {
    char name[PIPEVM_MAX_NAME];
    char source_path[256];
    PipelineStage stages[PIPEVM_MAX_STAGES];
    int stage_count;
    int topo_order[PIPEVM_MAX_STAGES];
    int topo_count;
    int max_layer;

    /* Compiled PipeVM bytecode */
    uint32_t code[PIPEVM_MAX_CODE];
    int code_len;
    char strings[PIPEVM_MAX_STRINGS][PIPEVM_MAX_STR_LEN];
    int string_count;
    uint64_t program_hash;
} Pipeline;

/* Callback invoked by the Assembly VM for host-side stage execution */
typedef int (*PipeVmHostCall)(void *ctx, uint32_t op, uint32_t arg, int64_t *io_value);

/* VM execution context passed to Assembly core */
typedef struct {
    const uint32_t *code;      /* offset 0  */
    uint32_t        code_len;  /* offset 8  */
    uint32_t        pc;        /* offset 12 */
    int32_t         sp;        /* offset 16 */
    int32_t         status;    /* offset 20: 0=OK, non-zero=error */
    uint64_t        insn_count;/* offset 24 */
    PipeVmHostCall  host_call; /* offset 32 */
    void           *host_ctx;  /* offset 40 */
    int64_t         stack[PIPEVM_MAX_STACK]; /* offset 48 */
} PipeVmState;

/* Assembly / fallback core entry points */
int      pipevm_exec_asm(PipeVmState *vm);
uint64_t pipevm_hash_asm(const void *data, size_t len);
const char *pipevm_backend_name(void);

/* Compiler & DAG engine */
int  pipevm_parse_file(const char *path, Pipeline *out, char *err, size_t err_cap);
int  pipevm_parse_string(const char *src, const char *name_hint, Pipeline *out, char *err, size_t err_cap);
int  pipevm_compile_dag(Pipeline *p, char *err, size_t err_cap);
void pipevm_disasm(const Pipeline *p, char *buf, size_t cap);
const char *pipevm_op_name(uint32_t op);
const char *pipevm_status_name(StageStatus st);

/* Runner */
int pipevm_run_pipeline(Pipeline *p, bool simulate_if_empty, bool verbose);
int pipevm_run_single_stage(Pipeline *p, int stage_idx);
void pipevm_reset_pipeline(Pipeline *p);

/* Persistence & themes */
typedef struct {
    char timestamp[32];
    char pipeline_name[PIPEVM_MAX_NAME];
    int  passed;
    int  failed;
    int  skipped;
    double total_ms;
    uint64_t insn_count;
} HistoryEntry;

void pipevm_store_ensure_dir(void);
void pipevm_store_append_history(const Pipeline *p, uint64_t insn_count, double total_ms);
int  pipevm_store_load_history(HistoryEntry *entries, int max_entries);
int  pipevm_store_load_theme(void);
void pipevm_store_save_theme(int theme_idx);
int  pipevm_cache_save(const Pipeline *p);

/* Demo pipelines */
int pipevm_load_demo(int index, Pipeline *out, char *err, size_t err_cap);
int pipevm_demo_count(void);

/* Interactive TUI */
int pipevm_tui_run(Pipeline *initial, int demo_idx);

#endif /* PIPEVM_H */
