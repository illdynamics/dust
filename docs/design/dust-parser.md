# Dust-Written Stored-Token Parser (S19-T03c5b)

Status: VERIFIED (2026-12-02). `compiler/parser_stored.dust` builds under the
C seed and emits a C-`parse`-compatible pre-order tree dump, byte-identical to
`dustc-bootstrap parse` on the bounded-subset fixtures. Bootstrap/B1 suite:
68 -> 77 checks.

## What it is

The first real Dust-written parser. It reads a source file through the audited
`fs_read` boundary, lexes it with `compiler/lexer_common.dust` into the same
16-byte little-endian token records used by `lex_stored`, then recursive-descent
parses a bounded token subset and prints the AST tree in the C seed's exact
format.

Supported grammar (byte-exact vs C `parse`):

- optional `module NAME;`
- `pub fn` / `fn` declarations with scalar params and scalar/unit return types
- `let`/`var` with explicit `: TYPE` and an initializer
- `return` (with or without value)
- expression statements and standalone `{ ... }` block statements
- expressions: integer (all radices via stored `aux`), bool, string and char
  literals, identifiers, calls, parenthesized groups, prefix unary (`-`, `!`,
  `~`), infix binary operators with C precedence, and right-associative
  assignment/compound assignment

## Design: why direct emission, not the arena yet

`ast_stored.dust` (S19-T03c5a) proved a `Buf`-backed AST record arena. This
parser does not yet build that arena. The current bootstrap subset cannot return
multiple values from a function, has no tuple/out-parameter, `Buf` is
append-only (no random write), and struct fields are scalar-only, so a
recursive parser cannot thread `(updated arena, new cursor, node index)` through
function returns. Instead, the parser computes spans with a dry precedence pass
(`expr_end`) and then emits the tree pre-order, matching C `parse` exactly.

The arena switch is deferred to S19-T03c5c and requires either a container
extension (random-write `Buf`/`buf_set`) or tuple/struct-with-Buf support.
Recorded in `DECISIONS.md` and `TODO.md`.

## Diagnostics

Malformed input produces a structured record and exit code 5:

```
error=<kind>
code=<E....>
offset=<byte offset>
```

Kinds/codes: `err_bad_item`/`E2004` (unsupported top-level item),
`err_unterm_block`/`E2001` (missing `}`), `err_unexpected_expr`/`E2002`
(unexpected token where an expression was expected). Source/lexer errors
(NUL, UTF-8, non-ASCII, unterminated string/char/comment, unexpected char)
reuse the `lexer_common`/`lex_stored` codes and exit 4.

## Known limits (not hidden)

- Left-associative chains of the **same** precedence (`a + b + c`) are not yet
  folded correctly; the shared fixtures avoid them. Right-associative assign
  chains are handled.
- Inferred `let x = ...` (no explicit type) is not supported.
- `if`/`while`/`loop`/`match`, structs, enums, consts, and `import` items are
  outside the bounded statement/item subset (top-level non-fn items are
  rejected with `E2004`).
- String/char literals are dumped from their raw source text; this matches C
  for canonical escapes used in the fixtures, but non-canonical escapes are not
  decoded/re-encoded yet.
- Integer payloads use the 28-bit `aux` window from `lex_stored`.
