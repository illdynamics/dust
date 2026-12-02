# C FFI boundary (S09-T04)

Status: **implemented for audited import declarations** (2026-12-01).
Scope: host C ABI calls from Dust through a closed inventory. Exporting
Dust symbols to C is a documented follow-up, not yet implemented.

## Syntax

```dust
extern fn c_add(a: i32, b: i32) -> i32;
extern fn c_abs(x: i32) -> i32;
```

An `extern fn` declaration has no body and ends in `;`. It introduces a callable
name in the module scope, exactly like a function for call typing and argument
checking.

## Calling convention, layout, and symbol naming

- Convention: the host C ABI (System V AMD64 here). No custom register or
  stack convention is introduced by the seed.
- Types: only fixed-width scalars are in the inventory today. `i8/i16/i32/i64`
  map to `int8_t/int16_t/int32_t/int64_t`; unsigned widths map analogously.
  `bool` maps to C `bool`; `()` maps to `void`.
- Symbol naming: the Dust extern name **is** the C symbol. Extern functions are
  emitted as `extern <ctype> <name>(<ctype>, ...);` and calls use the bare name;
  Dust-internal functions stay `static` and use the `dust_fn_` prefix.
- No C preprocessor macros, varargs, unions, bitfields, function pointers, or
  struct-by-value types are in the inventory yet.
- A `str` value has C layout `{ const unsigned char *ptr; size_t len; }` and is
  not NUL-terminated. It is not currently exposed through the C inventory
  because ownership/lifetime transfer rules are not yet implemented.

## Audited inventory

Foreign calls are allowed only through a closed list checked by name and exact
signature. Current entries:

| Dust declaration | C prototype |
|---|---|
| `extern fn c_add(a: i32, b: i32) -> i32;` | `int32_t c_add(int32_t, int32_t);` |
| `extern fn c_abs(x: i32) -> i32;` | `int32_t c_abs(int32_t);` |
| `extern fn c_min(a: i32, b: i32) -> i32;` | `int32_t c_min(int32_t, int32_t);` |
| `extern fn c_putchar(x: i32) -> i32;` | `int32_t c_putchar(int32_t);` |

Any other name, arity, parameter type, or return type is rejected with
`E3025`. This is deliberate: an unknown extern must not silently become an
ambient escape hatch.

## Safety contract

- FFI declarations are explicit and visible in the source. There is no implicit
  linking of arbitrary C symbols.
- The inventory is the safety boundary. A caller cannot assume C strings,
  pointers, or lifetimes are safe: those categories are not admitted yet.
- Passing ownership across the boundary is not supported. Scalars are copied.
- `unsafe` blocks/effect annotations are not implemented; the current contract
  is "audited scalar calls only".

## Verification

- Parser: `extern fn` AST + missing-semicolon recovery
  (`tests/unit/test_parser.c`).
- Checker: unknown extern and ABI mismatch reject with `E3025`
  (`tests/cli/fixtures/ffi_{unknown,abi_mismatch}.dust`).
- Native E2E: `tests/e2e/ffi.dust` links against `tests/e2e/ffi_host.c`,
  emits the audited prototypes, calls them, and prints `42/7/4`.
- Negative build: an unknown extern produces no artifact.

## Known limitations / follow-ups

- C-callable Dust export is implemented for the audited scalar/unit subset
  (S09-T04b): `export fn name(...)` emits an exact-name non-static wrapper that
  forwards to the `static dust_fn_name` body. `emit FILE --lib` omits the C
  `main` so a C host can link the unit. Rejected with `E3026`: non-scalar
  parameters/returns, `main`, and names beginning with `dust_`. Structs,
  slices, strings, pointers, callbacks and varargs remain unsupported.
- No unsafe wrapper distinction beyond the audited inventory.
- No structs, strings, pointers, callbacks, varargs, or ownership transfer.
- The inventory is compile-time and host-specific; cross-target ABI tables are
  S16 work.
