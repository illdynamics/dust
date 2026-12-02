# M3 First Native Dust Program Report

Date: 2026-11-30. Status: **M3 verified for the scalar/static-string subset**.

Pipeline exercised:
`source → lexer → parser/AST → scalar checker → typed HIR → deterministic C11 →
native cc/linker → executable`.

Evidence:
- `make CC=cc test` passes unit, CLI, E2E, and B1 suites.
- E2E builds and runs hello, arithmetic, all scalar widths, bitwise/shift,
  constants, string parameters/escapes, unit main, exit codes, signed/unsigned
  helpers, and runtime overflow/division traps.
- Generated C is deterministic and contains no prohibited runtime reference.
- Native executables do not link Rust/Cargo/CoreCLR libraries (host `ldd` scan).
- `build FILE [-o OUT]` writes the executable atomically and retains `OUT.c`.
- A Rust/Cargo-free `PATH` run passes the same suite.

Not covered by M3:
- Structs/enums as values, arrays/slices, `if`/`while`/`match`.
- Region/ownership checking, generics, effects, components, C FFI declarations.
- MCU/freestanding targets or performance measurements.


## Post-M3 expansion (still not M4/MH)

After the M3 gate, the same vertical slice was extended with structured control
flow (`if`/`else`, `while`, `loop`, `break`, `continue`, scopes/shadowing) and
one-level fixed arrays (literals, by-value parameters/returns, mutation, and
runtime bounds traps). These are verified by the current 8/8 suite. M4 remains
incomplete because usable structs/enums, `match`, slices, `Result`-style errors,
FFI, packages, and broader core-library work are absent.
