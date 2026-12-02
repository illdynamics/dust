# Dust Task Ledger

Canonical task source of truth. Statuses: `[ ] TODO`, `[~] IN_PROGRESS`,
`[!] BLOCKED`, `[x] DONE` (implemented, not yet verified), `[V] VERIFIED`
(acceptance command/procedure passed), `[-] DEFERRED`.

Rules: no `[V]` without recorded execution evidence; split tasks before they
become unverifiable; dependencies are real edges.

Milestone state (2026-12-02): **M0 VERIFIED**, **M1 VERIFIED**, **M2 PARTIAL**,
**M3 VERIFIED** (scalar/string/control/array/struct/enum/slice/buffer/FFI
subset), **M4 PARTIAL**, **M5 VERIFIED for the bootstrap subset** (affine `Buf`,
linear `Handle`, borrows/regions, drop order, profiles, aarch64 freestanding).
**S19 IN PROGRESS** (Dust utilities + real parser + bounded checker + bounded
DIR emitter; B1 95).
**MH/M9 NOT ACHIEVED**.
Active frontier: S19-T03c5c (Dust-written checker + DIR emitter). The bounded
scalar slice landed (`checker_stored.dust`, `dir_stored.dust`); full
scalar/control-flow parity remains.

## S00 — Operating contract and repository safety

### S00-T01 — Inspect worktree and baseline
- Depends on: none
- Files: read-only inspection; `docs/design/independence-reset.md`
- Acceptance: pwd, tracked/untracked inventory, Git revision and status recorded.
- Verify: `git status --short && git rev-parse HEAD`
- Status: [V] (2026-11-30; clean tree, HEAD 9fb7bbb, no tracked Rust paths)

### S00-T02 — Toolchain inventory and C11 probe
- Depends on: S00-T01
- Files: `AGENT_STATE.md`, reset report
- Acceptance: cc/GCC/Make/linker versions; a strict C11 compile+run probe passes.
- Verify: `cc -std=c11 -Wall -Wextra -Werror -pedantic probe.c && ./probe`
- Status: [V] (2026-11-30; `c11-probe:7`, Clang absent)

### S00-T03 — Supersede D-S02-1 and record zero-Rust reset
- Depends on: S00-T01, S00-T02
- Files: `DECISIONS.md`, `docs/design/independence-reset.md`
- Acceptance: D-0001 supersedes D-S02-1; stage path and prohibited deps stated.
- Verify: `grep -n 'D-S02-1\|D-0001' DECISIONS.md`
- Status: [V]

### S00-T04 — Create durable control files
- Depends on: S00-T03
- Files: `SPEC.md`, `ARCHITECTURE.md`, `DECISIONS.md`, `STATUS.md`,
  `AGENT_STATE.md`, `NEXT_SESSION.md`, `CHANGELOG.md`
- Acceptance: files exist, agree on C11→S19 path, no Cargo/.NET resume command.
- Verify: `make check-independence` plus consistency review.
- Status: [V] (2026-11-30)

### S00-T05 — Build full hierarchical task DAG including S19/MH
- Depends on: S00-T04
- Files: `TODO.md`
- Acceptance: S00–S19 represented; early tasks have deps/files/acceptance/verify;
  S19 and MH are explicit and not deferred to the end.
- Verify: `grep -c '^## S' TODO.md` and review this file.
- Status: [V] (S00–S19 present, S19/MH explicit)

### S00-T06 — Active dependency/independence scan
- Depends on: S02-T10
- Files: `scripts/check-independence.sh`, `tests/independence/*`
- Acceptance: rejects active Rust/Cargo/.NET paths and stale commands; excludes
  historical docs and build outputs explicitly.
- Verify: `make check-independence`
- Status: [V] (passes; scan includes tests/scripts/bootstrap and CI paths)

## S01 — Requirements, language identity, specification freeze

### S01-T01 — Goals, non-goals, profiles, source model
- Depends on: S00-T04
- Files: `SPEC.md`
- Acceptance: identity, `.dust` extension, UTF-8, half-open byte spans documented.
- Verify: `grep -n 'half-open\|UTF-8\|\.dust' SPEC.md`
- Status: [V]

### S01-T02 — Lexical rules freeze
- Depends on: S01-T01
- Files: `SPEC.md`
- Acceptance: identifiers, keywords, literals, comments, escapes, operators,
  invalid UTF-8 policy, longest match.
- Verify: S03 lexer tests pass.
- Status: [V]

### S01-T03 — Grammar and precedence freeze
- Depends on: S01-T02
- Files: `SPEC.md`
- Acceptance: EBNF covers initial vertical slice and precedence/associativity.
- Verify: parser precedence tests pass (S04-T06).
- Status: [V]

### S01-T04 — Initial type/error semantics freeze
- Depends on: S01-T03
- Files: `SPEC.md`
- Acceptance: scalar types, overflow policy, mutability, casts, main return,
  no hidden exceptions.
- Verify: scalar checker tests pass; aggregate/ownership clauses remain planned.
- Status: [V] (initial scalar contract; see S05/S06)

### S01-T05 — Feature status matrix and compatibility policy
- Depends on: S01-T04
- Files: `STATUS.md`, `SPEC.md`
- Acceptance: every major feature marked honestly; pre-1.0 changes require docs.
- Verify: STATUS matrix reviewed; no unimplemented claim marked implemented.
- Status: [V]

### S01-T06 — Research provenance and README claim correction
- Depends on: S00-T03
- Files: `README.md`, `docs/design/independence-reset.md`, `CHANGELOG.md`
- Acceptance: unmeasured claims qualified; deep research marked historical;
  task ledger and C11 quickstart point to real commands.
- Verify: `grep -n 'hypothes\|historical\|make CC' README.md`
- Status: [V]

## S02 — Project scaffold, build system, diagnostics foundation

### S02-T01 — C11 Makefile and source layout
- Depends on: S00-T03, S01-T01
- Files: `Makefile`, `bootstrap/c11/include/dust/*`, `bootstrap/c11/src/*`
- Acceptance: `make CC=cc bootstrap` builds `build/dustc-bootstrap` with strict
  C11 warnings; `CC` and `BUILD_DIR` override; no Rust/.NET path.
- Verify: `make CC=cc bootstrap`
- Status: [V] (`make CC=cc bootstrap`)

### S02-T02 — CLI --version and --help
- Depends on: S02-T01
- Files: `bootstrap/c11/src/main.c`, `bootstrap/c11/src/cli.c`
- Acceptance: exact version/help output; exit 0.
- Verify: `build/dustc-bootstrap --version; build/dustc-bootstrap --help`
- Status: [V] (help/version)

### S02-T03 — Source manager
- Depends on: S02-T01
- Files: `source.[ch]`, tests
- Acceptance: file IDs, checked read, UTF-8 validation, half-open spans, line
  starts for LF/CRLF/CR, cleanup.
- Verify: `make test TEST_FILTER=source`
- Status: [V] (6 source tests)

### S02-T04 — Structured diagnostics model
- Depends on: S02-T03
- Files: `diagnostic.[ch]`, tests
- Acceptance: severity, code, message, primary/secondary spans, notes, safe
  ownership.
- Verify: `make test TEST_FILTER=diagnostic`
- Status: [V] (structured diagnostics)

### S02-T05 — Diagnostic renderer
- Depends on: S02-T04
- Files: `diagnostic.[ch]`, tests
- Acceptance: deterministic path:line:col snippets, CRLF/EOF, tabs, out-of-range
  fallback, 1-based byte columns.
- Verify: `make test TEST_FILTER=diagnostic`
- Status: [V] (6 renderer tests)

### S02-T06 — C11 test harness and smoke test
- Depends on: S02-T02
- Files: `tests/unit/*`, `tests/cli/*`, `Makefile`
- Acceptance: `make test` executes real binaries, filters tests, reports pass/fail
  and nonzero on failure.
- Verify: `make CC=cc test`
- Status: [V] (`make CC=cc test`)

### S02-T07 — Lint/warning CI
- Depends on: S02-T01, S02-T06
- Files: `.github/workflows/ci.yml`, `Makefile`
- Acceptance: strict compile and tests run in C11-only host CI; no network or
  Rust prerequisite.
- Verify: local `make clean-check`-equivalent out-of-tree build; inspect workflow.
- Status: [V] (local strict/out-of-tree; CI file added, hosted run NOT RUN)

### S02-T08 — Source/diagnostic regression expansion
- Depends on: S02-T03, S02-T04, S02-T05
- Files: `tests/unit/test_source.c`, `tests/unit/test_diagnostic.c`
- Acceptance: file IDs, spans, UTF-8, CRLF, EOF, out-of-range, invalid input,
  deterministic output, cleanup paths.
- Verify: `make test TEST_FILTER=source`, then diagnostic filter.
- Status: [V] (source/diagnostic/CLI regression)

### S02-T09 — Honest unsupported-stage CLI
- Depends on: S02-T02, S02-T03
- Files: `cli.c`, `tests/cli/*`
- Acceptance: `check`/`build` and positional source invocation currently exit
  nonzero with stable codes; missing args/unknown flags fail; no output artifact.
- Verify: `tests/cli/run.sh build/dustc-bootstrap`
- Status: [V] original unsupported behavior passed, then graduated to real check/build after typed core

