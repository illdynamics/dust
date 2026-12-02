# Dust Decision Log

Status values: **FINAL**, **PROVISIONAL**, **SUPERSEDED**, **HISTORICAL**.
Dates use ISO-8601. Newest binding decisions at the top.

## D-0045 — Random-write `buf_set` builtin for flat byte tables
- Date: 2026-12-02
- Status: FINAL for the current subset
- Decision: Add `buf_set(Buf, usize, u8) -> Buf` to the C11 seed. It writes a
  byte at an arbitrary index, growing the buffer and zero-filling gaps, and
  returns the possibly-reallocated buffer. This provides the random-write
  primitive the Dust-written checker/DIR emitter needs for fixed-record byte
  tables (AST arena, symbol table, DIR stream) without tuples, generics, or a
  Rust runtime.
- Alternatives rejected: tuples/multi-return (larger language change) and
  `struct` fields of `Buf` (non-scalar aggregate fields + affine propagation).
  Both remain the likely long-term unblockers; `buf_set` is the minimal
  contained step and is independently verified by `tests/bootstrap/buf_set.dust`.
- Consequences: B1 77 -> 80; full `make CC=cc test` 18/18. `buf_set` is a
  checked builtin in checker/DIR-verifier/codegen and participates in the
  allocator audit. It does not yet unblock the checker's multi-value result
  threading, which still needs tuples/out-params or a state-buffer convention.


## D-0044 — Dust parser emits the tree directly; arena deferred to checker
- Date: 2026-12-02
- Status: FINAL for the current subset
- Decision: `compiler/parser_stored.dust` (S19-T03c5b) parses stored token
  records and emits the C-`parse`-compatible tree pre-order rather than
  building the `ast_stored` record arena. Reason: the bootstrap subset cannot
  return multiple values from a function (no tuples/out-params), `Buf` is
  append-only, and struct fields are scalar-only, so a recursive parser cannot
  thread `(arena, cursor, node index)` through returns.
- Alternatives rejected: building the arena now by fabricating tuples (would
  require a seed language change before the gate), or re-parsing to build the
  arena after emission (unnecessary duplication for the current subset).
- Follow-up: S19-T03c5c needs either a `buf_set`/tuple/struct-with-Buf
  extension or a flat DIR record stream emitted directly.

## D-0043 — Reference types are checker-only until DIR/codegen lowering exists

- Date: 2026-12-02
- Status: FINAL for the current subset
- Decision: `&T`/`&mut T` are parsed and fully borrow/region-checked, but any
  program whose HIR/DIR still contains a reference value is rejected before C11
  codegen (`check`/`hir` pass; `build`/`emit` reject). This keeps the ownership
  gate sound without fabricating pointer lowering prematurely.
- Alternatives rejected: lowering references to raw C pointers now (would
  silently introduce an unverified aliasing/lifetime backend), or rejecting
  references at parse/check time (would prevent testing the checker model).

## D-0042 — Non-Copy values move on let/assign/call/return; borrows are not movable
- Date: 2026-12-02
- Status: FINAL for the current subset
- Decision: `Buf` (the only non-Copy owning value) moves on `let`, plain `=`,
  `own` argument passing, consuming builtin calls, and return. A plain `Buf`
  parameter is an implicit read-only borrow, so moving/consuming it is rejected
  with `E3039`. Owned initialized `Buf` locals are dropped automatically in
  reverse declaration order at scope exit, including early return/break/continue.
- Alternatives rejected: implicit shallow-copy of non-Copy values (unsound,
  causes double-free), or requiring every buffer helper to declare `own`
  without a borrow form (breaks view-style helpers).

## D-0040 — Affine user move signatures use `own`; plain `Buf` params borrow
- Date: 2026-12-01
- Status: FINAL for the current subset
- Decision: `fn f(b: own Buf) -> Buf` marks a consuming (move) parameter; the
  caller's non-Copy local is moved (`E3027` on later use). Plain `Buf`
  parameters keep the existing implicit read-only borrow convention so the
  Dust-written compiler utilities (`compiler/*.dust`) can read buffers without
  transferring ownership. `own` on a Copy type is rejected; `own` params are
  mutable to support the `b = f(b)` value-in/out pattern.
- Alternatives rejected: making every non-Copy parameter move by default
  (breaks existing view-style helpers), or a separate `move` keyword without a
  type/parameter position.

## D-0041 — Non-owning view escape rule for `str` and slices
- Date: 2026-12-01
- Status: FINAL for the current subset
- Decision: returning a slice (`[T]`) or a non-literal `str` value is rejected
  with `E3010`; only string literals may be returned as `str`. This is a
  conservative lexical-region escape rule until reference regions exist.
- Alternatives rejected: silently allowing borrowed `buf_as_str` views to
  escape (unsound), or full provenance tracking before references exist.

## D-0042 — `std` runtime profile and aarch64 freestanding cross-audit
- Date: 2026-12-01
- Status: FINAL for the current subset
- Decision: add `--profile std` as the libc standard-library profile (same
  facilities as `host` but a distinct, audited name) and add
  `scripts/check-std-profile.sh` + `scripts/check-cross-freestanding.sh` to
  `make test`. The latter cross-builds a CORE Dust program into an aarch64
  freestanding ELF with `aarch64-linux-gnu-gcc` when available, and SKIPs
  otherwise.
