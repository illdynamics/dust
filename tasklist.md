# Dust — Next Exact Tasks (ready queue)

Derived from `TODO.md` (source of truth) on 2026-12-02, after **`buf_set`
random-write builtin** is VERIFIED (B1 77 -> 80). M5 remains VERIFIED for the
bootstrap subset; the S06 ownership/regions work was a **dependency** (already
verified), not a blocker.

Milestone context: M0/M1/M3 verified; M2/M4 partial; M5 verified (bootstrap
subset); S19 IN PROGRESS (five utilities + a real Dust parser + `buf_set`);
MH/M9 not achieved.

Legend: [ ] TODO · [~] IN_PROGRESS · [!] BLOCKED · [x] DONE · [V] VERIFIED

---

## A. Completed this session (VERIFIED)

- [V] **S19-T03c5c0** — random-write `buf_set` builtin in the C11 seed +
  `tests/bootstrap/buf_set.dust` fixture. Grows on write, zero-fills gaps,
  participates in the allocator audit.
- Evidence: `make CC=cc test` 18/18; **B1 77 -> 80**; `check-independence` PASS.

## B. Critical path — S19-T03c5c (bounded checker/backend)

### S19-T03c5c — bounded namespace/type gate + DIR-record emitter in Dust
- Depends on: S19-T03c5b [V], S19-T03c5c0 [V]
- Status: [ ] TODO — `buf_set` removes the byte-table gap; the remaining
  decision is result threading: add tuples/multi-return (or a state-buffer
  convention) so recursive checker functions can return (cursor, type, value-id).

### S19-T04/T05/T06 + MH — stage1/2/3, seed-independent path, production gate
- Status: [!] blocked by S19-T03c5c completion; MH is a hard prerequisite of M9.

---

## C. Ready independent work

- **S11-T01b2** function effect rows (parse only): depends S11-T01b1 [V].
- **S15-T03** LSP JSON-RPC framing: depends S15-T01/T02 [V].
- **S17-T02** coverage-guided fuzzing: depends S17-T01 [V]; needs libFuzzer/AFL
  availability or documented blocker.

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

1. Start **S19-T03c5c**; resolve the result-threading question first
   (tuples/multi-return vs. state-buffer convention).
2. Implement `checker_stored.dust` + `dir_stored.dust`, diffing DIR records
   against the C seed for shared fixtures.
3. Do not claim B2/MH or M9 until S19-T04/T05/T06 gates pass.
