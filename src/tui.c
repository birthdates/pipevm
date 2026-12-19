#include "pipevm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#endif

typedef struct {
    const char *name;
    const char *accent;
    const char *ok;
    const char *err;
    const char *warn;
    const char *muted;
    const char *border;
} Theme;

static const Theme THEMES[4] = {
    { "Catppuccin", "\033[38;5;111m", "\033[38;5;114m", "\033[38;5;210m", "\033[38;5;221m", "\033[38;5;244m", "\033[38;5;239m" },
    { "Nord",       "\033[38;5;110m", "\033[38;5;108m", "\033[38;5;174m", "\033[38;5;179m", "\033[38;5;243m", "\033[38;5;238m" },
    { "Dracula",    "\033[38;5;141m", "\033[38;5;84m",  "\033[38;5;203m", "\033[38;5;228m", "\033[38;5;245m", "\033[38;5;60m"  },
    { "Mono",       "\033[1m",        "\033[37m",       "\033[1;37m",     "\033[37m",       "\033[90m",       "\033[90m"       }
};

#define RST "\033[0m"
#define BLD "\033[1m"
#define CLR "\033[2J\033[H"

#ifndef _WIN32
static struct termios g_orig_term;
static bool g_raw_active = false;

static void term_restore(void) {
    if (g_raw_active) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_orig_term);
        printf("\033[?25h");
        fflush(stdout);
        g_raw_active = false;
    }
}

static void term_enable_raw(void) {
    if (!isatty(STDIN_FILENO)) return;
    if (tcgetattr(STDIN_FILENO, &g_orig_term) == 0) {
        struct termios raw = g_orig_term;
        raw.c_lflag &= (tcflag_t)~(ECHO | ICANON);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
        g_raw_active = true;
        atexit(term_restore);
        printf("\033[?25l");
        fflush(stdout);
    }
}

static int read_key(void) {
    unsigned char c = 0;
    if (read(STDIN_FILENO, &c, 1) != 1) return 'q';
    if (c == 27) {
        unsigned char seq[2];
        if (read(STDIN_FILENO, &seq[0], 1) == 1 && seq[0] == '[') {
            if (read(STDIN_FILENO, &seq[1], 1) == 1) {
                if (seq[1] == 'A') return 'k';
                if (seq[1] == 'B') return 'j';
            }
        }
        return 27;
    }
    return (int)c;
}
#else
static void term_restore(void) {}
static void term_enable_raw(void) {}
static int read_key(void) { return 'q'; }
#endif

static const char *status_color(const Theme *th, StageStatus st) {
    switch (st) {
        case STAGE_PASS:
        case STAGE_CACHED:  return th->ok;
        case STAGE_FAIL:    return th->err;
        case STAGE_RUNNING:
        case STAGE_SKIP:    return th->warn;
        default:            return th->muted;
    }
}

static const char *status_icon(StageStatus st) {
    switch (st) {
        case STAGE_PASS:    return "●";
        case STAGE_CACHED:  return "◆";
        case STAGE_FAIL:    return "✖";
        case STAGE_RUNNING: return "◐";
        case STAGE_SKIP:    return "⊘";
        default:            return "○";
    }
}

