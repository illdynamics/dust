# Next Session — resume here

Updated: 2026-12-02 (release v0.1.0-alpha, after random-write `buf_set` builtin;
B1 77 -> 80).

## State in one line
C11 seed green (**18/18 suites**; B1 now 80). `buf_set` random-write builtin is
verified end-to-end (`tests/bootstrap/buf_set.dust`). A real Dust-written parser
already exists; the next frontier is the Dust-written checker/DIR emitter.

## Do not
- Do not run Cargo, add `.rs`, use Rust/.NET/Cranelift.
- Do not claim M4/MH/M9, self-hosting, memory safety, embedded readiness, or
  measured performance.
- Do not claim the Dust parser covers structs/enums/if/while/match/imports.
- Do not claim S19-T03c5c is done; only the `buf_set` prerequisite landed.

## First commands (verify before editing)
```sh
cd /x/dust
make CC=cc bootstrap
make CC=cc test          # expect 18/18; B1 80
make check-independence
```

## Read next (bounded)
1. `AGENT_STATE.md` and `current-state.md`.
2. `DECISIONS.md` D-0045 (`buf_set`) and D-0044 (parser direct emission).
3. `TODO.md` S19-T03c5c (next frontier) and S19-T04/T05/T06/MH.
4. `docs/design/dust-ast-records.md`, `docs/design/dir-schema.md`.

## Next exact task
**S19-T03c5c** — bounded namespace/type gate + DIR-record emitter in Dust.
Decision first: add tuples/multi-return (or a state-buffer convention) so
recursive checker functions can thread (cursor, type, value-id), then implement
`compiler/checker_stored.dust` + `compiler/dir_stored.dust` with C DIR diff.
First verify `make CC=cc test`.
