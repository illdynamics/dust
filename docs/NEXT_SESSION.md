# Next Session — resume here

Updated: 2026-12-02 (release v0.1.3-alpha, after extended S19-T03c5c checker
slice; B1 99).

## State in one line
C11 seed green (18/18; B1 99). `checker_stored.dust` now type-checks a
scalar/control-flow subset; `dir_stored.dust` remains a bounded scalar slice.
Next is DIR parity for binary/bool/str/control-flow.

## Do not
- Do not run Cargo, add `.rs`, use Rust/.NET/Cranelift.
- Do not claim full S19-T03c5c, MH, M9, self-hosting, memory safety, embedded
  readiness, or measured performance.

## First commands (verify before editing)
```sh
cd /x/dust
make CC=cc bootstrap
make CC=cc test          # expect 18/18; B1 99
make check-independence
```

## Read next (bounded)
1. `AGENT_STATE.md` and `current-state.md`.
2. `docs/design/dust-checker-dir.md` and `docs/design/state-buffer-convention.md`.
3. `TODO.md` S19-T03c5c (next frontier), S19-T04/T05/T06/MH.

## Next exact task
Extend `dir_stored.dust` to binary/bool/str DIR records and control-flow blocks,
then diff against the C seed; then extend `checker_stored.dust` to `match`,
non-`main` functions, and calls.
