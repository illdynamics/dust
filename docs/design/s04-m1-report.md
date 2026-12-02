# S04 Parser and M1 Report

Date: 2026-11-30. Status: **M1 verified** for the initial subset.

14 parser tests cover items, types, bindings, calls, postfix chains, precedence,
right-associative assignment, nested comments/lexing integration, item/statement
recovery, missing semicolons/braces, nesting limits, and deterministic AST dumps.

M1 evidence:
- Real C11 `--version`/`--help`.
- Source loader and structured diagnostics.
- Honest CLI behavior (now graduated to real check/build).
- Real lexer and parser tests, `make CC=cc test` 7+/8 suites, independence pass.

M1 does not imply typed/native completeness; M3 evidence is separate.
