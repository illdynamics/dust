# Changelog

## v0.1.3-alpha — 2026-12-02

- **Version bump.** `VERSION` is now `0.1.3-alpha`; the C11 seed embeds it at
  build time so `build/dustc-bootstrap --version` reports `0.1.3-alpha`.
- **S19-T03c5c checker slice extended (VERIFIED).** `compiler/checker_stored.dust`
  now type-checks `u32`/`i64`/`u64`/`str` scalar names, `if`/`else`, `while`,
  comparison operators (`==`, `!=`, `<`, `<=`, `>`, `>=`), logical `&&`/`||`,
  unary `!`/`-`, string literals, and lexical block scoping with shadowing.
  It still checks only a single `main` function and does not implement
  ownership/move/region semantics, aggregates, slices, calls, or non-`main`
  functions.
- **B1 harness extended.** Bootstrap/B1 suite 95 -> **99** checks; new
  control-flow positive, scoped-shadowing positive, non-bool condition
  negative, and `u32`/`bool` mismatch negative.
- **Documentation.** README gains a current-state percentage table; internal
  documentation links fixed after the docs move; `DOCUMENTATION.md` now points
  to the in-`docs/` working snapshots.
- Test totals: `make CC=cc test` **18/18 suites**; unit 156, CLI 130, E2E 181,
  fuzz 101, **B1 99**, core/alloc/freestanding/std/cross PASS;
  `check-independence` PASS.

## v0.1.2-alpha — 2026-12-02

- **Version bump.** `VERSION` is now `0.1.2-alpha`; the C11 seed embeds it at
  build time so `build/dustc-bootstrap --version` reports `0.1.2-alpha`.
- **Release workflow.** The `Build installable release` workflow builds the
  installable tarball on `v*` tags and attaches it to the GitHub release;
  pushing `v0.1.2-alpha` triggers the release build.
- Includes the S19-T03c5c bounded Dust checker + DIR emitter merged from
  `feature/v0.1.1-alpha` (B1 95).

## v0.1.1-alpha — 2026-12-02

- **Version bump.** `VERSION` is now `0.1.1-alpha`; the C11 seed embeds it at
  build time so `build/dustc-bootstrap --version` reports `0.1.1-alpha`.
- **S19-T03c5c1 state-buffer result-threading mechanism (VERIFIED).** Added
  `compiler/statebuf.dust`: an `own Buf` call frame with little-endian u32
  slots proves recursive checker functions can return (cursor, type, value-id)
  without tuples/out-params. `tests/bootstrap/run.sh` checks build + byte-exact
  output `11\n3\n7\n`; B1 80 -> 83.
- **S19-T03c5c bounded slice (session 10).** Added
  `compiler/checker_stored.dust` (Dust-written name/type gate; stable
  E3002/E3004/E3005/E3006/E3007/E3012 codes) and `compiler/dir_stored.dust`
  (Dust-written DIR-record emitter; byte-identical to the C seed `dir` for
  shared fixtures). `tests/bootstrap/run.sh` grew 12 checks; B1 83 -> 95.
- **Design decision documented.** `docs/design/state-buffer-convention.md` and
  `DECISIONS.md` D-S02-2 record the state-buffer choice and rejected
  alternatives.
- **Documentation reorganization.** Internal/project Markdown documents moved
  into `docs/`; `README.md` remains the root entry point.
- Test totals: `make CC=cc test` **18/18 suites**; unit 156, CLI 130, E2E 181,
  fuzz 101, **B1 95**, core/alloc/freestanding/std/cross PASS;
  `check-independence` PASS.

## v0.1.0-alpha — 2026-12-02

- **Repository release version.** Added `VERSION` as the single `0.1.0-alpha`
  release string. The C11 seed embeds it at build time (`--version` reports
  `dustc-bootstrap 0.1.0-alpha`), generated projects inherit it, and the CLI
  version test reads it from `VERSION`.
- **Documentation set.** Added `QUICKSTART.md` and `docs/DOCUMENTATION.md`;
  moved `ARCHITECTURE.md` to `docs/ARCHITECTURE.md` and linked the quickstart,
  documentation map, architecture, status, specification, and version files from
  `README.md`.