- Alternatives rejected: claiming embedded readiness without a concrete
  cross-build, or making cross-tool presence a hard dependency.

## D-0001 — Independent zero-Rust architecture (owner-directed reset)

- Date: 2026-11-30
- Status: FINAL
- Supersedes: D-S02-1 and every earlier decision that made Rust, Cargo, crates,
  Cranelift, or a Rust runtime an active Dust implementation dependency.
- Decision: Dust is implemented through the fixed staged path
  **C11 seed (`bootstrap/c11/`, `dustc-bootstrap`) → native Dust subset →
  Dust-written compiler → staged self-hosted production compiler**.
  Rust is an isolated, optional external benchmark subject only and is never a
  build, test, compiler, runtime, tooling, or distribution dependency.
- Rationale: the owner required language sovereignty and an independent
  toolchain. The host environment has GCC 15.3.1 and Make 4.4.1. The repository
  contains no inherited Rust scaffold in its tracked tree at revision
  `9fb7bbb`, so no deletion of active Rust work is required.
- Consequences: active build commands use `make` and `CC`; all live docs and
  CI must point at the C11 seed. S19/MH are mandatory, not optional. The C seed
  is transitional; normal compiler development migrates to `.dust` sources.

## D-0002 — C11 seed scope and phase separation

- Date: 2026-11-30
- Status: FINAL
- Decision: Stage B0 is a small portable ISO C11 compiler with explicit bounds,
  checked growth, deterministic diagnostics, and narrow host adapters. It is
  kept under `bootstrap/c11/` and built only with `CC` + `make`. The generated
  program form is deterministic C11, compiled by a documented native compiler.
- Alternatives rejected: Rust/Cargo, .NET/C#, cloning an unrelated same-named
  Dust project, adopting an external language VM, or using a C compiler as the
  Dust semantic checker.
- Consequences: C11 may host the seed and serve as a lowering format; it does
  not define Dust syntax, types, effects, ownership, or ABI.

## D-0003 — Initial source subset and syntax freeze for S01–S04

- Date: 2026-11-30
- Status: FINAL for the first vertical slice; extensions require a decision.
- Decision: source extension is `.dust`; files are UTF-8. Identifiers are ASCII
  `[A-Za-z_][A-Za-z0-9_]*` initially. Statements/declarations use semicolons.
  Function syntax is `fn name(param: Type) -> Type { ... }`. Mutable locals use
  `var`, immutable locals use `let`. Types include `()`, `bool`, `i8`, `i16`,
  `i32`, `i64`, `u8`, `u16`, `u32`, `u64`, `isize`, and `usize`. The first
  native slice targets integer/boolean computation and a minimal print path.
- Alternatives rejected: promising the full research syntax before semantics
  exist; importing Rust lifetime syntax; creating parser-only ad-hoc syntax.
- Consequences: `SPEC.md` is authoritative. A grammar or token change updates
  both the spec and tests.

## D-0004 — Diagnostics and source coordinates

- Date: 2026-11-30
- Status: FINAL
- Decision: spans are half-open byte offsets. Line and column are 1-based;
  columns are byte columns for the initial implementation. CRLF and lone CR
  are line terminators for line indexing. Diagnostics use stable `E`/`W`/`I`
  codes, primary and secondary labels, and notes. UTF-8 is validated in source
  comments/strings; invalid UTF-8 is a diagnostic rather than silent skipping.
- Consequences: diagnostics render source snippets without allowing span
  arithmetic to overflow. Out-of-range spans produce a safe renderer fallback.

## D-0005 — Honest unsupported stages

- Date: 2026-11-30
- Status: FINAL
- Decision: a command whose required stage is absent exits nonzero with a stable
  unsupported-stage diagnostic and writes no output artifact. Source loading or
  lexing alone is never reported as successful compilation.
- Consequences: as each stage becomes real, its CLI path graduates to real work
  and gains positive/negative tests.

## Historical entries

- `D-S02-1` — superseded by D-0001. The original scaffold decision selected a
  Rust implementation. It is preserved only as historical context and has no
  authority over active paths, commands, dependencies, or milestones.

## D-0006 — Initial typed/native subset semantics

- Date: 2026-11-30
- Status: FINAL for the current seed subset.
- Decision: the first typed/native slice supports scalar integer/bool types,
  unit, static `str`, functions/calls, `let`/`var`, assignment statements,
  constants, and arithmetic/bitwise/shift/comparison/logical expressions.
  Checked arithmetic traps on overflow, division by zero, invalid negation, and
  out-of-range shifts. Unsuffixed literals default to `i32`; mixed-width
  arithmetic requires explicit casts (`as` not yet implemented). Assignment is
  statement-only. `str` is Copy/static and has no comparison or mutation.
- Consequences: HIR → C11 was the active path at the time of this decision;
  DIR/verifier, casts, and aggregates were then debt. The typed subset rejects
  rather than ignores unsupported syntax. **Updated 2026-11-30:** DIR lowering
  and verification now exist (D-0010); the C11 emitter still consumes HIR and
  DIR passes remain debt.