static void render_dashboard(const Pipeline *p, int sel, int tab, int theme_idx, bool show_help, const char *flash) {
    const Theme *th = &THEMES[theme_idx & 3];
    printf(CLR);

    /* Count statuses */
    int pass = 0, fail = 0, pend = 0;
    double total_ms = 0.0;
    for (int i = 0; i < p->stage_count; i++) {
        if (p->stages[i].status == STAGE_PASS || p->stages[i].status == STAGE_CACHED) pass++;
        else if (p->stages[i].status == STAGE_FAIL) fail++;
        else pend++;
        total_ms += p->stages[i].duration_ms;
    }

    /* Header */
    printf("%s%s┌─────────────────────────────────────────────────────────────────────────────┐%s\n", BLD, th->border, RST);
    printf("%s│%s %s%spipevm v%s%s  %s│%s  %s%s%s  %s│%s  VM: %s%s%s  %s│%s  Theme: %s%s%s\n",
           th->border, RST,
           BLD, th->accent, PIPEVM_VERSION, RST,
           th->border, RST,
           BLD, p->name, RST,
           th->border, RST,
           th->ok, pipevm_backend_name(), RST,
           th->border, RST,
           th->accent, th->name, RST);
    printf("%s│%s Stages: %s%d pass%s  %s%d fail%s  %s%d pending%s  %s│%s  Bytecode: %d insns  %s│%s  Time: %.1f ms\n",
           th->border, RST,
           th->ok, pass, RST,
           th->err, fail, RST,
           th->muted, pend, RST,
           th->border, RST,
           p->code_len,
           th->border, RST,
           total_ms);
    printf("%s└─────────────────────────────────────────────────────────────────────────────┘%s\n", th->border, RST);

    if (show_help) {
        printf("\n  %s%sKEYBOARD SHORTCUTS%s\n", BLD, th->accent, RST);
        printf("  %s──────────────────────────────────────────%s\n", th->border, RST);
        printf("   %sj / ↓%s      Select next stage\n", BLD, RST);
        printf("   %sk / ↑%s      Select previous stage\n", BLD, RST);
        printf("   %sr%s          Run full pipeline through Assembly VM\n", BLD, RST);
        printf("   %ss%s          Run selected stage only\n", BLD, RST);
        printf("   %sd%s          Cycle demo pipelines (3 built-in)\n", BLD, RST);
        printf("   %st%s          Cycle color theme (Catppuccin/Nord/Dracula/Mono)\n", BLD, RST);
        printf("   %s1-4 / Tab%s  Switch inspector tab (Details/Logs/Bytecode/History)\n", BLD, RST);
        printf("   %sc%s          Reset stage statuses\n", BLD, RST);
        printf("   %s?%s          Toggle this help overlay\n", BLD, RST);
        printf("   %sq%s          Quit\n", BLD, RST);
        printf("\n  %sPress any key to close help...%s\n", th->muted, RST);
        fflush(stdout);
        return;
    }

    /* DAG View */
    printf("\n  %s%sPIPELINE DAG (Topological Layers)%s\n", BLD, th->accent, RST);
    for (int k = 0; k < p->topo_count; k++) {
        int idx = p->topo_order[k];
        const PipelineStage *st = &p->stages[idx];
        bool is_sel = (k == sel);
        const char *sc = status_color(th, st->status);

        printf("  %s", is_sel ? th->accent : " ");
        printf("%s ", is_sel ? "▸" : " ");
        for (int l = 0; l < st->layer; l++) {
            printf("%s│  %s", th->border, RST);
        }
        if (st->layer > 0) {
            printf("%s├─%s ", th->border, RST);
        }
        printf("%s%s %-7s%s %s%-18s%s",
               sc, status_icon(st->status), pipevm_status_name(st->status), RST,
               is_sel ? BLD : "", st->name, RST);
        if (st->duration_ms > 0.0) {
            printf(" %s%.1f ms%s", th->muted, st->duration_ms, RST);
        }
        if (st->tags[0] != '\0') {
            printf("  %s[%s]%s", th->muted, st->tags, RST);
        }
        printf("\n");
    }

    /* Inspector Tabs */
    printf("\n  %s─────────────────────────────────────────────────────────────────────────────%s\n", th->border, RST);
    const char *tab_names[4] = { "1:Details", "2:Logs", "3:Bytecode", "4:History" };
    printf("  ");
    for (int i = 0; i < 4; i++) {
        if (i == tab) printf("%s%s[ %s ]%s  ", BLD, th->accent, tab_names[i], RST);
        else printf("%s  %s  %s  ", th->muted, tab_names[i], RST);
    }
    printf("\n\n");

    int stage_idx = (sel >= 0 && sel < p->topo_count) ? p->topo_order[sel] : 0;
    const PipelineStage *st = &p->stages[stage_idx];

    if (tab == 0) {
        printf("  %sStage:%s      %s%s%s (Layer %d)\n", BLD, RST, th->accent, st->name, RST, st->layer);
        printf("  %sStatus:%s     %s%s%s (exit=%d, %.1f ms)\n", BLD, RST, status_color(th, st->status), pipevm_status_name(st->status), RST, st->exit_code, st->duration_ms);
        printf("  %sCommand:%s    %s\n", BLD, RST, st->cmd[0] ? st->cmd : "(none)");
        printf("  %sCache Hash:%s 0x%016llx\n", BLD, RST, (unsigned long long)st->cache_hash);
        printf("  %sDepends On:%s ", BLD, RST);
        if (st->dep_count == 0) printf("(root stage)\n");
        else {
            for (int d = 0; d < st->dep_count; d++) {
                printf("%s%s", st->dep_names[d], (d + 1 < st->dep_count) ? ", " : "\n");
            }
        }
        printf("  %sPolicy:%s     timeout=%ds  retries=%d\n", BLD, RST, st->timeout_sec, st->retries);
    } else if (tab == 1) {
        if (st->log_count == 0) {
            printf("  %sNo logs yet for '%s'. Press 'r' to run pipeline or 's' to run stage.%s\n", th->muted, st->name, RST);
        } else {
            int start = (st->log_count > 10) ? st->log_count - 10 : 0;
            for (int i = start; i < st->log_count; i++) {
                printf("  %s│%s %s\n", th->border, RST, st->logs[i]);
            }
        }
    } else if (tab == 2) {
        char buf[4096];
        pipevm_disasm(p, buf, sizeof(buf));
        int lines = 0;
        const char *c = buf;
        while (*c && lines < 12) {
            printf("  ");
            while (*c && *c != '\n') putchar(*c++);
            putchar('\n');
            if (*c == '\n') c++;
            lines++;
        }
        if (*c) printf("  %s... (run 'pipevm disasm' for full listing)%s\n", th->muted, RST);
    } else if (tab == 3) {
        HistoryEntry hist[8];
        int n = pipevm_store_load_history(hist, 8);
        if (n == 0) {
            printf("  %sNo run history recorded yet. Press 'r' to execute a pipeline.%s\n", th->muted, RST);
        } else {
            printf("  %s%-19s  %-18s  %4s  %4s  %8s  %6s%s\n",
                   BLD, "TIMESTAMP", "PIPELINE", "PASS", "FAIL", "TIME", "INSNS", RST);
            for (int i = 0; i < n; i++) {
                printf("  %-19s  %-18s  %s%4d%s  %s%4d%s  %6.1fms  %6llu\n",
                       hist[i].timestamp, hist[i].pipeline_name,
                       th->ok, hist[i].passed, RST,
                       hist[i].failed > 0 ? th->err : th->muted, hist[i].failed, RST,
                       hist[i].total_ms, (unsigned long long)hist[i].insn_count);
            }
        }
    }

    if (flash && flash[0]) {
        printf("\n  %s▸ %s%s\n", th->warn, flash, RST);
    }
    printf("\n  %s[r]%s Run  %s[s]%s Stage  %s[d]%s Demo  %s[t]%s Theme  %s[Tab]%s View  %s[c]%s Reset  %s[?]%s Help  %s[q]%s Quit\n",
           BLD, RST, BLD, RST, BLD, RST, BLD, RST, BLD, RST, BLD, RST, BLD, RST, BLD, RST);
    fflush(stdout);
}

