# Next Session — resume here

Updated: 2026-12-02 (release v0.1.1-alpha, after state-buffer mechanism; B1 83).

## State in one line
C11 seed green (18/18; B1 83). S19-T03c5c result-threading decision is made and
verified (`compiler/statebuf.dust`); next is the Dust-written checker/DIR.

## Do not
- Do not run Cargo, add `.rs`, use Rust/.NET/Cranelift.
- Do not claim M4/MH/M9, self-hosting, memory safety, embedded readiness, or
  measured performance.
- Do not claim S19-T03c5c is done; only the result-threading mechanism landed.

## First commands (verify before editing)
```sh
cd /x/dust
make CC=cc bootstrap
make CC=cc test          # expect 18/18; B1 83
make check-independence
```

## Read next (bounded)
1. `AGENT_STATE.md` and `current-state.md`.
2. `DECISIONS.md` D-S02-2 (state-buffer convention).
3. `docs/design/state-buffer-convention.md`.
4. `TODO.md` S19-T03c5c (next frontier), S19-T04/T05/T06/MH.

## Next exact task
**S19-T03c5c** — implement `compiler/checker_stored.dust` +
`compiler/dir_stored.dust` on the state-buffer call frame; resolve names,
reject type errors with stable codes, emit DIR records and diff them against
the C seed for shared fixtures. First verify `make CC=cc test`.