### S02-T10 — Independence check
- Depends on: S02-T01, S02-T09
- Files: `scripts/check-independence.sh`, `Makefile`
- Acceptance: active graph scan rejects Rust/Cargo/.NET dependencies/stale
  commands; reports prohibited vs historical exclusions; exits nonzero on failure.
- Verify: `make check-independence`
- Status: [V] (`make check-independence`)

### S02-T11 — Sanitizer build path
- Depends on: S02-T06
- Files: `Makefile`
- Acceptance: optional ASan/UBSan target builds and tests when GCC supports it;
  unsupported platforms documented, not silently claimed.
- Verify: `make CC=cc test-sanitize`
- Status: [!] BLOCKED: host GCC cannot link ASan/UBSan runtime (`libasan.so.8.0.0`, `libubsan.so.1.0.0` missing); target detects/SKIPs honestly

### S02-T12 — S02 verification record
- Depends on: S02-T01..S02-T11
- Files: `AGENT_STATE.md`, `STATUS.md`, `docs/design/s02-report.md`
- Acceptance: clean build, help/version, real tests, negative CLI, independence
  and CI all recorded. Does not complete M1.
- Verify: documented command transcript.
- Status: [V] (S02 report + full suite)

## S03 — Lexer and token model

### S03-T01 — Token kinds, spans, names
- Depends on: S02-T03, S01-T02
- Files: `token.h`, `lexer.c`, tests
- Acceptance: every specified punctuation/keyword/literal kind; stable text
  names for dumps; EOF span.
- Verify: `make test TEST_FILTER=lexer`
- Status: [V] (12 lexer tests + CLI token dump)

### S03-T02 — Identifiers, keywords, whitespace
- Depends on: S03-T01
- Files: `lexer.c`, `tests/lexer/*`
- Acceptance: ASCII identifier policy; exact keyword table; separators; keyword
  boundary cases; non-ASCII identifier diagnostic.
- Verify: `make test TEST_FILTER=lexer_ident`
- Status: [V] (12 lexer tests + CLI token dump)

### S03-T03 — Integer literals
- Depends on: S03-T01
- Files: `lexer.c`, tests
- Acceptance: decimal/hex/binary/octal, separators, malformed digits/prefix,
  spans; no silent skipping.
- Verify: `make test TEST_FILTER=lexer_number`
- Status: [V] (12 lexer tests + CLI token dump)

### S03-T04 — Floating literals
- Depends on: S03-T03
- Files: `lexer.c`, tests
- Acceptance: decimal point/exponent forms tokenize; malformed exponent errors.
- Verify: `make test TEST_FILTER=lexer_float`
- Status: [V] (12 lexer tests + CLI token dump)

### S03-T05 — String/char literals and escapes
- Depends on: S03-T01
- Files: `lexer.c`, tests
- Acceptance: all specified escapes; unterminated/raw newline/invalid escape
  diagnostics; Unicode escape bounds; byte spans.
- Verify: `make test TEST_FILTER=lexer_string`
- Status: [V] (12 lexer tests + CLI token dump)

### S03-T06 — Comments including nesting
- Depends on: S03-T01
- Files: `lexer.c`, tests
- Acceptance: line/block comments, nested block depth, unterminated diagnostic,
  CRLF behavior.
- Verify: `make test TEST_FILTER=lexer_comment`
- Status: [V] (12 lexer tests + CLI token dump)

### S03-T07 — Operators/punctuation longest match
- Depends on: S03-T01
- Files: `lexer.c`, tests
- Acceptance: all listed operators; tricky splits `&/&&`, `|/||`, `</<=/<<`,
  `>/>=/>>`, `:/::`, `./../..=/->/=>`.
- Verify: `make test TEST_FILTER=lexer_operator`
- Status: [V] (12 lexer tests + CLI token dump)

### S03-T08 — Lexer error recovery and invalid UTF-8
- Depends on: S03-T02..T07
- Files: `lexer.c`, tests
- Acceptance: errors carry spans, lexer advances predictably, invalid UTF-8 and
  NUL policy tested; no panic.
- Verify: `make test TEST_FILTER=lexer_error`
- Status: [V] (12 lexer tests + CLI token dump)

### S03-T09 — Token dump CLI
- Depends on: S03-T01, S02-T09
- Files: `cli.c`, tests
- Acceptance: `dustc-bootstrap lex FILE` deterministic dump; exit nonzero on
  lexical errors; no artifact.
- Verify: `tests/cli/run.sh` plus `build/dustc-bootstrap lex examples/hello.dust`
- Status: [V] (12 lexer tests + CLI token dump)

### S03-T10 — Lexer gate verification
- Depends on: S03-T01..T09
- Files: `TODO.md`, `AGENT_STATE.md`, `docs/design/s03-report.md`
- Acceptance: all positive/negative families pass; deterministic span tests.
- Verify: `make test TEST_FILTER=lexer`
- Status: [V] (12 lexer tests + CLI token dump)

## S04 — Parser, AST, grammar, recovery

### S04-T01 — AST ownership model and dump
- Depends on: S03-T01
- Files: `ast.h`, `ast.c`, tests
- Acceptance: file/module, items, types, blocks, statements, expressions; deep
  cleanup; stable dump.
- Verify: `make test TEST_FILTER=ast`
- Status: [V] (14 parser/recovery tests; M1 report)

### S04-T02 — Parser cursor, errors, recovery
- Depends on: S04-T01
- Files: `parser.[ch]`, tests
- Acceptance: advance/expect with span diagnostics; declaration/statement
  synchronization; no infinite loop/panic on malformed input.
- Verify: `make test TEST_FILTER=parser_recover`
- Status: [V] (14 parser/recovery tests; M1 report)

### S04-T03 — Items: module/fn/struct/enum/const
- Depends on: S04-T02
- Files: `parser.c`, tests
- Acceptance: valid declarations parse; duplicate/malformed accepted only with
  diagnostics; stable spans.
- Verify: `make test TEST_FILTER=parser_item`
- Status: [V] (14 parser/recovery tests; M1 report)

### S04-T04 — Types and parameters
- Depends on: S04-T03
- Files: `parser.c`, tests
- Acceptance: unit, named, array, reference types; params/returns; recovery.
- Verify: `make test TEST_FILTER=parser_type`
- Status: [V] (14 parser/recovery tests; M1 report)

### S04-T05 — Statements and blocks
- Depends on: S04-T03
- Files: `parser.c`, tests
- Acceptance: let/var/return/assignment/expr/semicolon; block nesting; missing
  semicolon/brace errors.
- Verify: `make test TEST_FILTER=parser_stmt`
- Status: [V] (14 parser/recovery tests; M1 report)

### S04-T06 — Precedence and associativity
- Depends on: S04-T05
- Files: `parser.c`, tests
- Acceptance: table matches SPEC; binary/logical/bitwise/shift/compare/add/mul;
  unary/postfix; assignment right-assoc; stable AST dump.
- Verify: `make test TEST_FILTER=parser_precedence`
- Status: [V] (14 parser/recovery tests; M1 report)

### S04-T07 — Primary/postfix/calls/grouping
- Depends on: S04-T06
- Files: `parser.c`, tests
- Acceptance: literals, names, parentheses, call args, field/index postfix, block
  expression policy.
- Verify: `make test TEST_FILTER=parser_expr`
- Status: [V] (14 parser/recovery tests; M1 report)

### S04-T08 — Recovery at item/statement boundaries
- Depends on: S04-T02, S04-T03, S04-T05
- Files: `parser.c`, tests
- Acceptance: one malformed declaration does not avalanche; respects EOF and
  braces; diagnostics remain ordered.
- Verify: `make test TEST_FILTER=parser_recover`
- Status: [V] (14 parser/recovery tests; M1 report)

### S04-T11 — Control flow parsing (if/else/while/loop/break/continue)
- Depends on: S04-T02, S04-T05
- Files: `parser.c`, `ast.c`, parser tests
- Acceptance: nested if/else-if, while, loop, break/continue, block statements;
  spans and recovery; unsupported match/for still diagnosed.
- Verify: `make test TEST_FILTER=test_parser`
- Status: [V] (16 parser tests)

### S04-T09 — Parse CLI and fixtures
- Depends on: S04-T01..T08, S02-T09
- Files: `cli.c`, `tests/parser/*`, `examples/*`
- Acceptance: `parse` prints AST only on success; malformed input exits nonzero;
  no artifact.
- Verify: `build/dustc-bootstrap parse examples/hello.dust`
- Status: [V] (14 parser/recovery tests; M1 report)

### S04-T10 — Parser gate + M1 recheck
- Depends on: S02-T12, S03-T10, S04-T01..T09
- Files: `TODO.md`, `AGENT_STATE.md`, `docs/design/m1-report.md`
- Acceptance: S02/S03/S04 gates all pass; M1 evidence real (not source load only).
- Verify: `make test && make check-independence`
- Status: [V] (14 parser/recovery tests; M1 report)

## S05 — Name resolution and type checker

Status: [~] IN PROGRESS. Type-system gate VERIFIED for the single-file
scalar/aggregate subset (S05-T09, 2026-12-01). Remaining: multi-file module
resolver/visibility, owned by S14; no other type-system deliverable outstanding.

