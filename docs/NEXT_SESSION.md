# Next Session — resume here

Updated: 2026-12-02 (release v0.1.1-alpha, after bounded S19-T03c5c slice; B1 95).

## State in one line
C11 seed green (18/18; B1 95). `checker_stored.dust` + `dir_stored.dust`
landed as a bounded scalar slice of S19-T03c5c; next is full
scalar/control-flow parity.

## Do not
- Do not run Cargo, add `.rs`, use Rust/.NET/Cranelift.
- Do not claim full S19-T03c5c, MH, M9, self-hosting, memory safety, embedded
  readiness, or measured performance.

## First commands (verify before editing)
```sh
cd /x/dust
make CC=cc bootstrap
make CC=cc test          # expect 18/18; B1 95
make check-independence
```

## Read next (bounded)
1. `AGENT_STATE.md` and `current-state.md`.
2. `docs/design/dust-checker-dir.md` and `docs/design/state-buffer-convention.md`.
3. `TODO.md` S19-T03c5c (next frontier), S19-T04/T05/T06/MH.

## Next exact task
Extend **S19-T03c5c** to full scalar/control-flow parity: `if`/`while`/`match`,
more scalar types, and binary/bool/str DIR records, then diff DIR vs C.
