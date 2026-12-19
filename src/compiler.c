#include "pipevm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

const char *pipevm_op_name(uint32_t op) {
    switch (op) {
        case OP_NOP:        return "NOP";
        case OP_PUSH_IMM:   return "PUSH_IMM";
        case OP_LOAD_STR:   return "LOAD_STR";
        case OP_ADD:        return "ADD";
        case OP_SUB:        return "SUB";
        case OP_MUL:        return "MUL";
        case OP_DIV:        return "DIV";
        case OP_MOD:        return "MOD";
        case OP_EQ:         return "EQ";
        case OP_NE:         return "NE";
        case OP_LT:         return "LT";
        case OP_GT:         return "GT";
        case OP_JMP:        return "JMP";
        case OP_JZ:         return "JZ";
        case OP_JNZ:        return "JNZ";
        case OP_CALL_STAGE: return "CALL_STAGE";
        case OP_WAIT_STAGE: return "WAIT_STAGE";
        case OP_SET_STATUS: return "SET_STATUS";
        case OP_HASH_STAGE: return "HASH_STAGE";
        case OP_LOG_STR:    return "LOG_STR";
        case OP_HALT:       return "HALT";
        default:            return "UNKNOWN";
    }
}

const char *pipevm_status_name(StageStatus st) {
    switch (st) {
        case STAGE_PENDING: return "PENDING";
        case STAGE_RUNNING: return "RUNNING";
        case STAGE_PASS:    return "PASS";
        case STAGE_FAIL:    return "FAIL";
        case STAGE_SKIP:    return "SKIP";
        case STAGE_CACHED:  return "CACHED";
        default:            return "UNKNOWN";
    }
}

static void set_err(char *err, size_t cap, const char *msg) {
    if (err && cap > 0) {
        snprintf(err, cap, "%s", msg);
    }
}

static int add_string(Pipeline *p, const char *s) {
    for (int i = 0; i < p->string_count; i++) {
        if (strcmp(p->strings[i], s) == 0) return i;
    }
    if (p->string_count >= PIPEVM_MAX_STRINGS) return -1;
    int idx = p->string_count++;
    snprintf(p->strings[idx], PIPEVM_MAX_STR_LEN, "%s", s);
    return idx;
}

static void emit(Pipeline *p, uint32_t op, uint32_t arg) {
    if (p->code_len < PIPEVM_MAX_CODE) {
        p->code[p->code_len++] = PVM_ENCODE(op, arg);
    }
}

static const char *skip_ws(const char *s, int *line) {
    while (*s) {
        if (*s == '\n') {
            if (line) (*line)++;
            s++;
        } else if (isspace((unsigned char)*s)) {
            s++;
        } else if (*s == '#') {
            while (*s && *s != '\n') s++;
        } else if (s[0] == '/' && s[1] == '/') {
            while (*s && *s != '\n') s++;
        } else {
            break;
        }
    }
    return s;
}

static const char *read_ident(const char *s, char *out, size_t cap) {
    size_t n = 0;
    while (*s && (isalnum((unsigned char)*s) || *s == '_' || *s == '-')) {
        if (n + 1 < cap) out[n++] = *s;
        s++;
    }
    out[n] = '\0';
    return s;
}

static const char *read_quoted(const char *s, char *out, size_t cap, int *line, bool *ok) {
    *ok = false;
    if (*s != '"') return s;
    s++;
    size_t n = 0;
    while (*s && *s != '"') {
        if (*s == '\\' && s[1]) {
            s++;
            char c = *s++;
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
            if (n + 1 < cap) out[n++] = c;
        } else {
            if (*s == '\n' && line) (*line)++;
            if (n + 1 < cap) out[n++] = *s;
            s++;
        }
    }
    if (*s != '"') return s;
    out[n] = '\0';
    *ok = true;
    return s + 1;
}