## D-0007 — Host print builtins and native driver

- Date: 2026-11-30
- Status: PROVISIONAL seed-profile decision.
- Decision: `print_i32`, `print_u32`, `print_bool`, and `print_str` are
  compiler-known host builtins for the seed. `build` emits deterministic C11 and
  invokes `DUST_CC`/`CC`/`cc` via `fork`/`execvp` with an argv array, never a
  shell. Successful builds atomically rename the executable and retain `OUT.c`;
  failed builds create no new executable.
- Consequences: these builtins are not final effect/capability semantics and
  must be replaced or wrapped when S09/S11 exist. DUST_CC must be an executable
  name/path, not a shell command line.

## D-0008 — S19/B1 status boundary

- Date: 2026-11-30
- Status: FINAL status record.
- Decision: B0 is verified; B1 is limited to `library/core/math.dust` and
  `tests/bootstrap/seed_math.dust`. B2/B3/MH are not started and are blocked by
  missing control flow, arrays/slices, aggregates, errors, byte buffers, host
  I/O, modules, and casts documented in `docs/design/bootstrap-subset.md`.
- Consequences: no self-hosting claim may be made; S19-T02b is the critical path.

## D-0009 — Fixed-size array semantics for the seed subset

- Date: 2026-11-30
- Status: PROVISIONAL implementation decision.
- Decision: support one-level fixed arrays `[T; N]` with integer or boolean
  elements. Arrays are Copy values in the seed (by-value assignment, arguments,
  and returns). Literals are `[e0, ...]`; expected types drive element context
  and length checks. Indexing requires an integer and traps at runtime when the
  unsigned index is outside `[0, N)`. Mutable array locals support whole-array
  and indexed element assignment. Nested arrays/slices/string-array elements are
  rejected.
- Alternatives rejected: pretending all arrays are pointer slices; requiring a
  block-expression syntax; silently wrapping indices.
- Consequences: C11 lowering uses generated struct-wrapped array typedefs and
  typed index-pointer helpers. Slices were added later as a separate non-owning
  view design; see D-0016.

## D-0010 — DIR schema, lowering, and verifier for the current subset

- Date: 2026-11-30
- Status: PROVISIONAL for the bootstrap subset (S07-T02, S07-T03).
- Decision: DIR is a typed, block-structured, slot-based IR. Temps are SSA-like
  but may be used only in their defining block; cross-block state uses slots.
  Every block has one terminator. Checked operations carry exact trap masks.
  `build` lowers and verifies DIR before invoking C11 codegen and fails closed.
- Alternatives rejected: requiring phi nodes now (premature); a linear
  pseudo-IR without blocks (cannot verify control flow); using DIR as a dump
  only without gating builds (would be placeholder evidence).
- Consequences: S07-T04 passes and the S08 backend migration to DIR remain
  open. The C11 emitter still consumes typed HIR. Ownership/region/effect
  metadata is not yet represented in DIR.

## D-0011 — Minimal DIR pass pipeline and checked folding semantics

- Date: 2026-11-30
- Status: PROVISIONAL for the bootstrap subset (S07-T04).
- Decision: the fixed pipeline verifies input, folds constants, removes
  structurally unreachable blocks, then eliminates dead code, verifying after
  every pass. Folding follows the runtime checked semantics exactly: it refuses
  to fold signed overflow, unsigned add/mul overflow, unsigned subtraction
  underflow, division/remainder by zero, signed MIN/-1, or out-of-range shifts.
  Signed `>>` folds as an arithmetic shift. Folded instructions keep their span
  and lose trap bits only when the concrete operation cannot trap.
- DCE removes only unused pure values (constants, loads, array literals,
  non-trapping unary/binary) and redundant self-stores `store s <- load s` with
  no intervening write to `s`. Calls, stores, indexed accesses, and any
  operation carrying a trap mask are retained even when unused.
- Alternatives rejected: folding through a trap or wrapping silently; removing
  trapping expression statements; liveness-based store elimination in the same
  task (not yet proven); running passes without a verifier.
- Consequences: DIR value/block ids are compacted deterministically after
  removal. Advanced passes (GVN, branch specialization, DSE) remain open.

## D-0012 — Active C11 backend consumes verified DIR

- Date: 2026-11-30
- Status: PROVISIONAL for the bootstrap subset (S08-T08).
- Decision: `build` emits C11 from the verified, optimized DIR via
  `dust_codegen_c11_dir`. Blocks become labeled C compound statements with
  gotos; slots become C locals; used SSA values become initialized temporaries;
  unused effectful/trapping results are emitted as `(void)(expr)`. Checked
  helper calls and bounds helpers are reused unchanged. The legacy HIR emitter
  remains as reference code but is not on the active path.
- Alternatives rejected: keeping HIR as the production backend input; emitting
  uninitialized temporaries (violates `-Werror` cleanliness); relying on
  compiler-specific extensions for unreachable blocks (emit a runtime trap).
- Consequences: DIR is now the real backend contract, so verifier/pass bugs
  affect native output. Aggregate lowering (S08-T04) and language expansion
  (S19-T02b) build on this DIR path.

