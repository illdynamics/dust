# Dust Status Matrix

Legend: **implemented** (code + passing tests), **partial**, **designed**,
**experimental**, **deferred**, **unsupported**. Release: **v0.1.3-alpha**. Last
verified: 2026-12-02.

Milestones: **M0 verified**, **M1 verified**, **M2 partial**, **M3 verified for
the scalar/string/control-flow/array/struct/enum/slice/buffer/FFI subset**,
**M4 partial**, **M5 verified for the bootstrap subset** (affine `Buf` moves,
linear `Handle` exactly-once consumption, borrows/regions, drop order,
core/alloc/std profiles, aarch64 freestanding cross-build; broader S16 target
registry/budgets remain deferred). MH/M9 not achieved.

| Area | Status | Evidence / limitation |
|---|---|---|
| Zero-Rust authority/reset | implemented | D-0001; independence scan; Rust-free PATH test |
| Offline/vendor dependency policy | implemented | `scripts/check-offline.sh`; clean=0/curl=7/npm=7 self-tests; no registry/lockfile (`docs/design/dependency-policy.md`) |
| C11 seed build | implemented | GCC 15.3.1, `make CC=cc bootstrap` |
| CLI help/version/exit codes | implemented | 130 CLI checks (incl. `--profile alloc`/`std`, `--lib`, `format`, `manifest`, `E9003`, FFI/export negatives, `create`/`run`/`test`) |
| Source manager (UTF-8/NUL/spans/line map) | implemented (C seed) + partial (Dust) | 7 C source tests incl. UTF-8 boundary/overlong/surrogate/above-max/bad-continuation; LF/CRLF/CR. Dust `line_index.dust` + `source_scan.dust` reproduce line starts and strict UTF-8/NUL policy (S19-T03b/c1/c2, VERIFIED) |
| Structured diagnostics/snippets | implemented (C) + partial (Dust) | 6 C renderer tests (CRLF/EOF/out-of-range); Dust `lex_stored` emits stable lexer codes E0002/E0003/E1001/E1002/E1003/E1007/E1008 + byte offset (`docs/design/dust-diagnostics.md`) |
| Lexer/token model | implemented (C) + partial (Dust) | 12 C tests; Dust `token_scan.dust` matches C `index:span kind` on 9 programs; `lex_stored.dust` stores 16-byte Buf records, byte-matches C `lex` on 9 fixtures, decodes INT radix/payload (cross-checked vs C HIR), and emits stable-code diagnostics; no parser/checker and no ownership claim |
| Parser/AST/recovery | implemented (C) + partial (Dust) | 33 C tests (incl. `extern fn`, `export fn`, export-on-non-fn rejection, provisional `effect Name;` parse + malformed rejection); precedence/recovery/control flow/arrays/struct literals/enum ctor + payload syntax + match bindings + slice type/ranges + postfix `?` |
| Name resolution/type checker | partial | 42 tests (incl. buffer types/errors, `E3026` export ABI, `move_semantics`, `user_buf_move`, `str_escape`); S05-T09 gate VERIFIED for single-file scalar/aggregate/slice subset; modules/imports implemented for cross-module `pub` functions; cross-module structs/enums deferred; result-enum `?` typing |
| Modules/imports | implemented (functions) | `module NAME;`/`import NAME;`; same-dir loader; cycles/dupes/mismatch/missing rejected; `pub` cross-module calls only; cross-module types deferred |
| Scalar types/operators/calls/consts | implemented | checker + native E2E |
| Structs with scalar fields | implemented | construction, field read/write, nominal identity, by-value params/returns, DIR + C11; 3 checker/DIR tests + E2E |
| Enum values/match | implemented (scalar payloads) | nominal identity, unit/one/two-field and `str` payloads, exhaustive `match`, E3022/E3023, tagged-union DIR/C11 lowering; aggregate/non-scalar payloads unsupported |
| Result enums + `?` operator | implemented | monomorphic two-variant result enums; `?` early-return propagation; E3024; `docs/design/result-option.md` |
| Casts/conversions | implemented | checked integer `as`; runtime range trap; E3017 const overflow; S05-T07/S08-T09 |
| Ownership/move/regions | implemented (current subset) | Affine `Buf` moves on `let`/`=`/own/call/return; `own` params/returns transfer; plain `Buf` params are borrowed views and cannot be moved (`E3039`); shared/exclusive borrows with alias conflicts (`E3035`/`E3036`) and lexical block release; references cannot escape (`E3037`); automatic drop order for owned `Buf` locals incl. early return/break/continue; **linear `Handle`** (`handle_new`/`handle_use`/`handle_dispose`/`forget`) with exactly-once consumption on all exits (`E3040`) and `forget` restricted to linear (`E3041`). Raw pointer/`unsafe` and interprocedural region parameters deferred; no formal proof |
| Typed HIR | implemented | scalar/control-flow/fixed-array/struct/enum/slice HIR; enum payload types/values and arm binding slots; slice view node; `hir` command |
| DIR lowering + verifier + passes | implemented | current subset; 32 DIR tests; `E5002` verify and `E5004` pass diagnostics; fold/unreachable/DCE pipeline; struct table + field IR; unit enums use u32 tags; payload enums use `enum.make/tag/payload`; `slice` IR + slice-base `index.load` |
| C11 backend | implemented (current subset) | consumes verified DIR; scalar/string/control flow/fixed arrays/scalar-field structs/slices (ptr+len); unit enums as u32 tags; scalar-payload enums as tagged unions |
| Native executable generation | implemented | 170 E2E checks; atomic output; retained C |
| Checked integer arithmetic/traps | implemented | runtime overflow/divzero/shift tests |
| Control flow (`if`/`while`/`loop`/break/continue) | implemented | parser/checker/HIR/C11 + native tests |
| `match`/`for` | partial | `match` exhaustive for enums with unit/scalar payloads end to end; `for` unsupported |
| Fixed scalar arrays + bounds checks | implemented | literals, params/returns, mutation, traps |
| Slices | implemented | `[T]`, `base[lo..hi]`/open ranges, slice-of-slice, slice params, ptr+len C view, bounds-checked index/range traps, conservative no-escape rule (S19-T02b1..b3 verified) |
| Static strings + print builtins | implemented | host profile only |
| Capability-scoped host I/O + argv | implemented (host) | `FsCap`/`ArgsCap` tokens; `fs_write`/`fs_read_print`/`fs_read`/`args_count`/`args_str`; `fs_read` returns `Buf` (1 MiB cap, `buf_is_err` sentinel); no ambient file/argv builtin; `core`/`alloc` reject `E9003`; token boundary is not an OS sandbox; paths NUL-terminated |
| Byte buffers (`Buf`) + allocator | implemented | `buf_new/push/len/get/as_str/free/is_err`; deterministic doubling growth; `alloc` profile; bounds trap; `core`+Buf → `E9003`; E2E 20-push growth + read-to-buffer; alloc audit links+runs against supplied hooks (S09-T02 + S19-T02b5 + S19-T03a); S06-T02 makes `Buf` non-Copy with move-on-consume (`E3027`); `buf_set` random-write added 2026-12-02 (grow + zero-fill gaps; `tests/bootstrap/buf_set.dust`) |
| Runtime profiles (`host`/`core`/`alloc`/`std`) | implemented | `host` self-contained, `core` freestanding extern hooks, `alloc` explicit optional allocator, and `std` libc profile all audited (`scripts/check-core-profile.sh`, `check-alloc-profile.sh`, `check-freestanding.sh`, `check-std-profile.sh`); `--profile std` marker + link/run verified |
| C FFI declarations/calls | implemented (scalar imports) | `extern fn` syntax; audited inventory by exact signature; `E3025` for unknown/mismatch; bare C symbol prototypes + calls; native E2E links `ffi_host.c` |
| C-callable Dust exports | implemented (scalar) | `export fn` -> exact-name non-static C wrapper over `static dust_fn_*`; scalar/unit ABI only (`E3026`); `emit FILE --lib` omits C `main`; E2E `export.dust` + `export_host.c` -> 49/15 |
| Generics/shape sharing/comptime | designed | `docs/design/generics.md` (S10-T01); no implementation/measurement |
| Effects/capabilities/handlers | designed | `docs/design/effects.md` (S11-T01a); no implementation |
| Concurrency/actors | designed | `docs/design/concurrency.md` (S12-T01a); no implementation |
| Components/hot-patching | designed | no implementation |
| Packages/manifests | partial (parser/resolver implemented) | `dust.toml` subset parsed/validated (`E4101`/`E4102`), `manifest FILE` prints resolved local paths, `create NAME` validates its scaffold; 8 unit + 39 CLI checks; lockfiles/vendoring/registry and `run`/`test` manifest discovery not implemented |
| Formatter | implemented | `format [--write] FILE`; comment-preserving, token-text verbatim, idempotent; 5 unit + 8 CLI checks |
| LSP | unsupported | S15-T03 |
| Cross/embedded targets | partial | host x86_64 Linux plus concrete aarch64 freestanding ELF cross-build from CORE Dust (`scripts/check-cross-freestanding.sh`, SKIP if `aarch64-linux-gnu-gcc` absent); full registry/layout/budgets TODO |
| Fuzzing | implemented (smoke) | `make fuzz-smoke`: corpus + 40 srand mutations through lex/parse/check (101 checks); no coverage-guided fuzzing |
| Benchmarks/performance claims | unsupported | **NOT MEASURED** |
| Host CI workflow | partial | file added; hosted CI **NOT RUN** |
| Sanitizers | blocked on host | GCC cannot link ASan/UBSan runtime here |
| Dust-written compiler (B2) | partial (parser + extended checker + bounded DIR emitter) | `line_index.dust` + `source_scan.dust` + `token_scan.dust` + `lex_stored.dust` + `ast_stored.dust` + `parser_stored.dust` + `lexer_common.dust` build with B0 and pass fixtures (VERIFIED). `compiler/checker_stored.dust` now type-checks `u32`/`i64`/`u64`/`str`, `if`/`else`, `while`, comparison/logical operators, string literals, and scoped shadowing (B1 99); `compiler/dir_stored.dust` remains a bounded scalar DIR emitter whose dump is byte-identical to C `dir` for shared fixtures. Full control-flow/aggregate/bool/str DIR parity and non-`main` functions still TODO |
| Self-hosting stages/MH | unsupported | no stage1/2/3 |
| Freestanding boundary audit | implemented | `make check-freestanding` (host x86_64) and `make check-cross-freestanding` (aarch64) audit CORE undefined symbols restricted to `dust_rt_*`; runtime group 5/5 PASS (S09-T05 + std + cross) |
| Memory-safety proof | unsupported | no formal proof/full checker |
| MCU readiness | unsupported | no target build/hardware evidence |

## Claim discipline

`implemented` requires a passing command recorded in `TODO.md`/reports.
Research performance percentages remain hypotheses. No M4/MH/M9 claim exists.