- **Install and packaging path.** Added `make install`/`scripts/install.sh`
  (with `PREFIX` and `DESTDIR` support) and `make dist`, which stages an
  installable host tarball containing the compiler, docs, examples, and library
  sources.
- **GitHub workflow.** Added the `Build installable release` workflow: it builds,
  tests, verifies a staged install, uploads the host tarball as an artifact, and
  attaches it to `v*` GitHub releases.
- **Verification.** `make CC=cc test` remains the gate for the release candidate;
  no unverified feature claims are added by this release.

## 2026-12-02 (session 8) — random-write `buf_set` builtin

- **S19-T03c5c0 `buf_set` builtin (VERIFIED).** Added `buf_set(Buf, usize,
  u8) -> Buf` to the C11 seed: writes at an arbitrary index, grows the buffer,
  zero-fills gaps, and returns the updated buffer. Registered in the checker,
  DIR verifier, codegen helpers/callee/allocator-audit switches, and
  `dir_builtin_name`.
- **Source-level fixture.** `tests/bootstrap/buf_set.dust` builds and runs;
  output `6\n65\n0\n66\n67\n` proves grow-on-write + gap zero-fill.
- **B1 harness extended.** Bootstrap/B1 suite 77 -> 80 checks.
- Test totals: `make CC=cc test` **18/18 suites**; unit 156, CLI 130, E2E 181,
  fuzz 101, **B1 80**, core/alloc/freestanding/std/cross PASS;
  `check-independence` PASS.


## 2026-12-02 (session 7) — Dust-written parser (S19-T03c5b)

- **S19-T03c5b Dust-written parser (VERIFIED).** Added
  `compiler/lexer_common.dust` (shared Dust lexer primitives + 16-byte token
  record encode/decode) and `compiler/parser_stored.dust`, a real recursive-
  descent Dust parser that reads a source file, lexes it into stored token
  records, and emits a C-`parse`-compatible pre-order tree dump. Byte-identical
  to the C seed on `parser_input`, `arithmetic`, `bitwise`, and `strings`.
- **Stable parse diagnostics.** `E2004` bad top-level item, `E2001` unterminated
  block, and `E2002` unexpected expression; exit 5, no crash on malformed input.
- **B1 harness extended.** Bootstrap/B1 suite 68 -> 77 checks.
- Test totals: `make CC=cc test` **18/18 suites**; unit 156, CLI 130, E2E 181,
  fuzz 101, **B1 77**, core/alloc/freestanding/std/cross PASS;
  `check-independence` PASS.

## 2026-12-02 (session 5) — borrows/regions, drop order, non-Copy moves


- **S06-T03b automatic drop order (VERIFIED).** Owned initialized `Buf` locals
  are now freed at scope exit in reverse declaration order, including early
  `return`/`break`/`continue`. Borrowed `Buf` params are not dropped; explicit
  `buf_free` prevents a second automatic drop. New `tests/e2e/drop_order.dust`;
  E2E 170->174.

- **S06-T04 borrow/alias checks (VERIFIED).** Added `&T` shared and `&mut T`
  exclusive reference types/expressions. Shared borrows coexist; exclusive
  borrows exclude reads, mutation, and other borrows (`E3035`); `&mut` of an
  immutable binding is `E3036`. Borrows are released at lexical block scope.
  Backend still rejects reference values before codegen.

- **S06-T05 lexical region no-escape (VERIFIED).** Reference values cannot be
  returned (`E3037`) and cannot outlive the block that took the borrow.
  Existing `str`/slice no-escape retained.

- **Non-Copy move enforcement (VERIFIED).** `Buf` values now move on `let`,
  plain `=`, `own` arguments, consuming builtin calls, and return instead of
  shallow-copying. Moving out of a borrowed plain `Buf` param is rejected
  (`E3039`). `compiler/lex_stored.dust` push helpers updated to `own Buf`.

- Test totals: `make CC=cc test` **18/18 suites**; unit 153 (checker 44),
  CLI 130, E2E 174, fuzz 101, B1 62; `check-independence`/`check-offline` PASS.