## D-0013 — Checked integer casts for the bootstrap subset

- Date: 2026-11-30
- Status: PROVISIONAL for the bootstrap subset (S05-T07/S08-T09, S19-T02b).
- Decision: implement `expr as T` for integer-to-integer conversions only.
  Casts are postfix and left-associative. Runtime conversion traps when the
  source value is outside the target type's full range (negative to unsigned,
  unsigned above signed max, or narrowing overflow). Constant casts are folded
  at compile time; an out-of-range constant is `E3017`. DIR carries a cast
  instruction with an exact range-trap mask (NONE when the target range contains
  the entire source range) and the C11 backend uses four checked helpers
  (`dust_cast_ss/su/uu/us`). Bool and aggregate casts are rejected.
- Alternatives rejected: unchecked wrapping casts (violates the checked-integer
  model); implicit mixed-width arithmetic; converting through the C compiler's
  implementation-defined signed conversions without checks.
- Consequences: casts provide a prerequisite for byte/layout compiler code.
  Structs/enums/match remain the next S19-T02b slice.

## D-0014 — Nominal scalar-field structs in seed HIR/DIR

- Date: 2026-11-30
- Status: PROVISIONAL for the bootstrap subset (S05-T08a/S08-T04a, S19-T02b).
- Decision: struct identity is nominal via a `struct_id` (index into a
  program-level struct table), not structural field comparison. `DustSemType`
  carries that id. HIR programs and DIR programs own deep-copied struct tables
  so metadata survives independently. HIR uses `struct_lit`/`field` expressions
  and a field-flag on assignment; DIR adds `struct`, `field.load`, and
  `field.store` instructions. Field loads/stores target local slots, mirroring
  the existing array index model. C11 emits `dust_struct_<id>` typedefs and
  positional initializers in declaration order.
- Scope: fields may be `bool`, integer, or static `str`; structs are `Copy`;
  parameters/returns are by value. Nested structs, arrays of structs, enum
  fields, comparison, compound field assignment, and references are rejected.
- Alternatives rejected: structural typing (loses the required nominal
  identity); storing struct names as pointers in `DustSemType` (dangles after
  checker symbol cleanup); SSA-only aggregate temporaries (local field stores
  cannot be represented without materializing/rebuilding).
- Consequences: HIR/DIR dumps and verifier now include the struct table.
  Enum/match (S05-T08b/S08-T04b) must extend this table/instruction model.

## D-0015 — Unit-variant enum identity and tag lowering

- Date: 2026-11-30
- Status: PROVISIONAL for the bootstrap subset (S05-T08b1/S08-T04b1, S19-T02b).
- Decision: enum identity is nominal via an `enum_id` (index into a
  program-level enum table). `DustSemType` carries that id for
  `DUST_STYPE_ENUM`; HIR has a deep-owned enum table plus `enum-ctor` and
  `match` nodes. The checker enforces that construction names a declared
  variant, that every pattern belongs to the scrutinee's enum, that arms are
  unique, and that all variants are covered (E3022/E3023).
- DIR representation: unit-only enums have no payload, so they lower to a
  32-bit tag. `lower_compat_type` maps enum slots/params/returns/values to
  `u32` before DIR construction; enum construction becomes a `const.int` and
  `match` lowers to a hidden `$matchN` tag slot plus an equality/compare branch
  chain. This deliberately keeps DIR free of new instruction kinds while the
  verifier remains strict; the checker/HIR are the authority for enum identity.
- Alternatives rejected: a distinct DIR enum-value instruction now (more
  verifier/pass/emitter surface with no semantic gain for unit enums); reusing
  cross-block SSA values directly (the verifier resets availability per block);
  unqualified variant names (ambiguous across enums).
- Consequences: payload enums (S05-T08b2/S08-T04b2) will require a tagged
  aggregate representation and new DIR support; unit enums are not a proxy for
  that work. `match` currently yields unit and is used as a statement.

## D-0016 — Enum payload syntax/typing precedes tagged-union lowering

- Date: 2026-12-01
- Status: FINAL/VERIFIED (S05-T08b2a/b, S08-T04b2a-d, 2026-12-01).
- Decision: parse and type-check scalar enum payloads before implementing their
  runtime representation. `Enum::Variant(expr, ...)` is represented as an
  `enum-ctor` with ordered typed payload values (not a generic call); patterns
  `Enum::Variant(a, b)` carry ordered binding names. The HIR enum table stores
  each variant's ordered payload `DustSemType`s. The checker enforces
  constructor arity/types, pattern binding arity, arm-local binding scope, and
  duplicate binding rejection; exhaustiveness remains variant-index based.
- Original fail-closed staging rule (now superseded by implementation): payload
  lowering stayed rejected with `E5003` until explicit DIR and C11 support
  existed. S08-T04b2b added `enum.make`/`enum.tag`/`enum.payload` DIR IR with
  verifier and pass support; S08-T04b2c added tagged-union C11 emission; and
  S08-T04b2d added native E2E, so the guards were removed only after evidence.
