# Dust Compiler Architecture

## Overview

Dust is a Rust-based compiler that takes a `.dust` source file and produces a C11 source file, which can then be compiled with GCC or Clang.

```
┌─────────────┐     ┌──────────────┐     ┌──────────────┐
│   Source    │────▶│  Lexer      │────▶│   Parser     │
│  (.dust)    │     │  (tokens)   │     │  (AST)       │
└─────────────┘     └──────────────┘     └──────────────┘
                                              │
                                              ▼
┌─────────────┐     ┌──────────────┐     ┌──────────────┐
│   Type      │◀────│  Checker    │────▶│   Codegen    │
│  Checker    │     │  (HIR/DIR)   │     │  (C11)       │
└─────────────┘     └──────────────┘     └──────────────┘
                                              │
                                              ▼
                                         ┌──────────────┐
                                         │   Linker      │
                                         │  (GCC/Clang) │
                                         └──────────────┘
```

## Component Responsibilities

| Module | Responsibility | Dependencies |
|--------|---------------|--------------|
| `error` | Diagnostic types, span handling, error reporting | — |
| `lexer` | Tokenization of source text into tokens with spans | `error` |
| `parser` | Recursive descent parsing from AST to HIR/DIR | `lexer`, `ast` |
| `types` / `checker` | Type inference and type checking | `parser`, `hir` |
| `codegen` | IR lowering + C11 code generation | `hir`, `types` |
| `runtime` | Runtime support (if needed) | — |

## AST / HIR / DIR

- **AST** (Abstract Syntax Tree): Raw parse tree from the parser, before type checking.
  - Nodes: Expr, Stmt, Type, Pattern, etc.
- **HIR** (High-level IR): Typed representation after type inference and type checking.
  - Includes types on expressions, control flow graphs for conditionals.
- **DIR** (Dust Intermediate Representation): Lowered IR closer to the backend.
  - Contains SSA-like form, explicit value numbering hints for shape sharing.

## Code Generation Pipeline

1. Parse → AST with source locations
2. Type inference + type checking → HIR
3. IR lowering and optimization → DIR
4. C11 code generation from DIR → `.c` file
5. Linker assembles final executable (GCC/Clang)

## Build Configuration

```toml
[workspace]
members = ["crates/dustc", "crates/dust-runtime"]
resolver = "2"
```

The compiler is a single Rust crate (`dustc`) that:
- Lexes, parses, types-checks, and code-generates in one pass.
- Emits C11 source as output (for linking with host toolchain).
- Optionally supports embedded targets via toolchain selection flags.

## Error Handling

Dust uses Rust's `Result<T, DustError>` for compile-time errors:

```rust
#[derive(Debug)]
pub enum DustError {
    Lexeme(String),           // Lexer error
    Parse(ParseError),        // Parser error with span info
    Type(TypeError),         // Type mismatch
    Ownership(OwnshipError),  // Invalid ownership usage
    UnknownIdent(String),     // Undefined identifier
}

#[derive(Debug)]
pub struct Span {
    pub file: usize,      // Source file index
    pub line: usize,
    pub column: usize,
    pub length: usize,
}
```

## Design Decisions

- **Single-pass compilation:** Lexer → Parser → Type Check → Codegen in one pass for simplicity.
- **C11 output only:** No C++ features (no `auto`, no `nullptr` literal).
- **No built-in GC:** Ownership and regions are enforced at compile time via type system.
- **Rust compiler backend:** The Rust compiler is used as the host; we emit C, not IR that goes directly to LLVM/Rustc.

---

## Directory Structure

```
dust/
├── Cargo.toml                 # Workspace root
├── crates/
│   └── dustc/
│       ├── src/
│       │   ├── error.rs       # Diagnostic types and error handling
│       │   ├── lexer.rs       # Tokenizer implementation
│       │   ├── parser.rs      # Recursive descent parser
│       │   ├── ast.rs         # AST node definitions
│       │   ├── checker.rs     # Type checker + ownership checks
│       │   ├── codegen.rs     # C11 code generator
│       │   └── main.rs        # CLI entry point
│       └── Cargo.toml
├── tests/
│   ├── lexer/
│   ├── parser/
│   ├── checker/
│   └── integration/
├── docs/design/spec.md       # Language spec (above)
├── docs/reference/           # Full reference documentation
├── TODO.md                   # Task plan
├── AGENT_STATE.md            # Current agent state
├── NEXT_SESSION.md           # Handoff instructions for next session
└── ARCHITECTURE.md           # This file
```

## Implementation Order (Priority)

1. **Lexer** — Tokenize Dust source into tokens with span info.
2. **Parser** — Build AST from tokens using recursive descent grammar.
3. **AST nodes** — Define all language constructs as Rust enums/enums.
4. **Type checker** — Infer types, check ownership/regions, emit HIR.
5. **Codegen** — Lower HIR to C11 source code strings.
6. **Integration tests** — Verify end-to-end compilation and execution.

This architecture is designed for modularity: each module can be tested independently. The type checker and codegen are the two largest components but both can be implemented incrementally.
