# tasklist-report.md — session end report (2026-12-02, session 8)

## Result of this session

Continued the Dust zero-Rust C11-seed implementation in dependency order. M5 was
already verified for the bootstrap subset. This session landed the **`buf_set`
random-write builtin** (`S19-T03c5c0`), the minimal byte-table primitive that
unblocks the next Dust-written checker/DIR frontier, plus a source-level fixture.

### Verified task IDs
- **S19-T03c5c0** — random-write `buf_set` builtin + fixture — VERIFIED.
- Evidence: Bootstrap/B1 suite 77 -> **80**; full `make CC=cc test` 18/18.

### Clarification on "blocked because of S06 ownership and regions"
S06 ownership/regions was **not a blocker**; it was a **dependency** for later
sections, and that dependency is already satisfied for the bootstrap subset
(affine `Buf` moves, linear `Handle`, borrows, lexical regions, drop order).
The actual remaining gate for the Dust-written checker is a **result-threading**
capability (recursive checker functions must return cursor + type + value-id,
which needs tuples/multi-return or a state-buffer convention) — not S06.

### What changed (files)
- `bootstrap/c11/include/dust/hir.h` — added `DUST_BUILTIN_BUF_SET`.
- `bootstrap/c11/src/checker.c` — registered `buf_set(Buf, usize, u8) -> Buf`.
- `bootstrap/c11/src/codegen.c` — `dust_buf_set` helper (grow + zero-fill) +
  codegen/allocator-audit switch cases.
- `bootstrap/c11/src/dir.c` — DIR builtin name + verifier signature.
- `tests/bootstrap/buf_set.dust` (new) — source-level fixture.
- `tests/bootstrap/run.sh` — added build/run checks (B1 77->80).
- Durable docs updated: `TODO.md`, `AGENT_STATE.md`, `NEXT_SESSION.md`,
  `current-state.md`, `STATUS.md`, `DECISIONS.md`, `CHANGELOG.md`,
  `docs/design/buffers.md`, `tasklist.md`.

### Build/test commands and outcomes
- `make CC=cc bootstrap` -> success (rebuild of checker/codegen/dir/driver/hir).
- `build/dustc-bootstrap build tests/bootstrap/buf_set.dust -o ...` -> success.
- Fixture run -> `6\n65\n0\n66\n67\n` (grow-on-write + gap zero-fill).
- `make CC=cc test TEST_FILTER=bootstrap` -> 80/80.
- `make CC=cc test` -> **18/18 suites** (unit 156, CLI 130, E2E 181, fuzz 101,
  B1 80, core/alloc/freestanding/std/cross PASS).
- `make check-independence` -> PASS (includes `check-offline` PASS).
- Rust/Cargo/.NET: never invoked; no `.rs`/Cargo active path.

### Known limitations / blockers
- S19-T03c5c (Dust-written bounded checker + DIR emitter) still needs a
  result-threading mechanism; `buf_set` removed only the byte-table gap.
- Left-associative same-precedence binary chains (`a+b+c`) not folded by the
  Dust parser.
- `if`/`while`/`match`/structs/enums/consts/imports outside the parser subset.
- MH/M9 not achieved; Dust-written checker/backend and stage1/2/3 are next.

### Next exact TODO task
**S19-T03c5c** — decide tuples/multi-return vs. state-buffer convention, then
implement `compiler/checker_stored.dust` + `compiler/dir_stored.dust` with a
C DIR diff. Verify with `make CC=cc test`.
