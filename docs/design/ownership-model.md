# Ownership, affine/linear resources, and regions — model note (S06-T01)

Status: design note verified by review (2026-12-01); implementation updated
2026-12-02. Implemented increments now include S06-T02 (`Buf` non-Copy moves,
`E3027`, branch/loop joins), S06-T03a (`own` user moves), S06-T03b (automatic
drop order for owned `Buf` locals incl. early return/break/continue),
S06-T04 (`&T`/`&mut T` borrow/alias checks), S06-T05 (lexical region
no-escape for references; existing `str`/slice no-escape), and **S06-T06/T07
linear `Handle` values** (`handle_new`/`handle_use`/`handle_dispose`/`forget`;
exactly-once consumption on all exits, `E3040`; `forget` restricted to linear
`E3041`; branch/loop consumption-state merge). Non-Copy values move on
`let`/`=`/own/call/return. Raw pointer/`unsafe` semantics and interprocedural
region parameters remain deferred; `FsCap`/`ArgsCap` remain borrowed
capability handles until S11.
Purpose: fix the vocabulary and rules so S06-T03..T08 and S19 (`?`, slice
returns, Result) have a target semantics.

## 1. Value classes

- **Copy**: plain data with no ownership obligation (integers, `bool`, `str`
  views, fixed arrays/structs/enums of Copy fields, and slices as non-owning
  views). Copying duplicates bits; no drop.
- **Affine**: at most one *use* in a consuming position (move); may be dropped
  without consumption. Standard for heap/byte buffers.
- **Linear**: exactly one use in a consuming position (must be consumed or
  explicitly forgotten/leaked); reserved for capabilities/handles where losing
  the resource silently is a bug.

Implementation order status: Copy (done) → affine (`S06-T03a`, done) →
linear (`S06-T06/T07`, restricted `Handle`, VERIFIED) → borrows/regions (`S06-T04/T05`, VERIFIED).

## 2. Moves

- A move transfers the obligation from the source binding to the destination.
- After a move, the source is **moved-from** and unusable until reinitialized;
  diagnostics carry the move span and the later use span.
- Moves occur on: assignment to an owning local, passing to a `own`/linear
  parameter, returning an owning value, and storing into an owning aggregate.
- Copy values are never moved-from; the checker may copy implicitly.
- Branch/loop join (`S06-T06`): a value moved on any path is moved-from at the
  join unless every path moves it identically.

## 3. Affine/linear restrictions

- Affine: a value may be used zero or one time in a consuming position; reads
  that borrow do not consume.
- Linear: every path must consume exactly once. `forget(x)` (explicit leak) is
  the only escape hatch and must be audited.
- No implicit duplication of owning values; clone is explicit and named.

## 4. Borrows and aliasing

- `&T` shared borrow: many concurrent shared borrows; no mutation.
- `&mut T` exclusive borrow: one exclusive borrow; no shared borrows alive.
- Borrow lifetime is bounded by its lexical region (first cut) and by the
  backing value's lifetime.
- A borrow may not outlive its referent; region inference generalizes this.

## 5. Regions and escape

- Each local has a lexical region (function body, block, or loop iteration).
- First cut (`S06-T05`): lexical regions + a conservative no-escape rule, as
  already used for slices: a view may not escape the function that created it.
- Later: region inference with constraints (`outlives`, borrow edges) and
  branch/loop join; escape diagnostics name both the view and its backing.
- Returning a slice/reference requires a region parameter tying the result to
  an input region (e.g. `fn f<'a>(x: &'a [T]) -> &'a [T]`); not in the first cut.

## 6. Drop order

- Locals drop in reverse declaration order at scope exit.
- Aggregate fields drop in declaration order; enum payloads drop for the active
  variant only.
- On `return`/`break`/`continue`, drop all locals whose regions end.
- Drop must be infallible; a failing destructor is a language-design error.
- `Copy` values have no drop.

## 7. Unsafe boundary

- `unsafe` blocks may perform raw pointer operations and call audited FFI.
- Ownership/region rules are **not** suspended wholesale; only explicitly
  documented operations are allowed and must have a safety contract.
- FFI declarations must state ownership transfer (`borrowed`, `owned`,
  `moved`) for pointer parameters/returns; missing annotations are rejected.
- All `unsafe` uses are inventoried and require a rationale comment.

## 8. Interaction with S19 prerequisites

- `?`/Result propagation moves the error value out of the caller's `Result`;
  the success path moves the payload. This needs the affine rules above.
- Slice returns are deferred until region parameters exist; until then the
  conservative escape rule stands.
- Byte buffers (`alloc` profile) are affine owners; host I/O capabilities are
  linear handles behind an explicit capability boundary.

## 9. Verification plan (future tasks)

- `S06-T07`: positive/negative checker tests for double-move, use-after-move,
  move-in-branch, borrow conflicts, and escaping views.
- `S06-T08`: stable diagnostic codes + spans, and a gate: all memory/ownership
  tests pass, no checker weakening, DIR verifier still green.
- No claim of memory safety is made until S06 and S17 evidence exist.