- Alternatives rejected: lowering payload enums to the existing u32 tag (silent
  data loss); treating constructors as calls to a hidden function (loses
  nominal variant identity and payload arity); binding payload names without
  slots (cannot enforce scopes or later lower them).
- Consequences: scalar payloads now lower end to end, including unit,
  one-field, two-field, and `str` payload variants and nested `match`. Payload
  enums remain `Copy`; ownership/drop integration is deferred to S06.
  Non-scalar/aggregate payloads stay rejected by the checker.

## D-0017 — Runtime profile boundary: `host` vs `core` (S09-T01)

- Date: 2026-12-01
- Status: FINAL/VERIFIED (S09-T01, 2026-12-01).
- Decision: the generated C11 lowering now carries an explicit runtime profile.
  `host` (default) is the self-contained POSIX-host unit using `stdio` for
  `print` and `trap` (`exit(101)`). `core` is freestanding-friendly: it
  includes only `<stdbool.h>`, `<stddef.h>`, and `<stdint.h>`, and declares
  `dust_rt_trap`/`dust_rt_print_*` as `extern` hooks supplied by the embedding
  environment. The CLI gains `emit FILE [--profile host|core]` to produce C11
  without linking, enabling a symbol audit.
- Alternatives rejected: pretending every profile is a host executable;
  silently weakening the `core` boundary by retaining `stdio`/`stdlib`;
  treating `core` as a completed freestanding startup (it is a translation-unit
  boundary, not a full startup/board runtime yet).
- Consequences: `make check-runtime-profile` compiles a `core` emit with
  `-ffreestanding -c` and rejects libc heap/OS symbols. `alloc` and `std`
  profiles are future work (S09-T02/T03). Host behavior is unchanged.

## D-0018 — Explicit optional allocator (`alloc` profile) and `Buf` (S09-T02, S19-T02b5)

- Date: 2026-12-01
- Status: FINAL/VERIFIED (S09-T02 + S19-T02b5, 2026-12-01).
- Decision: add a third runtime profile `alloc` = `core` + an explicit,
  optional allocator interface. The generated unit declares
  `dust_rt_alloc`/`dust_rt_realloc`/`dust_rt_free` as `extern` hooks (no libc
  heap/OS symbols) and provides a pure deterministic growth helper
  `dust_rt_grow_cap` (start 8, double, clamp on overflow). `host` defines the
  same hooks as wrappers over the explicitly selected standard allocator.
  `core` has no allocator. Introduce the builtin `Buf` value type
  (`buf_new/push/len/get/as_str/free`) lowered to inline C helpers that call
  the hooks. `buf_push` returns an updated buffer; growth failure frees old
  storage and traps; `buf_get` bounds-checks and traps.
- Alternatives rejected: a hidden always-on `malloc` (forbidden by the master);
  a library-only buffer with no allocation primitive (cannot exist yet); a
  generic container (generics are S10); reference-based `&mut Buf` (references
  are S06). Rejected emitting `Buf` helpers in `core` because that would
  reintroduce an implicit allocator/undefinable symbol.
- Consequences: `emit --profile alloc` and `make check-alloc-profile` are
  verified; the alloc audit emits `buffers.dust`, compiles `-ffreestanding`,
  links against supplied hooks, and runs the 20-push growth test. `Buf` under
  `core` is rejected with `E9003` (exit 1) instead of producing an unbuildable
  unit. Buffers are not yet ownership-checked; `buf_free` is explicit and
  use-after-free is not prevented until S06.

## D-0019 — Closed audited C FFI import inventory (S09-T04)

- Date: 2026-12-01
- Status: FINAL/VERIFIED for scalar imports.
- Decision: `extern fn name(params) -> T;` declares a C import. The checker
  validates it against a closed inventory (`c_add`, `c_abs`, `c_min`,
  `c_putchar` initially) by exact name, arity, parameter types, and return type.
  Mismatch or unknown name is `E3025`. Extern functions are marked in HIR/DIR,
  emitted as bare `extern` prototypes using the Dust name as the C symbol, and
  calls use the bare symbol. No body is lowered and no `dust_fn_` prefix is
  applied.
- Alternatives rejected: free-form FFI to any symbol (unbounded escape hatch);
  a header/import parser (not needed for the seed); ABI inference from C types
  (cannot be verified without a real header model). C-callable Dust export was
  deferred rather than claiming bidirectional FFI.
- Consequences: FFI calls are explicit, typed, and auditable; unknown externs
  fail before codegen and produce no artifact. Only scalar-by-value calls are
  supported; pointers, strings, structs, callbacks, varargs, ownership transfer,
  and `unsafe` wrappers are not implemented. See `docs/design/ffi.md`.

## D-0020 — Capability-token host file I/O and argv (S19-T02b6 / S09-T03)

- Date: 2026-12-01
- Status: FINAL/VERIFIED for the `host` profile.
- Decision: add nominal `FsCap` and `ArgsCap` sem types. Host I/O and argv are
  reachable only through builtins that require those tokens
  (`fs_write`, `fs_read_print`, `args_count`, `args_str`), acquired explicitly
  via `cap_fs()` / `cap_args()`. No builtin performs file or argv access without
  a capability parameter. The tokens are opaque single-byte structs in generated
  C. The host `main` wrapper records `argc/argv`; `args_str` borrows process-
  lifetime storage. Programs using these builtins are rejected under `core` and
  `alloc` with `E9003`.
