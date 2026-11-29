# Dust Compiler Build - Task Plan

## Milestones

### M0 — Project initialized
- [V] S00-T01 — Verify environment and toolchain availability
- [V] S02-T01 — Create project scaffold and Cargo.toml
- [V] S03-T01 — Initialize lexer module structure
- [V] AGENT_STATE.md exists with current dashboard

### M1 — Compiler skeleton
- [ ] S02-T02 — Implement error types and diagnostics (error module)
- [ ] S03-T02 — Implement token type definitions and tokenizer
- [ ] S04-T01 — Create AST node definitions
- [ ] S05-T01 — Basic name resolution framework

### M2 — Typed core
- [ ] S05-T02 — Core type system (int, float, bool)
- [ ] S05-T03 — Type inference engine
- [ ] S06-T01 — Ownership and reference types
- [ ] S06-T02 — Region inference for local scopes

### M3 — First native Dust program
- [ ] S08-T01 — C11 code generation pass
- [ ] S08-T02 — Linker integration with GCC/Clang
- [ ] S08-T03 — End-to-end compile and run test

### M4 — Useful language alpha
- [ ] S05-T04 — Structs, enums, unions
- [ ] S05-T05 — Control flow (if, match, loops)
- [ ] S07-T01 — HIR/DIR IR representation
- [ ] S08-T04 — Expression lowering to intermediate form

### M5 — Safer embedded foundation
- [ ] S06-T03 — Linear and affine types
- [ ] S06-T04 — Region-based escape analysis
- [ ] S09-T01 — Core library and runtime profiles

### M6 — Generic and compile-time features
- [ ] S10-T01 — Generics baseline (type parameters, bounds)
- [ ] S10-T02 — Shape polymorphism support
- [ ] S10-T03 — Comptime syntax and evaluation

### M7 — Effects and capabilities
- [ ] S11-T01 — Effect system definition
- [ ] S11-T02 — Capability types (read, write, execute)
- [ ] S11-T03 — Handler specification

### M8 — Modular component alpha
- [ ] S13-T01 — Component manifest format
- [ ] S13-T02 — Content-addressed module resolution
- [ ] S14-T01 — Package and dependency management

### M9 — Toolchain release candidate
- [ ] S15-T01 — Formatter implementation
- [ ] S15-T02 — LSP server scaffold
- [ ] S17-T01 — Test suite completion
- [ ] S18-T01 — Documentation complete

---

## Section S00: Agent operating contract and repository safety
### S00-T01 — Verify environment and toolchain availability
- Depends on: none
- Files: .env, Cargo.toml, rustup-toolchains (if applicable)
- Acceptance: Tool versions recorded in AGENT_STATE.md
- Verify: `rustc --version`, `cargo --version`, `clang --version`

## Section S01: Requirements, language identity, and specification freeze
### S01-T01 — Language design document finalization
- Depends on: none
- Files: docs/design/spec.md or SPEC.md
- Acceptance: Design doc exists with stable syntax/semantics
- Verify: SPEC.md is current

## Section S02: Project scaffold, build system, diagnostics foundation
### S02-T01 — Create project scaffold and Cargo.toml
- Depends on: none
- Files: Cargo.toml (workspace), crates/dustc/Cargo.toml, .gitignore
- Acceptance: `cargo --version`, `rustc --version` work; workspace members listed

### S02-T02 — Implement error types and diagnostics system
- Depends on: S02-T01
- Files: crates/dustc/src/error.rs or crates/dustc/src/lib.rs (error module)
- Acceptance: Error type can be constructed with message, span, severity
- Verify: `cargo build --lib` succeeds

