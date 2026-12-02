# Seed-Compiler Migration Source

Status: placeholder boundary only; no `.dust` compiler code yet.

Future B2 compiler sources belong under `compiler/` (this directory may hold
seed-subset bootstrap utilities first). They must implement source management,
diagnostics, lexing, parsing, checking, ownership/regions, HIR/DIR, verification,
C11 lowering, and the driver. Empty directories are not implementation evidence.
