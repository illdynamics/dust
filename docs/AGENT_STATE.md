# Agent State

Updated: 2026-12-02 (session 9, release `v0.1.1-alpha`: state-buffer
result-threading mechanism VERIFIED for S19; B1 80 -> 83).

## Dashboard
- Master authority: `DUST_FULL_BUILD_PROMPT.md` revision 2.0, S19 + MH confirmed.
- Milestones: M0 VERIFIED, M1 VERIFIED, M2 PARTIAL, M3 VERIFIED, M4 PARTIAL,
  M5 VERIFIED for the bootstrap subset, S19 IN PROGRESS (six real Dust source
  utilities incl. parser + state-buffer frame), MH/M9 not started.
- Active implementation: C11 seed + Dust source; Rust/Cargo/.NET never invoked.

## Toolchain (actual)
- GCC/cc 15.3.1, Clang, GNU Make 4.4.1, binutils. aarch64 freestanding ELF
  cross-build works. Rust/Cargo excluded (prohibited).

## Verified this session
- `compiler/statebuf.dust`: `own Buf` call-frame with little-endian u32 slots
  (`put_u32`/`get_u32`) proves recursive checker functions can return
  (cursor, type, value-id) without tuples/out-params. Output `11\n3\n7\n`.
- B1 suite 80 -> 83; full `make CC=cc test` 18/18; `check-independence` PASS.

## Last successful verification (2026-12-02)
- `make CC=cc test` -> 18/18 (unit 156, CLI 130, E2E 181, fuzz 101, B1 83,
  core/alloc/freestanding/std/cross PASS).
- `make check-independence` -> PASS.

## Blockers / limitations
- S06 ownership/regions is a **satisfied dependency** for the bootstrap subset,
  not a blocker (affine `Buf` moves, borrows, lexical regions, drop order,
  linear `Handle`). The real S19-T03c5c gate is now the checker/DIR emitter.
- S19-T03c5c (Dust-written bounded checker + DIR emitter) is next: implement
  `checker_stored.dust` + `dir_stored.dust` on the state-buffer frame and diff
  DIR vs C.
- MH/M9 not achieved; no stage1/2/3; no self-hosting claim.

## Next exact action
Implement **S19-T03c5c** on the verified state-buffer convention:
`compiler/checker_stored.dust` + `compiler/dir_stored.dust`, with C DIR diff.
First verify `make CC=cc test`.
