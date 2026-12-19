# pipevm

[![CI & Release](https://github.com/birthdates/pipevm/actions/workflows/ci.yml/badge.svg)](https://github.com/birthdates/pipevm/actions/workflows/ci.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)

A local CI/CD pipeline runner and interactive DAG visualization dashboard powered by a **custom bytecode compiler and stack VM written in ARM64 & x86-64 Assembly**.

![pipevm Dashboard Preview](assets/preview.svg)

## Why I built this

Most local pipeline runners bury simple DAG scheduling under heavy runtimes or megabytes of YAML dependencies. I wanted to see how clean, fast, and transparent a CI/CD runner becomes when you treat a pipeline as a **compiled bytecode program** executed directly by a hand-written Assembly VM loop—with a crisp interactive terminal dashboard, instant disassembly, and zero external dependencies.

## Features

| Feature | Description |
| :--- | :--- |
| **Assembly Bytecode VM** | Custom 32-bit fixed-width ISA executed in hand-written **ARM64** (`src/asm/vm_arm64.s`) and **x86-64** (`src/asm/vm_x86_64.s`) Assembly, with a C11 fallback for Windows/other targets. |
| **Pipeline DSL Compiler** | Lexer, parser, dependency resolver, Kahn's topological sort, cycle detector, and bytecode emitter with human-readable error messages. |
| **Interactive TUI Dashboard** | Live DAG layer visualization, stage inspector, logs, bytecode disassembly, run history, and 4 switchable themes (`Catppuccin`, `Nord`, `Dracula`, `Mono`). |
| **Fast Assembly Hashing** | Native DJB2 cache-key hashing in Assembly (`pipevm_hash_asm`) for stage and program bytecode fingerprinting. |
| **Local Persistence** | Append-only run history (`.pipevm/history.tsv`), theme config (`.pipevm/config.cfg`), and binary bytecode cache (`.pipevm/cache/*.pbc`). |
| **Zero Dependencies** | Pure Assembly + C11 standard library. Compiles in under a second with `-Wall -Wextra -Werror`. |

## Benchmarks

Reproducible locally with `make bench` (Apple Silicon ARM64, `-O2`):

| Benchmark | Result |
| :--- | :--- |
| **VM Bytecode Dispatch** (`ARM64-ASM`) | **254.6 M insns/sec** (**3.9 ns/insn**) |
| **DJB2 Cache Hashing** (`ARM64-ASM`) | **913.5 MB/s** |

## Quick Start

```bash
# Build and run the interactive TUI dashboard (demo pipelines preloaded)
make run

# Run the unit & integration test suite
make test

# Validate, disassemble, or run a pipeline headlessly
./pipevm validate examples/backend-ci.pipe
./pipevm disasm examples/backend-ci.pipe
./pipevm run examples/backend-ci.pipe

# Run the Assembly VM benchmark
make bench
```

### Keyboard Shortcuts (TUI)

| Key | Action |
| :--- | :--- |
| `j` / `k` or `↑` / `↓` | Select stage in DAG |
| `r` | Run full pipeline through the Assembly VM |
| `s` | Run selected stage only |
| `d` | Cycle built-in demo pipelines |
| `t` | Cycle color theme |
| `1`–`4` / `Tab` | Switch inspector tab (Details, Logs, Bytecode, History) |
| `c` | Reset stage statuses |
| `?` | Toggle help overlay |
| `q` | Quit |

## License

Licensed under the [GNU General Public License v3.0](LICENSE).
