# Dependency, Vendor, and Offline Policy (S14-T03)

Date: 2026-12-01. Status: **active policy**, enforced by `make check-offline`
(wired into `make check-independence`). This document covers the current
local-only package path; registry/lockfile/vendoring mechanics are future work.

## Rules

1. **Offline by default.** `make bootstrap`, `make test`, and the compiler CLI
   must not fetch anything from the network. No hidden network prerequisite is
   allowed for a build.
2. **Vendored or local paths only.** A dependency is either checked into the
   repository (vendored) or referenced by a project-relative local path. The
   manifest resolver (`bootstrap/c11/src/manifest.c`) resolves only local paths;
   it rejects absolute paths and `..` escapes.
3. **No registry client, no lockfile yet.** There is no registry, lockfile, or
   version solver in the active graph. Adding one requires a new task and an
   explicit offline/vendored story; it must not introduce a mandatory network
   step.
4. **No shell-constructed commands.** Process invocation goes through
   `dust_host_spawn`/`dust_host_run` with an argv array (no shell string
   building), so dependency paths cannot be re-interpreted by a shell.
5. **No foreign package managers in the build.** Cargo/Rust, .NET/NuGet and
   npm/pip/dnf/apt installs are prohibited in the active graph (Rust/.NET also
   prohibited outright by the independence reset).

## Enforcement

`scripts/check-offline.sh`:

- Scans `Makefile`, `scripts/`, `bootstrap/`, `library/`, `compiler/`, `tests/`,
  `.github/` executable files (`*.sh`, `*.c`, `*.h`, `Makefile`, `*.mk`,
  `*.yml`, `*.yaml`) for `curl`/`wget`, `git clone|fetch|pull|push`,
  `npm install|ci`, `pip install`, `dnf install`, `apt(-get) install`.
- Asserts the manifest resolver contains no socket/HTTP calls.
- Supports `--scan-file F` for self-testing; returns 7 on violation.

`tests/cli/run.sh` exercises the guard on clean input (expect 0) and on a
`curl` file and an `npm install` file (expect 7), so the policy check is itself
tested rather than merely asserted.

`make check-independence` now depends on `make check-offline`.

## Non-claims

- No registry, lockfile, semver solver, or transitive dependency graph exists.
- The manifest format currently has no `[dependencies]` section.
- "Offline" here means the *active build/test graph* invokes no network
  fetchers; it is not a sandbox that prevents a user from running other tools.
