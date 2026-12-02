# Dust Documentation

Version: `v0.1.3-alpha` (see [`../VERSION`](../VERSION)).

This file is the map for the Dust documentation set. It explains what each
document is for, which documents are authoritative, and how to keep claims tied
to reproducible evidence.

## Start here

| Goal | Read |
|---|---|
| Understand the project in five minutes | [`../README.md`](../README.md) |
| Build, install, and run Dust | [`QUICKSTART.md`](QUICKSTART.md) |
| See the current implementation status | [`STATUS.md`](STATUS.md) |
| Read the language contract | [`SPEC.md`](SPEC.md) |
| Understand the compiler design | [`ARCHITECTURE.md`](ARCHITECTURE.md) |

## Canonical project documents

- [`../README.md`](../README.md) — project overview, status headline, build
  commands, and document index.
- [`QUICKSTART.md`](QUICKSTART.md) — the shortest supported path from a
  fresh checkout to a running Dust program and an installed compiler.
- [`../VERSION`](../VERSION) — the single release version string used by the
  build, CLI, and release packaging.
- [`SPEC.md`](SPEC.md) — authoritative language syntax and semantics for
  the implemented and planned subset.
- [`ARCHITECTURE.md`](ARCHITECTURE.md) — bootstrap stages, compiler pipeline,
  diagnostics, runtime profiles, targets, and self-hosting architecture.
- [`STATUS.md`](STATUS.md) — implemented/partial/designed/unsupported
  feature matrix with evidence references.
- [`DECISIONS.md`](DECISIONS.md) — binding engineering decisions and their
  supersession history.
- [`TODO.md`](TODO.md) — dependency-ordered task ledger and current
  frontier.
- [`tasklist.md`](tasklist.md) — next exact tasks (ready queue).
- [`tasklist-report.md`](tasklist-report.md) — session end report.
- [`current-state.md`](current-state.md) — current milestone/state snapshot.
- [`CHANGELOG.md`](CHANGELOG.md) — dated implementation history and test
  totals.
- [`AGENT_STATE.md`](AGENT_STATE.md), [`NEXT_SESSION.md`](NEXT_SESSION.md),
  [`current-state.md`](current-state.md) — working snapshots for the next
  implementation session.

## Design notes

The design notes live in [`design/`](design/). They are narrower than the
specification: they record the intended contract, constraints, and verification
plan for one area. Useful entry points include:

- [`design/independence-reset.md`](design/independence-reset.md) — the revision
  2.0 reset and zero-Rust/C11-seed decision.
- [`design/bootstrap-subset.md`](design/bootstrap-subset.md) — language gaps
  required for a Dust-written compiler.
- [`design/dir-schema.md`](design/dir-schema.md) — DIR instruction schema and
  verifier expectations.
- [`design/runtime-profiles.md`](design/runtime-profiles.md) — `host`, `std`,
  `core`, and `alloc` runtime boundaries.
- [`design/ownership-model.md`](design/ownership-model.md) — affine/linear
  values, borrows, regions, and drop order as currently implemented.
- [`design/dependency-policy.md`](design/dependency-policy.md) — offline,
  vendored, dependency-free build policy.
- [`design/testing.md`](design/testing.md) — unit, CLI, E2E, fuzz-smoke, B1,
  profile, and independence checks.
- [`design/m3-report.md`](design/m3-report.md) — first native vertical slice
  evidence and explicit limits.

## Historical research

- [`dust-brainstorm.md`](dust-brainstorm.md) — primary conceptual research
  source. It contains hypotheses and is not an implementation claim.
- [`dust-deep-research.md`](dust-deep-research.md) — historical
  engineering research. It describes an unrelated .NET/DustLanguage project and
  is not an active build recipe.
- [`DUST_FULL_BUILD_PROMPT.md`](DUST_FULL_BUILD_PROMPT.md) and
  [`DUST_KICKSTARTER.md`](DUST_KICKSTARTER.md) — historical build
  authorities for the revision 2.0 reset.

## Evidence rules

Dust documentation separates four kinds of statements:

1. **Implemented** — code exists and named tests pass.
2. **Designed** — a contract exists, but code/tests do not yet prove it.
3. **Experimental** — code exists, but behavior or performance is not a stable
   promise.
4. **Unsupported/deferred** — no implementation claim is made.

When a feature, test count, benchmark, hardware result, or self-hosting stage is
mentioned, it must point to reproducible evidence (a test name, command,
fixture, or report). Unmeasured performance, binary-size, memory-safety,
MCU-readiness, and hot-patch benefits are not claimed.

## Versioning and releases

The release version is stored once in [`../VERSION`](../VERSION) and embedded
into the C11 seed at build time. Git release tags use the `v` prefix, for
example `v0.1.3-alpha`. `make dist` builds an installable host tarball, and the
GitHub release workflow publishes that artifact for `v*` tags.

## Documentation conventions

- Use relative Markdown links so the docs work in the repository and in an
  installed documentation tree.
- Keep implementation status in `STATUS.md`; keep design intent in `SPEC.md` and
  `docs/design/`; keep chronological evidence in `CHANGELOG.md`.
- Prefer commands that are covered by `make CC=cc test` and the CI workflows.
- Do not describe placeholder directories or planned modules as working code.
