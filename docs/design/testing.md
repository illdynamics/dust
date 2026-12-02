# Dust testing layers (S17-T01)

Status: active policy (2026-12-01). Applies to the C11 seed and, by intent, to
the future Dust-written compiler.

## Principle

Every claim in `STATUS.md` must point at an executable check. A layer is only
counted when it runs real code and fails loudly. Empty targets, skipped suites,
and "source loaded" are not evidence. `make test` is the aggregate gate;
individual layers below can be run through `TEST_FILTER`.

## Layers

| Layer | Command | Proves | Does not prove |
|---|---|---|---|
| Unit | `make test TEST_FILTER=test_<name>` | lexer/parser/checker/DIR/source/diagnostic/fmt contracts, positive and negative | end-to-end execution |
| CLI | `make test TEST_FILTER=cli` | exit codes, usage errors, no artifact on failure, project workflow, formatter | language semantics |
| E2E native | `make test TEST_FILTER=e2e` | Dust source compiles through DIR -> C11 -> native cc, runs, prints/exit-code matches | optimization quality |
| Bootstrap/B1 | `make test TEST_FILTER=bootstrap` | seed-built programs for the bootstrap subset | self-hosting |
| Runtime profile | `make test TEST_FILTER=runtime` | `core`/`alloc` profiles emit no libc heap/OS symbols | MCU readiness |
| Fuzz smoke | `make fuzz-smoke` | lex/parse/check never crash on corpus + mutations; exit codes stay documented | semantic correctness, coverage |
| Independence | `make check-independence` | no active Rust/Cargo/.NET/Cranelift path | full self-hosting |
| Self-host | `make verify-selfhost` (planned) | stage1->stage2->stage3 fixed point | nothing yet (not implemented) |

## Fuzz smoke (implemented)

`tests/fuzz/run.sh BIN [ROUNDS]`:

1. Runs every file in `tests/fuzz/corpus/` through `lex`, `parse`, and `check`.
2. Derives `ROUNDS` mutants with a fixed-seed `srand()` mutation
   (truncate + up to three byte replacements) and runs `parse` + `check`.
3. Passes only when every run exits with `0|1|2|4|5`. Signals/other codes are
   crashes. The corpus includes valid scalar/control/aggregate programs, lexical
   and parse errors, semantic errors, and invalid UTF-8.

Corpus policy: add the minimal input that reproduces a bug; never delete a seed
that once crashed. This is a smoke net, not coverage-guided fuzzing; a future
S17 task may add libFuzzer/AFL harnesses and ASan/UBSan where the host supports
them (ASan/UBSan currently fail to link on this host; recorded in AGENT_STATE).

## Adding a check

- Positive and negative cases for every feature; negative cases assert the
  stable error code and that no artifact is produced.
- Prefer committed fixtures over generated strings when the fixture documents
  the contract.
- Update `TODO.md` status to `[V]` only after the exact command was run and
  passed; record the command and counts in `AGENT_STATE.md`.

## Benchmarks

Benchmarks are a separate, later layer. Research performance numbers remain
hypotheses until `docs/benchmarks/` contains reproducible commands and measured
host/target data against equivalent C (and optionally isolated Rust). No
superiority claim may cite research text alone.
