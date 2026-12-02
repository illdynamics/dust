# Dust — Next Exact Tasks (ready queue)

Derived from `TODO.md` (source of truth) on 2026-12-02, after the extended
**S19-T03c5c** checker slice landed (B1 95 -> 99): `checker_stored.dust` now
type-checks more scalar types plus `if`/`else`, `while`, comparisons, logical
operators, string literals, and scoped shadowing. The Dust-written DIR emitter
still covers only the bounded scalar slice.

Milestone context: M0/M1/M3 verified; M2/M4 partial; M5 verified (bootstrap
subset); S19 IN PROGRESS (Dust utilities + parser + extended checker + bounded
DIR emitter); MH/M9 not achieved.

Legend: [ ] TODO · [~] IN_PROGRESS · [!] BLOCKED · [x] DONE · [V] VERIFIED

---

## A. Completed this session (VERIFIED)

- [V] **S19-T03c5c checker slice extended** — `compiler/checker_stored.dust`
  now covers `u32`/`i64`/`u64`/`str`, `if`/`else`, `while`, `==`/`!=`/`<`/`<=`/
  `>`/`>=`, `&&`/`||`, unary `!`/`-`, string literals, and lexical block
  scoping with shadowing.
  - It still checks only a single `main` function and does not implement
    ownership/move/region semantics, aggregates, slices, calls, or non-`main`
    functions.
- Evidence: `make CC=cc test` 18/18; **B1 95 -> 99**; `check-independence` PASS.

## B. Critical path — S19-T03c5c (full scalar/control-flow parity)

### S19-T03c5c — Dust-written bounded checker/backend (full acceptance)
- Depends on: S19-T03c5b [V], S19-T03c5c1 [V]
- Status: [~] checker extended; remaining TODO:
  - `checker_stored.dust`: `match`, non-`main` functions, call targets, and
    aggregate/slice types.
  - `dir_stored.dust`: binary/bool/str DIR records, control-flow blocks,
    aggregates, and non-`main` functions.
  - Diff all against the C seed for shared fixtures.

### S19-T04/T05/T06 + MH — stage1/2/3, seed-independent path, production gate
- Status: [!] blocked by full S19-T03c5c completion; MH is a hard prerequisite of M9.

---

## C. Ready independent work

- **S11-T01b2** function effect rows (parse only): depends S11-T01b1 [V].
- **S15-T03** LSP JSON-RPC framing: depends S15-T01/T02 [V].
- **S17-T02** coverage-guided fuzzing: depends S17-T01 [V]; needs libFuzzer/AFL.

---

## D. Deferred (not blockers)

| Task | Deferred because |
|---|---|
| S06 raw pointer/`unsafe` | master: only after full semantics |
| S06 interprocedural region params | master: "later" |
| S06 generational/atomic-RC fallbacks | master: only after stable model |
| `FsCap`/`ArgsCap` linear capability values | S11 capabilities |
| S10 generics | S10-T01 design + S06 regions |
| S11 effect semantics | S11-T01b2 + S06/S07/S09/S10 |
| S12 concurrency | S06/S11 |
| S13 components/hot-patching | component ABI + ownership/quiescence/security |
| S16 full cross/embedded | S08/S09 + real cross toolchain + budgets |
| S18 release | MH |

---

## Immediate sequence recommendation

1. Extend `dir_stored.dust` from the bounded scalar slice to binary/bool/str
   DIR records and control-flow blocks, then diff DIR vs C for shared fixtures.
2. Extend `checker_stored.dust` to `match`, non-`main` functions, and calls.
3. Do not claim B2/MH or M9 until S19-T04/T05/T06 gates pass.