## 2026-12-01 (session 4) — affine `own` moves, view escape, `std` profile, aarch64 cross

- **S06-T03a affine user move signatures (VERIFIED).** Added `own` keyword and
  `fn f(b: own Buf) -> Buf` consuming parameters/returns. `own` params are
  mutable, support `b = f(b)` value-in/out, and are rejected on Copy types
  (`E3010`). Plain `Buf` params keep the implicit read-only borrow convention.
  Returning a non-Copy local marks it moved. `test_checker` 41 (new
  `user_buf_move`), E2E 166->170 (new `own_buf.dust`), full 16/16.

- **S06-T05 partial non-owning-view escape (VERIFIED).** Returning a slice or a
  non-literal `str` view is now rejected with `E3010`; only string literals may
  be returned as `str`. `test_checker` 41->42 (new `str_escape`), full 16/16.

- **M5 `std` runtime profile (VERIFIED).** `--profile std` emits a distinct
  libc standard-library profile; `scripts/check-std-profile.sh` audits marker,
  libc stdio, link, and run. `make test` runtime group now 5 checks.

- **M5 concrete freestanding cross-target (VERIFIED).** New
  `scripts/check-cross-freestanding.sh` and
  `tests/freestanding/core_hooks_a64.c` cross-build a CORE Dust program into an
  aarch64 freestanding ELF with `aarch64-linux-gnu-gcc` (SKIP if unavailable).
  `make test` now 18/18 suites.

## 2026-12-01 (session 3) — S06-T02 non-Copy `Buf` move semantics

- **S06-T02 non-Copy `Buf` move semantics (VERIFIED).** `Buf` is now the first
  non-Copy owning value in the C11 seed. Passing a `Buf` to the consuming
  builtins `buf_push`/`buf_free` moves it; a later read of that local is a
  compile-time `E3027` use-after-move error (`E3028` reserved for an explicit
  double-move diagnostic). A plain `=` assignment to a non-Copy local
  reinitializes it, keeping `b = buf_push(b, byte)` valid. If/else and
  while/loop move joins are return/break/continue-aware so early-return and
  `continue` paths do not poison the fall-through state. `tests/unit/test_checker.c`
  gains `move_semantics` (4 fixtures); `test_checker` 39->40; full `make CC=cc test`
  remains 16/16. This unblocks the S19-T03c5 Dust parser/checker/backend path.


## 2026-12-01 (session 2, continued) — provisional effect declaration syntax

- **S11-T01b1 provisional `effect Name;` parse slice (VERIFIED).** Added
  `DUST_ITEM_EFFECT` (`effect_decl.name`) to the AST, top-level parsing for
  `effect IDENT ;`, declaration-start recovery including `effect`, and AST dump
  output. Malformed forms are rejected: missing semicolon (`E2001`), missing
  name (`E2001`), `pub effect` (`E2004`). Checker/HIR/codegen ignore the node
  (syntax only; no effect semantics/sandbox/runtime claim). Parser 29->33,
  CLI 120->130. Format is idempotent for effect declarations.

## 2026-12-01 (session 2) — stored Dust lexer, literal payloads, Dust diagnostics, offline guard

- **S19-T03c4b Dust-written stored token lexer (VERIFIED).** New
  `compiler/lex_stored.dust` pushes one 16-byte little-endian record per token
  (`kind` u8 + 3 reserved + `start`/`end`/`aux` u32 LE) into a single `Buf`
  byte arena and decodes it for the dump. Kind ids match `DUST_TOK_*`; the dump
  is byte-identical to C `lex` (text removed) on 9 shared fixtures. Negatives
  cover NUL/invalid UTF-8/non-ASCII/unterminated string/comment. B1 40->58.

- **S19-T03c4c1 INT literal payload+radix in `aux` (VERIFIED).** `decode_aux`
  packs bit30 overflow, bits28..29 radix, bits0..27 value. Aux mode
  (`lex_stored FILE aux`) round-trips the stored record to
  `index:r<radix> v<value>[ ovf]`. Hand-computed fixture plus cross-check
  against the C HIR `int N` decoder (42,10,42,1000,42). B1 58->61.