### S05-T01 — Scopes, symbols, duplicate/unresolved names
- Depends on: S04-T10
- Files: `checker.c`, `tests/unit/test_checker.c`
- Acceptance: function/const/type symbols, one function scope, params/locals,
  duplicate and unresolved diagnostics.
- Verify: `make test TEST_FILTER=test_checker`
- Status: [V] (single-scope semantics; nested shadowing not yet applicable)

### S05-T02 — Function signatures and forward calls
- Depends on: S05-T01
- Acceptance: explicit params/return, duplicate params, forward calls, main rules.
- Verify: checker tests (`call_arity_and_forward_call`, `main_requirements`).
- Status: [V]

### S05-T03 — Scalar typing, literals, operators, calls
- Depends on: S05-T02
- Acceptance: all scalar widths, context literal ranges, arithmetic/logical/
  comparison/bitwise/shift checks, call arity/type.
- Verify: checker tests + native E2E types/bitwise suites.
- Status: [V] (string comparison explicitly rejected)

### S05-T04 — Mutability, assignment, compound ops, constants
- Depends on: S05-T03
- Acceptance: let immutability, assignment statement rules, compound integer
  ops, bounded const evaluation/overflow.
- Verify: checker tests; `consts` E2E.
- Status: [V]

### S05-T05 — Struct/enum declaration checks
- Depends on: S05-T01
- Acceptance: duplicate type/field/variant diagnostics; scalar payload resolution.
- Verify: `struct_enum_declarations` checker test.
- Status: [V] (declarations only; aggregates not usable/lowered)

### S05-T06 — Return-path checks
- Depends on: S05-T03, S04-T11
- Acceptance: non-unit functions require all paths to return; an if with else
  requires both branches; loop analysis stays conservative.
- Verify: `missing_return`, `if_both_branches_return`, control-flow tests.
- Status: [V] (initial structured control-flow analysis)

### S05-T06b — Lexical block scopes/shadowing
- Depends on: S04-T11
- Acceptance: inner shadowing; branch locals invisible outside; duplicate local
  in one scope rejected.
- Verify: `branch_scope_and_shadowing`, native `scope` E2E.
- Status: [V]

### S05-T07 — Explicit casts/conversions
- Depends on: S05-T03
- Acceptance: `as` with checked narrowing/sign rules and diagnostics.
- Files: `ast.h`, `parser.c`, `checker.c`, `hir.h`, `dir.h`, `dir.c`,
  `codegen.c`, `tests/unit/test_checker.c`, `tests/unit/test_dir.c`,
  `tests/e2e/casts.dust`, `tests/e2e/cast_overflow.dust`
- Verify: `make test` (27 checker, 23 DIR, 82 E2E checks).
- Status: [V] (2026-11-30). Syntax `expr as T`; integer-only; checked runtime
  range trap; compile-time E3017 for out-of-range constants; HIR cast; DIR
  cast instruction with exact trap masks; folded when in range; DIR backend
  emits `dust_cast_{ss,su,uu,us}`; native widening/narrowing/sign tests and
  overflow trap.

### S05-T10 — Fixed arrays, literals, indexing, bounds semantics
- Depends on: S05-T03, S04-T11
- Acceptance: one-level integer/bool arrays, length checking, by-value
  params/returns, whole/element assignment, integer indices, bounds trap.
- Verify: checker array tests + E2E arrays/array_bounds/negative index.
- Status: [V] (27 checker tests, 82 E2E checks)

### S05-T08 — Usable aggregate typing (construction/fields/enums/match)
- Depends on: S05-T05
- Acceptance: aggregate values, construction, field access, exhaustive matching.
- Verify: aggregate suite + codegen.
- Status: [V] (2026-12-01; scalar-field structs, unit/payload enums, exhaustive
  match, nominal identity, DIR/C11 lowering, E2E).

### S05-T08a — Nominal struct typing with scalar fields
- Depends on: S05-T05, S04-T11
- Files: `bootstrap/c11/src/{parser,checker,hir,ast}.c`,
  `bootstrap/c11/include/dust/{ast,hir}.h`
- Acceptance: nominal struct identity; `Name { f: v }` construction with
  any-order field initializers, exact coverage, unknown/duplicate rejection;
  `base.field` read and mutable `=` write; by-value params/returns.
- Verify: `make CC=cc test TEST_FILTER=test_checker` (struct tests).
- Status: [V] (2026-11-30)

### S05-T08b — Enum values, exhaustive match, payload typing
- Depends on: S05-T08a
- Acceptance: enum construction, tagged payloads, exhaustive `match`.
- Status: [V] unit-variant construction + exhaustive match and scalar payload
  construction/binding/lowering verified (S08-T04b2a..d).

### S05-T08b1 — Unit-variant enums and exhaustive match
- Depends on: S05-T08a
- Files: `bootstrap/c11/include/dust/{ast,hir,diagnostic}.h`,
  `bootstrap/c11/src/{ast,parser,checker,hir}.c`,
  `tests/unit/{test_parser,test_checker}.c`
- Acceptance: nominal enum type identity; `Enum::Variant` construction;
  `match expr { Enum::V => { ... } }`; unknown enum/variant rejection;
  duplicate-arm and non-exhaustive rejection with E3022/E3023 spans.
- Verify: `make CC=cc test TEST_FILTER=test_checker`; `test_parser`.
- Status: [V] (2026-11-30; 31 checker + 19 parser tests)

### S05-T08b2 — Enum payload typing
- Depends on: S05-T08b1
- Design: `docs/design/enum-payloads.md` (tagged-union layout, HIR/DIR plan).
- Acceptance: `Variant(T, ...)` payloads type-check; construction accepts
  payload values; patterns bind payloads; exhaustiveness still enforced.
- Status: [V] (2026-12-01; parser/checker/HIR/DIR/C11/native E2E for scalar
  payloads, including nested match; aggregate/non-scalar payloads unsupported).

### S05-T08b2a — Parser payload construction and pattern bindings
- Depends on: S05-T08b1
- Files: `bootstrap/c11/include/dust/ast.h`,
  `bootstrap/c11/src/{ast,parser}.c`, `tests/unit/test_parser.c`
- Acceptance: `Enum::Variant(expr, ...)` builds `DUST_EXPR_ENUM_CTOR` with
  payload values; patterns `Enum::Variant(a, b)` retain ordered binding names;
  malformed payload lists/bindings produce diagnostics; AST free/dump updated.
- Verify: `make CC=cc test TEST_FILTER=test_parser`.
- Status: [V] (2026-12-01; 22 parser tests incl. 3 payload tests)

### S05-T08b2b — Checker payload typing and binding scopes
- Depends on: S05-T08b2a
- Files: `bootstrap/c11/include/dust/hir.h`,
  `bootstrap/c11/src/{checker,hir,dir}.c`, `tests/unit/{test_checker,test_dir}.c`
- Acceptance: variant payload types are stored in HIR; constructor arity/type
  checked; pattern binding arity checked; payload names are scoped arm locals;
  duplicate bindings rejected; exhaustiveness unchanged; DIR payload lowering
  deferred to S08-T04b2 (now completed).
- Verify: `make CC=cc test TEST_FILTER=test_checker`; `test_dir`.
- Status: [V] (2026-12-01; 33 checker tests; DIR payload lowering completed in
  S08-T04b2b..d with 29 DIR tests)

### S05-T09 — S05 gate review
- Depends on: S05-T01..T08
- Acceptance: full S05 gate incl. casts/aggregates.
- Verify: `make CC=cc test` (9/9 suites); `make check-independence`; fresh
  ill-typed probes (E3005/E3006 spans, exit 1, no artifact).
- Status: [V] (2026-12-01). Type-system gate PASS for the single-file
  scalar/aggregate subset. Report: `docs/design/s05-gate-review.md`. Only
  outstanding S05 deliverable is the module resolver/visibility, deferred to
  S14; section stays IN PROGRESS on that one line but no active T-task remains.

## S06 — Ownership, affine/linear, regions, escape analysis
Status: [V] for the implemented bootstrap ownership subset (2026-12-02).
Affine `Buf` moves, borrow/alias checks (`&T`/`&mut T`), lexical region
no-escape, automatic drop order, and linear `Handle` exactly-once consumption
are implemented and tested. Raw pointer/`unsafe` and interprocedural region
parameters remain deferred; full formal proof is not claimed.
- S06-T01 model note [V]; T02 builtin move tracking [V]; T03a affine user
  `own` moves [V]; T03b drop order/automatic cleanup [V]; T04 borrow/alias
  [V]; T05 lexical regions/escape [V]; T06 branch/loop states [V]; T07
  negative/adversarial tests [V]; T08 diagnostics and verification gate [V].

### S06-T01 — Ownership/affine/linear/region model note
- Depends on: S05
- Files: `docs/design/ownership-model.md`; SPEC/ARCHITECTURE pointers
- Acceptance: Copy/move, affine/linear, borrow/alias, region/escape, drop-order,
  and unsafe-boundary rules written; no code change.
- Verify: document review against slice no-escape rule and S19 needs.
- Status: [V] (2026-12-01; `docs/design/ownership-model.md`)

