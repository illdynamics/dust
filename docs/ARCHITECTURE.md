# Dust Architecture

Status: draft implementation architecture for master revision 2.0 and release
`v0.1.0-alpha`.

Part of the [Dust documentation set](DOCUMENTATION.md). Start with the
[README](../README.md) or [Quickstart](../QUICKSTART.md) if you only need to
build and run the compiler.

## 1. Sovereignty and bootstrap stages

Dust uses a fixed, auditable staged bootstrap:

| Stage | Artifact | Source | Role |
|---|---|---|---|
| B0 | `build/dustc-bootstrap` | `bootstrap/c11/` | portable C11 seed compiler |
| B1 | `.dust` libraries/utilities | `library/`, `compiler/` | native language implementation begins |
| B2 | `dustc-stage1` | `compiler/` `.dust` sources | full Dust-written compiler |
| B3 | stage2/stage3 | same versioned `.dust` sources | self-rebuild fixed-point verification |
| B4 | production `dustc` | Dust sources plus inventoried native tools | normal release path |

C11 is a seed host and a lowering target. It is not Dust's semantic model.
Normal builds must migrate off the seed as S19 progresses. Rust, Cargo, .NET,
Cranelift, and same-named external Dust projects are prohibited active
dependencies.

## 2. Compiler pipeline

```text
.dust source
  -> source manager (UTF-8, line map, spans)
  -> lexer (tokens + lexical diagnostics)
  -> parser (AST + recovery diagnostics)
  -> scalar resolver/type checker
  -> typed HIR
  -> HIR-to-DIR lowering -> DIR verifier (S07-T02/T03)
  -> fold -> verify -> unreachable removal -> verify -> DCE/copy prop -> verify
  -> DIR-consuming deterministic C11 emitter (S08-T08)
  -> native C compiler/linker
  -> executable
```

`build` lowers typed HIR to DIR, verifies it, runs the minimal pass pipeline with
verification after each pass, and emits C11 from the verified DIR. Any lowering,
pass, or verification failure fails closed and no native artifact is produced.
The legacy HIR-to-C emitter remains as reference code but is not on the active
build path. Advanced passes (GVN, branch specialization, liveness-based dead
store elimination) and ownership/region/effect annotations in DIR are not
implemented; no complete optimizing pipeline is claimed.

Checked integer casts are represented explicitly in AST, HIR and DIR; DIR cast
instructions carry an exact range-trap mask and are folded only when the
concrete source value is representable in the target type.

Nominal scalar-field structs are represented by a `struct_id` in `DustSemType`
and program-level struct tables in HIR and DIR (deep-copied, ordered fields).
HIR carries struct-literal and field expressions plus field-assignment metadata;
DIR adds `struct`, `field.load`, and `field.store` instructions over local slots.
The verifier checks nominal ids, field indices, and field types; the C11 emitter
emits `dust_struct_<id>` typedefs and positional initializers in declaration
order.

Enums are nominal via an `enum_id` and a program-level enum table in HIR and
DIR (deep-copied, ordered variants and scalar payload types). HIR carries
`enum-ctor` expressions (including typed payload values), `match` statements,
per-variant ordered payload types, and per-arm binding slots. The checker is the
authority for variant identity, constructor arity/types, pattern binding
arity/scoping, exhaustiveness, and duplicate arms.

Unit-only enums are mapped to a 32-bit tag (`lower_compat_type`); construction
becomes `const.int`, and `match` becomes a hidden `$matchN` slot, per-arm
equality compares, and branches to arm blocks/merge. Enums with at least one
payload variant preserve nominal identity in DIR: construction lowers to
`enum.make`, tag tests to `enum.tag`, and pattern bindings to `enum.payload`
loads into arm-local slots. The verifier checks enum ids, variant indices,
payload arity, and payload field types; passes remap and remove these
instructions uniformly.

The C11 emitter emits one tagged-union `dust_enum_<id>` typedef per enum with a
`uint32_t tag`, a union of per-payload-variant structs, and `offsetof` layout
assertions. Construction uses designated initializers and payload access lowers
to direct field reads. All enums remain `Copy`; ownership/drop integration is
deferred to S06. Aggregate-typed struct fields remain unimplemented.

