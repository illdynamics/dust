# Runtime profiles (`host` / `core` / `alloc`)

Status: S09-T02 implemented and verified 2026-12-01. `std` remains TODO.

## Purpose

A Dust translation unit is lowered to C11 with an explicit runtime boundary.
The profile decides which runtime symbols the generated unit may reference. The
compiler never assumes a hidden allocator or OS: unsupported facilities must be
selected deliberately.

## Profiles

### `host` (default)

- Generated unit includes `<stdio.h>`, `<stdlib.h>`, `<string.h>`, `<inttypes.h>`.
- `dust_rt_trap` prints to stderr and exits 101.
- `dust_rt_print_*` use stdio.
- Allocator hooks are **explicit wrappers over the selected standard
  allocator**: `dust_rt_alloc`/`dust_rt_realloc`/`dust_rt_free` are `static
  inline` wrappers over `malloc`/`realloc`/`free`. Selecting `host` is the
  deliberate "use the OS process + standard allocator" choice.
- The only profile that can be linked directly into a host executable today.

### `core` (freestanding-friendly, no heap)

- Includes only `<stdbool.h>`, `<stddef.h>`, `<stdint.h>`.
- Declares `dust_rt_trap` and `dust_rt_print_*` as `extern` hooks supplied by
  the embedding environment.
- References **no** libc heap or OS symbols.
- Provides **no allocator**. A program that allocates cannot be built for
  `core`; this is intentional.
- Verified by `scripts/check-core-profile.sh` (generated-C symbol audit +
  `-ffreestanding` object compile) and `scripts/check-freestanding.sh`
  (object undefined-symbol allowlist + link/run against
  `tests/freestanding/core_hooks.c`).

### `alloc` (freestanding-friendly, explicit optional allocator)

- Includes only `<stdbool.h>`, `<stddef.h>`, `<stdint.h>`.
- Declares the same `core` hooks, plus the explicit allocator interface:
  - `extern void *dust_rt_alloc(size_t size);`
  - `extern void *dust_rt_realloc(void *ptr, size_t size);`
  - `extern void dust_rt_free(void *ptr);`
- Provides the pure inline growth policy helper
  `dust_rt_grow_cap(cap, need)`: start at 8 elements, double, clamp to `need`
  on `size_t` overflow. Deterministic across runs.
- `dust_rt_alloc` returns `NULL` on exhaustion; callers must handle it (buffer
  operations will trap with a stable message rather than silently continuing).
- No hidden allocator: the embedding environment must supply the hooks.
- Verified by `scripts/check-alloc-profile.sh`: marker, interface symbols,
  forbidden-symbol scan, `-ffreestanding` object compile, and a native
  link+run of the freestanding unit against `tests/runtime/alloc_hooks.c`.
  S09-T05 adds the CORE object undefined-symbol audit and link/run boundary.

## Contract summary

| Profile | stdio/OS | print/trap | allocator | linkable standalone |
|---|---|---|---|---|
| `host` | yes | inline stdio | std allocator wrappers | yes |
| `core` | no | extern hooks | none | no (needs hooks) |
| `alloc` | no | extern hooks | extern hooks | no (needs hooks) |
| `std` | TODO | TODO | TODO | TODO |

## Verification commands

```sh
make CC=cc test
make check-runtime-profile      # core + freestanding + alloc audits
make check-freestanding         # CORE undefined symbols + link/run hooks
make check-alloc-profile
```