- Alternatives rejected: ambient `read_file`/`argv` builtins (violates the
  explicit-capability rule); OS sandboxing now (not available portably and not
  claimed); allocating whole-file strings (lifetime/ownership unresolved);
  reusing `u32` handles (forgeable, loses the type boundary).
- Consequences: the Dust API shape enforces explicit acquisition and blocks
  accidental ambient access, but this is **not** an OS sandbox and not yet
  effect-typed/attenuating (S11). Paths are copied to NUL-terminated C strings,
  so embedded NUL truncates. Error results are negative `i32` codes, not a
  structured enum. See `docs/design/host-io.md`.

## D-0021 — Defer real modules until a namespaced multi-file frontend exists

- Date: 2026-12-01
- Status: BLOCKED/DEFERRED (S19-T02b7).
- Decision: do not implement `import` by concatenating files into one symbol
  table. That would make every non-`pub` item visible across modules and silently
  weaken visibility. S19-T02b7 requires a design and implementation of: an AST
  import item, a loader resolving module paths with cycle/duplicate detection,
  per-module symbol namespaces, visibility checks at resolution, and multi-file
  pipeline/codegen. Until then S19-T03 (Dust-written compiler subsystems) stays
  blocked.
- Alternatives rejected: flat concatenation (unsound visibility); dropping
  non-`pub` items (breaks intra-module helpers); separate compilation with
  unresolved cross-module symbols (no ABI/module format yet).
- Consequences: M4's "modules" item remains open. Ready independent S14 work
  (manifest design + `create`/`run`/`test`) was completed instead.

## D-0022 — C-callable exports use exact-name wrappers with a scalar ABI

- Date: 2026-12-01
- Status: FINAL (initial scope).
- Decision: `export fn` lowers to a non-static C function with the exact Dust
  name whose body forwards to the existing `static dust_fn_<name>`. Internal
  calls keep using the static symbol, so no call sites change and no unexported
  symbol becomes visible. The first ABI inventory is unit/bool/integer scalars
  only; other types and `main`/`dust_*` names are rejected with `E3026`.
  `emit FILE --lib` emits the translation unit without a C `main`.
- Alternatives rejected: renaming every internal call site; exporting `main`
  (collides with the C entry point); exposing structs/slices before a stable
  layout/ownership ABI exists.
- Consequences: C can call Dust for the audited scalar subset; the export ABI
  is intentionally narrower than the Dust type system. Broad ABI work is S16.

## D-0023 — Formatter is token-driven and preserves literal text

- Date: 2026-12-01
- Status: FINAL (current token set).
- Decision: the formatter walks the lexer token stream, re-emits each token's
  exact source slice (so literals/escapes are untouched), and extracts comments
  from inter-token gaps into their own indented lines. No AST is required.
- Consequences: formatting is idempotent by construction and cannot silently
  change token values. It normalizes layout only; trailing same-line comments
  move to their own line on first format, then stay stable. Comment text inside
  a line is preserved verbatim.

## D-0024 — Fuzzing starts as a deterministic crash-smoke layer

- Date: 2026-12-01
- Status: PROVISIONAL.
- Decision: `tests/fuzz/run.sh` runs a committed corpus plus `srand()`-seeded
  byte mutations through lex/parse/check and treats exit codes outside
  `0|1|2|4|5` as crashes. It is wired into `make test` (`make fuzz-smoke`).
- Consequences: a cheap regression net exists on hosts without libFuzzer/ASan
  (ASan/UBSan do not link here). It does not measure coverage or prove semantic
  correctness; S17-T02 may add coverage-guided harnesses later.

## D-0025 — Module identity uses `module$item` keys and C `$`->`__` mangling

- Date: 2026-12-01
- Status: FINAL — implemented and verified 2026-12-01 for cross-module functions (b7a..f).
- Decision: modules are explicit (`module NAME;`, default file stem) and imports
  are same-directory `import NAME;` in v1. Cross-module access is qualified
  (`mod.item`) and restricted to `pub` items via an export table. Internal keys
  are `module$item`; because `$` is not a legal Dust identifier byte, source
  cannot forge or collide with another module's private key. The C backend maps
  `$` to `__`. All modules lower into one HIR/DIR translation unit; there is no
  module ABI or separate compilation yet.
- Alternatives rejected: flat concatenation (visibility leak, D-0021);
  unqualified import injection (ambiguity/shadowing); early separate compilation
  (no stable ABI/module format).
- Consequences: visibility is enforceable before codegen; implementation
  touches loader, parser, checker resolution, HIR/DIR names and C name emission.
  Child tasks are S19-T02b7a..f in `TODO.md`.

## D-0026 — `fs_read` returns an owned `Buf` with a sentinel error state

- Date: 2026-12-01
- Status: FINAL for the current subset — implemented and verified (S19-T03a).
- Decision: the audited host read boundary is `fs_read(FsCap, str) -> Buf`,
  reading at most 1 MiB. Because a `Buf` cannot also carry a scalar status code,
  failures use a documented sentinel: `len == (size_t)-1`, tested with
  `buf_is_err(Buf) -> bool`. A valid empty file is `len == 0`. `fs_read` is
  host-profile only; `core`/`alloc` emit `E9003`.
