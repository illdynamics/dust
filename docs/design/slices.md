# Slices — first-cut design (S19-T02b1)

Status: implemented end to end (S19-T02b1/b2/b3), verified 2026-12-01.
Parser -> checker -> HIR -> DIR (`slice` node) -> C11 ptr+len view, with
bounds checks and a conservative no-escape rule.

## Syntax

- Slice type: `[T]` (contrast fixed array `[T; N]`).
- Slice expression: `base[lo..hi]`, plus the open forms `base[lo..]`,
  `base[..hi]`, and `base[..]`.
- `base` is a fixed array `[T; N]` or another slice `[T]`; `lo`/`hi` are
  integer-typed expressions. `..` is the existing `DUST_TOK_DOTDOT` token.

Parsing is unambiguous: inside `[...]`, a following `..` selects the slice
node; otherwise the node is an index expression. `xs[]` is a parse error;
`xs[1 2]` and an unterminated range also produce span-correct diagnostics.

## AST

- `DUST_TYPE_SLICE` reuses `DustType.elem`; `array_len` is unused.
- `DUST_EXPR_SLICE` holds `base`, `lo`, `hi`; `lo`/`hi` may be `NULL` for
  open ends. The dump renders `slice lo=... hi=...` deterministically.

## Representation (implemented, S19-T02b3)

A slice is a non-owning view: `{ T *ptr; usize len; }`. It does not allocate
and does not own its backing storage. Indexing a slice is bounds-checked
against `len` exactly like fixed arrays.

## Escape rule (implemented, S19-T02b2)

Conservative intraprocedural rule: a slice value may not escape the function
that created it and may not outlive its backing array/slice. The initial
checker will reject returning a slice derived from a local array, storing it in
a longer-lived aggregate, or capturing it across a region boundary. This is a
deliberately small, sound-for-the-subset rule; a full region-inference model
(S06) generalizes it later.

## Verification

- `make CC=cc test TEST_FILTER=test_parser` -> 24 tests (incl. slice AST and
  malformed ranges).
- `make CC=cc test TEST_FILTER=test_checker` -> 35 tests (incl. slice types,
  escape and bound/index type errors).
- `make CC=cc test TEST_FILTER=test_dir` -> 32 tests (slice lowering, result
  and base-flag verifier negatives).
- `tests/e2e/slices.dust` prints `20 40 90 30 70 50`; `slice_bounds.dust` and
  `slice_index.dust` trap with exit 101.

## Compatibility

No existing syntax changes: `[T; N]`, `xs[i]`, and `xs[i] = v` keep their
current meaning. Slices are additive and remain unsupported past the parser
until S19-T02b2/b3 land.
