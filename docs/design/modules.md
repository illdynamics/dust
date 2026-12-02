# Modules, imports and visibility (S19-T02b7 design)

Status: IMPLEMENTED (2026-12-01) for cross-module **functions** (S19-T02b7a..f
verified; 14/14 suites, E2E 162). The loader, parser, namespaced checker, HIR/DIR
merge, `$`->`__` C mangling and CLI pipeline are live. Cross-module structs,
enums, constants and non-scalar export ABI remain deferred as listed below.

## Why flat concatenation is rejected

Concatenating files into one flat symbol table would make every non-`pub`
helper visible from every module and would let two modules define the same
private name by accident. That silently weakens visibility (D-0021). Any
implementation must give each module its own namespace and enforce `pub` at
resolution.

## Syntax (v1)

```
// math.dust
module math;

pub fn add(a: i32, b: i32) -> i32 { return a + b; }

fn hidden(x: i32) -> i32 { return x; }   // not importable

// main.dust
module main;
import math;

fn main() -> i32 {
    return math.add(2, 3);
}
```

- `module NAME;` is optional; when absent the module name is the file stem.
- `import NAME;` appears after the optional module declaration. v1 resolves
  `NAME.dust` in the same directory as the importing file. Dotted paths and
  package-relative imports are later work.
- Cross-module references are always qualified: `math.add(...)`,
  `math.Point`, `math.Flag.On`. Unqualified imported names are **not** injected
  in v1 (avoids ambiguity and accidental shadowing).
- Only `pub` items are importable. `pub` on a non-item or inside a function is
  rejected.

## Identity and mangling

Internal symbol keys are `module$item`. The `$` byte cannot appear in a Dust
identifier (the lexer rejects it), so no source program can forge an internal
key. The C11 backend mangles `$` to `__`:

| Internal | Emitted C |
|---|---|
| `math$add` (fn) | `dust_fn_math__add` |
| `math$Point` (struct) | `math__Point` |
| `math$Flag` (enum) | `math__Flag` |

The root module's `main` is special: it keeps the internal name `main` so the
existing entry-point lowering (`dust_fn_main`) and C `main` wrapper keep
working. No imported module may export a function named `main`.

## Loader

1. Start from the root file. Parse it; derive its module name.
2. For each `import`, resolve `same-dir/NAME.dust`, parse, compare the declared
   module name with the import (mismatch is an error).
3. DFS with three states per module (unseen / loading / done) to detect cycles.
   A cycle is an error with the import path printed.
4. Reject duplicate module names even if the paths differ.
5. Missing files, unreadable files, invalid UTF-8 and parse errors are reported
   against the importing file's import span with a note on the target path.

## Checker

Two passes over the loaded module set:

1. **Export pass**: for each module, resolve `pub` item signatures (functions,
   structs, enums, constants) into a global export table keyed by
   `module$item`. Non-`pub` items are absent from this table.
2. **Body pass**: check each module with:
   - its own symbols visible unqualified under the module prefix;
   - builtins as today;
   - qualified `mod.item` resolved only through the export table;
   - a private item reached through `mod.item` produces `E3030` (private),
     naming the item and module.

Diagnostics: `E3030` private item, `E3031` unknown module, `E3032` import
cycle, `E3033` duplicate module name, `E3034` module/name mismatch.

## HIR/DIR and codegen

- All modules are lowered into one `DustHirProgram` / `DustDirProgram`. This is
  not separate compilation; there is no module ABI yet.
- Function/struct/enum names carry the `module$item` key through HIR and DIR.
- `emit_function_name` and C type-name emission replace `$` with `__`.
- Cross-module calls lower exactly like local calls, using the mangled callee.
- DIR verification additionally rejects duplicate mangled names.

## CLI

- `check`, `build`, `run`, `emit`, `format` accept the root file and load its
  imports automatically.
- `build` compiles the single merged translation unit; output naming is
  unchanged.
- A future `--module-root DIR` flag may change resolution roots; not v1.

## Tests (acceptance for S19-T02b7)

- Positive: two-file program prints the expected result; nested import
  (`main -> a -> b`) works.
- Negative: calling a non-`pub` function via `mod.hidden` fails `E3030`; a
  cycle fails `E3032`; duplicate module names fail `E3033`; importing a missing
  file fails with an import-span diagnostic; `main` cannot be exported.
- Determinism: repeated builds emit identical C.
- No flat concatenation: a private name must not be resolvable from another
  module, even when unqualified.

## Deferred

- Dotted paths, package manifests, re-exports, `use` aliases, selective
  imports, separate compilation, a binary module format, and hot-patching.
- Generic items across modules (depends on S10 implementation).
- Cross-module structs/enums/constants. Only cross-module `pub` **functions**
  are resolved in v1.
- `export fn` and `extern fn` keep their exact C name, so they are not reachable
  through a qualified `mod.item` Dust call in v1 (they exist for the C ABI).
- A `pub export fn` is currently emitted under its exact C name only; making it
  both C-exported and Dust-importable is future work.
