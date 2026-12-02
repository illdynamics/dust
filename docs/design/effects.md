# Effects and capabilities — design note (S11-T01)

Status: **DESIGN ONLY (2026-12-01)**. No effect syntax is accepted by the seed.
This note fixes vocabulary and contracts for S11-T02..T05. It builds on the
ownership model (`docs/design/ownership-model.md`) and the existing capability
token boundary (`docs/design/host-io.md`).

## Goals

1. Make side effects visible in function signatures so modular code can be
   audited without whole-program analysis.
2. Make authority explicit: a function may perform an effect only if it holds a
   capability witness and declares the effect.
3. Keep reduction static and predictable: handlers lower to ordinary Dust
   calls/data, not hidden exceptions or a tracing runtime.
4. Preserve the seed's current guarantee — no ambient file/argv access — and
   extend it to future hardware/I/O effects.

## Proposed surface (not implemented)

```text
effect FsRead;
effect FsWrite;
effect Console;

capability Fs: FsRead, FsWrite;   // nominal, non-forgeable witness type
capability Args: Console;

fn load(fs: Fs, path: str) -> Buf effects FsRead { ... }
fn log(fs: Fs, msg: str) -> () effects FsWrite { ... }
```

- `effect Name;` declares an effect row element.
- A function's `effects` row is the union of effects it may perform directly.
- A capability type is nominal and linear/affine. It is minted only at an
  explicit boundary (`cap_fs()`, `cap_args()`, or an embedding hook).
- Callers must pass a capability value; an effect row without a witness is an
  error. A witness without the corresponding row is also an error.
- The exact `effects` keyword placement and handler syntax remain provisional
  until parser work starts.

## Typing rules (intended)

1. **Effect row checking:** a call to `f effects E` requires the caller's row to
   include `E`. Row subtyping is set inclusion; duplicate rows are canonicalized.
2. **Capability non-forgeability:** capability types have no integer cast, no
   struct literal constructor in source, and no public field. Only boundary
   functions/embedding hooks produce them.
3. **Affine use:** a capability may be passed by borrow or moved according to
   the ownership class declared for it. A linear capability must be consumed or
   explicitly forgotten on every path.
4. **Profiles:** `host` may mint host capabilities. `core`/`alloc` may only
   receive capability values from the embedding environment; they may not
   reference OS minting symbols.
5. **FFI:** an `extern fn` that performs an effect declares it; the audited ABI
   inventory records whether ownership of pointer arguments transfers.

## Handler lowering (intended)

- A handler is a static record of operations (function pointers or direct
  calls), specialized at compile time. No dynamic exception unwinding.
- `perform`/handler syntax is intentionally not fixed yet. The first
  implementation may restrict handlers to a closed effect set and direct
  calls, then generalize only with tests.
- Handler state is ordinary owned data; drop order follows the ownership model.
- A handled effect is removed from the residual row; unhandled effects remain
  and must be discharged at `main` or an embedding boundary.

## Typestate (deferred)

Typestate is a later extension: resource state transitions checked at compile
time (e.g. `File<Open>` -> `File<Closed>`). The first effects implementation
must not pretend typestate exists. Capability linearity is the prerequisite.

## Implementation order (feeds TODO)

1. S11-T01a: this design note (done).
2. S11-T01b: parser/AST for effect declarations and rows, with negative tests.
3. S11-T02: checker rows + capability witness matching; no ambient effects.
4. S11-T03: non-forgeability tests (casts/literals/private fields).
5. S11-T04: static handler lowering through DIR/C11.
6. S11-T05: host/core mock and target tests; no hidden runtime exceptions.

## Non-claims

Nothing here is implemented. The existing `FsCap`/`ArgsCap` values are an
API-shape boundary, not an effect checker, not an OS sandbox, and not proof of
non-forgeability. No handler, typestate, or effect-inference claim is made.


## Implementation status (2026-12-01)

- **S11-T01b1 (VERIFIED):** `effect Name;` now parses into `DUST_ITEM_EFFECT`
  (`DustItem.as.effect_decl.name`). Malformed forms are rejected: missing
  semicolon (`E2001`), missing name (`E2001`), and `pub effect` (`E2004`).
  The checker, HIR, and C backend ignore the node, so this adds **syntax only**.
  Parser tests 29→33; CLI 120→130.
- **Not implemented:** function effect rows, effect checking, capability
  witnesses/non-forgeability, handler lowering, mock/target tests. No ambient
  effect, sandbox, or runtime claim is made.