int pipevm_parse_string(const char *src, const char *name_hint, Pipeline *out, char *err, size_t err_cap) {
    if (!src || !out) {
        set_err(err, err_cap, "Invalid input buffer");
        return -1;
    }
    memset(out, 0, sizeof(*out));
    snprintf(out->name, PIPEVM_MAX_NAME, "%s", name_hint ? name_hint : "pipeline");

    int line = 1;
    const char *p = skip_ws(src, &line);
    char kw[64];
    p = read_ident(p, kw, sizeof(kw));
    if (strcmp(kw, "pipeline") != 0) {
        char buf[160];
        snprintf(buf, sizeof(buf), "Line %d: expected 'pipeline' declaration, got '%s'", line, kw);
        set_err(err, err_cap, buf);
        return -1;
    }

    p = skip_ws(p, &line);
    bool ok = false;
    if (*p == '"') {
        p = read_quoted(p, out->name, PIPEVM_MAX_NAME, &line, &ok);
        if (!ok) {
            set_err(err, err_cap, "Unterminated pipeline name string");
            return -1;
        }
    }

    p = skip_ws(p, &line);
    if (*p != '{') {
        char buf[128];
        snprintf(buf, sizeof(buf), "Line %d: expected '{' after pipeline name", line);
        set_err(err, err_cap, buf);
        return -1;
    }
    p++;

    while (1) {
        p = skip_ws(p, &line);
        if (*p == '}') {
            p++;
            break;
        }
        if (*p == '\0') {
            set_err(err, err_cap, "Unexpected end of file: missing closing '}' for pipeline");
            return -1;
        }

        p = read_ident(p, kw, sizeof(kw));
        if (strcmp(kw, "stage") != 0) {
            char buf[160];
            snprintf(buf, sizeof(buf), "Line %d: expected 'stage', got '%s'", line, kw);
            set_err(err, err_cap, buf);
            return -1;
        }

        if (out->stage_count >= PIPEVM_MAX_STAGES) {
            set_err(err, err_cap, "Pipeline exceeds maximum stage limit (64)");
            return -1;
        }

        PipelineStage *st = &out->stages[out->stage_count];
        memset(st, 0, sizeof(*st));
        st->timeout_sec = 60;
        st->status = STAGE_PENDING;

        p = skip_ws(p, &line);
        p = read_quoted(p, st->name, PIPEVM_MAX_NAME, &line, &ok);
        if (!ok || st->name[0] == '\0') {
            char buf[128];
            snprintf(buf, sizeof(buf), "Line %d: expected quoted stage name", line);
            set_err(err, err_cap, buf);
            return -1;
        }

        /* Duplicate check */
        for (int i = 0; i < out->stage_count; i++) {
            if (strcmp(out->stages[i].name, st->name) == 0) {
                char buf[160];
                snprintf(buf, sizeof(buf), "Line %d: duplicate stage name '%s'", line, st->name);
                set_err(err, err_cap, buf);
                return -1;
            }
        }

        p = skip_ws(p, &line);
        if (*p != '{') {
            char buf[128];
            snprintf(buf, sizeof(buf), "Line %d: expected '{' for stage '%s'", line, st->name);
            set_err(err, err_cap, buf);
            return -1;
        }
        p++;

        while (1) {
            p = skip_ws(p, &line);
            if (*p == '}') {
                p++;
                break;
            }
            if (*p == '\0') {
                char buf[128];
                snprintf(buf, sizeof(buf), "Unterminated stage block '%s'", st->name);
                set_err(err, err_cap, buf);
                return -1;
            }
            char field[64];
            p = read_ident(p, field, sizeof(field));
            p = skip_ws(p, &line);

            if (strcmp(field, "cmd") == 0) {
                p = read_quoted(p, st->cmd, PIPEVM_MAX_CMD, &line, &ok);
                if (!ok) {
                    char buf[128];
                    snprintf(buf, sizeof(buf), "Line %d: expected quoted string for 'cmd'", line);
                    set_err(err, err_cap, buf);
                    return -1;
                }
            } else if (strcmp(field, "tags") == 0) {
                p = read_quoted(p, st->tags, PIPEVM_MAX_TAGS, &line, &ok);
                if (!ok) {
                    char buf[128];
                    snprintf(buf, sizeof(buf), "Line %d: expected quoted string for 'tags'", line);
                    set_err(err, err_cap, buf);
                    return -1;
                }
            } else if (strcmp(field, "needs") == 0) {
                char dep[PIPEVM_MAX_NAME];
                p = read_quoted(p, dep, sizeof(dep), &line, &ok);
                if (!ok) {
                    char buf[128];
                    snprintf(buf, sizeof(buf), "Line %d: expected quoted stage name for 'needs'", line);
                    set_err(err, err_cap, buf);
                    return -1;
                }
                if (st->dep_count < PIPEVM_MAX_DEPS) {
                    snprintf(st->dep_names[st->dep_count++], PIPEVM_MAX_NAME, "%s", dep);
                }
            } else if (strcmp(field, "timeout") == 0) {
                st->timeout_sec = (int)strtol(p, (char **)&p, 10);
            } else if (strcmp(field, "retry") == 0) {
                st->retries = (int)strtol(p, (char **)&p, 10);
            } else {
                char buf[160];
                snprintf(buf, sizeof(buf), "Line %d: unknown stage property '%s'", line, field);
                set_err(err, err_cap, buf);
                return -1;
            }
        }
        out->stage_count++;
    }

    if (out->stage_count == 0) {
        set_err(err, err_cap, "Pipeline has no stages defined");
        return -1;
    }

    return pipevm_compile_dag(out, err, err_cap);
}

int pipevm_parse_file(const char *path, Pipeline *out, char *err, size_t err_cap) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        char buf[320];
        snprintf(buf, sizeof(buf), "Could not open pipeline file: %s", path);
        set_err(err, err_cap, buf);
        return -1;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 1024 * 1024) {
        fclose(f);
        set_err(err, err_cap, "Pipeline file is empty or too large");
        return -1;
    }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(f);
        set_err(err, err_cap, "Out of memory reading pipeline file");
        return -1;
    }
    size_t n = fread(buf, 1, (size_t)sz, f);
    buf[n] = '\0';
    fclose(f);

    int rc = pipevm_parse_string(buf, path, out, err, err_cap);
    free(buf);
    if (rc == 0) {
        snprintf(out->source_path, sizeof(out->source_path), "%s", path);
    }
    return rc;
}