### S06-T02 — Non-Copy `Buf` move semantics and use-after-move diagnostics
- Depends on: S06-T01, S05/S07
- Files: `hir.[ch]`, `checker.c`, `diagnostic.h`, `tests/unit/test_checker.c`
- Acceptance: `Buf` is non-Copy; `buf_push`/`buf_free` consume their `Buf`
  argument; the consumed local is unusable afterward and reads emit `E3027`;
  plain `=` to a `Buf` local reinitializes it; branch/loop joins are
  return/break/continue-aware so early-return and `continue` paths do not
  poison fall-through state; all existing E2E/B1 suites stay green.
- Verify: `make CC=cc test TEST_FILTER=test_checker` then `make CC=cc test`
- Status: [V] (2026-12-01; test_checker 40 tests incl. `move_semantics`;
  full 16/16 suites pass; `check-independence`/`check-offline` PASS)

### S06-T03a — Affine user move signatures (`own`) and move-out returns
- Depends on: S06-T02
- Files: `token.h/.c`, `lexer.c`, `parser.c`, `ast.[ch]`, `checker.c`,
  `tests/unit/test_checker.c`, `tests/e2e/own_buf.dust`
- Acceptance: `own Buf` user params/returns move; plain `Buf` params remain
  implicit read-only borrows; `own` on Copy types rejected; return of a
  non-Copy local marks it moved; `b = f(b)` value-in/out reinitializes.
- Verify: `make CC=cc test` (test_checker 42, E2E 170, B1 62)
- Status: [V] (2026-12-01)

### S06-T03b — Drop order and automatic cleanup for owning locals
- Depends on: S06-T03a
- Files: `hir.[ch]`, `checker.c`, `tests/e2e/drop_order.dust`
- Acceptance: initialized non-moved owned `Buf` locals are freed at scope exit
  in reverse declaration order, including early return/break/continue paths;
  no double-free after explicit `buf_free`; borrowed `Buf` params are not
  dropped; non-Copy values move on `let`/`=`/call/return instead of copying.
- Verify: `make CC=cc test` (E2E 174 incl. `drop_order`, B1 62)
- Status: [V] (2026-12-02)

### S06-T04 — Borrow (`&T`/`&mut T`) aliasing checks
- Depends on: S06-T03a
- Files: `ast.[ch]`, `parser.c`, `hir.[ch]`, `checker.c`, `diagnostic.h`,
  `tests/unit/test_checker.c`
- Acceptance: shared borrows coexist; exclusive borrows exclude others;
  mutation/move while borrowed rejected; borrows are released at block scope.
  Backend still rejects reference values before codegen.
- Verify: `make CC=cc test TEST_FILTER=test_checker` (`borrow_aliasing`)
- Status: [V] (2026-12-02)

### S06-T05 — Lexical region inference and escape analysis
- Depends on: S06-T03a, S06-T04
- Files: `checker.c`, `tests/unit/test_checker.c`
- Acceptance: non-owning views (`str`/slice/references) cannot escape the
  function that created them; references cannot outlive their lexical block;
  direct string literals remain returnable.
- Verify: `make CC=cc test TEST_FILTER=test_checker` (str/slice/reference)
- Status: [V] (2026-12-02)

### S06-T06 — Branch/loop ownership state and linear consumption merge
- Depends on: S06-T03a, S06-T03b, S06-T05
- Files: `hir.[ch]`, `checker.c`, `tests/unit/test_checker.c`
- Acceptance: affine moves in one branch poison the join (`E3027`); moves on
  every branch are valid; loop-body `b = buf_push(b, x)` reinitializes;
  loop-body `Handle` locals consumed each iteration are valid; linear
  consumption merges with AND so a path missing consumption emits `E3040`.
- Verify: `make CC=cc test TEST_FILTER=test_checker` (`ownership_branch_loop`)
- Status: [V] (2026-12-02)

### S06-T07 — Adversarial ownership negative tests
- Depends on: S06-T02..T06
- Files: `tests/unit/test_checker.c`, `tests/e2e/linear_missing.dust`,
  `tests/e2e/handle.dust`
- Acceptance: stable codes for use-after-move, move-out-of-borrow, borrow
  conflict, immutable-mutable borrow, reference escape, missing linear
  consumption, and `forget` on a non-linear value; failure produces no
  artifact.
- Verify: `make CC=cc test` (test_checker 47 incl `ownership_adversarial`,
  E2E 181 incl `handle` and `linear_missing`)
- Status: [V] (2026-12-02)

## S07 — HIR, DIR, verifier, pass architecture

Status: [V] for the current bootstrap subset (2026-11-30). Typed HIR, DIR
lowering, verifier, constant folding, unreachable-block removal, DCE/copy
propagation, and the verifier-after-each-pass pipeline are implemented and
tested.

### S07-T01 — Typed HIR
- Depends on: S05-T03
- Files: `hir.[ch]`, `checker.c`, `tests/unit/test_checker.c`
- Acceptance: typed scalar expressions/statements/functions; spans retained;
  deterministic dump.
- Verify: `make test TEST_FILTER=test_checker`; `dustc-bootstrap hir FILE`.
- Status: [V] (scalar/static-string subset)

### S07-T02 — DIR schema and lowering
- Depends on: S07-T01
- Acceptance: basic blocks/terminators, typed values, slots, calls, traps,
  source spans, deterministic dump; all checked core programs lower.
- Status: [V] (S07-T02a/b/c; see below).

#### S07-T02a — DIR data model, constructors, ownership, dump
- Depends on: S07-T01
- Files: `bootstrap/c11/include/dust/dir.h`, `bootstrap/c11/src/dir.c`
- Acceptance: typed values, slots, blocks, instructions (const/load/store/
  unary/binary/call/index/array), terminators (return/branch/jump/trap/
  unreachable), trap masks and spans; deterministic `dir` dump.
- Verify: `make test TEST_FILTER=test_dir` (10/10)
- Status: [V] (2026-11-30)

#### S07-T02b — HIR→DIR lowering for the current typed subset
- Depends on: S07-T02a
- Files: `bootstrap/c11/src/dir.c`
- Acceptance: every checker-accepted scalar/string/array/control-flow program
  lowers to DIR with explicit blocks, slots and checked-operation trap masks;
  unreachable tails still receive a terminator.
- Verify: `make test TEST_FILTER=test_dir`; `dustc-bootstrap dir FILE` (10/10)
- Status: [V] (2026-11-30)

#### S07-T02c — Gate DIR lowering/verification into build and CLI
- Depends on: S07-T02b, S07-T03a
- Files: `cli.c`, `driver.c`, `tests/cli/run.sh`
- Acceptance: `dustc-bootstrap dir FILE` dumps verified DIR; `build` fails
  closed if DIR lowering/verification fails; no artifact on failure.
- Verify: `make test` (9/9 suites, CLI 34); `make check-independence` PASS
- Status: [V] (2026-11-30)

### S07-T03 — DIR verifier
- Depends on: S07-T02a
- Acceptance: rejects malformed blocks/types/operands/terminators; tests craft
  invalid DIR directly.
- Status: [V] (S07-T03a/b).

#### S07-T03a — Structural/type/trap/terminator verifier
- Depends on: S07-T02a
- Files: `bootstrap/c11/src/dir.c`, `tests/unit/test_dir.c`
- Acceptance: reject missing/duplicate terminators, invalid block/value/slot/
  function ids, cross-block temporary use, operand and result type mismatches,
  bad call arity/types, invalid bounds/index metadata, illegal trap masks,
  malformed returns/branches, and duplicate definitions. Craft invalid DIR
  directly in tests.
- Verify: `make test TEST_FILTER=test_dir` (10/10)
- Status: [V] (2026-11-30)

#### S07-T03b — Verifier negative/adversarial coverage gate
- Depends on: S07-T03a
- Files: `tests/unit/test_dir.c`
- Acceptance: valid lowering passes; at least one crafted-malformed case per
  checked invariant fails with `E5002`; no crash/abort on malformed input.
- Verify: `make test TEST_FILTER=test_dir` (10/10 crafted-invalid cases pass)
- Status: [V] (2026-11-30)

### S07-T04 — Minimal passes and invariant checks
- Depends on: S07-T03 [V]
- Acceptance: constant folding, unreachable block removal, DCE/copy propagation
  with verifier after each pass.
- Status: [V] (2026-11-30; T04a-d).

#### S07-T04a — Constant folding with defined integer semantics
- Depends on: S07-T03
- Acceptance: integer/bool unary/binary folding follows Dust checked semantics;
  no fold of trapping or non-representable operations; spans retained.
- Verify: `make test TEST_FILTER=test_dir`
- Status: [V] (23/23 DIR tests; checked semantics incl. signed/unsigned
  overflow, div/rem zero, shift range, arithmetic right shift).

#### S07-T04b — Unreachable block removal
- Depends on: S07-T04a
- Acceptance: blocks unreachable from `b0` removed only after remapping all
  targets; DIR remains verifier-clean with deterministic block ids.
- Verify: `make test TEST_FILTER=test_dir`
- Status: [V] (targets and value ids remapped; deterministic block ids).

#### S07-T04c — DCE and copy propagation
- Depends on: S07-T04b
- Acceptance: dead pure temporaries/stores removed only under documented safe
  rules; no removal across trapping/effectful operations; verifier after pass.
