# Dust — Next Exact Tasks (ready queue)

Derived from `TODO.md` (source of truth) on 2026-12-02, after the
**state-buffer result-threading mechanism** is VERIFIED (B1 80 -> 83).
M5 remains VERIFIED for the bootstrap subset; S06 ownership/regions is a
**satisfied dependency** (not a blocker). The next S19 frontier is the
Dust-written bounded checker + DIR emitter.

Milestone context: M0/M1/M3 verified; M2/M4 partial; M5 verified (bootstrap
subset); S19 IN PROGRESS (six utilities incl. parser + state-buffer frame);
MH/M9 not achieved.

Legend: [ ] TODO · [~] IN_PROGRESS · [!] BLOCKED · [x] DONE · [V] VERIFIED

---

## A. Completed this session (VERIFIED)

- [V] **S19-T03c5c1** — state-buffer result-threading mechanism.
  `compiler/statebuf.dust` proves recursive checker functions can return
  (cursor, type, value-id) via an `own Buf` call frame (`put_u32`/`get_u32`),
  no tuples/out-params required.
- Evidence: `make CC=cc test` 18/18; **B1 80 -> 83**; `check-independence` PASS.

## B. Critical path — S19-T03c5c (bounded checker/backend)

### S19-T03c5c — bounded namespace/type gate + DIR-record emitter in Dust
- Depends on: S19-T03c5b [V], S19-T03c5c1 [V]
- Status: [ ] TODO — result threading is now decided and verified. Implement
  `compiler/checker_stored.dust` + `compiler/dir_stored.dust` on the
  state-buffer frame; resolve names, reject type errors with stable codes,
  emit DIR records and diff against the C seed.

### S19-T04/T05/T06 + MH — stage1/2/3, seed-independent path, production gate
- Status: [!] blocked by S19-T03c5c completion; MH is a hard prerequisite of M9.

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

1. Implement **S19-T03c5c**: `checker_stored.dust` (name/type gate) and
   `dir_stored.dust` (DIR-record emitter) on the state-buffer convention.
2. Diff DIR records against the C seed for shared fixtures; add negatives.
3. Do not claim B2/MH or M9 until S19-T04/T05/T06 gates pass.
