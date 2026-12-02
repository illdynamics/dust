# S02 Scaffold Report

Date: 2026-11-30. Status: **verified except host sanitizer runtime**.

Verified:
- Strict C11 build (`-Wall -Wextra -Wpedantic -Werror`) via `make CC=cc bootstrap`.
- Real `--help`/`--version`, source loading with UTF-8/NUL checks, byte spans,
  LF/CRLF/CR line maps, structured diagnostics with snippets, negative CLI exits.
- 6 source tests, 6 diagnostic tests, 23+ CLI checks, 42+ E2E checks.
- `make check-independence` rejects prohibited active dependencies.
- Out-of-tree build and a test run with Rust/Cargo absent from `PATH` pass.

Limitation:
- `make test-sanitize` detects and SKIPs because this host's GCC cannot link
  `/usr/lib64/libasan.so.8.0.0` or `/usr/lib64/libubsan.so.1.0.0`. CI provides a
  stricter environment; local sanitizer execution remains unverified.
