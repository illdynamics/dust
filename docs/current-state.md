# Dust — Current State (2026-12-02, session 9, release v0.1.1-alpha)

Snapshot after the **state-buffer result-threading mechanism** is verified
(B1 80 -> 83). Percentages are rough estimates against master scope.

## Headline

- **Master authority:** `DUST_FULL_BUILD_PROMPT.md` revision 2.0 (S19 + MH
  confirmed). Zero-Rust binding; C11 seed only.
- **Milestones:** M0 V · M1 V · M2 PARTIAL · M3 V · M4 PARTIAL ·
  M5 V (bootstrap subset) · S19 IN PROGRESS · MH/M9 NOT ACHIEVED.
- **S06 clarification:** S06 ownership/regions is a **satisfied dependency**
  for the bootstrap subset (affine `Buf`, borrows, lexical regions, drop order,
  linear `Handle`) — it is **not** the blocker. The blocker for the next S19
  frontier was result-threading, now resolved and verified via the state-buffer
  call-frame convention (`compiler/statebuf.dust`).

## Milestones

| Milestone | State | Note |
|---|---|---|
| M0 | V | zero-Rust reset + control files + C11 toolchain |
| M1 | V | lexer + parser + focused tests |
| M2 | PARTIAL | single-file type gate; ownership/regions substantial |
| M3 | V | native GCC/linker, deterministic C |
| M4 | PARTIAL | modules/imports (functions), manifests, tooling |
| M5 | V (bootstrap subset) | affine + linear + regions/drop + profiles + aarch64 freestanding |
| S19 | IN PROGRESS | six Dust utilities incl. parser + state-buffer frame |
| MH | NOT STARTED | no stage1/2/3 |
| M9 | NOT MET | gated by MH |

## Verified this session

- `make CC=cc test` -> **18/18 suites** (unit 156, CLI 130, E2E 181, fuzz 101,
  **B1 83**, core/alloc/freestanding/std/cross PASS).
- `make check-independence` -> PASS.
- `compiler/statebuf.dust` builds under B0 and prints `11\n3\n7\n` for
  `check_expr(10,3,7)`, proving the `own Buf` call-frame convention.

## What is genuinely working

Scalars, functions/calls, control flow, `let`/`var`, compound assignment,
constants, checked arithmetic/traps, static `str` + print, fixed arrays, casts,
structs, enums + `match`, slices, `?`, affine `Buf` (incl. `buf_set`), linear
`Handle`, multi-file modules (pub functions), DIR verifier/passes, native
executables, CLI, audited scalar C FFI, profiles, fuzz smoke, and six Dust
source utilities (line index, source scan, token scan, stored lexer, stored
parser, state-buffer frame).

## What is NOT working / not claimed

Dust-written checker/backend, self-hosting stages/MH, M9, reference backend
lowering, raw pointer/`unsafe`, interprocedural regions, `FsCap`/`ArgsCap`
linear values, generics/shape sharing, comptime, effect semantics, concurrency,
components/hot-patching, LSP, coverage fuzz, sanitizers, benchmarks, memory
safety proof, MCU readiness, performance superiority.

## Next single task

**S19-T03c5c** — bounded namespace/type gate + DIR-record emitter in Dust,
built on the verified state-buffer convention. Implement
`compiler/checker_stored.dust` + `compiler/dir_stored.dust`; verify with
`make CC=cc test`.