- Alternatives rejected: a second out-parameter (no mutable references in the
  subset); a status struct (structs hold scalar fields only today); trapping on
  a missing file (a source loader must report, not crash).
- Consequences: enables Dust-written source loading without ambient file access.
  The sentinel is an internal convention, not a general `Result`; replacing it
  with a proper `Result`-typed boundary is future work once non-scalar enum
  payloads and ownership land.

## D-0027 — `dust.toml` v1 is a small, dependency-free TOML subset with a local-only resolver

- Date: 2026-12-01
- Status: FINAL (v1 scope) — implemented and verified as S14-T02.
- Decision: parse only `[package]` (name/version/edition/profile) and
  `[targets]` (main/tests) with basic quoted strings, string arrays and `#`
  comments. Unknown keys/sections are reserved and ignored. Names are Dust
  identifiers (1..64). Target paths must be project-relative and may not start
  with `/`/`~` or contain `..`/empty components. `profile` defaults to `host`.
  Resolution joins the manifest directory and a relative target with checked
  allocation; no shell, environment or network expansion is performed.
- Alternatives rejected: accepting arbitrary TOML now (unneeded parser surface,
  weak validation); absolute/traversal paths (project escape); a registry or
  lockfile before a package/module ABI exists.
- Consequences: `dustc-bootstrap manifest FILE` can validate and resolve local
  projects deterministically (`E4101`/`E4102`), and `create` validates its own
  scaffold. `run`/`test` still take explicit paths; lockfiles/vendoring/registry
  remain S14-T03/T05.

## D-0028 — Dust source scanner mirrors the C source-manager policy byte-for-byte

- Date: 2026-12-01
- Status: FINAL for the implemented scanner.
- Decision: `compiler/source_scan.dust` is the second Dust-written compiler
  primitive. It reads through `fs_read`, rejects NUL, validates strict UTF-8
  (2-byte C2..DF; 3-byte with E0/ED range checks; 4-byte with F0/F4 range
  checks; continuation bytes 80..BF), and counts line starts using LF, CRLF and
  lone CR. A CRLF's LF is still counted as one codepoint and one whitespace
  byte even though the line map folds the pair into one terminator.
- Alternatives rejected: a permissive UTF-8 decoder (would diverge from the C
  frontend); allocating a token vector in the current subset (no dynamic
  containers/ownership yet); counting only line starts (loses byte-class data
  needed by a future lexer).
- Consequences: the scanner is byte-for-byte cross-checked against the C source
  manager's valid boundary sequences and invalid fixtures. A tokenizing lexer
  still requires dynamic token/container support; this primitive deliberately
  streams and emits deterministic counts instead of pretending to be a lexer.

## D-0029 — Freestanding CORE boundary is proven by object-symbol allowlist plus link/run

- Date: 2026-12-01
- Status: FINAL (current CORE/ALLOC profiles).
- Decision: S09-T05 adds `tests/freestanding/core_hooks.c` and
  `scripts/check-freestanding.sh`. The script emits a CORE unit, compiles it
  with `-ffreestanding`, extracts undefined symbols with `nm -u`, and fails if
  any undefined symbol does not start with `dust_rt_`. It then links against a
  minimal print/trap stub and runs the unit, checking output.
- Alternatives rejected: text-only forbidden-symbol scans (can miss compiler
  intrinsics); `-nostdlib`/custom `_start` (architecture-specific and beyond a
  boundary test); treating a successful object compile as proof of linkability.
- Consequences: the CORE boundary now has both source-level and object-level
  evidence. Sanitizers remain blocked on this host; embedded targets remain
  untested and are not claimed.

## D-0030 — The first Dust token pass is a streaming classifier, not a lexer

- Date: 2026-12-01
- Status: FINAL for the current subset — S19-T03c3 implemented/verified.
- Decision: `compiler/token_scan.dust` prints `INDEX:START..END KIND` for the
  bootstrap token families without allocating a token vector. It handles
  identifiers/keywords (including `_` -> `UNDERSCORE`), decimal/prefixed
  integers, floats, strings/chars, line comments, nested block comments, and
  longest-match operators. It is cross-checked byte-for-byte against
  `dustc-bootstrap lex` with the text column removed.
- Alternatives rejected: pretending a print-only pass is a real lexer; adding a
  dynamic token vector before ownership/container support exists; decoding
  literal payloads before a diagnostics model is in Dust.
- Consequences: the Dust implementation now exercises the same token
  boundaries as the C lexer on real programs, which de-risks a later stored
  lexer. Token storage, literal decoding, span diagnostics and error recovery
  remain S19-T03c4 prerequisites.

## D-0031 — Token storage uses fixed 16-byte records in a Buf arena

