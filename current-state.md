# Dust — Current State (2026-12-02, session 8, release v0.1.0-alpha)

Snapshot after **random-write `buf_set` builtin** is verified (B1 77 -> 80).
Percentages are rough estimates against master scope, not measured coverage.

---

## Headline

- **Master authority:** `DUST_FULL_BUILD_PROMPT.md` revision 2.0 (S19 + MH
  confirmed). Zero-Rust binding; C11 seed only; Rust/Cargo/.NET never invoked.
- **Milestones:** M0 V · M1 V · M2 PARTIAL · M3 V (scalar/aggregate/slice/buffer/
  FFI subset) · M4 PARTIAL · M5 V (bootstrap subset) · MH/M9 not started.
- **S19:** five Dust source utilities **plus a real Dust-written parser**; this
  session added the **`buf_set` random-write builtin** (the byte-table
  prerequisite for the next checker/DIR frontier).
- **Next frontier:** S19-T03c5c bounded namespace/type gate + DIR-record emitter
  (needs a result-threading mechanism: tuples/multi-return or a state-buffer).

---

## Milestones

| Milestone | State | Note |
|---|---|---|
| M0 | V | zero-Rust reset + control files + C11 toolchain |
| M1 | V | lexer + parser + focused tests |
| M2 | PARTIAL | single-file type gate; ownership/regions substantial |
| M3 | V | native GCC/linker, deterministic C |
| M4 | PARTIAL | modules/imports (functions), manifests, tooling |
| M5 | V (bootstrap subset) | affine + linear + regions/drop + profiles + aarch64 freestanding |
| S19 | IN PROGRESS | five utilities + Dust parser + `buf_set`; checker/backend next |
| MH | NOT STARTED | no stage1/2/3 |
| M9 | NOT MET | gated by MH |

---

## Verified this session

- `make CC=cc test` -> **18/18 suites**: unit 156 (checker 47, DIR 32, parser 33,
  lexer 12, module 10, manifest 8, fmt 5, diagnostic 6, source 7), CLI 130,
  E2E 181, fuzz 101, **B1 80**, core/alloc/freestanding/std/cross PASS.
- `make check-independence` -> PASS (includes `check-offline` PASS).
- Rust/Cargo/.NET: never invoked; no `.rs`/Cargo active path.

## New this session (verified)

1. **`buf_set(Buf, usize, u8) -> Buf`** — random-write byte buffer builtin in
   the C11 seed (checker + DIR verifier + codegen + allocator audit path).
2. **`tests/bootstrap/buf_set.dust`** — builds and runs; `6\n65\n0\n66\n67\n`
   proves grow-on-write and gap zero-fill.

## What is genuinely working

Scalars, functions/calls, `if`/`else`, `while`, `loop`, break/continue,
`let`/`var`, compound assignment, constants, checked arithmetic/traps, static
`str` + print, fixed arrays, checked casts, nominal structs, enums + exhaustive
`match`, slices, `?`, affine `Buf` (now incl. `buf_set`), linear `Handle`,
multi-file modules (pub functions), DIR verifier/passes, native executables,
CLI, audited scalar C FFI, capability-scoped host I/O, profiles, fuzz smoke,
four Dust source utilities, a Dust-written parser, and the `buf_set` primitive.

## What is explicitly NOT working / not claimed

Reference backend lowering (checker-only), raw pointer/`unsafe`, interprocedural
regions, `FsCap`/`ArgsCap` as true linear capabilities, generic `Option`/`Result`,
cross-module structs/enums/consts, generics/shape sharing, comptime, effect
semantics, concurrency, components/hot-patching, LSP, coverage fuzz, sanitizers,
benchmarks, **Dust-written checker/backend**, self-hosting stages/MH, memory
safety proof, MCU readiness, performance superiority. The Dust parser is
bounded (no structs/enums/if/while/match/imports; same-precedence left-assoc
chains not folded; arena not built).

---

## Next single task

**S19-T03c5c** — bounded namespace/type gate + DIR-record emitter in Dust. First
decide/implement the result-threading mechanism (tuples/multi-return or a
state-buffer convention), then implement `checker_stored.dust` +
`dir_stored.dust`. Verify with `make CC=cc test`.
