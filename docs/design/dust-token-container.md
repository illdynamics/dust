# Dust token storage without generics — design note (S19-T03c4a)

Status: **DESIGN ONLY (2026-12-01)**. `compiler/token_scan.dust` currently
streams tokens without storing them. This note proposes the smallest honest way
to store tokens in the current Dust subset, so the next session can build a real
stored lexer without waiting for generics/ownership.

## Constraint

The seed subset has no generic vectors, no references, no ownership, and no
arrays of structs. It does have:

- `Buf` — a growable byte buffer (`buf_new/push/len/get/free`), passed by value
  and updated by reassignment;
- fixed-width integers (`u8`, `u32`, `usize`) and checked casts;
- `while`, `if`, functions and static strings.

Therefore token storage must be a **byte arena with fixed-width records**, not
a `Vec<Token>`.

## Proposed record layout (16 bytes, little-endian)

| Offset | Field | Type | Meaning |
|---|---|---|---|
| 0 | `kind` | `u8` | internal token-kind id |
| 1..3 | reserved | `u8[3]` | zero; future flags |
| 4 | `start` | `u32` LE | byte offset in source |
| 8 | `end` | `u32` LE | byte offset (exclusive) |
| 12 | `aux` | `u32` LE | literal payload/radix or 0 |

- Token text is **not copied**; `start..end` indexes the source `Buf`.
- The source `Buf` and token `Buf` must both stay alive until dumping/checking
  finishes. Both are explicitly freed.
- `buf_push` returns the possibly-reallocated `Buf`; callers must reassign.
- Byte encoding/decoding uses explicit shifts/masks or arithmetic, with tests
  for round-tripping all fields.

## Why this is not ownership

This design deliberately avoids claiming ownership/move/region support. It is a
single-owner byte arena with explicit lifetime discipline. It is sufficient for
a lexer prototype and DIR lowering tests, but it is not a general container
facility and must not be described as one.

## Migration path

1. **S19-T03c4b**: move the existing classifier loop into a `lex_stored`
   utility that pushes a 16-byte record per token.
2. Dump records by iterating `Buf` and decoding kind/start/end.
3. Cross-check the stored dump against the C lexer exactly as `token_scan` does
   today (text column removed).
4. Add malformed-input negatives (NUL, invalid UTF-8, non-ASCII outside
   literals/comments, unterminated string/char/comment).
5. Only after that add decoded literal payloads and structured diagnostics.

## Limits / non-claims

- No token growth beyond the 1 MiB `fs_read` source cap; the token buffer is
  bounded by the bytes pushed and must trap/report on allocation failure.
- No generic container, no ownership checker, no borrows, no token-text copies.
- A stored token buffer is still not a parser, type checker, or self-hosting
  compiler. MH/M9 remain unclaimed.
