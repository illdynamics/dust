# Independence Reset (Revision 2.0)

Date: 2026-11-30

## Authority

`DUST_FULL_BUILD_PROMPT.md` was confirmed as **Revision 2.0**, containing
Section S19 and milestone MH. This reset supersedes D-S02-1 and all conflicting
resume instructions.

## Baseline inspected

- Repository: `/x/dust`, Git worktree on `main`.
- Baseline commit: `9fb7bbb` (`updated plan`).
- Tracked files before reset: `.gitignore`, `DUST_FULL_BUILD_PROMPT.md`,
  `DUST_KICKSTARTER.md`, `README.md`, `dust-brainstorm.md`,
  `dust-deep-research.md`, `dust.png`.
- Tracked Rust source, Cargo manifests, lockfiles, CI workflows, or generated
  binaries: none found.
- Working tree status before changes: clean.
- Available tools: GCC/cc 15.3.1, GNU Make 4.4.1, CMake, binutils `ld`.
  Clang absent. Rust/Cargo are installed on the host but are not invoked.

## Source reconciliation

- `dust-brainstorm.md` is the primary conceptual research source. Its four
  pillars remain design hypotheses. Its performance numbers are not evidence.
- `dust-deep-research.md` is historical research. It assumes an unrelated
  DustLanguage/.NET project and is not an executable build recipe. No .NET,
  NuGet, C#, or solution-file path is active.
- `README.md` contained unmeasured superiority claims. Active wording is being
  qualified; historical material is preserved rather than silently deleted.
- The old Rust scaffold described by S00.1 is not present in this checkout, so
  there is no active Cargo path to remove. Historical Git history is preserved.

## Active build closure

- Canonical build: `make CC=cc bootstrap`
- Canonical tests: `make CC=cc test`
- Dependency scan: `make check-independence`
- Seed source: `bootstrap/c11/`
- Seed executable: `build/dustc-bootstrap`
- Prohibited active dependencies: Rust/Cargo/crates/Cranelift, .NET/C#/NuGet,
  or an unrelated same-named Dust implementation.

## Preserved behavioral contracts

The reset preserves and tests source IDs, half-open byte spans, 1-based
line/column reporting, UTF-8 validation, CRLF handling, EOF rendering,
out-of-range span safety, deterministic diagnostics, and nonzero exits for
unsupported stages. These contracts are implemented in C11 tests.

## Unresolved risks

- M1 requires a real lexer and parser, not only the S02 scaffold.
- The first native Dust program is not yet implemented.
- Self-hosting (S19/MH) has not started and cannot be claimed.
- No embedded target has been built or measured.