- Date: 2026-12-01
- Status: FINAL for the current subset — S19-T03c4b implemented/verified.
- Decision: `compiler/lex_stored.dust` stores tokens as 16-byte little-endian
  records in a single growable `Buf`: `kind` (u8), 3 reserved bytes, then
  `start`/`end`/`aux` (u32 LE). Token text is not copied; spans index the source
  buffer. Encoding/decoding uses explicit shifts/masks (`push_record`,
  `read_u8`, `read_u32`) and both buffers are explicitly freed.
- Alternatives rejected: a generic `Vec<Token>` (no generics/containers in the
  subset); copying token text (duplicates memory and lifetime rules); variable
  records (harder to decode without slices/ownership).
- Consequences: stored dump matches C `lex` (text removed) on 9 fixtures. The
  buffer is a single-owner byte arena with explicit lifetime discipline, not a
  general ownership/container facility; a stored token buffer is not a parser.

## D-0032 — Integer literal payloads live in the record `aux` field

- Date: 2026-12-01
- Status: FINAL for the current subset — S19-T03c4c1 implemented/verified.
- Decision: for INT tokens, `aux` packs bit30 = overflow, bits28..29 = radix
  code (0=10,1=16,2=2,3=8), bits0..27 = value. `decode_aux` skips `_` separators
  and prefixes. Aux dump mode (`lex_stored FILE aux`, any third argv) decodes
  the stored record back to `index:r<radix> v<value>[ ovf]`.
- Alternatives rejected: claiming u64 payloads with only 32 bits of storage;
  storing radix as a string (no interning/containers); printing aux in the
  normal dump (would break the byte-exact C `lex` cross-check).
- Consequences: values are cross-checked against the C seed's HIR `int N`
  decoder for a valid program (42,10,42,1000,42) and hand-computed for
  `0x2A/0b1010/0o52/1_000/42/0xFFFFFFFF/007`. Values >= 2^28 are flagged
  overflow; exact wide payloads remain a later task.

## D-0033 — Dust diagnostic errors carry stable C-identical codes

- Date: 2026-12-01
- Status: FINAL for the current subset — S19-T03c4c2 implemented/verified.
- Decision: `compiler/lex_stored.dust`'s `fail` emits `error=<kind>`,
  `code=<E....>`, `offset=<n>` reusing the C seed's stable codes
  (E0002/E0003/E1001/E1002/E1003/E1007/E1008). Exit code 4 for lexer/source
  errors. The full renderer/diagnostic list remains blocked on containers and
  is documented in `docs/design/dust-diagnostics.md`.
- Alternatives rejected: inventing a divergent Dust-only code space; claiming a
  full diagnostic renderer in Dust before containers exist.
- Consequences: negatives assert kind+code+offset; the code/offset contract is
  durable even if the renderer later changes.

## D-0034 — Offline/vendor dependency policy is enforced, not just documented

- Date: 2026-12-01
- Status: FINAL (policy) — S14-T03/T05 implemented/verified.
- Decision: `scripts/check-offline.sh` scans the active build/test graph for
  network fetchers and package-manager installs and asserts the manifest
  resolver has no socket/HTTP calls. `--scan-file` enables positive/negative
  self-tests, which run in the CLI suite. `make check-independence` depends on
  `make check-offline`.
- Alternatives rejected: a documentation-only policy (unverifiable); scanning
  documentation prose (high false-positive rate).
- Consequences: offline/vendor is a testable property. No registry, lockfile,
  or semver solver exists; adding one requires a new task.

## D-0035 — `effect Name;` is syntax-only until effect semantics exist

- Date: 2026-12-01
- Status: FINAL for S11-T01b1 — parse slice implemented/verified.
- Decision: add `DUST_ITEM_EFFECT` with `effect_decl.name`; the parser accepts
  top-level `effect IDENT ;` and rejects malformed forms (missing semicolon,
  missing name, `pub`/`export`). The checker/HIR/C11 backend ignore the node.
- Alternatives rejected: attaching provisional effect rows to function
  signatures before a row/checker design (larger, riskier); silently dropping
  effect declarations in the parser (loses the AST contract); claiming ambient
  effect/sandbox semantics from syntax alone.
- Consequences: `effect Name;` round-trips through parse/format and builds
  alongside normal code, but has **no runtime or type-system meaning**. Effect
  rows, checking, non-forgeability, handlers and mocks remain future tasks.

---

## 2026-12-02 — D-S02-2: State-buffer result threading (S19-T03c5c1)

- **Decision:** implement multi-value returns for the Dust-written checker as a
  `Buf` call-frame with fixed little-endian u32 slots, threaded by `own Buf`
  parameters/returns, rather than adding tuples/out-params now.
- **Alternatives rejected:** tuples/multi-return (needs new syntax + checker +
  HIR/DIR + codegen first); out-params (`var` refs, needs reference-typed
  parameters); global mutable state (breaks ownership/reentrancy).
- **Status:** final for the bootstrap frontier; revisit tuples after
  self-hosting.
- **Evidence:** `compiler/statebuf.dust` builds under B0 and prints
  `11\n3\n7\n`; `tests/bootstrap/run.sh` covers it (B1 80 -> 83);
  `make CC=cc test` 18/18.
- **Supersedes:** nothing. Complements D-S02-1 (zero-Rust reset) and confirms
  S06 ownership/regions is a satisfied dependency, not a blocker.
