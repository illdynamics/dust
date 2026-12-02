# Result / Option Explicit Error Enums (S19-T02b4)

Status: VERIFIED (2026-12-01). This bootstrap slice adds the postfix `?`
("try") operator over user-declared, monomorphic result enums. Full generic
`Option<T>`/`Result<T,E>` builtins remain deferred until the S10 generics
baseline; this document records the conservative, verified monomorphic
equivalent and its exact typing rules.

## Why monomorphic first

The compiler does not yet have generics/shape polymorphism (S10). A builtin
`Result<T,E>` would require a generic type system, so this slice defines a
language rule over ordinary two-variant enums that users declare themselves:

```dust
enum Res {
    Err(i32),   // variant 0 = the error/short-circuit arm
    Ok(i32),    // variant 1 = the success/value arm
}

fn step(v: Res) -> Res {
    let x: i32 = v?;   // if v is Err(e), return Res::Err(e); else bind Ok payload
    return Res::Ok(x + 1);
}
```

This is the `Result<T,E>` shape without needing `T`/`E` parameters. `Option`
(none/some) is intentionally not covered in this slice because its unit error
variant (`None`) is a different shape; it will be added with generics or a
documented unit-error extension.

## Exact `?` rules

`operand?` type-checks only when all of the following hold:

1. The operand's type is an enum with exactly two variants.
2. Both variants have exactly one payload:
   - variant 0 (error) payload type `E`;
   - variant 1 (success) payload type `T`.
3. The enclosing function's return type is an enum whose variant 0 has exactly
   one payload of type `E` (the error types must match). The function's success
   variant is not constrained by `?`; it is produced by ordinary `return`.

Semantics, evaluated once:

- evaluate the operand to a temporary;
- if its tag equals 0 (error), extract the variant-0 payload and return
  `ret_enum::variant0(payload)`;
- otherwise extract the variant-1 payload of type `T`; the whole expression has
  type `T` and continues in the current block.

`?` is an expression, so it can nest and appear in binary/call/array/etc.
subexpressions; each short-circuit path returns immediately.

## Diagnostics

New code `E3024` (`DUST_E_BAD_TRY`) covers non-enum operands, wrong variant
count, non-single-payload variants, use in a non-result function, mismatched
error payload types, and use inside a constant initializer (where `fc == NULL`).

## Lowering

No new DIR instructions were added. `?` lowers to an existing-instruction
pattern over `store`, `enum.tag`, `const.int`, `binary ==`, `branch`,
`enum.payload`, `enum.make`, `load`, and `return`. The operand is stored into a
hidden slot so both arms can read it without violating the DIR cross-block
temporary rule; the success payload is stored into a second hidden slot and
loaded in the join block, giving a verifier-safe value result. This is why
`lower_expr` was changed to thread `LowerFlow *` (control-flow expressions now
update the current block), and `lower_while` branches from the post-lowering
block rather than a stale `cond_block`.

## Limitations

- `Option`-style unit error variants are rejected by design in this slice.
- Payload types remain the existing scalar subset (bool, integers, static
  `str`); non-scalar/aggregate payloads are still deferred.
- No `for`/`?` interaction and no auto-`From`-style error conversion; the error
  payload type must match exactly.

## Verification

- `make CC=cc test` -> 9/9 suites (checker 37 incl. try_operator/try_errors,
  parser 25 incl. try_ast, E2E 113 incl. results/results_error).
- `make check-independence` -> PASS.
- Clean out-of-tree `BUILD_DIR=/tmp/... bootstrap` -> OK.
