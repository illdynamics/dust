# Byte buffers (`Buf`) — S09-T02 + S19-T02b5

Status: implemented and verified 2026-12-01.

## Why

Reaching a Dust-written compiler needs dynamic text accumulation (token text,
diagnostic fragments, emitted C chunks) without a tracing GC and without a
hidden allocator. `Buf` is the first heap-using core type and the first proof
that the explicit `alloc` runtime profile works from Dust source end to end.

## Language surface

`Buf` is a builtin value type (like `str`) representing `{ptr, len, cap}`. It is
passed **by value** in this first cut; the value carries a borrowed pointer.

Builtin functions (no method syntax yet):

| Function | Signature | Notes |
|---|---|---|
| `buf_new()` | `() -> Buf` | empty, no allocation |
| `buf_push(b, byte)` | `(Buf, u8) -> Buf` | returns possibly-reallocated buffer |
| `buf_len(b)` | `(Buf) -> usize` | current length |
| `buf_get(b, i)` | `(Buf, usize) -> u8` | bounds-checked; traps out of range |
| `buf_set(b, i, byte)` | `(Buf, usize, u8) -> Buf` | random-write; grows and zero-fills gaps |
| `buf_as_str(b)` | `(Buf) -> str` | borrowed view, no copy |
| `buf_free(b)` | `(Buf) -> ()` | releases the backing store |

Usage requires reassignment because `buf_push` returns the updated value:

```dust
var b: Buf = buf_new();
b = buf_push(b, 65);
print_str(buf_as_str(b));
buf_free(b);
```

## Representation and lowering

```c
typedef struct dust_buf { unsigned char *ptr; size_t len; size_t cap; } dust_buf;
```

- Initial capacity is 0; the first push grows to 8.
- `dust_rt_grow_cap(cap, need)` doubles from the current capacity (minimum 8)
  and clamps to `need` on `size_t` overflow. Growth is deterministic.
- Growth uses `dust_rt_realloc`; a `NULL` result frees the old storage and
  traps `"out of memory"` (no leak, no silent continue).
- `buf_get` traps `"buffer index out of bounds"`.
- Helpers are emitted for `host` and `alloc` profiles only. `Buf` in a `core`
  unit is rejected by the compiler with `E9003`: core has no allocator.

## Profiles

- `host`: allocator hooks are wrappers over the selected standard allocator.
- `alloc`: allocator hooks are `extern`; the embedding environment supplies
  them. The generated unit references no libc heap/OS symbol.

## Honest limits (current)

- No ownership/drop: `buf_free` is explicit; using a freed buffer is not
  prevented yet (S06).
- No reference/`&mut`, so mutation is value-in/updated-value-out.
- No `Option<Buf>`/generic containers yet.
- `buf_get` returns a byte; there is no `buf_set` or bulk append yet.
- Not thread-safe; no capability scoping yet.

## Verification

- `tests/unit/test_checker.c`: `buffer_types`, `buffer_errors` (39 total).
- `tests/e2e/buffers.dust`: 20 pushes across a growth boundary, contents,
  `buf_as_str` print; `tests/e2e/buffer_bounds.dust`: bounds trap exit 101.
- `scripts/check-alloc-profile.sh`: emits `buffers.dust` under `alloc`,
  proves no libc symbols, compiles `-ffreestanding`, links against
  `tests/runtime/alloc_hooks.c`, runs and matches output.
- `emit --profile core` on a buffer program fails with `E9003` (exit 1).
