# Dust Language Specification

Status: **draft, revision 0.1, release v0.1.0-alpha**, reconciled with master
prompt revision 2.0.
This document defines the supported initial subset and explicitly marks planned
or unsupported features. Implemented behavior is listed in `STATUS.md`.

## 1. Identity and goals

Dust is a native ahead-of-time systems language for constrained devices. Its
long-term research pillars are shape-polymorphic code generation, region-
inferred memory with explicit safe fallbacks, effect/capability modularity, and
content-addressed Micro-AOT components. The first implementation prioritizes a
sound, small vertical slice over unverified research claims.

Non-goals for the initial subset: tracing-GC semantics, hidden exceptions,
unrestricted compile-time execution, dynamic hot-patching, a trait solver, and
claims of memory safety or MCU readiness without tests.

Profiles: `host` (self-contained POSIX host), `core` (freestanding-friendly
extern runtime hooks), `alloc` (`core` + explicit optional allocator hooks),
and `std` (libc standard library, distinct profile name but same host
facilities as `host`). `core`/`alloc`/`std` are the three M5 profile
boundaries and are audited by `make test` (core/alloc/freestanding/std checks).
Only `host`/`std` link a host executable directly today; `core` and `alloc`
units compile freestanding for an embedding environment that supplies hooks,
and a concrete aarch64 freestanding ELF cross-build is audited by
`scripts/check-cross-freestanding.sh`.

## 2. Source model

- Source files use the `.dust` extension and must be valid UTF-8.
- A source file is a byte sequence. Every span is a half-open byte range
  `[start, end)`. Spans are retained through all implemented compiler stages.
- Line and column are 1-based. Initial columns are byte columns. LF, CRLF, and
  lone CR terminate lines.
- EOF has a valid zero-width span at the byte length of the file.
- Diagnostics never silently skip malformed bytes.

## 3. Lexical structure

### 3.1 Whitespace and comments

ASCII space, tab, LF, CR, and form feed separate tokens. `//` starts a line
comment. `/* ... */` is a block comment; block comments nest, and an unterminated
comment is an error. Comments do not produce tokens.

### 3.2 Identifiers and keywords

An identifier begins with ASCII `A-Z`, `a-z`, or `_` and continues with those
characters or digits. Non-ASCII identifier characters are reserved for a future
decision and currently produce a lexical error.

Reserved keywords:

```text
as break capability const comptime continue effect else enum export extern false fn
for if impl import in let loop match module mut pub return self struct true
type unsafe use var while
```

Reserved for future use but lexed as keywords: `capability`, `comptime`,
`effect`, `impl`, `import`, `mut`, `self`, `type`, `unsafe`, `use`.
`export` is active only as a function modifier: `export fn` emits a
C-callable wrapper (scalar/unit ABI; see `docs/design/ffi.md`).
The initial grammar does not accept all reserved keywords.

### 3.3 Integer literals

- Decimal: `0`, `42`, with `_` separators between digits.
- Hexadecimal: `0x2A`, `0X2A`.
- Binary: `0b1010`.
- Octal: `0o52`.
- Separators may not lead, trail, or repeat. A base prefix needs at least one
  digit. Integer overflow detection occurs during parsing when a literal is
  converted to a type; the lexer preserves spelling and radix.
- Suffixes are not part of the initial subset.

### 3.4 Floating literals

Decimal forms such as `1.5`, `1.5e2`, `1e-3` are tokenized. Floating-point
arithmetic/code generation is not part of the first native slice.

### 3.5 Character and string literals

Strings use double quotes; characters use single quotes. Escapes:

```text
\n \r \t \\ \" \' \0 \xNN \u{HEX}
```

Raw newlines inside string/character literals are errors. Invalid escapes,
malformed Unicode escapes, and unterminated literals produce span-correct
diagnostics. Strings are byte sequences in this subset.

### 3.6 Operators and punctuation

```text
( ) { } [ ] , ; : :: . .. ..= -> => ? @ # _ 
+ - * / % & | ^ ! ~ = == != < <= > >= << >>
&& || += -= *= /= %= &= |= ^= <<= >>=
```