Every stage retains source spans. Stable IDs identify files, symbols, types,
and diagnostics. A later stage may not reinterpret a construct silently when
the frontend rejected or did not support it.

## 3. Implemented bootstrap layout

```text
bootstrap/c11/include/dust/
  util.h          checked allocation/growth/string buffer helpers
  source.h        source files, byte spans, line maps
  diagnostic.h    structured diagnostics and renderer
  token.h         token model
  lexer.h         deterministic lexer
  ast.h           owned AST
  parser.h        recursive-descent parser
  cli.h           CLI entry points
bootstrap/c11/src/
  main.c cli.c source.c diagnostic.c lexer.c parser.c ast.c util.c
  checker.c hir.c codegen.c driver.c host.c
tests/unit/       C11 unit tests
tests/lexer/      lexer fixtures and tests
tests/parser/     parser fixtures and tests
tests/cli/        shell smoke/negative tests
tests/independence/ active dependency checks
```

Directories are created only when real code exists. Empty advanced-feature
directories are not evidence of implementation.

## 4. Bootstrap memory policy

The seed uses explicit ownership and cleanup. All size arithmetic for allocation
and buffer growth is checked. Allocation failure is propagated, never ignored.
Vectors and arenas grow with checked doubling. Recursion is bounded by practical
input limits or an explicit parser nesting cap. The seed may allocate on the
host; this policy does not leak into target Dust programs.

## 5. Diagnostics

A diagnostic has severity, stable code, message, primary span, zero or more
secondary labels, and notes. Rendering is deterministic and uses:

```text
path:line:column: severity[code]: message
  |
N | source line
  |   ^^^^ label
```

Out-of-range spans render a safe fallback rather than reading outside the
source. CRLF is normalized only for snippet display; offsets remain byte offsets
into the original source. File paths are never interpolated into shell commands.

## 6. CLI contract

Stable commands:

```sh
build/dustc-bootstrap --version
build/dustc-bootstrap --help
build/dustc-bootstrap lex FILE
build/dustc-bootstrap parse FILE
build/dustc-bootstrap check FILE
build/dustc-bootstrap build FILE
make bootstrap
make test
make check-independence
```

`lex`, `parse`, `hir`, `check`, and `build` are real for the scalar/static-string
subset. `build` emits deterministic C11 and invokes a documented native
compiler/linker directly with `fork`/`execvp`; it never constructs a shell
command. Output is renamed atomically only after successful linking, generated C
is retained beside the executable, and failed builds leave no new executable.

## 7. Runtime and profiles

Implemented split: `host` (self-contained stdio print/trap, default), `core`
(freestanding-friendly extern `dust_rt_trap`/`dust_rt_print_*` hooks; no libc
heap/OS symbols), and `alloc` (`core` + explicit optional allocator hooks
`dust_rt_alloc`/`dust_rt_realloc`/`dust_rt_free` plus deterministic
`dust_rt_grow_cap`). `core` and `alloc` are verified by `make
check-runtime-profile`; `alloc` additionally links+runs a buffer program against
supplied hooks. `Buf` in `core` is rejected with `E9003`. Planned: `std` (host
services) and embedded/platform modules behind capabilities. Every non-Dust symbol is inventoried once the
first native program links. No tracing GC and no hidden foreign runtime are
permitted.

## 8. Self-hosting architecture (S19/MH)

The compiler written in Dust must implement source management, diagnostics,
lexing, parsing, resolution/types, ownership/regions, HIR/DIR, verification,
lowering, C11 emission, and the driver. The C seed is invoked only to bootstrap
stage1. Stage1 builds stage2; stage2 builds stage3; stage2/stage3 artifacts are
differentially compared and must pass the same production test suite with the
seed executable unavailable. External native C compilers/linkers are disclosed
tools; self-hosting does not imply independence from them. That is a separate
native-backend milestone.

## 9. Target strategy

Host x86_64 Linux is the first verified target. The backend emits conservative,
fixed-width C11 suitable for later cross-compilation. Freestanding/embedded
targets, map/size/stack/heap budgets, and direct native codegen are unverified
until their toolchains and tests exist. No MCU-readiness claim is active.