- Verify: `make test TEST_FILTER=test_dir`
- Status: [V] (pure dead temps removed; trapping/effectful ops and stores kept;
  redundant self-stores removed; verifier-clean).

#### S07-T04d — Pass pipeline with verifier after each pass
- Depends on: S07-T04c
- Acceptance: pipeline runs folding/removal/DCE in fixed order, invokes
  `dust_dir_verify_program` after each pass, and aborts on verifier failure;
  focused positive/negative tests.
- Verify: `make test`; `make check-independence`
- Status: [V] (fixed fold -> unreachable -> DCE pipeline; verifier before and
  after each pass; aborts with `E5002`; deterministic/idempotent test).

### S07-T05 — S07 gate
- Depends on: S07-T02 [V], S07-T03 [V], S07-T04 [V]
- Status: [V] for the current bootstrap subset (2026-11-30). Gate re-run:
  `make test` 9/9 suites; out-of-tree 9/9; `make check-independence` PASS.

## S08 — C11 backend and native executable

Status: [~] IN PROGRESS. Scalar/static-string/array/control-flow slice verified
(M3); active backend consumes verified DIR. Structs/enums/language expansion
remain.

### S08-T01 — Deterministic C11 emitter
- Depends on: S07-T01
- Files: `codegen.c`, E2E fixtures
- Acceptance: scalar types/functions/calls/operators/strings; deterministic C.
- Verify: `tests/e2e/run.sh`; deterministic C comparison.
- Status: [V] (scalar subset)

### S08-T02 — Checked arithmetic/traps
- Depends on: S08-T01
- Acceptance: signed/unsigned add/sub/mul/div/rem/neg/shift checks; runtime trap
  tests.
- Verify: E2E overflow/divzero/types/bitwise.
- Status: [V]

### S08-T03 — Native driver without shell construction
- Depends on: S08-T01
- Files: `driver.c`, `host.c`
- Acceptance: direct fork/execvp, CC selection, atomic output, retained C, no
  executable on compiler failure.
- Verify: CLI/E2E suites.
- Status: [V]

### S08-T07 — Fixed array lowering and bounds checks
- Depends on: S05-T10, S08-T01
- Acceptance: wrapper C array types, literals, by-value params/returns,
  mutation, generated index-pointer bounds traps.
- Verify: E2E arrays/bounds suites.
- Status: [V]

### S08-T08 — DIR-consuming C11 emitter (active backend)
- Depends on: S07-T04d [V]
- Files: `codegen.c`, `include/dust/codegen.h`, `driver.c`, `tests/unit/test_dir.c`
- Acceptance: `build` emits C11 from verified, optimized DIR (not HIR); slots,
  values, blocks, branches/jumps, checked helpers, traps, arrays, calls and
  builtins preserved; deterministic C.
- Verify: `make test TEST_FILTER=test_dir` (23/23); E2E determinism 82/82.
- Status: [V] (2026-11-30). Legacy HIR emitter retained as reference, unused by
  the active `build` path.

### S08-T09 — Checked integer cast lowering
- Depends on: S05-T07 [V], S08-T08 [V]
- Files: `codegen.c`, `dir.c`, `tests/e2e/casts.dust`
- Acceptance: signed/unsigned widening/narrowing casts preserve values or trap;
  constants fold; DIR trap masks exact; deterministic C.
- Verify: `make test` (E2E casts/cast_overflow).
- Status: [V] (2026-11-30).

### S08-T04 — Structs/enums lowering
- Depends on: S05-T08, S08-T01
- Status: [V] structs (T04a), unit-variant enums (T04b1), and scalar-payload
  enums (T04b2a..d) verified end to end.

### S08-T04a — Struct DIR/backend lowering
- Depends on: S05-T08a, S08-T01
- Files: `bootstrap/c11/src/{dir,codegen}.c`,
  `bootstrap/c11/include/dust/dir.h`, `tests/unit/test_dir.c`,
  `tests/e2e/structs.dust`
- Acceptance: DIR struct table, `struct`/`field.load`/`field.store`
  instructions, verifier checks, pass preservation, C11 struct emission.
- Verify: `make CC=cc test TEST_FILTER=test_dir`; `make CC=cc test`.
- Status: [V] (2026-11-30)

### S08-T04b — Enum/match lowering
- Depends on: S05-T08b, S08-T04a
- Status: [V] unit variants (T04b1) and scalar payloads (T04b2a-d) verified.

### S08-T04b1 — Unit enum/match DIR + C11 lowering
- Depends on: S05-T08b1, S08-T04a
- Files: `bootstrap/c11/src/{hir,dir,codegen}.c`,
  `tests/unit/test_dir.c`, `tests/e2e/enums.dust`
- Acceptance: enum construction lowers to a 32-bit tag; match lowers to a
  compare/branch chain with a hidden tag slot; DIR verifies and passes run;
  native enum/match program prints expected output.
- Verify: `make CC=cc test TEST_FILTER=test_dir`; `make CC=cc test`.
- Status: [V] (2026-11-30; 26 DIR tests, 90 E2E checks)

### S08-T04b2 — Enum payload lowering/layout
- Depends on: S05-T08b2, S08-T04b1
- Acceptance: tagged union layout, payload construction/load, pattern binding,
  DIR verifier support, C11 emission.
- Status: [V] (2026-12-01; T04b2a/b/c/d verified; native unit/one/two-field and
  `str` payload E2E including nested match).

### S08-T04b2a — HIR enum-variant payload metadata
- Depends on: S05-T08b2b
- Files: `bootstrap/c11/include/dust/hir.h`, `bootstrap/c11/src/{hir,checker}.c`
- Acceptance: `DustHirEnumVariant` stores ordered payload `DustSemType`s;
  `DUST_HIR_ENUM_CTOR` stores typed payload values; match arms store binding
  slots; deep free/dump updated.
- Verify: `make CC=cc test TEST_FILTER=test_checker`.
- Status: [V] (2026-12-01; asserted by `enum_payload_types`)

### S08-T04b2b — DIR enum payload IR, verifier, and passes
- Depends on: S08-T04b2a
- Files: `bootstrap/c11/include/dust/dir.h`, `bootstrap/c11/src/dir.c`,
  `tests/unit/test_dir.c`
- Acceptance: explicit enum make/tag/payload instructions; verifier checks enum
  id, variant, field arity/types; pass use/removal/remap support; DIR dump.
- Verify: `make CC=cc test TEST_FILTER=test_dir`.
- Status: [V] (2026-12-01; 29 DIR tests; payload lowering verifies, passes
  run, and feeds the tagged-union C11 emitter from S08-T04b2c).

### S08-T04b2c — C11 tagged-union typedef and emission
- Depends on: S08-T04b2b
- Files: `bootstrap/c11/src/codegen.c`, `tests/unit/test_dir.c`
- Acceptance: `dust_enum_<id>` typedefs, construction/load emission, layout
  assertions; nested match works.
- Verify: `make CC=cc test TEST_FILTER=test_dir`.
- Status: [V] (2026-12-01; tagged-union typedefs + `offsetof` assertions;
  designated-initializer construction and payload access emitted).

### S08-T04b2d — Payload E2E and fail-closed removal
- Depends on: S08-T04b2c
- Files: `tests/e2e/enum_payloads.dust`, `tests/e2e/run.sh`,
  `tests/cli/fixtures/enum_payload_arity.dust`, `tests/cli/run.sh`
- Acceptance: native unit/one/two-payload programs and nested match; remove
  E5003 guards only when E2E passes; negative tests.
- Verify: `make CC=cc test`.
- Status: [V] (2026-12-01; 94 E2E checks, 37 CLI checks; arity error E3011 and
  no artifact on invalid payload build).

### S08-T05 — Control-flow lowering (if/else/while/loop)
- Depends on: S04-T11, S08-T01
- Acceptance: structured C control flow, break/continue, scoped locals, tests.
- Verify: E2E control/loop_control/scope suites.
- Status: [V] (lowered to blocks/branches/jumps in DIR, then emitted as C
  labels/gotos by the DIR backend)

### S08-T06 — M3 gate report
- Depends on: S08-T01..T03
- Files: `docs/design/m3-report.md`
- Status: [V] for scalar/static-string subset (2026-11-30)

## S09 — Runtime, core library, C FFI, profiles
Status: [~] host/core/alloc/std profiles verified; FFI (audited scalar) and
host I/O verified; `std` profile added 2026-12-01 and wired into `make test`.

- S09-T00 host runtime print/trap and checked helpers: [V] (generated C seed)
- S09-T01 core runtime profile split + freestanding-friendly symbol audit
  - Depends on: S08
  - Files: `codegen.[ch]`, `cli.c`, `scripts/check-core-profile.sh`, `Makefile`,
    `tests/cli/run.sh`
  - Acceptance: `core` profile emits only <stdbool.h>/<stddef.h>/<stdint.h> and
    extern trap/print hooks; no libc heap/OS symbols; freestanding object
    compile passes; host (`emit`/`build`) behavior unchanged.
  - Verify: `make CC=cc test` + `make check-runtime-profile`
  - Status: [V] (2026-12-01; 10/10 suites; check-runtime-profile PASS)
