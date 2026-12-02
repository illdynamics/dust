# S05 Gate Review — Name Resolution & Core Type Checker

Date: 2026-12-01. Reviewer: execution orchestrator (fresh verification, not a
re-read of old marks).

## Gate (master §S05)

> Well-typed programs pass; ill-typed programs fail before code generation with
> stable error codes and useful spans.

## Commands actually run

| Command | Result |
|---|---|
| `make CC=cc test` | PASS — 9/9 suites |
| `make check-independence` | PASS — no prohibited active dependency |

Suite totals (fresh): checker 33, DIR 29, parser 22, lexer 12, diagnostic 6,
source 6 unit; CLI 37; E2E 94; bootstrap/B1 5.

## Ill-typed probe (fresh, this review)

Three deliberately ill-typed programs built via `dustc-bootstrap build`:

| Case | Error | Span | Exit | Artifact |
|---|---|---|---|---|
| `let x: i32 = "hi"` | `E3006` string not compatible with `i32` | `2:16` caret | 1 | none |
| call to undefined `g()` | `E3005` unresolved function `'g'` | `2:27` caret | 1 | none |
| read `s.b` on struct `S { a }` | `E3006` struct has no field `'b'` | `1:50` caret | 1 | none |

All fail before code generation, with stable codes, useful `line:col` spans and
caret snippets, exit code 1, and **no output artifact**.

## Task-by-task re-check (S05-T01..T08)

| Task | Claim | Evidence re-confirmed |
|---|---|---|
| T01 scopes/symbols/dup/unresolved | V | `unresolved_and_duplicate_local`, symbol tables in `checker.c` |
| T02 signatures/forward calls | V | `call_arity_and_forward_call`, `main_requirements` |
| T03 scalar typing/operators/calls | V | `valid_scalar_program`, `bad_operator_and_division_zero`, E2E types/bitwise; string comparison rejected |
| T04 mutability/assign/compound/const | V | `immutable_assignment`, `constants`, `shift_count_and_compound_mutability` |
| T05 struct/enum declaration checks | V | `struct_enum_declarations`, `duplicate_declarations_and_params` |
| T06 return-path checks | V | `missing_return`, `if_both_branches_return` |
| T06b lexical scopes/shadowing | V | `branch_scope_and_shadowing`, native `scope` E2E |
| T07 casts/conversions | V | `integer_casts`, `cast_type_errors`, `casts`/`cast_overflow` E2E |
| T08 usable aggregates | V | structs (`struct_construction_and_fields`, `struct_errors`), enums (`enum_match_types`/`errors`), payloads (`enum_payload_types`/`errors`), native `structs`/`enums`/`enum_payloads` E2E |
| T08a struct typing | V | nominal identity, construction coverage, field read/write, by-value params/returns |
| T08b/b1/b2 enums+match | V | unit + scalar payload construction/binding/exhaustiveness (E3022/E3023) |
| T10 fixed arrays | V | `arrays_and_bounds_types`, `array_errors`, arrays/bounds E2E |

## Result

**Gate: PASS for the implemented subset** — every implemented well-typed
construct compiles and runs natively; every implemented ill-typed construct is
rejected before codegen with a stable code and span.

## Honest limitation (does NOT fail the gate, but scope is partial)

Master §S05 lists a *module resolver* and *visibility* as deliverables. Dust has
**no multi-file module/import/visibility system yet**; it lives in S14
(manifests/packages/modules). The single-file name-resolution + type-checker
contract is complete; cross-module resolution is deferred and not claimed.

Consequently:
- S05-T09 = **VERIFIED** for the in-scope single-file type system + aggregates.
- Section S05 overall remains **[~] IN PROGRESS** solely on the module
  resolver/visibility deliverable, owned by S14.

## What this does NOT prove

No ownership/move/region checking (S06), no generics/effects/FFI/modules, no
self-hosting, no MCU or performance claims.