Multi-character tokens use longest match. `&` and `&&`, `|` and `||`, and
comparison/assignment forms are distinct tokens. `_` alone is a wildcard token;
`_x` is an identifier.

### 3.7 EOF and invalid bytes

`EOF` is deterministic and carries the file-length offset. Invalid UTF-8 or a
disallowed non-ASCII identifier byte is a diagnostic, never silently skipped.

## 4. Grammar (initial vertical slice)

Notation: `*` zero or more, `?` optional, `|` alternatives. This grammar is the
only authority for the initial parser; grammar changes update this section.

```text
file        := module_decl? item*
module_decl := "module" IDENT ";"?
item        := visibility? (fn_decl | struct_decl | enum_decl | const_decl)
visibility  := "pub"
fn_decl     := "fn" IDENT "(" params? ")" ("->" type)? block
params      := param ("," param)* ","?
param       := IDENT ":" type
type        := "(" ")" | IDENT | "[" type ";" INT "]" | "&" type
struct_decl := "struct" IDENT "{" (field ("," field)* ","?)? "}"
field       := IDENT ":" type
enum_decl   := "enum" IDENT "{" (variant ("," variant)* ","?)? "}"
variant     := IDENT ("(" type ("," type)* ")")?
const_decl  := "const" IDENT ":" type "=" expr ";"

block       := "{" statement* "}"
statement   := let_stmt | var_stmt | return_stmt | if_stmt | while_stmt
             | loop_stmt | break_stmt | continue_stmt | block_stmt
             | expr_stmt | ";"
let_stmt    := "let" IDENT (":" type)? "=" expr ";"
var_stmt    := "var" IDENT (":" type)? "=" expr ";"
return_stmt := "return" expr? ";"
if_stmt     := "if" expr block ("else" (if_stmt | block))?
while_stmt  := "while" expr block
loop_stmt   := "loop" block
break_stmt  := "break" ";"
continue_stmt := "continue" ";"
block_stmt  := block
expr_stmt   := expr ";"

expr        := assignment
assignment  := logic_or (assign_op assignment)?
assign_op   := "=" | "+=" | "-=" | "*=" | "/=" | "%="
logic_or    := logic_and ("||" logic_and)*
logic_and   := equality ("&&" equality)*
equality    := comparison (("==" | "!=") comparison)*
comparison  := bitor (("<" | "<=" | ">" | ">=") bitor)*
bitor       := bitxor ("|" bitxor)*
bitxor      := bitand ("^" bitand)*
bitand      := shift ("&" shift)*
shift       := additive (("<<" | ">>") additive)*
additive    := multiplicative (("+" | "-") multiplicative)*
multiplicative := unary (("*" | "/" | "%") unary)*
unary       := ("!" | "-" | "~" | "&" | "*") unary | postfix
postfix     := primary ("(" args? ")" | "." IDENT | "[" expr "]")*
primary     := INT | FLOAT | STRING | CHAR | "true" | "false"
             | IDENT | "(" expr ")" | block | array_literal
array_literal := "[" (expr ("," expr)* ","?)? "]"

args        := expr ("," expr)* ","?
```

`if`/`else`, `while`, `loop`, `break`, and `continue` are implemented. `else if`
is parsed as a nested if in the else position. `for` and `match` remain
unsupported and produce explicit parse diagnostics. The grammar intentionally
exposes unsupported features rather than accepting them silently.

Newline/indentation are not semantically significant except in comments and
string termination.

## 5. Types and semantics

Implemented value types: `bool`, `i8`, `i16`, `i32`, `i64`, `u8`, `u16`,
`u32`, `u64`, `isize`, `usize`, `str` (immutable static string value), `Buf`
(growable byte buffer backed by the explicit allocator), unit `()`, and
one-level fixed-size arrays `[T; N]` whose element type is an integer or `bool`.
Signed integers use two's-complement bit patterns in the host backend.
Checked arithmetic traps on overflow/underflow, division/remainder by zero,
`MIN / -1`, invalid negation, and shift counts outside `[0, bit_width)`. The
initial backend always uses checked operations; a release wrapping mode is not
selected.