- S09-T02 alloc profile: [V] (2026-12-01) — explicit optional allocator
  (`dust_rt_alloc/realloc/free`), deterministic `dust_rt_grow_cap`, no hidden
  allocator; `emit --profile alloc`; `scripts/check-alloc-profile.sh` audits
  symbols + `-ffreestanding` compile + native link/run against
  `tests/runtime/alloc_hooks.c`. Evidence: 11/11 suites, CLI 49 checks. Design:
  `docs/design/runtime-profiles.md`.
- S09-T03 std host I/O: [V] (2026-12-01) — host file read/write + argv are
  implemented behind explicit `FsCap`/`ArgsCap` tokens (builtins `cap_fs`,
  `cap_args`, `fs_write`, `fs_read_print`, `args_count`, `args_str`). No
  ambient file/argv builtin exists. Design: `docs/design/host-io.md`.
  Limitation: token/API boundary, not an OS sandbox; paths are NUL-terminated
  copies. (Landed with S19-T02b6.)
- S09-T04 C FFI inventory: [V] (2026-12-01) — `extern fn name(params) -> T;`
  parses; checker enforces a closed ABI inventory by name + exact signature
  (`E3025`); DIR/C11 emit bare `extern` prototypes and calls; native E2E links
  `tests/e2e/ffi.dust` against `tests/e2e/ffi_host.c`. Design:
  `docs/design/ffi.md`.
- Follow-up S09-T04b C-callable export: [V] (2026-12-01) — `export fn` emits
  an exact-name non-static C wrapper around the `static dust_fn_*` body;
  audited scalar-only ABI (`E3026`), reserved `main`/`dust_` names rejected;
  `emit FILE --lib` omits the C `main`; E2E links `export_host.c` -> 49/15.
- S09-T05 freestanding boundary tests: [V] (2026-12-01) — new
  `tests/freestanding/core_hooks.c` + `scripts/check-freestanding.sh` compile a
  CORE unit with `-ffreestanding`, audit the object's undefined symbols (only
  `dust_rt_*` allowed), link against the minimal hook stub, and run it. Wired
  into `make test TEST_FILTER=runtime` and `make check-freestanding`; existing
  core/alloc audits remain. Evidence: runtime 3/3 suites PASS.
- S09-T06 linked-symbol audit for alloc/std: [~] alloc covered by S09-T02
  `check-alloc-profile`; `std` profile added 2026-12-01 with
  `scripts/check-std-profile.sh` (libc stdio marker + link/run evidence).
  Full linked-symbol matrix still TODO.
- Depends on: S08. Status: [~]

## S10 — Generics, shape sharing, layouts, comptime
- S10-T01 generic syntax/semantics: [V] (2026-12-01) — design contract in
  `docs/design/generics.md` (explicit instantiation, mangling, shape-sharing
  criterion). T02 baseline monomorphization; T03 shape equivalence proof/tests;
  T04 layout controls; T05 bounded comptime; T06 measured sharing report.
- Depends on: S05/S07/S08. Status: [~] (T01 done)

## S11 — Effects, capabilities, typestate
- S11-T01a effect/capability design note: [V] (2026-12-01) —
  `docs/design/effects.md`; fixes rows, witnesses, non-forgeability, static
  handler lowering, profile/FFI interaction and dependency order.
- S11-T01b1 provisional `effect Name;` syntax/AST slice: [V] (2026-12-01) —
  new `DUST_ITEM_EFFECT` AST node (`effect_decl.name`); parser accepts
  `effect IDENT ;` at top level, includes `effect` in declaration-start recovery,
  and rejects malformed forms: missing semicolon (`E2001`), missing name
  (`E2001`), `pub effect` (`E2004`). AST dump emits `effect NAME pub=no`.
  Checker/HIR/codegen ignore the node (no runtime semantics, no ambient effect
  claim); format is idempotent for effect declarations. Parser 29->33 tests,
  CLI 120->130.
- S11-T01b2 function effect rows, S11-T02 effect checking, T03 capability
  non-forgeability, T04 handler lowering, T05 mock/target tests remain TODO.
- Depends on: S07/S09. Status: [~] (T01a + T01b1 done; no effect semantics)

## S12 — Concurrency, actors, cross-thread ownership
- S12-T01a concurrency design note: [V] (2026-12-01) —
  `docs/design/concurrency.md`; fixes sendability, actor/task ownership,
  runtime shapes, atomics fallback and planned negatives.
- S12-T01b model implementation; T02 sendability; T03 actors; T04 shared
  fallback/atomics; T05 race/ownership negative tests remain TODO.
- Depends on: S06/S11. Status: [~] (design only; implementation TODO)

## S13 — Components, Micro-AOT, typed hot-patching
- S13-T01 component ABI/format; T02 content hashing/signature distinction;
  T03 loader hostile-input tests; T04 quiescence/capability-safe patching;
  T05 disabled-by-default isolation policy.
- Depends on: S08/S11/S12. Status: [ ]

## S14 — CLI, manifests, packages, dependencies
- S14-T01 manifest format: [V] (2026-12-01) — `dust.toml` schema documented
  (`docs/design/manifest.md`).
- S14-T02 manifest parser + local resolver: [V] (2026-12-01) — new
  `manifest.[ch]` parses a dependency-free TOML subset (`[package]`
  name/version/edition/profile, `[targets]` main/tests), validates names,
  profiles and project-relative paths, supports comments/CRLF/BOM, ignores
  reserved unknown keys, and rejects NUL/invalid UTF-8/duplicates/unsafe paths.
  `dustc-bootstrap manifest FILE` prints parsed fields plus resolved
  `main_resolved`/`test_resolved[]` paths without shell expansion or network
  access. `create` now parses its generated manifest before succeeding.
  Evidence: `test_manifest` 8 tests; CLI 78->117 (39 checks); `E4101`/`E4102`.
- S14-T04 create/run/test: [V] (2026-12-01) — `create NAME` scaffolds a
  non-overwriting buildable project; `run FILE [ARGS...]` builds, forwards args,
  and returns the child status; `test [DIR]` builds/runs every `*.dust` program.
- S14-T03 vendor/offline dependency policy: [V] (2026-12-01) —
  `docs/design/dependency-policy.md` codifies offline-by-default, vendored or
  local-path-only deps, no registry/lockfile client, argv-only process
  invocation, and no foreign package managers. Enforced by
  `scripts/check-offline.sh` (scans the active graph; `--scan-file` self-test),
  wired as `make check-offline` and required by `make check-independence`.
- S14-T05 negative package tests: [V] (2026-12-01) — CLI exercises 9 malformed
  manifests (bad name, missing version, bad profile, absolute path, `..`,
  duplicate key, bad escape, bad array, no section) plus missing-file `E4102`
  and no-argument usage; offline guard has clean/`curl`/`npm` self-tests.
  Evidence: CLI 117->120.
- Depends on: S08. Status: [~] (T01/T02/T03/T04/T05 done; no registry/lockfile)

## S15 — Formatter, LSP, developer tools
- S15-T01 formatter: [V] (2026-12-01) — `format [--write] FILE`, comment/span
  preserving, token-text verbatim, idempotent (5 unit + 8 CLI checks).
  S15-T02 idempotence/stable fixtures: [V] for the current token set;
  T03 LSP diagnostics; T04 AST/DIR inspection; T05 editor docs remain TODO.
- Depends on: S04/S05. Status: [~] (T01/T02 done)

## S16 — Targets, cross-compilation, embedded
- S16-T01 target triple/layout registry; T02 cross CC/linker adapters; T03
  freestanding startup; T04 concrete board profile/budget; T05 map/section tests.
- Depends on: S08/S09. Status: [~]
- S16-T02/T03 partial: [V] (2026-12-01) concrete aarch64 freestanding ELF
  cross-build from CORE Dust (`scripts/check-cross-freestanding.sh`,
  `tests/freestanding/core_hooks_a64.c`); full registry/layout/budgets TODO.

## S17 — Testing, fuzzing, safety, performance
- S17-T01 layered suite policy: [V] (2026-12-01) — `docs/design/testing.md`;
  `make fuzz-smoke` runs corpus + srand mutations through lex/parse/check
  (101 checks, wired into `make test`). S17-T02 coverage-guided fuzzers:
  [~] smoke harness only. T03 sanitizers/CI matrix; T04 C/Rust/Zig
  benchmark protocol; T05 measured report; T06 embedded budgets TODO.
- Depends on: S04/S08/S09. Status: [~] (T01 done, T02 smoke)

## S18 — Documentation, CI, packaging, release
- S18-T01 user guide/internals; T02 reproducible CI; T03 install package;
  T04 support matrix/known limitations; T05 release gate requiring MH.
- Depends on: MH for release candidate. Status: [ ]

## S19 — Mandatory self-hosting and compiler sovereignty

Status: [~] B1 verified and B2 started: three real Dust-written source
primitives (`line_index`, `source_scan`, `token_scan`) build under B0 and pass
shared fixtures. B3/MH not started. See `docs/design/bootstrap-subset.md` and
`docs/design/s19-migration-ledger.md`.

### S19-T01 — Bootstrap subset specification (started after M3)
- Depends on: S08-T06 (M3)
- Files: `docs/design/bootstrap-subset.md`, `docs/design/s19-migration-ledger.md`
- Acceptance: exact currently supported/gap list and dependency order.
- Verify: document review against checker/codegen/E2E tests.
- Status: [V] (2026-11-30; identifies hard blockers)