int pipevm_tui_run(Pipeline *initial, int demo_idx) {
#ifdef _WIN32
    printf("pipevm v%s (%s)\nInteractive TUI requires POSIX terminal; running '%s' in batch mode.\n",
           PIPEVM_VERSION, pipevm_backend_name(), initial->name);
    return pipevm_run_pipeline(initial, true, true);
#else
    if (!isatty(STDIN_FILENO)) {
        return pipevm_run_pipeline(initial, true, true);
    }

    Pipeline p = *initial;
    int sel = 0;
    int tab = 0;
    int theme_idx = pipevm_store_load_theme();
    bool show_help = false;
    char flash[128] = "Ready — press 'r' to execute via Assembly Bytecode VM.";

    term_enable_raw();

    while (1) {
        render_dashboard(&p, sel, tab, theme_idx, show_help, flash);
        int key = read_key();
        if (show_help) {
            show_help = false;
            continue;
        }
        flash[0] = '\0';

        if (key == 'q' || key == 'Q') {
            break;
        } else if (key == 'j') {
            if (sel + 1 < p.topo_count) sel++;
        } else if (key == 'k') {
            if (sel > 0) sel--;
        } else if (key == '?') {
            show_help = true;
        } else if (key == '\t') {
            tab = (tab + 1) % 4;
        } else if (key >= '1' && key <= '4') {
            tab = key - '1';
        } else if (key == 't') {
            theme_idx = (theme_idx + 1) % 4;
            pipevm_store_save_theme(theme_idx);
            snprintf(flash, sizeof(flash), "Switched theme to %s", THEMES[theme_idx].name);
        } else if (key == 'c') {
            pipevm_reset_pipeline(&p);
            snprintf(flash, sizeof(flash), "Cleared stage statuses.");
        } else if (key == 'r') {
            int rc = pipevm_run_pipeline(&p, true, false);
            snprintf(flash, sizeof(flash), "Pipeline finished: %s", rc == 0 ? "ALL PASSED" : "FAILED");
        } else if (key == 's') {
            int sidx = p.topo_order[sel];
            pipevm_run_single_stage(&p, sidx);
            snprintf(flash, sizeof(flash), "Stage '%s': %s (%.1f ms)",
                     p.stages[sidx].name, pipevm_status_name(p.stages[sidx].status), p.stages[sidx].duration_ms);
        } else if (key == 'd') {
            demo_idx = (demo_idx + 1) % pipevm_demo_count();
            char err[128];
            if (pipevm_load_demo(demo_idx, &p, err, sizeof(err)) == 0) {
                sel = 0;
                snprintf(flash, sizeof(flash), "Loaded demo pipeline '%s'", p.name);
            }
        }
    }

    term_restore();
    printf(CLR);
    return 0;
#endif
}
