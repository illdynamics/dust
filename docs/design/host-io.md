# Capability-scoped host I/O and argv (S19-T02b6 / S09-T03)

Status: **implemented for the `host` profile** (2026-12-01).

## Authority model

The seed has two explicit capability types:

- `FsCap` — authority to read/write host files.
- `ArgsCap` — authority to inspect process arguments.

They are distinct, nominal, opaque types. There is no builtin file or argv
operation that omits a capability parameter. A program must ask for authority
explicitly:

```dust
let fs: FsCap = cap_fs();
let args: ArgsCap = cap_args();
```

`cap_fs()` and `cap_args()` are the acquisition boundary. They mint a token for
the host environment. This is a **token/API-shape boundary**, not an OS sandbox:
the process still has the host's ambient permissions. The guarantee implemented
today is "no ambient file/argv access through the Dust builtin surface"; OS-level
confinement, attenuating/revocable capabilities, and effect typing are later
work (S11).

## Builtins

| Builtin | Signature | Behavior |
|---|---|---|
| `cap_fs` | `() -> FsCap` | Acquire file capability token |
| `cap_args` | `() -> ArgsCap` | Acquire argv capability token |
| `fs_write` | `(FsCap, str, str) -> i32` | Write bytes to a host path; 0 or negative error |
| `fs_read_print` | `(FsCap, str) -> i32` | Read a host file and write its bytes to stdout; 0 or negative error |
| `fs_read` | `(FsCap, str) -> Buf` | Read a whole host file into an owned `Buf` (1 MiB cap); on any error returns a `Buf` with `buf_is_err` true |
| `args_count` | `(ArgsCap) -> i32` | Number of process arguments, including argv[0] |
| `args_str` | `(ArgsCap, i32) -> str` | Borrow an argument; out-of-range yields an empty `str` |

Error codes return negative `i32` values: `-1` open failure, `-2` allocation
failure, `-3` read/write failure, `-4` close failure. They are not yet a
structured error enum.

`fs_read` cannot return a negative code because its result is a `Buf`. It uses
a documented sentinel instead: on open/alloc/read/close failure or a file over
the 1 MiB cap it returns a `Buf` whose `len` is `(size_t)-1`; `buf_is_err(b)`
tests this. A successfully read empty file is a valid `Buf` with `len == 0`.

## Lifetime and ownership

- `args_str` returns a borrowed `str` valid for the process lifetime. It must
  not be freed.
- `fs_read_print` streams through a bounded 4096-byte buffer; it does not
  allocate a whole-file object.
- `fs_read` returns an owned `Buf` the caller must `buf_free`; the read is
  capped at 1 MiB and fails rather than truncating silently.
- `fs_write` copies the provided bytes and returns. It does not transfer
  ownership of the `str`.
- Paths are byte strings copied into a NUL-terminated buffer. An embedded NUL in
  a path truncates the C string; documented limitation until a length-aware OS
  adapter exists.

## Profiles

These builtins require the `host` runtime profile (`stdio`, file APIs, process
startup arguments). `emit --profile core|alloc` rejects a program that uses them
with `E9003`, before emitting an unbuildable freestanding unit.

## Verification

- E2E `tests/e2e/host_io.dust`: argc, out-of-range argv borrow, write then
  read-print round trip (`1 / | / 0 / cap-file / 0`).
- CLI `run` forwards program arguments; `tests/e2e/argv.dust` prints argc and
  argv[1].
- Negative: `tests/cli/fixtures/fs_without_cap.dust` fails type checking with
  `E3006` because it passes `0` where `FsCap` is required.
- Negative: `emit --profile core|alloc` on `host_io.dust` or `fs_read.dust`
  fails with `E9003`.
- E2E `tests/e2e/fs_read.dust`: write, read into `Buf`, length/content check,
  and a missing-file read that `buf_is_err` reports.