### S19-T02 — First `.dust` library and executable fixture
- Depends on: S19-T01
- Files: `library/core/math.dust`, `tests/bootstrap/seed_math.dust`,
  `tests/bootstrap/run.sh`
- Acceptance: real Dust library checks; real Dust program builds/runs with B0.
- Verify: `make test TEST_FILTER=bootstrap`
- Status: [V] (2026-12-01) — library check plus `seed_math` and Dust-written
  compiler utilities build/run under B0.

### S19-T02b — Implement S19 prerequisite language features
- Depends on: S19-T02
- Acceptance order: usable structs/enums/match, slices/nested arrays,
  Result-style errors, byte buffers/allocation, host file/argv/process
  capability boundary, modules/imports, casts/layout, DIR/verifier.
- Status: [~] control flow, fixed arrays, DIR/verifier, checked integer casts,
  nominal scalar-field structs, unit-variant enums/exhaustive match,
  scalar-payload enums, slices, Result/Option, and byte buffers/allocation
  verified (2026-12-01). Next slice: host file/argv/process I/O, modules/imports.
  Granular children below.

### S19-T02b1 — Slice design note + AST/parser
- Depends on: S19-T02b
- Files: `docs/design/slices.md`, `ast.h`, `parser.c`, `tests/unit/test_parser.c`
- Acceptance: `[T]` type; `base[lo..hi]` / open ranges into `DUST_EXPR_SLICE`;
  deterministic dump; malformed ranges produce span diagnostics.
- Verify: `make CC=cc test TEST_FILTER=test_parser`
- Status: [V] (2026-12-01; 24 parser tests incl. slice_ast/slice_malformed)

### S19-T02b2 — Slice checker + conservative no-escape rule
- Depends on: S19-T02b1
- Files: `hir.[ch]`, `checker.c`, `tests/unit/test_checker.c`
- Acceptance: `[T]` resolves to `DUST_STYPE_SLICE`; slice bounds integer;
  slice element/backing agreement; slice values cannot escape the function.
- Verify: `make CC=cc test TEST_FILTER=test_checker`
- Status: [V] (2026-12-01; 35 checker tests incl. slice_types/slice_errors)

### S19-T02b3 — Slice DIR + C11 lowering and bounds checks
- Depends on: S19-T02b2
- Files: `dir.[ch]`, `codegen.c`, `tests/unit/test_dir.c`, `tests/e2e/slices.dust`
- Acceptance: `DUST_DIR_INST_SLICE`; ptr+len C struct; bounds-checked index and
  sub-slicing; verifier checks; native E2E prints expected output; traps.
- Verify: `make CC=cc test TEST_FILTER=test_dir` + `tests/e2e/run.sh`
- Status: [V] (2026-12-01; 32 DIR tests; E2E slices + 2 trap cases)

### S19-T02b4 — Result/Option explicit error enums
- Depends on: S19-T02b3
- Acceptance: Option/Result-style enums, `?`/match rules, E2E success+error.
- Verify: `make CC=cc test`
- Status: [V] (2026-12-01; `?` operator over monomorphic result enums;
  checker 37, parser 25, E2E 113; `docs/design/result-option.md`)

### S19-T02b5 — Byte buffer + `alloc` profile
- Depends on: S19-T02b3, S09-T01, S09-T02
- Files: `hir.h`, `checker.c`, `dir.c`, `codegen.c`, `docs/design/buffers.md`,
  `tests/e2e/buffers.dust`, `tests/e2e/buffer_bounds.dust`, `tests/unit/test_checker.c`
- Acceptance: growable byte buffer with deterministic doubling growth + explicit
  cleanup, builtin on the explicit `alloc` allocator interface; native E2E; no
  silent std-only dependency; `core` rejected with a clear diagnostic.
- Verify: `make CC=cc test` + `make check-alloc-profile`
- Status: [V] (2026-12-01) — `Buf` builtin type + `buf_new/push/len/get/as_str/free`;
  checker 39, E2E 121; alloc audit links+runs a buffer program against supplied
  hooks; `core`+Buf → `E9003` exit 1.

### S19-T02b6 — Capability-scoped host I/O + argv
- Depends on: S09-T04 [V], S19-T02b5 [V]
- Files: `hir.h` (CAP_FS/CAP_ARGS + builtins), `checker.c` (builtin signatures),
  `dir.c` (verifier cases), `codegen.c` (host runtime + argv main),
  `cli.c` (profile guard), `docs/design/host-io.md`, `tests/e2e/host_io.dust`,
  `tests/e2e/argv.dust`, `tests/cli/fixtures/fs_without_cap.dust`
- Acceptance: file read/write and argv behind explicit capability tokens; no
  ambient file/argv builtin; `core`/`alloc` reject with `E9003`; negative
  untyped-capability call fails.
- Verify: `make CC=cc test`
- Status: [V] (2026-12-01) — CLI 63→68, E2E 130; `fs_write`/`fs_read_print`
  round trip, argc/argv borrowing, E3006 missing-cap, E9003 profile rejection.

### S19-T02b7 — Modules/imports + visibility
- Depends on: S19-T02b1..b6 [V]
- Design: [V] (2026-12-01) — `docs/design/modules.md`; D-0025. Explicit
  `import NAME;`, qualified `mod.item`, `module$item` internal keys (source
  cannot forge `$`), `pub`-only export table, DFS cycle detection, `$`->`__`
  C mangling, one merged HIR/DIR (no separate compilation yet).
- Status: [V] (2026-12-01) — cross-module **functions** implemented end-to-end;
  cross-module structs/enums/consts and non-scalar export ABI remain deferred.
- S19-T02b7a loader + module identity: [V] (2026-12-01) — `module.[ch]`; DFS
  cycle (E3032), duplicate name (E3033), mismatch (E3034), missing (E3031).
- S19-T02b7b AST `import` item + parser: [V] (2026-12-01) — `DustFile.imports`,
  parser consumes `module NAME;` + `import NAME;`.
- S19-T02b7c checker namespaces/visibility: [V] (2026-12-01) — per-module
  `module$item` symbols, plain builtins, qualified `mod.fn` calls, `E3030`
  private rejection, `E3018` exported `main`; no unqualified leakage.
- S19-T02b7d HIR/DIR merge + codegen mangling: [V] (2026-12-01) — one HIR/DIR;
  `$`->`__`; DIR verifier rejects duplicate/mangled collisions; root `main`
  and C exports stay exact-name.
- S19-T02b7e CLI multi-file check/build/run/emit + E2E: [V] (2026-12-01) —
  `check/build/run/emit/hir/dir` load imports automatically; E2E `modules_add`
  (5) and `modules_nested` (7) run natively.
- S19-T02b7f negative suite: [V] (2026-12-01) — E3030/E3032/E3031/E3033/E3018
  fail with no artifact; `tests/unit/test_module.c` 10 tests; E2E 139->162.
- Evidence: `make CC=cc test` 14/14 suites; `make check-independence` PASS.

### S19-T03 — Dust-written compiler subsystems
- Depends on: S19-T02b and corresponding B0 subsystems
- Status: [~] IN_PROGRESS (2026-12-01) — host read boundary + first Dust
  source-manager utility implemented and verified; lexer/parser/checker/backend
  still to port.
- S19-T03a audited read-to-buffer host boundary: [V] (2026-12-01) —
  `fs_read(FsCap, str) -> Buf` (1 MiB cap, `(size_t)-1` error sentinel) plus
  `buf_is_err(Buf) -> bool`; host profile only; `E9003` under core/alloc.
  E2E `tests/e2e/fs_read.dust` (present file + missing file); CLI core-profile
  negative. Evidence: CLI 76->78, E2E 162->166.
- S19-T03b first Dust-written compiler utility: [V] (2026-12-01) —
  `compiler/line_index.dust`, a streaming line-index builder built by B0 and
  run against LF and mixed CRLF/lone-CR fixtures; matches the C source
  manager's line semantics. Evidence: B1 5->11 checks.
- S19-T03c1 source-manager line semantics in Dust: [V] (2026-12-01) —
  LF/CRLF/lone-CR termination, trailing partial line, argv-selected path.
- S19-T03c2 Dust-written UTF-8/NUL source scanner: [V] (2026-12-01) —
  `compiler/source_scan.dust` streams a file through `fs_read`, reproduces the C
  source manager's NUL rejection and strict UTF-8 rules (overlongs, surrogates,
  >U+10FFFF, bad continuation, truncated), counts CRLF/lone-CR line starts with
  the C convention (including the skipped CRLF LF as a codepoint), and emits
  deterministic ASCII class counts. Built by B0; tested against valid edge
  sequences and 7 invalid fixtures. Evidence: B1 11->23 checks; C
  `test_source` gained `valid_utf8_edges` and more invalid cases (7 tests).
- S19-T03c3 Dust-written streaming token classifier: [V] (2026-12-01) —
  `compiler/token_scan.dust` prints `INDEX:START..END KIND` without the text
  column and streams through `fs_read`. It covers identifiers/keywords
  (including `_` as `UNDERSCORE`), decimal/prefixed integers, floats, strings,
  chars, nested block comments, line comments, and longest-match operators. Its
  stream is byte-for-byte identical to `dustc-bootstrap lex` with text removed
  on 9 shared programs plus the dedicated comment/literal/operator fixture.
  Negatives cover NUL, invalid UTF-8, non-ASCII outside literals/comments,
  unterminated strings/chars/comments. Evidence: B1 23->40 checks. It is not a
  full lexer: no token vector, no decoded literal payloads, no diagnostics.