- **S19-T03c4c2 stable Dust lexer diagnostics (VERIFIED).** Lexer errors now
  emit `error=`, `code=<E....>` (C-identical stable codes), and `offset=`.
  Negatives assert kind+code+offset; new unexpected-char case. B1 61->62.
  Design/limits in `docs/design/dust-diagnostics.md`.

- **S14-T03/T05 offline/vendor policy (VERIFIED).** New
  `scripts/check-offline.sh` scans the active graph for network fetchers and
  package-manager installs; `--scan-file` self-tests run in the CLI suite
  (clean=0, curl=7, npm=7). `make check-independence` now depends on
  `make check-offline`. Policy: `docs/design/dependency-policy.md`. CLI
  117->120.

- **Docs/state.** Updated `TODO.md`, `STATUS.md`, `AGENT_STATE.md`,
  `NEXT_SESSION.md`, `current-state.md`, `compiler/README.md`, and the S19
  migration ledger. No claim of M4-complete/MH/M9/self-hosting/ownership.

## 2026-12-01 (latest) — S19-T03c3 token classifier, S19-T03c2 scanner, S14-T02 manifests, S09-T05 freestanding

- **S11-T01a/S12-T01a design notes (design-only).** Added
  `docs/design/effects.md` (effect rows, capability witnesses, non-forgeability,
  static handler lowering, profile/FFI rules, staged implementation) and
  `docs/design/concurrency.md` (sendability, actor/task ownership, runtime
  shapes, atomics fallback, planned negatives). No effect/concurrency syntax or
  runtime is implemented or claimed.

- **S19-T03c3 Dust-written streaming token classifier (VERIFIED).** New
  `compiler/token_scan.dust` prints `INDEX:START..END KIND` and matches the C
  lexer dump (text column removed) on 9 shared programs plus a dedicated
  comments/literals/operators fixture. It covers keywords, identifiers,
  integers/floats, strings/chars, nested comments and longest-match operators.
  Negatives cover NUL, invalid UTF-8, non-ASCII outside literals/comments and
  unterminated strings/chars/comments. B1 grows from 23 to 40 checks. No token
  vector/decoded payloads; this is a classifier, not a complete lexer.

## 2026-12-01 (earlier) — S19-T03c2 scanner, S14-T02 manifests, S09-T05 freestanding

- **S19-T03c2 Dust-written UTF-8/NUL source scanner (VERIFIED).** New
  `compiler/source_scan.dust` streams through `fs_read`, mirrors the C source
  manager's strict UTF-8 and NUL policy, counts LF/CRLF/lone-CR line starts and
  emits deterministic ASCII class counts. B1 grows from 11 to 23 checks;
  `test_source` grows to 7 tests with valid boundary codepoints and
  above-max/bad-continuation cases. No lexer/parser claim is made.
- **S14-T02 manifest parser + local resolver (VERIFIED).** New
  `bootstrap/c11/{include/dust/,src/}manifest.[ch]` parses a dependency-free
  `dust.toml` subset, validates names/profiles/paths, rejects NUL/invalid UTF-8/
  duplicates/unsafe paths, ignores reserved unknown keys, and resolves local
  target paths without shell/network access. New CLI `manifest FILE`; `create`
  validates its generated manifest. New `test_manifest` (8 tests); CLI grows
  from 78 to 117 checks; stable `E4101`/`E4102` diagnostics.
- **S09-T05 freestanding boundary tests (VERIFIED).** New
  `tests/freestanding/core_hooks.c` and `scripts/check-freestanding.sh` compile
  a CORE unit with `-ffreestanding`, allowlist object undefined symbols to
  `dust_rt_*`, link against minimal hooks, and run it. Wired into
  `make test TEST_FILTER=runtime` and `make check-freestanding`.
- **Evidence.** `make CC=cc test` -> 16/16 suites: unit 148, CLI 117, E2E 166,
  fuzz 101, B1 23, core/alloc/freestanding PASS. `make check-independence`
  PASS; clean out-of-tree build/test 16/16. Rust/Cargo/.NET never invoked.
- **Not claimed:** M4-complete, MH/M9, self-hosting stages, ownership,
  generics, effects, memory safety, embedded/MCU readiness, performance.

