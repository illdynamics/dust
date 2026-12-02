# Project manifest (`dust.toml`) — design (S14-T01)

Status: **implemented and verified (S14-T01/T02, 2026-12-01)** for a
dependency-free TOML subset. `dustc-bootstrap manifest FILE` parses, validates
and resolves a project; `create`, `run`, and `test` still take explicit paths.

## Schema (first cut)

```toml
[package]
name = "demo"          # required; Dust identifier
version = "0.1.0-alpha" # required; semantic-ish string
edition = "2026"       # optional; reserved
profile = "host"       # optional; host|core|alloc (default host)

[targets]
main = "src/main.dust"             # required for a runnable project
tests = ["tests/smoke.dust"]       # optional; each entry is a program
```

## Validation rules

- `name` must be a Dust identifier (`[A-Za-z_][A-Za-z0-9_]*`, 1..64 chars).
- Paths are relative to the manifest directory; absolute paths are not allowed.
- `profile` must be one of `host`, `core`, `alloc`.
- Unknown keys are reserved for future use and ignored until a parser exists.
- Duplicate targets/keys are errors once a parser exists.
- A project must not silently overwrite existing files: `create` refuses an
  existing directory.

## Scaffold produced by `dustc-bootstrap create NAME`

```
NAME/
  dust.toml
  .gitignore          # build/
  README.md
  src/main.dust       # prints hello, returns 0
  tests/smoke.dust    # prints smoke ok, returns 0
  build/              # reserved output directory
```

## Commands

- `create NAME` — scaffold a buildable project; exit 4 and refuse if it exists.
- `run FILE [ARGS...]` — build `FILE` to the default output, execute it, forward
  `ARGS`, and return the child's exit status.
- `test [DIR]` — build and run every `*.dust` program in `DIR` (default
  `tests`); each must exit 0. Reports `N passed, M failed`.

## Parser and resolver (implemented)

`bootstrap/c11/src/manifest.c` implements `dust_manifest_parse`,
`dust_manifest_load_file`, and `dust_manifest_resolve_path`.

- Supported syntax: `[package]` and `[targets]` sections; basic quoted strings
  with `\" \\ \n \t \r` escapes; arrays of strings; `#` comments; LF, CRLF and
  a leading UTF-8 BOM.
- Unknown keys and unknown sections are reserved and ignored. Duplicate known
  sections/keys, malformed strings/arrays, invalid UTF-8/NUL, and malformed
  section/key lines are `E4101`.
- Required: `package.name`, `package.version`, `targets.main`. `profile`
  defaults to `host`. `edition` and `tests` are optional.
- Names must be Dust identifiers (1..64 chars). Target paths must be
  project-relative, may not start with `/` or `~`, and may not contain a `..`
  component or empty path component.
- `dust_manifest_resolve_path` joins the manifest directory and a relative
  target with checked allocation. It performs no shell, environment or network
  expansion. Resolution remains local/offline in v1.
- `create` parses the manifest it writes before reporting success.

## Verification

- `tests/unit/test_manifest.c`: 8 tests (full/minimal/CRLF+BOM/comments and
  unknown keys/invalid name/missing required/unsafe paths/duplicates and syntax/
  path resolution).
- CLI suite: `manifest` accepts valid/minimal/unknown-key manifests and rejects
  9 malformed fixtures with `E4101`; a missing file is `E4102`; usage errors
  exit 2. CLI 78 -> 117 checks.
- Verify: `make CC=cc test TEST_FILTER=test_manifest` and `make CC=cc test`.

## Limitations

- `run`/`test` still take explicit paths and do not read `dust.toml` yet.
- Dependencies, lockfiles, vendoring, registry resolution and a `std` profile
  are S14-T03/S14-T05 or later.
- Tests are whole programs, not an assertion harness.
