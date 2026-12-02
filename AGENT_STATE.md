# Agent State

Updated: 2026-12-02 (session 8, release `v0.1.0-alpha`: random-write `buf_set`
builtin VERIFIED; B1 77 -> 80).

## Dashboard
- Master authority: `DUST_FULL_BUILD_PROMPT.md` revision 2.0, S19 + MH confirmed.
- Milestones: M0 VERIFIED, M1 VERIFIED, M2 PARTIAL, M3 VERIFIED (scalar/string/
  control/array/struct/enum/slice/buffer/FFI subset), M4 PARTIAL, M5 VERIFIED
  for the bootstrap subset, S19 IN PROGRESS (five real Dust source utilities +
  a real Dust-written parser), MH/M9 not started.
- Active implementation: C11 seed + Dust source; Rust/Cargo/.NET never invoked.
- New this session: `buf_set` random-write builtin (grow + zero-fill gaps) in
  the C11 seed + `tests/bootstrap/buf_set.dust` fixture.

## Toolchain (actual)
- GCC/cc 15.3.1, Clang 21.1.8, GNU Make 4.4.1, binutils ld/nm.
- `aarch64-linux-gnu-gcc` present; bare-metal ARM/RISC-V gcc absent; `ld.lld`
  absent; aarch64 freestanding ELF cross-build works.
- ASan/UBSan link runtimes absent (`test-sanitize` SKIP). Rust/Cargo installed
  but excluded.

## Verified this session
- `buf_set(Buf, usize, u8) -> Buf` builtin: checker registration, DIR verifier
  signature, `dust_buf_set` helper, `alloc`-audit path, and codegen switches.
- `tests/bootstrap/buf_set.dust` builds and runs; output `6\n65\n0\n66\n67\n`
  proves grow-on-write and gap zero-fill.

## Last successful verification (2026-12-02)
- `make CC=cc test` -> **18/18 suites**: unit 156, CLI 130, E2E 181, fuzz 101,
  **B1 80**, core/alloc/freestanding/std/cross PASS.
- `make check-independence` -> PASS (includes `check-offline` PASS).

## Blockers / limitations
- S19-T03c5c (Dust-written bounded checker + DIR emitter) is the next frontier.
  `buf_set` removes the byte-table primitive gap; the remaining capability is
  threading multiple results through recursive checker functions (needs tuples/
  out-params or a state-buffer convention). Recorded in DECISIONS D-0045.
- Left-associative same-precedence binary chains not folded in the Dust parser.
- `if`/`while`/`match`/structs/enums/consts/imports outside the parser subset.
- References checker-only; backend lowering still rejects them.
- Raw pointer/`unsafe`, interprocedural regions, generational/RC fallbacks
  deferred by master. `FsCap`/`ArgsCap` linear semantics are S11.
- MH/M9 not achieved; self-hosting stages not started.

## Next exact action
Start **S19-T03c5c**: decide the result-threading mechanism (tuples/multi-return
vs. a state-buffer convention) and implement `checker_stored.dust` +
`dir_stored.dust` with C DIR diff. First verify `make CC=cc test`.