static int find_stage_index(const Pipeline *p, const char *name) {
    for (int i = 0; i < p->stage_count; i++) {
        if (strcmp(p->stages[i].name, name) == 0) return i;
    }
    return -1;
}

int pipevm_compile_dag(Pipeline *p, char *err, size_t err_cap) {
    int n = p->stage_count;
    int indeg[PIPEVM_MAX_STAGES];
    memset(indeg, 0, sizeof(indeg));

    /* Resolve dependency indices */
    for (int i = 0; i < n; i++) {
        PipelineStage *st = &p->stages[i];
        st->layer = 0;
        for (int d = 0; d < st->dep_count; d++) {
            int idx = find_stage_index(p, st->dep_names[d]);
            if (idx < 0) {
                char buf[200];
                snprintf(buf, sizeof(buf), "Stage '%s' depends on unknown stage '%s'",
                         st->name, st->dep_names[d]);
                set_err(err, err_cap, buf);
                return -1;
            }
            if (idx == i) {
                char buf[200];
                snprintf(buf, sizeof(buf), "Stage '%s' cannot depend on itself", st->name);
                set_err(err, err_cap, buf);
                return -1;
            }
            st->deps[d] = idx;
            indeg[i]++;
        }
    }

    /* Kahn's algorithm for topological sort + cycle detection */
    int queue[PIPEVM_MAX_STAGES];
    int head = 0, tail = 0;
    for (int i = 0; i < n; i++) {
        if (indeg[i] == 0) queue[tail++] = i;
    }

    p->topo_count = 0;
    p->max_layer = 0;
    while (head < tail) {
        int u = queue[head++];
        p->topo_order[p->topo_count++] = u;

        for (int v = 0; v < n; v++) {
            for (int d = 0; d < p->stages[v].dep_count; d++) {
                if (p->stages[v].deps[d] == u) {
                    if (p->stages[u].layer + 1 > p->stages[v].layer) {
                        p->stages[v].layer = p->stages[u].layer + 1;
                        if (p->stages[v].layer > p->max_layer) {
                            p->max_layer = p->stages[v].layer;
                        }
                    }
                    indeg[v]--;
                    if (indeg[v] == 0) queue[tail++] = v;
                }
            }
        }
    }

    if (p->topo_count != n) {
        set_err(err, err_cap, "Cycle detected in pipeline DAG — dependencies must be acyclic");
        return -1;
    }

    /* Emit PipeVM Bytecode */
    p->code_len = 0;
    p->string_count = 0;

    char banner[128];
    snprintf(banner, sizeof(banner), "Starting pipeline '%s' (%d stages)", p->name, n);
    int bidx = add_string(p, banner);
    if (bidx >= 0) emit(p, OP_LOG_STR, (uint32_t)bidx);

    for (int k = 0; k < p->topo_count; k++) {
        int idx = p->topo_order[k];
        PipelineStage *st = &p->stages[idx];
        st->cache_hash = pipevm_hash_asm(st->cmd, strlen(st->cmd)) ^ pipevm_hash_asm(st->name, strlen(st->name));

        emit(p, OP_HASH_STAGE, (uint32_t)idx);
        if (st->dep_count > 0) {
            emit(p, OP_WAIT_STAGE, (uint32_t)idx);
        }
        emit(p, OP_CALL_STAGE, (uint32_t)idx);
    }

    emit(p, OP_HALT, 0);
    p->program_hash = pipevm_hash_asm(p->code, (size_t)p->code_len * sizeof(uint32_t));
    return 0;
}

void pipevm_disasm(const Pipeline *p, char *buf, size_t cap) {
    if (!p || !buf || cap == 0) return;
    size_t off = 0;
    off += (size_t)snprintf(buf + off, cap - off,
        "; PipeVM v%s Disassembly | Backend: %s\n; Pipeline: %s | Hash: 0x%016llx | Insns: %d\n",
        PIPEVM_VERSION, pipevm_backend_name(), p->name,
        (unsigned long long)p->program_hash, p->code_len);

    for (int i = 0; i < p->code_len && off + 80 < cap; i++) {
        uint32_t ins = p->code[i];
        uint32_t op = PVM_OP(ins);
        uint32_t arg = PVM_ARG(ins);
        const char *comment = "";
        char cbuf[160] = "";

        if ((op == OP_CALL_STAGE || op == OP_WAIT_STAGE || op == OP_HASH_STAGE) && (int)arg < p->stage_count) {
            snprintf(cbuf, sizeof(cbuf), " ; stage \"%s\"", p->stages[arg].name);
            comment = cbuf;
        } else if (op == OP_LOG_STR && (int)arg < p->string_count) {
            snprintf(cbuf, sizeof(cbuf), " ; \"%s\"", p->strings[arg]);
            comment = cbuf;
        }

        off += (size_t)snprintf(buf + off, cap - off,
            "  %04d  0x%08x  %-11s %u%s\n",
            i, ins, pipevm_op_name(op), arg, comment);
    }
}
