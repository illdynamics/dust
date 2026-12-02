# Dust — Current State (2026-12-02, session 11, release v0.1.3-alpha)

Snapshot after the extended **S19-T03c5c** checker slice landed:
`checker_stored.dust` now type-checks more scalar types plus control flow,
comparisons/logical operators, string literals, and scoped shadowing
(B1 95 -> 99). The Dust-written DIR emitter remains a bounded scalar slice.
Percentages are rough estimates against the full production-compiler scope.

## Headline

- **Master authority:** `DUST_FULL_BUILD_PROMPT.md` revision 2.0 (S19 + MH
  confirmed). Zero-Rust binding; C11 seed only.
- **Milestones:** M0 V · M1 V · M2 PARTIAL · M3 V · M4 PARTIAL ·
  M5 V (bootstrap subset) · S19 IN PROGRESS (extended checker + bounded DIR
  emitter landed) · MH/M9 NOT ACHIEVED.
- **S06/M5:** S06 ownership/regions is **verified** for the bootstrap subset;
  M5 is verified for that subset. Remaining S06 deferred items are not blockers.

## Milestones

| Milestone | State | Note |
|---|---|---|
| M0 | V | zero-Rust reset + control files + C11 toolchain |
| M1 | V | lexer + parser + focused tests |
| M2 | PARTIAL | single-file type gate; ownership/regions substantial |
| M3 | V | native GCC/linker, deterministic C |
| M4 | PARTIAL | modules/imports (functions), manifests, tooling |
| M5 | V (bootstrap subset) | affine + linear + regions/drop + profiles + aarch64 freestanding |
| S19 | IN PROGRESS | utilities + parser + extended checker + bounded DIR emitter |
| MH | NOT STARTED | no stage1/2/3 |
| M9 | NOT MET | gated by MH |

## Verified this session

- `make CC=cc test` -> **18/18 suites** (unit 156, CLI 130, E2E 181, fuzz 101,
  **B1 99**, core/alloc/freestanding/std/cross PASS).
- `make check-independence` -> PASS.
- `compiler/checker_stored.dust` builds under B0, type-checks the extended
  scalar/control-flow fixture silently (exit 0), and rejects undefined-name,
  type-mismatch, return-type, non-bool-condition, and duplicate-local cases
  with stable codes + byte offsets.

## What is genuinely working

Everything from session 10 plus the extended Dust-written checker. The C seed
compiler remains green and the bootstrap Dust passes (source/lexer/parser/
checker) build and run under B0.

## What is NOT working / not claimed

Full scalar/control-flow Dust-written DIR parity, `match`/non-`main`/call
targets in the Dust-written checker, self-hosting stages/MH, M9, raw
pointer/`unsafe`, interprocedural regions, `FsCap`/`ArgsCap` linear values,
generics/shape sharing, comptime, effect semantics, concurrency,
components/hot-patching, LSP, coverage fuzz, sanitizers, benchmarks,
memory-safety proof, MCU readiness.

## Next single task

Continue **S19-T03c5c**: extend `dir_stored.dust` to binary/bool/str DIR
records and control-flow blocks, then diff against the C seed; then extend
`checker_stored.dust` to `match`, non-`main` functions, and calls.
