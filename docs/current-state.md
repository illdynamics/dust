# Dust — Current State (2026-12-02, session 10, release v0.1.2-alpha)

Snapshot after the bounded **S19-T03c5c** slice landed: Dust-written
`checker_stored.dust` name/type gate + `dir_stored.dust` DIR-record emitter
(B1 83 -> 95). Percentages are rough estimates against master scope.

## Headline

- **Master authority:** `DUST_FULL_BUILD_PROMPT.md` revision 2.0 (S19 + MH
  confirmed). Zero-Rust binding; C11 seed only.
- **Milestones:** M0 V · M1 V · M2 PARTIAL · M3 V · M4 PARTIAL ·
  M5 V (bootstrap subset) · S19 IN PROGRESS (bounded Dust checker + DIR
  emitter landed) · MH/M9 NOT ACHIEVED.
- **S06/M5:** S06 ownership/regions is **verified** for the bootstrap subset;
  M5 is verified for that subset. The remaining S06 deferred items (raw
  pointer/`unsafe`, interprocedural region params, fallbacks) are explicitly
  deferred and not blockers.

## Milestones

| Milestone | State | Note |
|---|---|---|
| M0 | V | zero-Rust reset + control files + C11 toolchain |
| M1 | V | lexer + parser + focused tests |
| M2 | PARTIAL | single-file type gate; ownership/regions substantial |
| M3 | V | native GCC/linker, deterministic C |
| M4 | PARTIAL | modules/imports (functions), manifests, tooling |
| M5 | V (bootstrap subset) | affine + linear + regions/drop + profiles + aarch64 freestanding |
| S19 | IN PROGRESS | Dust utilities + parser + bounded checker + bounded DIR emitter |
| MH | NOT STARTED | no stage1/2/3 |
| M9 | NOT MET | gated by MH |

## Verified this session

- `make CC=cc test` -> **18/18 suites** (unit 156, CLI 130, E2E 181, fuzz 101,
  **B1 95**, core/alloc/freestanding/std/cross PASS).
- `make check-independence` -> PASS.
- `compiler/checker_stored.dust` builds under B0, type-checks the bounded
  fixture silently (exit 0), and rejects undefined-name/type-mismatch/return
  type with stable E3005/E3006/E3012 codes + byte offsets.
- `compiler/dir_stored.dust` builds under B0 and its DIR dump is byte-identical
  to the C seed `dir` for `dir_input.dust`, `return 42`, and a two-let fixture.

## What is genuinely working

Everything from session 9 plus the Dust-written bounded name/type gate and
bounded DIR-record emitter (`checker_stored.dust`, `dir_stored.dust`).

## What is NOT working / not claimed

Full scalar/control-flow Dust-written checker/DIR parity, control-flow and
bool/str DIR emission, self-hosting stages/MH, M9, raw pointer/`unsafe`,
interprocedural regions, `FsCap`/`ArgsCap` linear values, generics/shape
sharing, comptime, effect semantics, concurrency, components/hot-patching, LSP,
coverage fuzz, sanitizers, benchmarks, memory-safety proof, MCU readiness.

## Next single task

Continue **S19-T03c5c**: extend `checker_stored.dust` and `dir_stored.dust`
from the bounded scalar slice toward full scalar/control-flow parity and diff
against the C seed for shared fixtures.