## 2026-12-01 (latest) — S19-T03a/T03b/T03c1: host read boundary + first Dust utility

- **S19-T03a audited read-to-buffer boundary (VERIFIED).** New `fs_read(FsCap,
  str) -> Buf` and `buf_is_err(Buf) -> bool`. `fs_read` reads a whole file into
  an owned `Buf`, capped at 1 MiB; on open/alloc/read/close/oversize failure it
  returns a `Buf` with `len == (size_t)-1` that `buf_is_err` reports. Host
  profile only; `core`/`alloc` reject with `E9003`. Weaved through the builtin
  enum, checker, DIR verifier, both C-emission paths and `requires_host`.
- **S19-T03b first Dust-written compiler utility (VERIFIED).**
  `compiler/line_index.dust` streams a source file and prints each line-start
  byte offset plus the line count, built by `dustc-bootstrap` and run under
  `tests/bootstrap/`.
- **S19-T03c1 line semantics (VERIFIED).** The Dust utility matches the C source
  manager: LF, CRLF and lone CR each end a line; a trailing unterminated line
  counts; the path may come from argv.
- **Evidence.** `make CC=cc test` -> 14/14 suites: unit 139, CLI 76->78, E2E
  162->166, fuzz 101, B1 5->11. `make check-independence` PASS; clean
  out-of-tree `BUILD_DIR` full test 14/14. No Rust/Cargo/.NET invoked.
- **Not claimed:** M4/MH/M9, self-hosting stages, ownership, generics, effects.
  Only a source-manager line-index utility is in Dust; no lexer/parser/checker/
  backend port yet.

## 2026-12-01 (later) — S19-T02b7 modules/imports (VERIFIED, b7a..f)

- **Modules/imports (S19-T02b7 VERIFIED).** Real multi-file modules with no flat
  concatenation: `module NAME;` (optional; default file stem) and
  `import NAME;` resolving same-directory `NAME.dust`. New `module.[ch]` loader
  does a DFS with cycle detection (`E3032`), duplicate module names (`E3033`),
  name mismatch (`E3034`) and missing imports (`E3031`).
- **Namespaced checker.** Symbols are keyed `module$item`; builtins stay global;
  unqualified names resolve only to the current module (`E3005` on cross-module
  leakage); qualified `mod.fn(...)` resolves through `pub` and rejects private
  items with `E3030`. An imported module may not export `main` (`E3018`).
- **Merged HIR/DIR + mangling.** One translation unit; C emission lowers `$` to
  `__` (`math$add` -> `dust_fn_math__add`); DIR verifier rejects duplicate and
  mangled-collision names. Root `main`, `extern` and `export` names stay exact.
- **CLI + tests.** `check/build/run/emit/hir/dir` load imports automatically.
  `tests/unit/test_module.c` (10 tests) covers loader/parser/checker; E2E adds
  `modules_add` (5), `modules_nested` (7) and five negative cases with no
  artifact. Gate: 14/14 suites; unit 139, CLI 76, E2E 162, fuzz 101;
  independence PASS.
- **Deferred:** cross-module structs/enums/consts, non-scalar export ABI,
  separate compilation/module ABI, `use`/aliases/dotted paths.


## 2026-12-01 — S15 formatter, S09-T04b exports, S17 fuzz smoke, S10-T01 design

- **S15-T01/T02 formatter (VERIFIED).** New `dustc-bootstrap format [--write]
  FILE`. Token-driven: re-emits each token's exact source slice (literals and
  escapes untouched) and lifts comments from inter-token gaps onto indented
  lines. Idempotent; 5 unit tests + 8 CLI checks; formatted output re-checks.
- **S09-T04b C-callable exports (VERIFIED).** `export fn name(...)` parses and
  lowers to an exact-name non-static C wrapper over the existing
  `static dust_fn_name` body; unexported functions stay static. Initial ABI is
  scalar/unit only; `E3026` rejects non-scalars and reserved `main`/`dust_*`
  names. `emit FILE --lib` omits the C `main` for C-host linking. Native E2E
  `export.dust` + `export_host.c` -> `49/15`.
