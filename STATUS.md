# Status Matrix

| Feature | Implemented | Partial | Design Only | Not Started |
|---------|-----------|---------|-------------|-------------|
| Lexer (tokenize) | ✅ |  |  | ❌ |
| Parser (AST) | ❌ |  |  | ❌ |
| Type System | ❌ |  |  | ❌ |
| Codegen to C11 | ❌ |  |  | ❌ |
| Ownership/Regions | ❌ |  |  | ❌ |
| CLI (dustc) | ✅ (skeleton) |  |  | ❌ |

**Current Milestone:** M0 → M1 (Compiler skeleton in progress)
**Active Task:** S02-T02 — Implement error types and diagnostics

---

## Detailed Status

### S02-T01 — Project scaffold [V] VERIFIED
- Cargo.toml workspace configured ✓
- crates/dustc/src/main.rs exists ✓
- rustc/cargo available ✓

### S02-T02 — Error types [DONE] (not verified yet)
- `DustError` enum with variants: Lexeme, Parse, Type, Ownership, UnknownIdent
- `Span` struct for error location reporting
- `DustResult<T>` type alias for `Result<DustError, DustError>`

### S03-T01 — Lexer module [TODO]
- Token type definitions (Keyword, IntLiteral, FloatLiteral, StringLiteral, Identifier, etc.)
- Tokenizer implementation with span tracking

---

## Next Task: S02-T02 (incomplete) → S03-T02

The error module needs to be fully implemented and tested. Then we move on to the lexer.