`str` currently represents a pointer/length pair to static literal bytes. It is
Copy in this seed subset and has no mutation, slicing, or comparison operations.
String equality/ordering is rejected. Floating-point and character values are
lexed/parsed but rejected by the typed subset until runtime semantics exist.

Fixed arrays are values with by-value assignment/argument/return semantics in the
seed subset. Array length must be positive and at most `UINT32_MAX`. Literals
use `[e0, e1, ...]`; an expected array type determines element context and length
checking. Indexing requires an integer; `arr[i]` performs a runtime bounds check
using the unsigned index value (negative signed indices therefore fail). A
mutable array local may assign a whole array or an indexed element. Arrays
cannot be compared, nested, or contain strings/aggregates yet. Slices are a
separate non-owning view type (see §5.5).

`let` bindings are immutable after initialization; `var` bindings are mutable.
Assignment is supported only as an expression statement in the typed subset;
nested assignment is rejected. Compound assignment requires an integer target.
Integer literals are context-checked against the declared/expected type;
unsuffixed literals default to `i32` when no context exists. Mixed-width
arithmetic requires an explicit cast. The form `expr as T` converts between
integer types only. Casts are checked at runtime against the full target range
(negative to unsigned, unsigned too large for signed, or narrowing overflow
trap with exit 101). Constant casts are evaluated at compile time and an
out-of-range constant is a diagnostic (`E3017`). Casts bind at the postfix
level, before binary operators.

Booleans do not implicitly convert to integers. Logical operators require
`bool`; arithmetic/bitwise/comparison operators require matching scalar operand
types except context-driven literal adaptation. Equality is supported for
integers and booleans; ordering is supported for integers. Division or remainder
by a compile-time literal zero is a compile error; runtime zero division traps.

Functions have explicit parameter and return types (absence means unit). Calls
must target a named function or builtin; function values are not supported.
Forward calls work within a file. A function with a declared non-unit return
type must contain a return in the current straight-line subset. `main` may
return `i32` or `()` and takes no parameters for a native build; its exit code is
0 for unit and the returned value for `i32`.

Constants have explicit scalar types and deterministic bounds-checked constant
evaluation. Constant expressions support integer/boolean literals, earlier
constants, unary/binary integer and boolean operations; calls and strings are
rejected.

### 5.1 Host print builtins (seed subset)

The host profile currently exposes these compiler-known functions:

```text
print_i32(value: i32) -> ()
print_u32(value: u32) -> ()
print_bool(value: bool) -> ()
print_str(value: str) -> ()
buf_new() -> Buf
buf_push(b: Buf, byte: u8) -> Buf
buf_len(b: Buf) -> usize
buf_get(b: Buf, i: usize) -> u8
buf_as_str(b: Buf) -> str
buf_free(b: Buf) -> ()
```

They lower to the generated runtime's `stdout` operations. They are host-profile
seed facilities, not a claim that all effects/capability checking exists.

### 5.2 Control flow and scopes

Conditions must be `bool`. `while` reevaluates its condition before each
iteration; `loop` is unconditional. `break` and `continue` are valid only inside
a loop and are rejected otherwise. `if` executes its then block or else branch.
A function with a non-unit return type satisfies its return-path requirement
when a return is reached on the straight-line path or when an `if` has an else
branch and both branches return. Loop return-path analysis is conservative: a
loop does not by itself satisfy the requirement.

Blocks introduce lexical scopes. Inner declarations may shadow outer
declarations; duplicate declarations in the same scope are errors. A local
declared in a branch/block is not visible after that block. `let` remains
immutable, `var` mutable.

### 5.3 Arrays

```dust
fn sum3(xs: [i32; 3]) -> i32 { return xs[0] + xs[1] + xs[2]; }
let values: [i32; 3] = [10, 20, 30];
let total: i32 = sum3(values);
```

Array values are copied by value in the seed backend. The length is part of the
type and must match on literals, assignment, arguments, and returns. Index
expressions may have any integer type and are checked at runtime against the
array length; out-of-bounds access traps with exit 101. Only one-level arrays of
integer/bool element types are implemented.

