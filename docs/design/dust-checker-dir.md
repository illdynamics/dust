# Dust-written bounded checker + DIR emitter (S19-T03c5c slice)

Status: IN_PROGRESS (2026-12-02). This note documents the bounded slice that
landed on top of the state-buffer call-frame convention (`statebuf.dust`,
D-S02-2).

## What landed

- `compiler/checker_stored.dust` — a Dust-written recursive-descent
  namespace/type gate over a bounded scalar subset:
  `fn main() -> i32 { let/var x: i32 = <expr>; ... return <expr>; }` with
  integer literals, `true`/`false`, identifiers, `+ - * / %`, and grouping.
  It resolves locals via a `Buf`-backed symbol table and emits stable
  diagnostic codes (`E3002`, `E3004`, `E3005`, `E3006`, `E3007`, `E3012`) in
  the same `error=`/`code=`/`offset=` contract as the other Dust passes.
  On success it prints nothing (matching the C seed `check`) and exits 0.

- `compiler/dir_stored.dust` — a Dust-written DIR-record emitter for the same
  subset's DIR-relevant shape: `let/var x: i32 = <int literal>;` followed by a
  single trailing `return <int literal | identifier>;`. Its dump is
  byte-identical to the C seed `dir` for shared fixtures, including
  slot/value/block numbering, `const.int`/`store`/`load`/`ret` ordering, and
  span boundaries.

## Conventions

- Both programs reuse `lexer_common.dust` for token kinds, record layout, and
  character classification; each keeps its own bounded lex loop (the same
  pattern as `lex_stored.dust`/`parser_stored.dust`).
- Checker state (return slots + local symbol table) and DIR state (slot
  records) live in a single `own Buf` threaded through functions, using the
  little-endian `put_u32`/`get_u32` primitives from `statebuf.dust`.

## Honest boundaries

- Checker: only `i32` and `bool` are type-checked; `u32`/`i64`/`u64`/`str`,
  slices, aggregates, and non-`main` functions are rejected as unknown-type
  (or out-of-subset) rather than silently mis-handled.
- DIR emitter: only single-int-literal lets and a single trailing single-token
  return are emitted. Binary/`if`/`while`/`match`, bool/str DIR records, and
  multi-return bodies are not yet emitted.

## Verification

- `make CC=cc test` -> 18/18; **B1 83 -> 95**.
- `tests/bootstrap/run.sh` diffs `dir_stored` output against the C seed for
  `dir_input.dust`, `return 42`, and a two-let fixture, and asserts stable
  checker error codes/offsets for E3005/E3006/E3012.
- `make check-independence` -> PASS.