### S02-T03 — Basic build configuration and CI skeleton
- Depends on: S02-T01
- Files: .github/workflows/*.yml or makefile
- Acceptance: `cargo test` runs without error; basic formatting passes

## Section S03: Lexer and token model
### S03-T01 — Initialize lexer module structure
- Depends on: S02-T02
- Files: crates/dustc/src/lexer.rs, crates/dustc/src/token.rs (or separate files)
- Acceptance: Module compiles with no errors

### S03-T02 — Implement token type definitions
- Depends on: S01-T01
- Files: crates/dustc/src/lexer.rs or crates/dustc/src/token.rs
- Acceptance: All Dust keywords, literals, and operators defined as tokens

### S03-T03 — Implement lexer with error recovery
- Depends on: S02-T02, S03-T01
- Files: crates/dustc/src/lexer.rs
- Acceptance: Tokenizes valid inputs; produces span information for diagnostics
- Verify: `cargo test -p dustc lexer`

### S03-T04 — Lexer tests with known invalid input
- Depends on: S03-T02, S03-T03
- Files: tests/lexer/mod.rs or tests/lexer/test_lexer.rs
- Acceptance: Invalid tokens produce correct error messages with spans
- Verify: `cargo test -p dustc lexer`

## Section S04: Parser, AST, grammar, and recovery
### S04-T01 — Create AST node definitions
- Depends on: S03-T02
- Files: crates/dustc/src/ast.rs or crates/dustc/src/ast/mod.rs
- Acceptance: AST nodes cover all language constructs in supported subset

### S04-T02 — Implement recursive descent parser
- Depends on: S03-T03, S04-T01
- Files: crates/dustc/src/parser.rs or crates/dustc/src/parse/mod.rs
- Acceptance: Parses valid Dust programs into AST; recovers from errors

### S04-T03 — Parser tests for valid syntax
- Depends on: S04-T01, S04-T02
- Files: tests/parser/test_parser.rs or tests/parser/mod.rs
- Acceptance: Valid input parses without error

### S04-T04 — Parser tests for invalid syntax (error recovery)
- Depends on: S04-T02, S03-T03
- Files: tests/parser/test_parser.rs
- Acceptance: Invalid input produces parse errors with line/column info
- Verify: `cargo test -p dustc parser`

## Section S05: Name resolution and core type checker
### S05-T01 — Symbol table and name resolution framework
- Depends on: S04-T02, S04-T03
- Files: crates/dustc/src/resolve.rs or crates/dustc/src/name_resolve.rs
- Acceptance: Identifiers resolved to correct symbols in scope

### S05-T02 — Core type system (int, float, bool)
- Depends on: S05-T01
- Files: crates/dustc/src/types.rs or crates/dustc/src/ty/mod.rs
- Acceptance: Type of `x = 42` is int; `x + y` requires matching types

### S05-T03 — Type inference engine
- Depends on: S05-T01, S05-T02
- Files: crates/dustc/src/checker.rs or crates/dustc/src/type_checker.rs
- Acceptance: Inferred types match expected types for valid programs

### S05-T04 — Type checking tests
- Depends on: S05-T01, S05-T02, S05-T03
- Files: tests/checker/test_types.rs or tests/checker/mod.rs
- Acceptance: Correct types compile; type errors produce diagnostic messages

## Section S06: Ownership, affine/linear resources, regions, and escape analysis
### S06-T01 — Implement ownership and reference types
- Depends on: S05-T03
- Files: crates/dustc/src/types.rs or crates/dustc/src/checker.rs
- Acceptance: References have correct lifetime; borrow checking works

### S06-T02 — Region inference for local scopes
- Depends on: S05-T01, S06-T01
- Files: crates/dustc/src/regions.rs or crates/dustc/src/checker.rs
- Acceptance: References inside blocks are scoped correctly

### S06-T03 — Linear and affine types (when applicable)
- Depends on: S05-T02, S06-T01
- Files: crates/dustc/src/types.rs or crates/dustc/src/checker.rs
- Acceptance: Linear types consume value; affine allow limited sharing

### S06-T04 — Escape analysis and region validation
- Depends on: S05-T03, S06-T01, S06-T02
- Files: crates/dustc/src/checker.rs or separate escape_analysis module
- Acceptance: Escaping references detected; invalid escapes produce errors

## Section S07: HIR/Dust IR (DIR) and compiler pass architecture
### S07-T01 — Define HIR/Dust IR intermediate representation
- Depends on: S04-T02, S05-T03
- Files: crates/dustc/src/ir.rs or crates/dustc/src/hir.rs
- Acceptance: AST lowered to typed HIR with type information

### S07-T02 — Compiler pass framework
- Depends on: S07-T01
- Files: crates/dustc/src/pass.rs, crates/dustc/src/passes/
- Acceptance: Passes can be composed; optimization order is defined

## Section S08: C11 backend and native executable generation
### S08-T01 — Generate C11 source from HIR/DIR
- Depends on: S07-T01, S05-T02
- Files: crates/dustc/src/codegen.rs or crates/dustc/src/backend/mod.rs
- Acceptance: Valid Dust compiles to valid C11

### S08-T02 — Linker integration with GCC/Clang
- Depends on: S08-T01, S02-T03
- Files: build.rs, scripts/link.sh (if applicable)
- Acceptance: Generated C file links successfully on target platform

### S08-T03 — End-to-end compile and run test
- Depends on: S08-T01, S08-T02
- Files: tests/integration/test_e2e.rs or similar
- Acceptance: Full Dust program compiles, links, and runs with correct output

## Section S09: Runtime, standard library, C FFI, and embedded profile boundaries
### S09-T01 — Core runtime infrastructure
- Depends on: S08-T02
- Files: crates/dust-runtime/src/ or similar
- Acceptance: Basic runtime supports program execution

### S09-T02 — Standard library profiles (core, alloc, std)
- Depends on: S09-T01
- Files: librust_core.dust.rs, librust_alloc.dust.rs, etc.
- Acceptance: `use core::...` and `use std::...` work

### S09-T03 — C FFI support
- Depends on: S08-T02
- Files: crates/dustc/src/codegen/ffi.rs or similar
- Acceptance: `extern "C"` calls are generated correctly

## Section S10: Generics, shape polymorphism, layout synthesis, and comptime
### S10-T01 — Generics baseline (type parameters)
- Depends on: S05-T02, S07-T01
- Files: crates/dustc/src/checker.rs or crates/dustc/src/types.rs
- Acceptance: Generic functions work with concrete type instantiation

### S10-T02 — Shape polymorphism support
- Depends on: S10-T01
- Files: crates/dustc/src/checker.rs, crates/dustc/src/ir.rs
- Acceptance: Types grouped by shape; shared code generated where safe

### S10-T03 — Comptime syntax and evaluation
- Depends on: S04-T02, S05-T03
- Files: crates/dustc/src/checker/comptime.rs or similar
- Acceptance: `comptime` expressions evaluate at compile time

## Section S11: Effects, explicit capabilities, and hardware typestate
### S11-T01 — Effect system definition
- Depends on: S05-T02
- Files: crates/dustc/src/effects.rs or crates/dustc/src/ty/effect.rs
- Acceptance: Effects declared on functions; callers check permissions

### S11-T02 — Capability types (read, write, execute)
- Depends on: S11-T01
- Files: crates/dustc/src/types.rs
- Acceptance: Capabilities prevent invalid capability use

## Section S12: Concurrency and cross-thread ownership
### S12-T01 — Thread-local storage model
- Depends on: S06-T03, S05-T02
- Files: crates/dustc/src/threads.rs or crates/dustc/src/runtime/thread.rs
- Acceptance: Thread-local variables do not escape threads

### S12-T02 — Cross-thread ownership rules
- Depends on: S06-T01, S12-T01
- Files: crates/dustc/src/checker/threads.rs
- Acceptance: Ownership transfer across threads is explicit and safe

## Section S13: Content-addressed modules, Micro-AOT, typed hot-patching
### S13-T01 — Component manifest format
- Depends on: S14-T02
- Files: crates/dustc/src/component/manifest.rs or similar
- Acceptance: Manifests describe component identity and requirements

### S13-T02 — Content-addressed module resolution
- Depends on: S13-T01, S14-T02
- Files: crates/dustc/src/module_resolver.rs
- Acceptance: Modules resolved by content hash; duplicate hashes merge safely

### S13-T03 — Micro-AOT compilation and runtime
- Depends on: S12-T02, S13-T01
- Files: crates/dust-runtime/src/compilation.rs or similar
- Acceptance: Components compiled at runtime with content hash verification

## Section S14: CLI, project manifests, packages, dependencies
### S14-T01 — Dust CLI tool (dust)
- Depends on: S02-T03, S08-T03
- Files: crates/dust-cli/src/main.rs or similar
- Acceptance: `dust build`, `dust fmt`, `dust check` work

### S14-T02 — Package manifest format (Dust.toml)
- Depends on: S14-T01
- Files: crates/dust-cli/src/manifest.rs or similar
- Acceptance: Manifests declare dependencies, targets, and build config

## Section S15: Developer tooling and experience
### S15-T01 — Formatter (dust fmt)
- Depends on: S03-T02, S04-T01, S06-T01
- Files: crates/dustfmt/src/main.rs or similar
- Acceptance: Formatted output is consistent and valid

### S15-T02 — LSP server scaffold
- Depends on: S03-T03, S04-T02, S05-T03
- Files: crates/lsp-server/src/ or crates/dustc-lsp/src/
- Acceptance: LanguageServer protocol interface exists

## Section S16: Targets, cross-compilation, linker integration, embedded support
### S16-T01 — Target triple and toolchain selection
- Depends on: S02-T03
- Files: crates/dustc/build.rs or build configuration
- Acceptance: Toolchain selected based on target triple

### S16-T02 — Cross-compilation support (AArch64, RISC-V)
- Depends on: S16-T01
- Files: cross tools / toolchain selection logic
- Acceptance: Builds for non-host targets with correct ABI

## Section S17: Testing, fuzzing, safety validation, performance benchmarks
### S17-T01 — Unit tests for lexer and parser
- Depends on: S03-T02, S04-T02
- Files: tests/lexer/, tests/parser/
- Acceptance: All lexer/parser tests pass

### S17-T02 — Compile-pass regression tests
- Depends on: S05-T04, S08-T03
- Files: tests/regression/
- Acceptance: Known correct programs compile and run; known incorrect ones fail

### S17-T03 — End-to-end integration tests
- Depends on: S08-T03
- Files: tests/integration/
- Acceptance: Full build→link→run pipeline works for test cases

## Section S18: Documentation, CI, packaging, release, maintenance
### S18-T01 — Language reference documentation
- Depends on: S01-T01, SPEC.md
- Files: docs/reference/
- Acceptance: Reference document exists with syntax and semantics

### S18-T02 — Tutorial and examples
- Depends on: S03-T02, S04-T02, S05-T04, M3 gate
- Files: docs/tutorial/
- Acceptance: Hello World example compiles, builds, and runs

### S18-T03 — CI pipeline (GitHub Actions or similar)
- Depends on: S17-T01, S17-T02, S18-T01
- Files: .github/workflows/ci.yml
- Acceptance: Tests run automatically on push; format checks pass

### S18-T04 — Packaging (deb/rpm/windows/mac)
- Depends on: S18-T03
- Files: packaging/ or debian packages, windows-installer
- Acceptance: Package installs and `dust --version` works

---

# Current State Summary
This TODO is the authoritative task list for the Dust compiler build.
Execute tasks in dependency order. Update statuses as you work.