- **S17-T01/T02-smoke fuzzing (VERIFIED smoke).** `tests/fuzz/corpus/` plus
  `tests/fuzz/run.sh` (fixed-seed truncate/byte-flip mutations) runs lex/parse/
  check and treats undocumented exit codes as crashes. 101 checks; wired into
  `make test` and `make fuzz-smoke`. Not coverage-guided.
- **S10-T01 generics design (VERIFIED design).** `docs/design/generics.md` fixes
  explicit instantiation, deterministic mangling, and a conservative shape-
  sharing criterion (same DIR shape + layout + no nominal-dependent ops).
- **Docs/decisions.** D-0022 (export wrappers), D-0023 (token-driven formatter),
  D-0024 (fuzz smoke scope); SPEC keyword list includes `export`; STATUS/TODO/
  AGENT_STATE/tasklist/current-state updated. Gate: 13/13 suites, unit 129,
  CLI 76, E2E 139, fuzz 101, independence PASS.

## 2026-12-01 — S09-T04 FFI, S19-T02b6 host I/O caps, S14-T01/T04 CLI workflow

- **S09-T04 C FFI imports (VERIFIED).** Parse `extern fn name(params) -> T;`
  (no body). Checker validates against a closed ABI inventory by exact name,
  arity, parameter types, and return type, rejecting unknown/mismatched externs
  with `E3025`. HIR/DIR carry `is_extern`; codegen emits bare `extern`
  prototypes/calls. New native E2E links `tests/e2e/ffi.dust` against
  `tests/e2e/ffi_host.c` (outputs `42/7/4`). Design: `docs/design/ffi.md`.
- **S19-T02b6 / S09-T03 capability host I/O + argv (VERIFIED).** Added nominal
  `FsCap`/`ArgsCap`, builtins `cap_fs`, `cap_args`, `fs_write`,
  `fs_read_print`, `args_count`, `args_str`. Host runtime records `argc/argv`;
  no ambient file/argv builtin exists. `core`/`alloc` reject these programs with
  `E9003`. Negative missing-cap call fails `E3006`. Design:
  `docs/design/host-io.md`.
- **S14-T01 manifest design + S14-T04 create/run/test (VERIFIED).**
  `dust.toml` schema documented in `docs/design/manifest.md`; `create NAME`
  scaffolds a non-overwriting project; `run FILE [ARGS...]` forwards args and
  returns the child status; `test [DIR]` builds and runs every `*.dust` program.
  Host boundary gained `dust_host_run`/`path_exists`/`for_each_file`.
- **S19-T02b7 modules: BLOCKED/DEFERRED.** Real modules need per-module
  namespaces, a multi-file loader, and visibility enforcement; flat
  concatenation would leak non-`pub` symbols. Documented in D-0021 rather than
  half-implemented.
- Evidence: `make CC=cc test` → **11/11 suites**; parser **27**, CLI **68**,
  E2E **130**, B1 5, core/alloc profile audits PASS. Rust/Cargo/.NET never
  invoked. Follow-up: S09-T04b C-callable Dust export.

## 2026-12-01 — S09-T02 `alloc` profile + S19-T02b5 byte buffers verified
- Added `DustCodegenProfile::ALLOC`: `core` runtime + explicit optional
  allocator hooks (`dust_rt_alloc`/`dust_rt_realloc`/`dust_rt_free`) and a pure
  deterministic `dust_rt_grow_cap` (start 8, double, clamp on overflow). Host
  defines the hooks as std-allocator wrappers; core provides none.
- Added the builtin `Buf` type and `buf_new/push/len/get/as_str/free`, with
  bounds-checked `buf_get`, growth-failure trap, and `buf_as_str` borrowed view.
- CLI `emit --profile alloc`; `make check-alloc-profile` audits symbols,
  compiles `-ffreestanding`, and links+runs a buffer program against
  `tests/runtime/alloc_hooks.c`. `Buf` under `core` → `E9003` exit 1.
- New E2E `buffers.dust` (20-push growth) + `buffer_bounds.dust` trap; checker
  `buffer_types`/`buffer_errors`. Evidence: **11/11 suites**, checker 39, CLI 51,
  E2E 121. See D-0018 and `docs/design/{runtime-profiles,buffers}.md`.

