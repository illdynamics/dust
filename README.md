![Dust](./dust.png)

# Dust

**Version:** [`v0.1.3-alpha`](VERSION) · **Quickstart:** [`QUICKSTART.md`](docs/QUICKSTART.md) ·
**Docs:** [`docs/DOCUMENTATION.md`](docs/DOCUMENTATION.md) ·
**Architecture:** [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)

**A new native systems language for constrained, edge, and IoT devices.**

Dust is being built from scratch as an independent language: its own grammar,
semantics, memory model, intermediate representations, compiler, runtime, and
toolchain. It is **not** Rust with different syntax, a Rust frontend, a .NET
project, or a clone of another same-named project.

> Prettig gestoord, maar serieus wanneer het hoort. *(Quirky in spirit, serious when it matters.)*

## Status: v0.1.3-alpha, early bootstrap, first native slice verified

Milestones **M0**, **M1**, and **M3** are verified for an initial scalar subset;
**M2 is partial**. The active path is:

```text
portable C11 seed (bootstrap/c11, dustc-bootstrap)   [working]
  -> native Dust subset                             [working subset]
  -> Dust-written compiler                          [B1 + bounded checker/DIR]
  -> staged self-hosted production compiler         [not started]
```

The compiler currently implements source loading, diagnostics, lexer, parser,
name/type checking, typed HIR, deterministic C11 emission, and native
executable generation through GCC/linker. It supports scalar functions, local
bindings, arithmetic/bitwise/logical operations, constants, static strings,
host print builtins, `if`/`else`, `while`, `loop`, one-level fixed arrays with
bounds checks and by-value parameters/returns, checked integer casts, and
nominal structs with scalar fields (construction, field read/write, by-value
parameters/returns), and enums with exhaustive `match`. Scalar enum payloads
(`Shape::Circle(r)`, `Enum::Variant(expr, ...)`) lower through DIR to C11
tagged unions, including nested `match`. Slices (`[T]` with `base[lo..hi]` and
open ranges, pointer+length views, bounds-checked indexing) are implemented for
scalar elements; slice values obey a conservative no-escape rule. Scalar C FFI
imports are supported through an audited `extern fn` inventory, and host file
I/O plus argv are available only through explicit `FsCap`/`ArgsCap` tokens.
`create`, `run`, and `test` provide a minimal project workflow; `format`
prints (or rewrites with `--write`) canonical, comment-preserving layout.
C-callable scalar exports are available with `export fn` plus `emit --lib`.
Non-scalar/aggregate enum payloads, effects, concurrency, self-hosting,
and a non-scalar export ABI are **not** implemented. Ownership/regions and
modules/imports are implemented for the current scalar/function subset and
remain partial against the full language contract.

There is no active Rust/Cargo/.NET implementation or dependency. See
`docs/STATUS.md` for the feature matrix, `docs/design/m3-report.md` for evidence, and
`docs/TODO.md` for the dependency-ordered frontier.

## Current state

Percentages are rough, honest estimates against the path to the full Dust
language and the M9 production self-hosted compiler. They are not measured
performance, memory-safety, or MCU-readiness claims.

| Area | State | Est. complete |
|---|---|---|
| C11 seed compiler (lex/parse/check/HIR/DIR/C11/native) | implemented and tested | 90% |
| Dust-written utilities (source, tokens, stored lexer, parser) | implemented and tested | 85% |
| Dust-written checker (`checker_stored.dust`) | partial: scalar types + `if`/`while`/comparisons | 55% |
| Dust-written DIR emitter (`dir_stored.dust`) | partial: bounded scalar slice only | 35% |
| Ownership/regions/linear (S06) bootstrap subset | verified | 100% of subset |
| Modules/imports/manifests/tooling | partial | 60% |
| Generics/shape sharing/comptime | designed only | 5% |
| Effects/capabilities/handlers | designed only | 5% |
| Concurrency/actors | designed only | 5% |
| Components/hot-patching | designed only | 5% |
| LSP/coverage fuzz/release gates | partial or unsupported | 15% |
| Self-hosting stages (S19-T04/T05/T06, MH) | not started | 0% |
| M9 production compiler | not met (gated by MH) | 0% |

Overall bootstrap-to-M9 estimate: **~30% complete**.

What is next on the critical path:

1. Finish S19-T03c5c: extend the Dust-written DIR emitter to binary/bool/str
   records, control-flow blocks, aggregates, and non-`main` functions.
2. S19-T04 stage1→stage2→stage3, S19-T05 seed-independent path, and S19-T06/MH
   gate, which are hard prerequisites for M9.
3. Independent ready work: function effect-row parsing (S11-T01b2), LSP
   JSON-RPC framing (S15-T03), and coverage-guided fuzzing (S17-T02).

## Direction

Dust explores four research pillars:

1. **Shape-aware code generation** to share compiled generic code across
   layout-compatible types without claiming blanket zero-cost equivalence.