### 5.3 Structs with scalar fields

A struct declaration introduces a nominal type; identity is the declaration, not
the field shape. Two structs with identical fields are distinct types. The
current seed subset permits `bool`, integer, and static `str` fields. Struct
values are constructed with `Name { field: value, ... }`; initializers may
appear in any order, every declared field must be supplied exactly once, and
unknown fields are rejected. Evaluation and storage use declaration order.

A struct local is read with `base.field`; assignment to `base.field` is allowed
only when `base` is a mutable `var` struct local and the operator is plain `=`.
Structs are `Copy` values with by-value argument, return, and assignment
semantics. Constants and functions may use struct types after the declaration
is predeclared. The DIR carries a struct table and `struct`, `field.load`, and
`field.store` instructions; the verifier checks nominal identity, field indices,
and field types.

Unsupported in this slice: nested struct fields, arrays of structs or struct
fields of array/struct/enum type, struct comparison, compound field assignment,
references to fields, and destructuring. Unsupported backend constructs are
rejected with diagnostics rather than silently lowered.

### 5.3 Enums, payloads, and exhaustive match

An enum declaration introduces a nominal type; identity is the declaration.
Variants may be unit variants or carry an ordered payload of scalar types
(`bool`, integers, or static `str`). A value is constructed with the qualified
form `Enum::Variant` or `Enum::Variant(expr, ...)`. Variant names must belong to
a declared enum and are never resolved unqualified.

```dust
enum Shape { Point, Circle(u32), Rect(u32, u32) }

fn area(s: Shape) -> u32 {
    match s {
        Shape::Point     => { return 0; }
        Shape::Circle(r) => { return r * r * 3; }
        Shape::Rect(w, h) => { return w * h; }
    }
    return 0;
}
```

The checker requires constructor payload arity and types to match the
declaration exactly. A pattern may bind payload fields by position:
`Enum::Variant(a, b)`. Binding arity must match the variant, binding names are
scoped to the arm body, and duplicate binding names are rejected. A `match`
statement is exhaustive: every declared variant of the scrutinee enum must
appear exactly once. Unknown or foreign variants, duplicate arms, and missing
variants are rejected (`E3023`, `E3022`). Arms are blocks and `match` itself
yields unit. Enums with scalar payloads are `Copy` and may appear as locals,
parameters, and returns.

Scalar-payload enums lower end to end. An enum with at least one payload
variant preserves nominal identity in DIR; construction lowers to
`enum.make`, tag tests to `enum.tag`, and pattern bindings to `enum.payload`
loads into arm-local slots. The C11 backend emits a tagged-union
`dust_enum_<id>` typedef with a `uint32_t tag` and per-payload-variant structs,
designated-initializer construction, `offsetof` layout assertions, and direct
tag/payload field access. Unit-only enums retain the simpler 32-bit tag
representation. All enum values remain `Copy`; ownership/drop integration is
deferred to S06.

### 5.5 Slices

A slice `[T]` is a non-owning `{ T *ptr; usize len; }` view over a fixed array
or another slice. Syntax: `[T]` for the type; `base[lo..hi]`, `base[lo..]`,
`base[..hi]`, and `base[..]` for slicing, where `base` is an array/slice local
and bounds are integer expressions. Slicing and slice indexing are
bounds-checked (range: `lo <= hi <= base_len`; index: `i < len`) and trap on
violation. Slices are immutable views: elements cannot be assigned through a
slice. A conservative intraprocedural rule forbids a slice value from escaping
the function (returning a slice is rejected, `E3010`). Full region inference is
deferred to S06. Slice elements are limited to scalar integer/bool types in the
current subset.

### 5.6 Result enums and the `?` operator

A monomorphic "result" enum is an ordinary two-variant enum whose variant 0 is
the error arm and variant 1 is the success arm, each carrying exactly one
scalar payload:

```dust
enum Res { Err(i32), Ok(i32) }

fn step(v: Res) -> Res {
    let x: i32 = v?;
    return Res::Ok(x + 1);
}
```