## 2026-12-01 — S09-T01 core runtime profile split verified
- Added `DustCodegenProfile` (`host`/`core`) and `dust_codegen_c11_dir_profile()`.
  `core` profile emits only `<stdbool.h>`/`<stddef.h>`/`<stdint.h>` plus extern
  `dust_rt_trap`/`dust_rt_print_*` hooks; `host` profile is unchanged.
- New CLI `emit FILE [--profile host|core]` writes generated C11 to stdout for
  audit without linking.
- Added `scripts/check-core-profile.sh` and Make target `check-runtime-profile`;
  the audit rejects libc heap/OS symbols and compiles the core unit with
  `-ffreestanding -c`.
- `make CC=cc test` now runs a runtime-profile suite: 10/10 suites (CLI 44,
  E2E 113, B1 5, runtime-profile 1). Host behavior unchanged.
  See D-0017 in `DECISIONS.md`.

## 2026-12-01 — S19-T02b4 result enums + `?` operator verified
- Added the postfix `?` ("try") operator over monomorphic two-variant result
  enums (`variant 0 = error`, `variant 1 = success`, each with exactly one
  scalar payload). `expr?` extracts the success payload or early-returns the
  function's own error variant with the propagated payload.
- New AST/HIR `try` nodes with deterministic free/dump; checker rules and
  diagnostic code `E3024` for non-enum operands, wrong variant count, non-unit
  payload shape, non-result function context, mismatched error types, and
  constant-expression use.
- No new DIR instructions: `?` lowers to the existing store/enum.tag/binary/
  branch/enum.payload/enum.make/load/return pattern; `lower_expr` now threads
  `LowerFlow *` so control-flow expressions correctly update the current block.
- Evidence: parser 25, checker 37, E2E 113; `results.dust` prints `11` and
  `results_error.dust` exits 7; negative probes emit E3024 with no artifact.
  `make check-independence` PASS. See `docs/design/result-option.md`.

## 2026-12-01 — S19-T02b1/b2/b3 slices verified
- Added `[T]` slice type and `base[lo..hi]` / `base[lo..]` / `base[..hi]` /
  `base[..]` syntax; dedicated `DUST_TYPE_SLICE`/`DUST_EXPR_SLICE` AST nodes,
  deterministic dump, and span-correct malformed-range diagnostics.
- Checker resolves `DUST_STYPE_SLICE`, validates integer bounds and element
  agreement, indexes arrays or slices, rejects slice comparison, and enforces a
  conservative no-escape rule (slices may not be returned).
- DIR `slice` instruction plus slice-base `index.load`; verifier checks result
  type, base flag, length, bound types, and the exact bounds trap. Passes remap
  and account for slice operands.
- C11 backend emits `dust_slice_<tag>` ptr+len views with
  `dust_slice_make_`/`dust_slice_ptr_` bounds checks.
- Evidence: parser 24, checker 35, DIR 32, E2E 106; `tests/e2e/slices.dust`
  prints `20 40 90 30 70 50`; range/index traps exit 101. `make check-independence`
  PASS. See `docs/design/slices.md`.

## 2026-12-01 — S05 gate review verified
- Re-ran `make CC=cc test` (9/9 suites) and `make check-independence` (PASS).
- Fresh ill-typed probes fail before codegen with stable codes (E3005/E3006),
  line:col + caret spans, exit 1, and no artifact.
- Recorded `docs/design/s05-gate-review.md`: type-system gate PASS for the
  single-file scalar/aggregate subset; module resolver/visibility deferred to
  S14. S05-T09 marked VERIFIED.

## Unreleased — 2026-12-01

### Added
- Scalar-payload enums end to end (S05-T08b2a/b, S08-T04b2a-d):
  `Enum::Variant(expr, ...)` construction and `Enum::Variant(a, b)` bindings;
  payload types (`bool`/integers/static `str`) in HIR/DIR enum tables;
  `enum.make`/`enum.tag`/`enum.payload` DIR instructions with verifier checks,
  pass remapping/removal, and deterministic dump; C11 tagged-union
  `dust_enum_<id>` typedefs, designated-initializer construction,
  `.tag`/`.payload.vN.fK` access, and `offsetof` assertions. Native E2E covers
  unit, one-field, two-field, `str` payloads, and nested match; invalid payload
  arity still fails with E3011 and no artifact.

