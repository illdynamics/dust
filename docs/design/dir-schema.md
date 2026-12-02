# DIR schema and verifier (S07-T02/S07-T03)

Status: **verified for the current typed subset** (S07-T02a/T02b/T03a/T03b).
DIR is a real middle-end path, not a placeholder. S07-T04 optimization passes
remain unimplemented.

## Position in the pipeline

```text
Dust source -> lexer -> parser/AST -> checker -> typed HIR
            -> HIR-to-DIR lowering -> DIR verifier -> DIR dump
            -> C11 emitter (currently still consumes typed HIR) -> cc -> native
```

`build` **fails closed** if DIR lowering or verification fails; it does not
invoke `cc` and writes no executable. The C11 emitter still reads typed HIR, so
consuming DIR directly in S08 is the next backend integration task. This is
recorded explicitly to avoid claiming a completed DIR backend.

## Data model

- A **program** owns an ordered list of functions and a struct table (name +
  ordered field names/types); structs are nominal and referenced by table id.
- A **function** owns:
  - typed parameters (`DustDirParam`), each with an entry-block value id;
  - named **slots** (`DustDirLocal`) for locals and parameter storage;
  - typed **values** (`DustDirValue`) produced by parameters or instructions;
  - basic **blocks** (`DustDirBlock`), with `b0` as the entry block.
- A **block** owns instructions and exactly one terminator.
- Every instruction and terminator retains a source `DustSpan`.

Values are SSA-like temporaries. Cross-block state is carried only through
slots: a non-parameter value may be used only in the block that defines it.
Parameters are available in every block. This deliberately avoids phi nodes and
gives the verifier a simple, sound def-use rule for the bootstrap subset.

## Instructions

| Kind | Result | Meaning |
|---|---|---|
| `CONST_INT` | yes | integer literal bits + type |
| `CONST_BOOL` | yes | boolean literal |
| `CONST_STR` | yes | static string bytes + length |
| `LOAD` | yes | load a typed slot |
| `STORE` | no | store a typed value into a slot |
| `UNARY` | yes | `not`, `neg`, `bnot` with trap mask |
| `BINARY` | yes | arithmetic/bitwise/comparison/logical with trap mask |
| `CALL` | yes | builtin or user call with typed arguments |
| `INDEX_LOAD` | yes | bounds-checked array element load |
| `INDEX_STORE` | no | bounds-checked array element store |
| `ARRAY_LITERAL` | yes | typed array literal |
| `CAST` | yes | checked integer cast with range-trap mask |
| `STRUCT_LITERAL` | yes | nominal struct literal, values in declaration order |
| `FIELD_LOAD` | yes | load a scalar field from a struct slot |
| `FIELD_STORE` | no | store a scalar value into a struct slot field |
| `ENUM_MAKE` | yes | construct a nominal enum variant with ordered payload values |
| `ENUM_TAG` | yes | read an enum value's 32-bit variant tag |
| `ENUM_PAYLOAD` | yes | read payload field `f` of variant `v` from an enum value |

## Terminators

`RETURN`, `BRANCH`, `JUMP`, `TRAP`, `UNREACHABLE`. `NONE` is invalid in a
finished function. Every created block receives a terminator, including
unreachable merge/exit blocks (`UNREACHABLE` or an unreachable jump).

## Trap mask

`DUST_DIR_TRAP_*` is a bit mask:

- `OVERFLOW`, `UNDERFLOW` for checked integer arithmetic and signed negation;
- `DIV_ZERO` for `/` and `%`;
- `SHIFT_RANGE` for shifts;
- `BOUNDS` for indexed access;
- `EXPLICIT` for explicit trap terminators.

The verifier requires exact masks for the current lowering rules, so a
transformation cannot silently drop a check.

## Lowering rules

- `let`/`var` initialize a slot; compound assignment lowers to load, checked
  binary operation, then store.
- Indexed assignment lowers to `INDEX_STORE`; compound indexed assignment uses
  `INDEX_LOAD` + `BINARY` + `INDEX_STORE`.
