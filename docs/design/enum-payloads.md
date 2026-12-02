# Enum Payload Design (Next Slice: S05-T08b2 / S08-T04b2)

Status: VERIFIED (2026-12-01) — parser syntax, checker typing, HIR metadata,
DIR enum.make/tag/payload IR, verifier checks, pass remapping, and C11
tagged-union emission are implemented. Native E2E covers unit, one-field,
two-field, and `str` payloads including nested match. Unit-only enums retain
the simpler verified 32-bit tag path. Non-scalar/aggregate payloads remain
unsupported.

## Scope

Add `Variant(T, ...)` payloads to the bootstrap subset:

```dust
enum Shape {
    Point,
    Circle(u32),
    Rect(u32, u32),
}

fn area(s: Shape) -> u32 {
    match s {
        Shape::Point       => { return 0; }
        Shape::Circle(r)   => { return r * r * 3; }
        Shape::Rect(w, h)  => { return w * h; }
    }
    return 0;
}
```

Patterns bind payload fields by position. Exhaustiveness continues to be
enforced by the checker over variant indices. Unit variants remain zero-payload.

## Representation (provisional)

Physical layout is a tagged union, `Copy`, with a defined C ABI:

```c
typedef struct {
    uint32_t tag;            /* variant index, 0..N-1 */
    union {
        struct { uint32_t f0; } v1;       /* Circle */
        struct { uint32_t f0; uint32_t f1; } v2; /* Rect */
    } payload;
} dust_enum_<id>;
```

- Unit variants (e.g. `Point`) use only the tag; the payload union is
  unspecified/uninitialized for them and must never be read.
- Size is `sizeof(uint32_t tag) + max(osize, oalign)` with the union carrying
  the maximum payload alignment. Emit `_Alignas(max_align_t)` or per-field
  alignment as required by SPEC layout rules; record size/align in the enum
  table.
- Payload field types are initially restricted to supported scalar types
  (`bool`, integers, static `str`) and (later) nominal struct types; nested
  enums/arrays require a layout dependency pass and are deferred.
- All enums remain `Copy`; no drop/ownership integration yet. Record this as a
  limitation until S06.

## HIR changes

- `DustHirEnumVariant` gains `DustSemType *payload; size_t payload_count;`
  (deep-owned).
- `DUST_HIR_ENUM_CTOR` gains `DustHirExpr **payload_values; size_t count`.
- `DUST_HIR_STMT_MATCH` arms gain `char **binding_names; size_t binding_count`
  (or slot indices) and a payload-copy plan; for the bootstrap, bind by copying
  the scalar payload field into a fresh local slot at arm entry.
- Type rules: constructor arity/types must match the declaration exactly;
  unit variants take no payload; binding arity must match the variant.

## DIR changes

Preferred explicit IR (keeps enum identity visible and verifiable):

- `DUST_DIR_INST_ENUM_MAKE { enum_id, variant_index, fields[] } -> enum value`
- `DUST_DIR_INST_ENUM_TAG { enum_value } -> u32`
- `DUST_DIR_INST_ENUM_PAYLOAD { enum_value, variant_index, field_index } ->
  field type` (read-only; payload mutation is not supported in this slice).
  The variant index is carried explicitly because the C emitter must select
  `.payload.vN.fK` and the verifier must check the field against the matched
  variant; it is still a read of the hidden scrutinee slot.

Verifier: enum id in range, variant index in range, constructor field count/types
match the enum table, payload index in range, tags only from enum values.
Lowering reads the scrutinee once into a hidden enum-typed slot, then each arm
compares `enum.tag` with its variant index and, on match, emits payload loads
into the arm bindings. No cross-block SSA reuse.

Alternative (rejected for now): flattening each enum to a struct with explicit
tag + union slots. It complicates the verifier and C emitter; explicit enum IR
is clearer and matches the nominal-identity decision.

## C11 emission

- Emit one `dust_enum_<id>` typedef per enum before prototypes (forward-declare
  via struct tag if recursive layouts appear later).
- `enum.make` emits a compound literal/designated initializer:
  `((dust_enum_1){ .tag = 2, .payload.v2 = { .f0 = w, .f1 = h } })`.
- `enum.tag` emits `.tag`; `enum.payload` emits `.payload.vN.fK`.
- Add `_Static_assert` checks for size/align where the host compiler supports
  them; keep emission deterministic.

## Task split

1. [V] S05-T08b2a: parser pattern payload syntax `Variant(a, b)` and
   constructor payload syntax `Enum::Variant(expr, ...)`; AST tests.
2. [V] S05-T08b2b: checker payload typing, arity/type errors, binding scopes,
   exhaustiveness unchanged; negative tests.
3. [V] S08-T04b2a: HIR enum-variant payloads + enum table copy; HIR dump/free.
4. [V] S08-T04b2b: DIR enum IR + verifier checks + pass use/removal updates.
5. [V] S08-T04b2c: C11 tagged-union typedef and emission; layout assertions.
6. [V] S08-T04b2d: E2E payload program (unit + one-field + two-field + `str`
   variants; nested match) and invalid-arity/no-artifact negative test.

## Risks / gates

- Layout/alignment correctness on embedded targets is untested; do not claim
  MCU readiness.
- Ownership/drop for payloads is out of scope until S06; payloads stay `Copy`.
- Do not weaken unit-variant exhaustiveness or the E3022/E3023 diagnostics.
- Keep `make CC=cc test` and `make check-independence` green after each step.