## Unreleased — 2026-11-30

### Added
- Unit-variant enums and exhaustive `match` (S05-T08b1/S08-T04b1): nominal
  enum identity, `Enum::Variant` construction, `match expr { Enum::V => { ... } }`
  with duplicate-arm (E3023) and non-exhaustive (E3022) diagnostics, HIR enum
  tables/enum-ctor/match nodes, and DIR lowering of unit enums to 32-bit tags
  via a hidden slot + compare/branch chain. Adds parser/checker/DIR tests and a
  native E2E enum program. Enum payloads remain explicitly unsupported.
- Nominal scalar-field structs (S05-T08a/S08-T04a): `Name { field: value }`
  construction with any-order/exact-coverage checking, `base.field` reads,
  mutable field assignment, by-value parameters/returns, program-level struct
  tables in HIR/DIR, `struct`/`field.load`/`field.store` DIR instructions,
  verifier checks, and C11 `dust_struct_<id>` emission. Adds parser/checker/DIR
  tests and an E2E struct program.
- Checked integer casts `expr as T` through AST, HIR, DIR and the DIR backend:
  runtime range traps, compile-time E3017 for out-of-range constants, exact DIR
  trap masks, and constant folding when representable. Native casts and
  cast-overflow E2E tests added.
- DIR minimal passes (S07-T04): checked constant folding, structural
  unreachable-block removal, dead pure-temporary elimination, redundant
  self-store removal, and a verifier-after-each-pass pipeline (`E5004` on
  internal pass failure).
- DIR-consuming C11 backend (S08-T08): active `build` path emits C from
  verified, optimized DIR; legacy HIR emitter retained as reference only.
- 23 focused DIR tests (passes, checked-semantics negatives, deterministic
  pipeline, DIR codegen, casts); total unit suite 91 tests.
- Zero-Rust C11 seed: checked source manager, structured diagnostics, lexer,
  parser/AST/recovery, scalar checker, typed HIR, deterministic C11 backend,
  safe native-tool driver, and CLI (`lex`, `parse`, `hir`, `dir`, `check`,
  `build`).
- Typed DIR: slots, typed values, basic blocks, instructions, terminators, trap
  masks, deterministic dump, HIR-to-DIR lowering, and a verifier (`E5002`).
  `build` lowers/verifies DIR before codegen and fails closed.
- `if`/`else` (including else-if), `while`, `loop`, `break`, `continue`, block
  scopes/shadowing, and conservative return-path analysis.
- One-level fixed arrays `[T; N]`: literals, by-value params/returns, whole-array
  assignment, indexed mutation, and runtime bounds checks.
- Real tests: 76 unit tests, 34 CLI checks, 74 native E2E checks, 5 B1 checks;
  out-of-tree and Rust/Cargo-free PATH runs.
- Checked signed/unsigned arithmetic, division, narrowing literals, shifts, and
  runtime traps; deterministic C retention.
- B1 Dust fixtures: `library/core/math.dust` and
  `tests/bootstrap/seed_math.dust`.
- S19 bootstrap-subset gap analysis and migration ledger; S02/S03/S04/M3 reports.
- Host CI workflow and `make check-independence`.

### Changed
- Superseded D-S02-1 with the binding C11→Dust self-hosting architecture.
- Updated README/SPEC/ARCHITECTURE/STATUS/TODO to distinguish measured behavior
  from research hypotheses and unsupported features.

### Known limitations
- No DIR optimization passes (S07-T04); the C11 emitter still consumes HIR.
- No slices, aggregate values, match/for, casts, ownership/regions, generics,
  effects, FFI declarations, packages, formatter, LSP, embedded target, or
  self-hosting.
- Sanitizers SKIP on this host because ASan/UBSan link runtimes are missing.
- No performance or hardware measurements were made.