The postfix `?` operator (`expr?`) is an expression. It evaluates its operand
once; if the operand's tag is the error variant (index 0), the function returns
immediately with its own return-enum variant 0 carrying the propagated payload;
otherwise the expression yields the success-variant payload (variant 1). The
rules are enforced statically:

- the operand must be an enum with exactly two variants;
- both variants must have exactly one payload;
- the enclosing function must return an enum whose variant 0 has exactly one
  payload of the same type as the operand's error payload;
- `?` is rejected in constant initializers.

Violations use `E3024`. This is the monomorphic `Result<T,E>` shape; generic
`Option<T>`/`Result<T,E>` builtins and unit-error (`Option`-style) propagation
are deferred to S10. See `docs/design/result-option.md`.

### 5.4 Explicit unsupported features

The checker and backend reject `for`, slice escape/return, references, nested
or aggregate-typed struct fields, non-scalar enum payload fields,
floating/character runtime values, casts to/from non-integer types, FFI
declarations, generics, `comptime`, effects/capabilities, and modules/imports.
Scalar-payload enums and exhaustive `match` statements are supported end to end
as described above. Indexing is supported only for fixed array locals. Rejection
is always a diagnostic, never a silent no-op.


### 5.6 Byte buffers (`Buf`)

`Buf` is a builtin growable byte buffer represented at runtime as
`{ unsigned char *ptr; size_t len; size_t cap; }`. It is a value type passed by
copy; because it carries a borrowed heap pointer, mutation uses a
value-in/updated-value-out convention. Builtins:

```text
buf_new() -> Buf
buf_push(b: Buf, byte: u8) -> Buf
buf_len(b: Buf) -> usize
buf_get(b: Buf, i: usize) -> u8
buf_as_str(b: Buf) -> str
buf_free(b: Buf) -> ()
```

Growth is deterministic: the first push allocates capacity 8; later growth
doubles, clamping to the requested size on `size_t` overflow. Allocation is
performed only through the explicit allocator hooks (see §5.7/§9). Allocation
failure frees the old storage and traps `"out of memory"`. `buf_get` traps
`"buffer index out of bounds"`. `buf_as_str` returns a borrowed view. `buf_free`
is explicit; there is no automatic drop yet (ownership is S06). A `Buf` is only
buildable under the `host` or `alloc` runtime profile; `core` has no allocator
and rejects such a program with `E9003`.

## 6. Ownership, references, and regions (implemented subset, S06)

Implemented ownership increments (S06):

- `Buf` is the only non-Copy owning value in the current subset.
- Non-Copy values move on `let` binding, plain `=` assignment, `own` argument
  passing, consuming builtin calls (`buf_push`/`buf_free`), and return. A moved
  local is unusable until reinitialized; later use emits `E3027`.
- `own` user-function parameters/returns transfer ownership: `fn mirror(b:
  own Buf) -> Buf`. A plain `Buf` parameter is an implicit read-only borrow
  and cannot be moved/consumed (`E3039`). `own` on a Copy type is rejected.
  `own` parameters are mutable so `b = f(b)` value-in/out works.
- A plain `=` assignment to a non-Copy local reinitializes the target and
  moves the source.
- Branch and loop joins are return/break/continue-aware.
- Non-owning views do not escape: returning a slice, a non-literal `str`, or a
  reference is rejected; only string literals may be returned as `str`.
- Shared `&T` borrows coexist; exclusive `&mut T` borrows exclude all other
  borrows and mutation/read of the borrowed binding. Borrows are released at
  the end of the lexical block that took them. `&mut` requires a mutable
  binding (`E3036`); conflicts emit `E3035`; escape emits `E3037`.
- Owned initialized `Buf` locals are dropped automatically at scope exit in
  reverse declaration order, including early return/break/continue paths.
  Explicit `buf_free` still works and prevents a second automatic drop.
- The reference *backend* is still rejected before codegen; reference values
  are checker-level only until DIR/codegen lowering exists.

Still deferred, not implemented:

- Linear value implementation for capabilities (affine `Buf` implemented;
  linear semantics specified in `docs/design/ownership-model.md` and deferred
  to S11).
- Raw pointer/`unsafe` boundary semantics.
- Interprocedural region parameters (`fn f<'a>(...)`).