- S19-T03c4a token-storage design without generics: [V] (2026-12-01) —
  `docs/design/dust-token-container.md`; 16-byte little-endian records in a
  single `Buf` byte arena, spans into the source buffer, explicit lifetime and
  cleanup, no generics/ownership claim.
- S19-T03c4b stored lexer implementation: [V] (2026-12-01) —
  `compiler/lex_stored.dust` pushes one 16-byte little-endian record per token
  (`kind` u8 + 3 reserved bytes + `start`/`end`/`aux` u32 LE) into a single
  `Buf` byte arena via `push_record`, then decodes it with `read_u8`/`read_u32`
  for the dump. Kind ids match `DUST_TOK_*` (0..88) and `kind_name` reproduces
  `dust_token_kind_name`. Stored dump is byte-identical to C `lex` (text
  removed) on 9 shared fixtures; negatives cover NUL, invalid UTF-8, non-ASCII,
  unterminated string/comment; explicit `buf_free` of both buffers. Evidence:
  B1 40->58 checks (build+exe, 9 fixtures, 5 negatives, record-count, default
  path). Reservation: `aux` is 0 (literal payload decode is T03c4c); a stored
  token buffer is not a parser/checker and no ownership claim is made.
- S19-T03c4c1 INT literal payload+radix in record `aux`: [V] (2026-12-01) —
  `decode_aux` decodes decimal/hex/bin/oct literals (underscores skipped) into
  aux: bit30 overflow, bits28..29 radix code, bits0..27 value. Aux dump mode
  (`lex_stored FILE aux`) decodes the stored record back to
  `index:r<radix> v<value>[ ovf]`. Hand-computed fixture
  (`tests/bootstrap/literal_aux.txt`) covers 0x2A/0b1010/0o52/1_000/42/
  0xFFFFFFFF/007; the valid program `tests/bootstrap/literal_aux.dust` is
  cross-checked against the C HIR `int N` literal decoder (42,10,42,1000,42).
  Evidence: B1 58->61. Reservation: 28-bit value window; wider payloads are
  flagged overflow, exact u64 payloads are future work.
- S19-T03c4c2 structured Dust lexer diagnostics: [V] (2026-12-01) — `fail`
  emits `error=<kind>` + `code=<E....>` + `offset=<n>` using the C seed's
  stable codes (E0002/E0003/E1001/E1002/E1003/E1007/E1008). Negatives assert
  kind+code+offset. Design/limits in `docs/design/dust-diagnostics.md`; full
  renderer and diagnostic lists remain blocked on containers/ownership.
  Evidence: B1 61->62 (5 negatives strengthened + unexpected-char case).
- Evidence: `make CC=cc test` 16/16; `make check-independence` PASS; clean
  out-of-tree `BUILD_DIR` full test 16/16.

### S19-T03c5 — Dust-written parser/checker/backend (B1 → B2 frontier)
- Depends on: S19-T03c4c2 [V], S06-T02 [V]
- Files: `compiler/*.dust`, `tests/bootstrap/run.sh`
- Acceptance: a real `.dust` source program builds with the C seed and parses
  a stored token stream into an AST record arena, runs a bounded namespace/type
  gate, and emits/verifies DIR records without relying on generics or a Rust
  runtime; positive and negative fixtures are byte-exact against C reference
  dumps. No stage1/2/3 or MH claim until S19-T04/T05 complete.
- Verify: `make CC=cc test TEST_FILTER=bootstrap` plus focused fixtures.
- Status: [~] IN_PROGRESS (2026-12-02; parser S19-T03c5b and result-threading mechanism S19-T03c5c1 now VERIFIED)

#### S19-T03c5a — AST record arena + encoder/decoder in Dust
- Depends on: S19-T03c5 parent
- Files: `compiler/ast_stored.dust`, `tests/bootstrap/*`, `docs/design/dust-ast-records.md`
- Acceptance: fixed-size AST records (kind, span start/end, payload/child
  links) in a `Buf` byte arena round-trip exactly and dump deterministically;
  hand-built fixtures cross-check against the C AST node kinds for a minimal
  program.
- Verify: `make CC=cc test TEST_FILTER=bootstrap` plus fixture compare.
- Status: [V] (2026-12-02) — `compiler/ast_stored.dust` encodes/decodes a
  24-byte Buf AST record arena; encoded/decoded dumps byte-identical;
  node-kind order `file fn block return int` matches C `parse`; B1 62->68.
- Evidence: `make CC=cc test TEST_FILTER=bootstrap` 68/68.

#### S19-T03c5b — Stored-token → AST parser in Dust
- Depends on: S19-T03c5a, S19-T03c4b (stored lexer)
- Files: `compiler/lexer_common.dust`, `compiler/parser_stored.dust`,
  `tests/bootstrap/run.sh`, `tests/bootstrap/parser_input.dust`
- Acceptance: parses a bounded token subset (fn declarations, let/var, return,
  call, int/bool/string literals, blocks, groups, unary/binary/assign with C
  precedence) from `lexer_common` 16-byte token records and emits a
  C-`parse`-compatible pre-order tree dump; malformed inputs produce stable
  diagnostics (E2001/E2002/E2004) and exit 5 without crashing.
- Verify: `make CC=cc test TEST_FILTER=bootstrap` plus diff vs C `parse`.
- Status: [V] (2026-12-02) — `compiler/parser_stored.dust` builds under B0 and
  is byte-identical to C `parse` on `parser_input`, `arithmetic`, `bitwise`,
  `strings`; negatives E2004/E2001/E2002 stable; B1 68->77. Direct pre-order
  emission is used instead of the arena because the subset cannot yet return
  multiple values (no tuples/out-params; Buf append-only; struct fields scalar
  only). See `docs/design/dust-parser.md`.

#### S19-T03c5c0 — Random-write `buf_set` builtin (byte-table primitive)
- Depends on: S19-T02b5 [V], S19-T03c5 parent
- Files: `bootstrap/c11/include/dust/hir.h`, `bootstrap/c11/src/checker.c`,
  `bootstrap/c11/src/codegen.c`, `bootstrap/c11/src/dir.c`,
  `tests/bootstrap/buf_set.dust`, `tests/bootstrap/run.sh`
- Acceptance: `buf_set(Buf, usize, u8) -> Buf` writes at an arbitrary index,
  grows the buffer, zero-fills gaps, returns the updated buffer, and is
  enforced by the DIR verifier and allocator audit.
- Verify: `make CC=cc test TEST_FILTER=bootstrap` + full `make CC=cc test`.
- Status: [V] (2026-12-02) — B1 77 -> 80; full 18/18.

#### S19-T03c5c1 — State-buffer result-threading mechanism (prerequisite)
- Depends on: S19-T03c5c0
- Files: `compiler/statebuf.dust`, `tests/bootstrap/run.sh`,
  `docs/design/state-buffer-convention.md`, `DECISIONS.md`
- Acceptance: recursive compiler functions can return (cursor, type, value-id)
  without tuples/out-params by writing fixed little-endian u32 slots into an
  `own Buf` call frame; `put_u32`/`get_u32` round-trip exactly.
- Verify: `make CC=cc test TEST_FILTER=bootstrap`.
- Status: [V] (2026-12-02) — `compiler/statebuf.dust` builds under B0 and
  prints `11\n3\n7\n` for `check_expr(10,3,7)`; B1 80 -> 83; full 18/18.

#### S19-T03c5c — Bounded namespace/type gate + DIR-record emitter in Dust
- Depends on: S19-T03c5b, S19-T03c5c1
- Files: `compiler/checker_stored.dust`, `compiler/dir_stored.dust`,
  `tests/bootstrap/*`
- Acceptance: scalar/control-flow subset resolves names, rejects type errors
  with stable codes, and emits DIR records whose verified dump matches the C
  seed for shared fixtures; verifier failures are explicit.
- Verify: `make CC=cc test TEST_FILTER=bootstrap` plus C DIR diff.
- Status: [~] IN_PROGRESS (2026-12-02) — bounded scalar slice landed:
  `checker_stored.dust` resolves names and rejects type errors with stable
  codes; `dir_stored.dust` emits DIR records byte-identical to the C seed for
  shared fixtures; B1 83 -> 95. Remaining: control flow, bool/str and binary
  DIR records, aggregates, and non-`main` functions.

### S19-T04 — Stage1→stage2→stage3
- Depends on: S19-T03 (incl. S19-T03c5)
- Status: [ ] blocked.

### S19-T05 — Seed-independent production path
- Depends on: S19-T04
- Status: [ ] blocked.

### S19-T06 — MH gate and native-backend roadmap
- Depends on: S19-T05
- Status: [ ] blocked.

## MH — Mandatory self-hosting / independent production compiler
Gate: S19-T04/T05 complete; real Dust compiler core; stage2/stage3 equivalence;
production tests without seed; no Rust any stage; external tools disclosed.
Status: [ ] BLOCKED by S19.
Hard prerequisite of M9.
