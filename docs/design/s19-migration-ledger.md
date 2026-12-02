# S19 Migration Ledger

Date: 2026-12-01. Status: B0 verified; B1 verified; B2 partial (three
Dust-written source primitives); B3/MH unsupported.

| Subsystem | B0 C11 status | Dust status | Evidence / next dependency |
|---|---|---|---|
| Source manager | implemented | partial: `compiler/line_index.dust`, `compiler/source_scan.dust` | Line indexing + strict UTF-8/NUL scan reproduce the C policy (B1 23 checks); spans/diagnostics APIs still C-only |
| Diagnostics | implemented | partial: `compiler/lex_stored.dust` | stable lexer codes E0002/E0003/E1001/E1002/E1003/E1007/E1008 + byte offset; full renderer/lists blocked on containers (`docs/design/dust-diagnostics.md`) |
| Lexer | implemented | partial: `compiler/token_scan.dust`, `compiler/lex_stored.dust` | Dust classifier matches C `index:span kind` on 9 programs; `lex_stored` stores 16-byte Buf records, decodes `aux` int payloads (cross-checked vs C HIR), and emits stable-code lexer diagnostics (B1 62 checks). No parser/checker; no ownership claim |
| Parser/AST | implemented subset | none | 22 parser/recovery/struct/enum/payload tests; port after containers/slices |
| Name resolution/types | implemented scalar/control-flow/array/struct/enum-payload subset | none | 33 checker tests |
| Ownership/regions | designed; no checker | none | needs non-Copy aggregates/references |
| HIR | implemented scalar/control-flow/array/struct/enum-payload subset | none | typed HIR dump + struct/enum payload tables |
| DIR + verifier | implemented (current subset) | `dir.[ch]`, `test_dir` | S07-T04 passes; S08 consume DIR |
| C11 backend | implemented scalar/control-flow/array/struct/enum-payload subset | none | native E2E + deterministic C |
| Driver/host boundary | POSIX C seed | partial: `fs_read`/`buf_is_err` | Audited read-to-buffer under `FsCap` (1 MiB cap); enables Dust source loaders |
| Standard library | minimal builtins | `library/core/math.dust` checked | no dynamic memory/files yet |
| Self-host driver | none | none | requires full subset + stage builds |

## Stage evidence

- **B0**: `make CC=cc bootstrap`; native E2E and Rust-free `PATH` test pass.
- **B1**: `make test TEST_FILTER=bootstrap` builds/runs `seed_math.dust`,
  `compiler/line_index.dust` and `compiler/source_scan.dust` with B0, checks
  `library/core/math.dust`, and verifies line starts for LF and mixed
  CRLF/lone-CR inputs plus strict UTF-8/NUL acceptance/rejection (23 checks).
- **Implemented prerequisite subset**: if/else/while/loop, fixed arrays with
  bounds checks, block scopes, checked integer casts, and nominal scalar-field
  structs, and scalar-payload enums with exhaustive match through verified DIR
  and tagged-union C11; still missing slices, errors, byte buffers, host I/O,
  modules, and non-scalar payloads.
- **B2**: partial. Four kinds of Dust-written source primitive now exist:
  line indexing, strict UTF-8/NUL scanning, a streaming token classifier, and a
  stored token lexer (`lex_stored`) with 16-byte Buf records, decoded integer
  `aux` payloads, and stable-code lexer diagnostics. A full compiler still
  requires dynamic containers, ownership/regions and a Dust-written
  parser/checker/backend.
- **B3/MH**: not started. No `dustc-stage1`, stage2, stage3, or production test
  path exists.

## Non-negotiable migration rules

- Shared source/semantic fixtures must pass for B0 and Dust stages.
- No Rust/Cargo/.NET/Cranelift/hidden foreign semantic core.
- C11 remains seed/backend infrastructure, not Dust semantics.
- Self-host evidence requires stage1→stage2→stage3 and production tests with the
  seed executable unavailable. This ledger makes no such claim.
