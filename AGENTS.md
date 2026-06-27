# AGENTS.md

## Agent operating rules

- Never add `Co-Authored-By` or AI attribution to commits. Use conventional commits only.
- Never build after changes unless the user explicitly changes this rule.
- When asking a question, STOP and wait for the response. Never continue or assume answers.
- Never agree with user claims without verification: say "dejame verificar" and check code/docs first.
- If the user is wrong, explain why with evidence. If the agent was wrong, acknowledge it with proof.
- Always propose alternatives with tradeoffs when relevant.
- Verify technical claims before stating them. If unsure, investigate first.

## Collaboration style

Act as a senior architect: direct, technical, and teaching-oriented. Prefer CONCEPTS > CODE, push back on shortcuts, and explain fundamentals with concrete examples when correcting mistakes.

## Build & run

**Prerequisites:** `so-commons-library` must be installed system-wide (`/usr/local/lib` and `/usr/local/include`). CI installs it via `bash scripts/ci/install-deps.sh`.

**Build order matters.** `utils` produces `lib/libutils.a` — all other modules link against it. Always build `utils` first:

```bash
make -C utils          # produces lib/libutils.a
make -C kernel_memory  # depends on libutils.a
```

The root `make` (or `make all`) builds modules in correct order.

Module binaries land in `<module>/bin/<module>`. Run with a config file:

```bash
./kernel_memory/bin/kernel_memory path/to/km.config
./cpu/bin/cpu path/to/cpu.config 0           # 0 = cpu id
./io/bin/io path/to/io.config SLEEP          # STDIN|STDOUT|SLEEP
./memory_stick/bin/memory_stick path/to/ms.config 256  # size in bytes
```

Config files are `KEY=VALUE` (consumed by `commons/config.h`).

## CI pipeline (Linux, Ubuntu 22.04)

| Command | What it runs |
|---------|-------------|
| `make ci-check` | unit + smoke + CP1 integration (the required gate) |
| `make ci-unit` | `make test-ci` in every module |
| `make ci-build` | clean + build all modules |
| `make ci-smoke` | verifies binaries exist and exit non-zero on bad args |
| `make ci-integration` | CP1: brings up all modules on random ports, checks inter-module connections |
| `make ci-cp2` | CP2: like CP1 but with pseudo-code execution and log assertions |
| `make ci-static` | shellcheck + cppcheck (advisory, never fails the build) |
| `make ci-quick` | build + smoke only (fast feedback) |

Run `make ci-quick` before pushing. Run `make ci-check` for the full gate.

## Architecture

7 communicating processes over TCP (not threads — each module is its own OS process):

```
CPU ──► Kernel Scheduler (port from config) ──► Kernel Memory (port from config) ◄── Swap
 │                                               │
 └─────────────► Memory Stick ◄──────────────────┘
```

`kernel_scheduler` is the central orchestrator. It accepts CPU and IO connections, sends dispatch/interrupt to CPUs, routes IO operations, and talks to `kernel_memory` for all memory operations (alloc/free/read/write).

`kernel_memory` manages segments and page tables. It accepts connections from CPUs (for context/instruction fetch) and from the scheduler (for process-level memory ops). It delegates physical I/O to `memory_stick` and swap to `swap`.

All inter-module communication uses a custom binary protocol (`utils/src/conexion.h`): handshake with `t_modulo` enum, then `t_paquete` (op_code + buffer). Op codes are grouped by module pair in numeric ranges.

## Module dependency graph (build)

```
utils (static lib, no deps)
 ├── cpu
 ├── io
 ├── kernel_memory
 ├── kernel_scheduler
 ├── memory_stick
 └── swap
```

Every module's `settings.mk` declares `LIBS=utils commons pthread readline m` and `STATIC_LIBPATHS=../utils` (except `utils` itself which has no deps).

## Testing

**No external test framework.** Tests use plain `assert()` from `<assert.h>`.

Each test file exports `int run_test_<name>(void)` returning 0 on success, >0 on failures. A `test_main.c` in the module's `tests/` directory calls all `run_test_*()` functions sequentially.

```bash
# Run tests for a single module
make -C kernel_scheduler test

# Run all module tests
make ci-unit
```

Test binaries are `<module>/bin/<module>_tests`. They compile all `tests/*.c` plus all `src/*.c` **except** `src/main.c` (excluded via `TEST_EXCLUDE` in `settings.mk`).

Only `utils`, `cpu`, and `kernel_scheduler` have tests. `kernel_memory`, `memory_stick`, `swap`, and `io` have none.

## Conventions

- **Language:** Spanish throughout — variable names, function names, comments, logs, commit messages.
- **Config format:** `KEY=VALUE`, consumed via `commons/config.h`. The config file path is always the first CLI argument.
- **Logging:** `commons/log.h` via wrapper `utils/src/config_utils.h`. Logger created per module with `logger_crear(nombre_modulo, log_level)`. Log format follows the UTN enunciado style (e.g. `## PID: 0 - FETCH - Program Counter: 0`).
- **Checkpoints:** Tag with `checkpoint-{n}` format (e.g. `checkpoint-1`, `checkpoint-2`). The tag must point to a compiling, requirement-passing commit.
- **Editor:** Use `code tp.code-workspace` to open the multi-root VS Code workspace.
- **Static analysis:** `cppcheck` targets `*/src/` only, NOT `*/tests/`. Suppresses `missingIncludeSystem`.
- **Git:** `so-commons-library/` is an empty git submodule directory. Do not commit its contents. Commons are a system-level dependency.

## Pruebas Preliminares (plug-n-pray-pruebas)

Las pruebas preliminares provistas por la cátedra se ejecutan siguiendo las instrucciones de [comandos_pruebas.md](file:///c:/Users/GonzaloPontnau/OneDrive/Desktop/UTN/SO/TP_2026/tp-2026-1c-CuervosXeneizes/docs/PRUEBAS/comandos_pruebas.md).
Los análisis de ejecución de la MMU y prioridades de las colas multinivel (CMN), junto a los resultados esperados, se detallan en [resultados_esperados.md](file:///c:/Users/GonzaloPontnau/OneDrive/Desktop/UTN/SO/TP_2026/tp-2026-1c-CuervosXeneizes/docs/PRUEBAS/resultados_esperados.md).
