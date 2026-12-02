# S03 Lexer Report

Date: 2026-11-30. Status: **verified subset**.

12 lexer tests cover identifiers/keywords, spans, decimal/hex/binary/octal
integers, separators, floats, string/char escapes, Unicode escapes, malformed
literals, nested comments, all specified operators with longest match, invalid
non-ASCII identifiers, control bytes, and deterministic token dumps.

The lexer recovers with span-correct diagnostics and never silently skips
arbitrary input. Invalid UTF-8/NUL is rejected by the source manager before
lexing. `dustc-bootstrap lex FILE` exposes the token stream.
