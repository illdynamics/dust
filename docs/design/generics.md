# Generics and shape sharing (S10-T01 design)

Status: DESIGN ONLY (2026-12-01). No generic syntax is accepted by the seed yet;
this note fixes the intended model so implementation tasks have contracts.

## Goals

1. Generic functions and nominal generic types without a tracing GC or hidden
   runtime monomorphization machinery.
2. Compile-time specialization by default (monomorphization), with an optional
   *shape sharing* pass that merges specializations only when their layout and
   code shape are provably identical.
3. Predictable code size: sharing is an optimization with an explicit,
   inspectable criterion, not "all equal-sized types are interchangeable".

## Syntax (proposed)

```
fn max<T: Ord>(a: T, b: T) -> T { ... }

struct Pair<T> { first: T, second: T }

enum Option<T> { None, Some(T) }

impl<T> Pair<T> {
    fn swap(self) -> Pair<T> { ... }
}
```

- Type parameters are declared after the item name in `<...>`.
- Bounds are named traits/constraints; the first implementation may support only
  structural bounds (`Copy`, integer widths, capability tokens) before a trait
  system exists.
- Generic arguments are explicit at call sites: `max<i32>(a, b)`. Inference is a
  later task; starting explicit avoids ambiguous monomorphization keys.
- No generic methods on non-generic types until `impl` blocks exist.

## Semantics

- A generic item is only type-checked once per instantiation; constraints are
  enforced at the instantiation site.
- Monomorphized symbol names are mangled deterministically:
  `fn$max$i32` -> C `fn__max__i32` (the seed uses `__` because `$` is not
  portable C).
- Recursive generic instantiation must terminate; the checker enforces a depth
  limit and reports a stable diagnostic.
- Generic code may not inspect type identity at runtime (`sizeof`-driven
  dispatch is comptime, not runtime).

## Shape sharing criterion (proposed)

Two monomorphizations may share code only if all hold:

1. Same sequence of DIR operations after lowering (structural IR equality,
   ignoring symbol names).
2. Same size/alignment of every parameter, local, and return value, and same
   ABI class.
3. No operations depend on nominal identity (drop glue, capability tokens,
   type names).

Sharing is recorded in the DIR pass log with the merged symbol set so tests can
assert which specializations were combined. If any criterion is uncertain, do
not share. "Same size" alone is explicitly insufficient.

## Implementation order (feeds TODO)

1. AST/parser: type parameter lists, explicit generic arguments.
2. Checker: instantiation environment, bounds, recursion limit.
3. HIR/DIR: specialization keys, deterministic mangling.
4. C11 backend: emit specializations; verify with E2E.
5. Shape-sharing pass + audit output.
6. Traits/bounds expansion; comptime integration (S10 later tasks).

## Non-claims

Nothing in this document is implemented. `Option<T>`/`Result<T,E>` in the seed
are monomorphic result enums, not generics; do not cite them as generic support.
