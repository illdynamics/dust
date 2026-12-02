# Dust-Written Compiler (S19 B2+)

Status: **started (partial)** — three real Dust-written source utilities exist.

`line_index.dust` is a streaming line-index builder (the source manager's line
primitive). It is built by `dustc-bootstrap`, reads a file through the audited
`fs_read` boundary, and matches the C seed's LF/CRLF/lone-CR semantics.

`source_scan.dust` (S19-T03c2) is a streaming UTF-8/NUL source scanner. It
reproduces the C source manager's strict UTF-8 policy and line convention and
emits deterministic ASCII class counts. It is tested against valid boundary
codepoints and truncated/overlong/surrogate/out-of-range/bad-continuation
fixtures.

`token_scan.dust` (S19-T03c3) is a streaming token classifier. It emits
`INDEX:START..END KIND` and is cross-checked byte-for-byte against the C lexer
dump (text column removed) on shared programs. It does not allocate a token
vector and is not a full lexer.

`lex_stored.dust` (S19-T03c4b/c) is the first *stored* token pass. It pushes one
16-byte little-endian record per token (`kind` + 3 reserved + `start`/`end`/`aux`
u32) into a single `Buf` byte arena and decodes it for the dump, matching C
`lex` (text removed) on 9 fixtures. For INT tokens it decodes radix + payload
into `aux` (cross-checked against the C HIR literal decoder), and on error it
emits stable codes (`E0002`/`E0003`/`E1001`/`E1002`/`E1003`/`E1007`/`E1008`) plus
a byte offset. Aux mode is selected by passing any third argv
(`lex_stored FILE aux`). This is still not a parser/checker and makes no
ownership claim.

All four are exercised by `tests/bootstrap/run.sh` (B1, 62 checks).

No parser/checker/backend exists in `.dust` yet. The current B0 subset
still lacks dynamic token/container support and ownership; see
`docs/design/bootstrap-subset.md` for the remaining dependency order.

Do not create empty placeholder modules here and describe them as a compiler.
The first real Dust source utilities currently live in `library/core/` and
`tests/bootstrap/`; they are checked/built by B0.
