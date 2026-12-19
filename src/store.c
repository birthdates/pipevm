#include "pipevm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir(p, 0755)
#endif

void pipevm_store_ensure_dir(void) {
    MKDIR(".pipevm");
    MKDIR(".pipevm/cache");
}

void pipevm_store_append_history(const Pipeline *p, uint64_t insn_count, double total_ms) {
    if (!p) return;
    pipevm_store_ensure_dir();
    FILE *f = fopen(".pipevm/history.tsv", "a");
    if (!f) return;

    int passed = 0, failed = 0, skipped = 0;
    for (int i = 0; i < p->stage_count; i++) {
        if (p->stages[i].status == STAGE_PASS || p->stages[i].status == STAGE_CACHED) passed++;
        else if (p->stages[i].status == STAGE_FAIL) failed++;
        else if (p->stages[i].status == STAGE_SKIP) skipped++;
    }

    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    char ts[32] = "unknown";
    if (tm) strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tm);

    fprintf(f, "%s\t%s\t%d\t%d\t%d\t%.1f\t%llu\n",
            ts, p->name, passed, failed, skipped, total_ms, (unsigned long long)insn_count);
    fclose(f);
}

int pipevm_store_load_history(HistoryEntry *entries, int max_entries) {
    if (!entries || max_entries <= 0) return 0;
    FILE *f = fopen(".pipevm/history.tsv", "r");
    if (!f) return 0;

    HistoryEntry tmp[256];
    int total = 0;
    char line[256];
    while (fgets(line, sizeof(line), f) && total < 256) {
        HistoryEntry *e = &tmp[total];
        unsigned long long insns = 0;
        if (sscanf(line, "%31[^\t]\t%63[^\t]\t%d\t%d\t%d\t%lf\t%llu",
                   e->timestamp, e->pipeline_name,
                   &e->passed, &e->failed, &e->skipped,
                   &e->total_ms, &insns) == 7) {
            e->insn_count = (uint64_t)insns;
            total++;
        }
    }
    fclose(f);

    int count = 0;
    for (int i = total - 1; i >= 0 && count < max_entries; i--) {
        entries[count++] = tmp[i];
    }
    return count;
}

int pipevm_store_load_theme(void) {
    FILE *f = fopen(".pipevm/config.cfg", "r");
    if (!f) return 0;
    int idx = 0;
    char line[64];
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "theme=%d", &idx) == 1) break;
    }
    fclose(f);
    if (idx < 0 || idx > 3) idx = 0;
    return idx;
}

void pipevm_store_save_theme(int theme_idx) {
    pipevm_store_ensure_dir();
    FILE *f = fopen(".pipevm/config.cfg", "w");
    if (!f) return;
    fprintf(f, "theme=%d\n", theme_idx);
    fclose(f);
}

int pipevm_cache_save(const Pipeline *p) {
    if (!p) return -1;
    pipevm_store_ensure_dir();
    char path[128];
    snprintf(path, sizeof(path), ".pipevm/cache/%016llx.pbc", (unsigned long long)p->program_hash);
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    const char magic[4] = { 'P', 'V', 'M', '1' };
    fwrite(magic, 1, 4, f);
    uint32_t len = (uint32_t)p->code_len;
    fwrite(&len, sizeof(len), 1, f);
    fwrite(p->code, sizeof(uint32_t), len, f);
    fclose(f);
    return 0;
}
