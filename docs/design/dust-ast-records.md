# Dust-written AST record arena (S19-T03c5a)

Status: VERIFIED (2026-12-02). `compiler/ast_stored.dust` builds under B0,
encodes a hand-built minimal AST, dumps it, decodes it into a second arena, and
dumps the decode result byte-identically. Bootstrap/B1 suite: 68 checks.

## Why records, not pointers

The self-hosted Dust compiler targets the same bootstrap subset as the C seed:
no generics, no Rust runtime, no host allocator in `core`. A pointer-linked AST
would need per-node heap allocations. Instead, nodes live in a single `Buf`
byte arena with fixed-size little-endian records and explicit lifetime.

## Record layout

Each node is exactly 32 bytes:

| offset | width | field |
|---|---|---|
| 0 | u8 | `kind` (AST node kind id) |
| 1 | u8 | `flags` (pub bit / literal radix code) |
| 2..3 | u8 x2 | reserved (zero) |
| 4..7 | u32 LE | `span_start` (inclusive byte offset) |
| 8..11 | u32 LE | `span_end` (exclusive byte offset) |
| 12..15 | u32 LE | `payload` (literal value, op kind, token index) |
| 16..19 | u32 LE | `name_start` (name span start, or `NONE`) |
| 20..23 | u32 LE | `name_end` (name span end, or `NONE`) |
| 24..27 | u32 LE | `child` (first-child record index, or `NONE`) |
| 28..31 | u32 LE | `count` (number of contiguous children) |

`NONE` is `0xFFFFFFFF` (4294967295). Indices are zero-based record indices
into the same arena. Children are stored contiguously: `child` is the index of
the first child and `count` is the number of children, so the arena is built
forward-only (children are appended before their parent). `name_start`/
`name_end` store the byte span of a declaration's identifier; expression
literals/identifiers use their node span for the same text.

## Node kinds

`kind_name` maps stable ids 0..34 to the C seed's item/statement/expression
names used by `dustc-bootstrap parse`: `file`, `module`, `fn`, `param`, `type`,
`block`, `return`, `let`, `var`, `expr_stmt`, `int`, `float`, `string`, `char`,
`bool`, `ident`, `unary`, `binary`, `assign`, `call`, `field`, `index`,
`slice`, `cast`, `group`, `array`, `struct_lit`, `enum_ctor`, `try_expr`,
`struct`, `enum`, `const`, `field_decl`, `variant`, `import`.

This is the Dust-record subset, not the C `DustExprKind`/`DustStmtKind`
enum values; ids are chosen for the self-hosted subset and documented here.

## Round-trip proof

`ast_stored.dust` pushes a hand-built AST for

```dust
fn main() -> i32 {
    return 0;
}
```

then calls `dump_ast(arena, "encoded")`, rebuilds a second arena by decoding
each record and re-encoding it, and calls `dump_ast(arena2, "decoded")`. The
two sections must be byte-identical, proving the encoder/decoder pair is
lossless for all six fields.

## Verification

- `make CC=cc test TEST_FILTER=bootstrap` — 68 checks (includes build/run/
  retained-C/round-trip/node-kind-order/C-parse cross-check).
- The encoded node-kind order `file fn block return int` matches the C seed's
  `parse` dump for the same minimal source.

## Limits

This is an arena + codec, not yet a parser. `parser_stored.dust` (S19-T03c5b)
consumes `lex_stored` records and emits these AST records. The payload encoding
of names, types, params and literal payloads is specified by the next task.