- `if` creates then/else/merge blocks and a `BRANCH`; fall-through branches jump
  to the merge block. Merge reachability is the logical OR of branch
  reachability.
- `while` creates condition/body/exit blocks. `continue` targets the condition
  block; `break` targets the exit block.
- `loop` creates body/exit blocks. `continue` targets the body header; `break`
  targets the exit. If no `break` is reachable, the exit is marked unreachable.
- `return` terminates the current block.
- Arguments, array elements, and struct field initializers are lowered
  **before** their consuming instruction, preserving textual def-before-use.
- Struct-field assignment lowers to `FIELD_STORE`; field reads lower to
  `FIELD_LOAD`. Struct literals store initializer values in declaration order
  regardless of source order.
- Payload enum construction lowers to `ENUM_MAKE`; unit-only enums retain the
  legacy `CONST_INT` tag path. Payload-enum `match` stores the scrutinee once
  in a hidden enum slot, compares `ENUM_TAG` results with variant indices, and
  binds payload fields with `ENUM_PAYLOAD` into arm-local slots.

## Verifier invariants

The verifier rejects malformed DIR with stable diagnostic `E5002`:

- null/missing functions, slots, blocks, values;
- `b0` not the entry block;
- block ids not matching their index;
- missing terminators;
- invalid block targets;
- invalid, missing, duplicate, or cross-block value definitions;
- results that do not match their value metadata or instruction type;
- slot/load/store type mismatches;
- illegal operand types and operator categories;
- exact trap-mask mismatches and unknown trap bits;
- user-call arity/type/return mismatches and invalid builtin calls;
- indexed access with the wrong array length, non-integer index, wrong element
  type, or missing bounds trap;
- array literal length/element type mismatches;
- struct literal/field ids or field indices out of range, wrong field counts,
  and field value/type mismatches;
- enum ids, variant indices, payload counts/types, tag result types, and
  payload field indices/result types out of range or mismatched;
- malformed return/branch/jump/trap/unreachable terminators;
- duplicate function names.

Tests craft malformed DIR directly (not only by corrupting lowered output) in
`tests/unit/test_dir.c`.

## Evidence

```sh
make CC=cc test TEST_FILTER=test_dir      # 29 DIR tests
build/dustc-bootstrap dir examples/hello.dust
make CC=cc test                           # 9/9 suites
make check-independence                   # PASS
```

Observed on 2026-11-30: DIR tests 23/23, CLI 34 checks, E2E 82 checks, B1 5
checks, total 9/9 suites. The `dir` command on hello prints `dir-program
functions=2`; the control-flow dump shows `br`/`jmp`, slots, and
`traps=overflow`.

## Passes (S07-T04) and backend (S08-T08)

`dust_dir_run_passes` verifies the input, then runs in fixed order:

1. constant folding (`dust_dir_fold_constants`) using Dust checked integer
   semantics: signed/unsigned overflow, unsigned underflow, division/remainder
   by zero, signed MIN/-1, shift range, arithmetic right shift. Trapping or
   non-representable operations are left intact; folded instructions keep spans
   and carry no trap bits;
2. structural unreachable-block removal (`dust_dir_remove_unreachable_blocks`)
   from `b0`, repairing branch/jump targets, value block ids and compacting both
   block and value ids deterministically;
3. dead-code elimination (`dust_dir_eliminate_dead_code`): removes only pure
   unused temporaries (constants, loads, array literals, non-trapping unary/
   binary) and redundant self-stores `store s <- load s` with no intervening
   write. Stores, calls, indexed accesses and any operation carrying traps are
   retained.

The verifier runs before and after every pass. `E5004` reports internal pass
failure. The active C11 emitter consumes the verified DIR; the legacy HIR
emitter is retained as reference only.

## Not yet done

- Advanced passes: GVN, constant branch specialization, liveness-based dead
  store elimination, inlining.
- Ownership/region/effect annotations in DIR (S06/S11 dependencies).
