# State-Buffer Result-Threading Convention

Date: 2026-12-02. Status: **decision made and mechanism verified** (S19-T03c5c1).

## Problem

The Dust-written checker (`S19-T03c5c`) needs recursive functions that return
several values at once — for example `check_expr` must return
`(cursor, type, value_id)`. The current bootstrap subset has:

- no tuples or multi-value returns;
- no out-params;
- `Buf` was append-only until `buf_set` landed (S19-T03c5c0).

This is why the parser (S19-T03c5b) had to emit its tree directly instead of
building an AST arena, and it is the concrete dependency that gates the
checker/DIR frontier — not S06 ownership/regions (S06 is already verified for
the bootstrap subset).

## Decision

Use a **state-buffer call frame** rather than extending the language with
tuples or out-params now.

- A single `Buf` is threaded through the compiler call chain.
- Fixed-size, named little-endian u32 slots hold the return values
  (slot 0 = cursor, slot 4 = type, slot 8 = value-id).
- Functions that produce/consume a frame take `own Buf` and return the updated
  `Buf`, preserving single-owner discipline.
- `buf_set` provides random writes; `buf_get` reads a byte; helper `put_u32` /
  `get_u32` do the little-endian packing.

## Verified mechanism

`compiler/statebuf.dust` is the mechanism proof. It builds with B0, runs, and
emits `11\n3\n7\n` for a `check_expr(10, 3, 7)` frame, proving that
(cursor+1, type, value-id) can be written and read back through a `Buf` frame.

`tests/bootstrap/run.sh` checks the build, retained C, and byte-exact output;
B1 suite count is 83.

## Trade-offs and rejected alternatives

- **Tuples/multi-return**: cleaner call sites, but requires new syntax,
  checker, HIR/DIR, codegen and ownership rules before the checker can be
  written. Rejected for this frontier; revisit after the compiler is
  self-hosted.
- **Out-params (`var` refs)**: also requires reference-typed parameters and
  mutable-borrow semantics beyond the current subset. Rejected for the same
  reason.
- **Global mutable state**: rejected; would violate the language's ownership
  model and make the compiler non-reentrant.

## Next step

Build the bounded namespace/type gate and DIR-record emitter
(`compiler/checker_stored.dust`, `compiler/dir_stored.dust`) on this
convention, diffing DIR records against the C seed for shared fixtures.