2. **Region-inferred memory** with conservative escape analysis and explicit
   safe fallbacks, rather than a mandatory tracing GC or unrestricted lifetime
   inference.
3. **Effects and non-forgeable capabilities** for modular hardware and I/O
   boundaries, with explicit lowering costs.
4. **Content-addressed components and typed hot-patching** only after a stable
   ABI, quiescence, and security model exist.

These are design goals and hypotheses. Claimed performance, binary-size,
memory-safety, MCU-readiness, or hot-patch benefits remain **unmeasured** until
benchmark and hardware evidence is recorded. The initial deliverable is a small
sound vertical slice: source -> diagnostics -> typed core -> DIR -> native
executable.

Targets are ultimately constrained devices, but only the host target is being
developed initially. Future measurements will compare like-for-like behavior
against C and Rust `no_std`.

## Build and test

Requirements: a C11 compiler (tested with GCC 15.3.1) and GNU Make.

```sh
make CC=cc bootstrap
make CC=cc test
make CC=cc install                  # install to /usr/local
make CC=cc install PREFIX="$HOME/.local"
make CC=cc dist                     # installable host tarball
build/dustc-bootstrap --version
build/dustc-bootstrap --help
build/dustc-bootstrap check examples/hello.dust
build/dustc-bootstrap dir examples/hello.dust
build/dustc-bootstrap build examples/hello.dust -o build/hello
build/hello
build/dustc-bootstrap emit examples/hello.dust --profile core
build/dustc-bootstrap emit tests/e2e/buffers.dust --profile alloc
build/dustc-bootstrap run examples/hello.dust
build/dustc-bootstrap create my_project
build/dustc-bootstrap test tests/e2e  # runs every program in the directory
build/dustc-bootstrap format examples/hello.dust
build/dustc-bootstrap format --write examples/hello.dust
build/dustc-bootstrap emit tests/e2e/export.dust --lib
make fuzz-smoke
make check-runtime-profile
make check-alloc-profile
make check-independence
```

Overrides: `CC`, `BUILD_DIR`, `PREFIX`, and `DESTDIR`; the native backend selects
`DUST_CC`, then `CC`, then `cc`. Generated files go under `build/` and are
ignored by Git. No Cargo, .NET, NuGet, or network access is required.

The test suite includes unit, CLI, native E2E, fuzz-smoke, and B1 Dust-source checks. The
host sanitizer target honestly reports SKIP because this machine's GCC lacks
linkable ASan/UBSan runtime libraries.

## Documentation

- [`QUICKSTART.md`](docs/QUICKSTART.md) — build, run, install, and package Dust.
- [`docs/DOCUMENTATION.md`](docs/DOCUMENTATION.md) — documentation map, evidence
  rules, and versioning conventions.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — bootstrap, compiler pipeline,
  diagnostics, runtime, targets, and self-hosting architecture.
- [`SPEC.md`](docs/SPEC.md) — authoritative language syntax/semantics actually
  supported or planned.
- [`STATUS.md`](docs/STATUS.md) — implemented/partial/designed/unsupported matrix.
- [`DECISIONS.md`](docs/DECISIONS.md) — binding decisions; D-0001 supersedes the old
  Rust D-S02-1.
- [`TODO.md`](docs/TODO.md) — canonical dependency-aware task ledger including S19/MH.
- [`CHANGELOG.md`](docs/CHANGELOG.md) — dated implementation history and test totals.
- [`VERSION`](VERSION) — release version embedded in the CLI and packaging.
- [`docs/design/`](docs/design/) — focused design notes, including
  [`independence-reset.md`](docs/design/independence-reset.md),
  [`bootstrap-subset.md`](docs/design/bootstrap-subset.md),
  [`m3-report.md`](docs/design/m3-report.md),
  [`runtime-profiles.md`](docs/design/runtime-profiles.md), and
  [`buffers.md`](docs/design/buffers.md).
- [`dust-brainstorm.md`](docs/dust-brainstorm.md) — primary conceptual research source
  (hypotheses).
- [`dust-deep-research.md`](docs/dust-deep-research.md) — **historical** engineering
  research; it assumes an unrelated .NET/DustLanguage project and is not an
  active build recipe.

## Contributing

Keep changes small, tested, and aligned with `docs/SPEC.md`. Do not introduce Rust,
Cargo, Cranelift, .NET, an unrelated same-named Dust implementation, or a hidden
foreign semantic core. Never claim a test, benchmark, hardware result, or
self-hosting stage without reproducible evidence.

**Prior art and references:** Rust polymorphization research, OCaml uniform
representation, Swift value witnesses, MLKit/Cyclone/Vale/Tofte–Talpin regions,
Koka/OCaml 5 effects, Tock/Hubris/Zephyr/WAMR, Zig `comptime`, Pony reference
capabilities, Austral linear types, Unison content addressing, and Daslang.
