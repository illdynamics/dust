# Dust-Written Diagnostics — design + implemented slice (S19-T03c4c2)

Date: 2026-12-01. Status: **partial implementation** (lexer error records) plus
design for the remainder. No claim of a full diagnostic renderer in Dust.

## What is implemented today

`compiler/lex_stored.dust` emits a **structured lexer diagnostic record** on
error, using the same stable code contract as the C seed
(`bootstrap/c11/include/dust/diagnostic.h`):

```
error=<kind>
code=<E....>
offset=<byte offset>
```

| Dust error kind        | Stable code | C constant              |
|------------------------|-------------|-------------------------|
| `err_unexpected_char`  | `E1001`     | `DUST_E_UNEXPECTED_CHAR`|
| `err_unterm_comment`   | `E1002`     | `DUST_E_UNTERM_COMMENT` |
| `err_non_ascii`        | `E1003`     | `DUST_E_NON_ASCII_ID`   |
| `err_unterm_string`    | `E1007`     | `DUST_E_UNTERM_STRING`  |
| `err_unterm_char`      | `E1008`     | `DUST_E_UNTERM_CHAR`    |
| `err_utf8`             | `E0002`     | `DUST_E_SOURCE_UTF8`    |
| `err_nul`              | `E0003`     | `DUST_E_SOURCE_NUL`     |

Exit code is `4` for all lexer/source errors (distinct from `2` read errors and
`0` success). The test harness (`tests/bootstrap/run.sh`) asserts both the
human `error=` kind and the stable `code=` for every negative case, plus a
numeric `offset=` line.

## Planned fuller record (not yet implemented)

A complete Dust diagnostic needs more than a code + offset. The intended record
(once the subset has a general container and ownership) is:

| Field        | Type        | Notes                                   |
|--------------|-------------|-----------------------------------------|
| `severity`   | `u8`        | error / warning / note                  |
| `code`       | `u32`       | packed `E`-code id (or interned string) |
| `primary`    | `start`,`end` (u32) | byte span in the primary file    |
| `secondary`  | `u32`,`u32`,`u32`   | file id + span, optional         |
| `message_id` | `u32`       | interned message key                    |

Rendering (source snippet, caret, notes) stays in the C seed until a Dust
string/slice/container facility exists. The stable codes and byte spans are the
durable contract; the renderer is replaceable.

## Dependency note

A general diagnostic *list* requires a growable record container. That is the
same dependency that blocks the Dust parser/checker (S19-T03c5): the current
`Buf` byte arena can store fixed records (as `lex_stored` does for tokens), but
there is no generic vector, no ownership/borrow model, and no dynamic string
interning. Therefore:

- T03c4c (this slice) is **verified at lexer-error-record scope**.
- A full diagnostics subsystem and the parser/checker port remain blocked on
  containers + ownership/regions, and must not be described as done.

## Non-claims

- Not a full diagnostic renderer in Dust.
- No warning/secondary-span/notes support yet.
- No claim that Dust diagnostics match the C seed's formatted output
  byte-for-byte; only the stable code + byte offset contract is shared.