No safety claim exists for features not yet implemented and tested; these
rules are implemented and exercised by negative tests, not formally proven.

## 7. Effects, generics, modules, and components (planned)

Effects/capabilities, generics/shape sharing, `comptime`, component ABI, content
addressing, and hot-patching are designed extensions. They are **not** accepted
by the initial compiler. Their syntax sketches in the research are non-binding.
No implementation may silently accept these features as no-ops.

Modules begin as a single `.dust` file with an optional single-identifier
`module` declaration. Dotted module names and imports are not yet accepted;
multi-file resolution is planned for S14/S19 prerequisites.

## 8. Errors and runtime behavior

User errors are explicit diagnostics with stable codes and spans. There are no
hidden exceptions. A checked native runtime failure prints `dust trap: ...` to
stderr and exits 101. Out-of-memory during compiler operation is reported as an
internal/operational error; target OOM behavior depends on the selected profile
and is not yet implemented.

## 8.1 CLI and native build contract

```text
dustc-bootstrap lex FILE
dustc-bootstrap parse FILE
dustc-bootstrap hir FILE
dustc-bootstrap dir FILE
dustc-bootstrap check FILE
dustc-bootstrap build FILE [-o OUT]
```

`build` emits deterministic C11, invokes `DUST_CC`, then `CC`, then `cc`
without constructing a shell command, writes the executable atomically on
success, and retains generated C as `OUT.c`. The default output is
`build/<source-stem>`. A failed compile creates no executable. Direct positional
source compilation is not supported; use `check` or `build`.

## 8.2 DIR contract (current seed subset)

Dust IR (DIR) is a typed, block-structured, slot-based middle representation.
The current `build` path lowers every checker-accepted program to DIR, verifies
it, runs the minimal pass pipeline, verifies after each pass, and emits C11 from
the resulting DIR. `dustc-bootstrap dir FILE` performs the same lowering,
verification and passes and prints the deterministic optimized DIR dump. A
verification failure is a compiler failure (`E5002`); an internal pass failure
is `E5004`, not a source acceptance.

- Values are SSA-like temporaries; parameters are available in every block.
  Other values may be used only in the block that defines them.
- Slots carry locals and parameter storage across blocks.
- Every block has exactly one terminator: return, branch, jump, trap, or
  unreachable.
- Instructions and terminators keep source spans.
- Checked operations carry an exact trap mask (overflow, underflow, division by
  zero, shift range, bounds) or are rejected by the verifier.
- The program carries a struct table (name, ordered scalar fields). Struct
  literals, field loads, and field stores retain nominal struct ids.
- Unit-variant enums lower to 32-bit tags (`const.int`), and `match` lowers to a
  hidden `$matchN` tag slot plus an equality/compare branch chain, so no
  cross-block SSA value is reused. Enum identity is enforced before DIR.
- Enums with scalar payloads keep nominal `enum_id` identity in DIR. `enum.make`
  constructs a variant with ordered field values, `enum.tag` reads the tag, and
  `enum.payload` reads a named variant field into an arm binding. The verifier
  checks enum/variant/field ids and payload arity/types.
- The verifier also checks block/value/slot/function ids, definitions and uses,
  types, call arity/signature agreement, array lengths and element types, struct
  ids/field indices/field types, enum ids/variant indices/payload types, and
  return/branch/trap well-formedness.

Passes (fixed order, verifier before and after each): constant folding with
checked Dust integer semantics (never folds trapping/non-representable
operations), structural unreachable-block removal with target/value remapping,
and dead pure-temporary elimination plus redundant self-store removal. Trapping
and effectful operations are never removed. The active C11 emitter consumes
this verified DIR; the legacy HIR emitter remains only as reference code.
See `docs/design/dir-schema.md`.

## 9. Compatibility policy

Before 1.0, grammar/semantic changes are allowed but must update this file, the
decision log, parser/checker/tests, and migration notes. Accepted source from a
previous revision must not silently change meaning: the change is documented or
the old source is rejected with an explicit error. Stable diagnostic codes are
not reused for different meanings.
