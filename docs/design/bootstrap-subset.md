# Bootstrap Subset (S19.1)

Date: 2026-11-30. Status: **partial specification and gap analysis**.
This document defines the language surface required to implement a Dust compiler
in Dust, and states exactly what the current B0 seed supports. It does not claim
that the compiler can yet be written in the current subset.

## Required compiler-implementation subset

A Dust-written compiler needs the following, in dependency order:

1. **Control flow**: `if`/`else`, `while`/`loop`, `break`/`continue`, boolean
   short-circuiting, and explicit return paths.
2. **Byte/string data**: byte slices, array indexing with bounds checks, static
   byte literals, a growable byte buffer, and deterministic allocation.
3. **Aggregates**: structs with scalar/byte fields; enums/tagged variants; match
   or equivalent exhaustive destructuring; aggregate construction and access.
4. **Errors**: explicit `Result`/`Option`-like enums or a minimal equivalent;
   no hidden exceptions; propagation without stack unwinding.
5. **Containers**: checked vectors/maps implemented in Dust or behind narrow,
   inventoried host primitives; deterministic growth and cleanup.
6. **Host boundary**: read files, write files, rename/remove compiler-owned
   outputs, obtain argv/environment, and invoke an external native compiler
   without shell-string construction. These operations must be explicit and
   capability/effect-scoped when that system exists.
7. **Modules/imports**: multiple source files, module identity, visibility, and
   deterministic symbol lookup.
8. **Integer conversions**: explicit checked casts between integer widths and
   signedness, including diagnostics for narrowing/overflow.
9. **Layout and ABI**: size/alignment/offset queries and fixed-width scalar
   support sufficient to emit C declarations and verify layouts.
10. **Diagnostics data structures**: source files, byte spans, line maps,
    structured diagnostics, stable codes, and deterministic rendering.

## Current B0 support

Implemented and tested today:

- Single `.dust` file with optional `module IDENT` declaration.
- `if`/`else` (including `else if`), `while`, `loop`, `break`, `continue`, block
  scopes/shadowing, and conservative return-path analysis.
- One-level fixed arrays `[T; N]` of integer/bool elements with literals,
  by-value parameters/returns, whole-array assignment, indexed mutation, and
  runtime bounds checks.
- Top-level scalar functions, scalar constants, and nominal structs with
  `bool`/integer/`str` fields (construction, field read, and mutable field
  assignment). By-value struct parameters/returns are supported. Enums support
  qualified construction, exhaustive `match`, and scalar payload declarations,
  construction, pattern bindings, and tagged-union DIR/C11 lowering.
- `let`/`var`, assignment/compound assignment, `return`, and expression
  statements.
- Integer, boolean, comparison, logical, bitwise, shift, and arithmetic
  expressions over matching scalar types.
- Checked integer casts `expr as T` in AST/HIR/DIR: runtime range trap,
  compile-time `E3017` for out-of-range constants, exact DIR trap masks.
- Explicit scalar type names, deterministic literal inference (unsuffixed
  integer literals default to `i32`), literal range checks, immutable binding
  checks, duplicate/unresolved-name checks, call arity/type checks, return-path
  checks, and constant evaluation.
- Slices `[T]` with `base[lo..hi]`/open ranges, slice-of-slice, slice params,
  ptr+len C views, bounds-checked slicing/indexing, and a no-escape rule.
- Static `str` values, string/function parameters, and host print builtins:
  `print_i32`, `print_u32`, `print_bool`, `print_str`.
- Checked arithmetic/division/shift traps in generated C11 and native
  executable generation through a direct `fork`/`execvp` tool invocation.
- Typed HIR dump and deterministic C11 output.

## Not yet supported (hard blockers for a Dust compiler)

- `for`; non-unit `match` results; non-scalar/aggregate enum payloads.
- Nested arrays; slice return/escape; nested or aggregate-typed struct fields;
  arrays of structs/enums; struct comparison.
- Dynamic strings/byte buffers and heap/container facilities.
- File I/O, argv/environment, or process invocation from Dust source.
- Imports/multiple files and real module resolution.
- `comptime`, generics, effects/capabilities, FFI declarations.
- `unsafe`, raw pointers, reference types, region analysis, ownership moves.
- Casts to/from bool or non-integer types.
- Float/char runtime semantics (tokens/parsing exist; typed lowering rejects).
- Non-scalar/aggregate enum payload code generation; scalar payloads are
  implemented, unit-only enums still lower to u32 tags.

## Seed-library and B1 status

`library/core/math.dust` is checked by B0 and
`tests/bootstrap/seed_math.dust` is built and run by B0. This establishes the
first non-compiler B1 source and a reproducible fixture, but **no compiler
subsystem has been migrated to Dust**.

## Next subset increments

1. (done) Slices `[T]` over scalar elements with bounds checks and no-escape.
2. Add `Result`-style explicit errors and byte/string buffers (next).
3. Add a capability-scoped host I/O adapter and argv access.
4. Add modules/imports and casts/layout queries.
5. Add non-scalar/aggregate enum payloads and non-unit `match` results.
6. Only then begin S19-T03 Dust compiler subsystems.
