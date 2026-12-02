# Concurrency and cross-thread ownership — design note (S12-T01)

Status: **DESIGN ONLY (2026-12-01)**. No concurrency syntax or runtime exists.
This note fixes the intended model and its dependencies on ownership
(`S06`) and effects/capabilities (`S11`).

## Goals

1. Make the safe subset data-race-free by construction: no shared mutable state
   without an explicit, typed mechanism.
2. Support actors/tasks on hosted and embedded targets, with a deterministic
   scheduling option for tests.
3. Keep cross-thread transfer explicit and checked by ownership/regions.
4. Avoid a tracing GC and hidden global runtime; allocation remains profile-
   selected (`alloc` or an embedding hook).

## Proposed model (not implemented)

- A **task/actor** owns its state and receives messages through a typed queue.
- Spawning moves a value or function closure into the new task; the spawner
  loses access unless the value is `Copy`.
- Message send requires **Sendable**:
  - `Copy` scalars/immutable views are Sendable;
  - uniquely owned affine/linear values are Sendable by move;
  - `&mut T` is never Sendable;
  - `&T` is Sendable only when `T` is explicitly `Sync`/immutable;
  - capability tokens are Sendable only if their declaration allows transfer.
- Receiving a message moves it into the receiver's ownership region. No
  references into another task's stack/heap region may cross a boundary.
- Shared fallback uses explicit atomics (`AtomicU32`, etc.) with documented
  ordering; there is no implicit "shared mutable global" escape.

## Runtime shapes (intended)

| Target/model | Scheduling | Notes |
|---|---|---|
| host threaded | OS threads + typed queues | default for host tests |
| host deterministic | single-thread executor, seeded order | CI/regression |
| embedded cooperative | no OS threads | single-core MCU baseline |
| embedded RTOS | embedding-supplied hooks | not claimed until measured |

Tasks are ordinary Dust values with explicit lifetimes. The runtime may use
audited host primitives behind a narrow boundary; `core` must not reference OS
thread symbols.

## Ownership interactions

1. A spawned task's captured values move into the task; later use is a
   use-after-move error.
2. A message send is a move unless the payload is `Copy`.
3. A task handle is linear: join/detach must consume it exactly once.
4. Join returns the task result by move; error paths follow `Result`/`?` rules.
5. Cross-thread drop order is deterministic per task; the runtime must not
   silently leak live tasks at process exit.

## Tests planned (S12-T02..T05)

- Sendability positives/negatives (move into spawn, use-after-move, `&mut`
  rejection, non-Sync `&T` rejection).
- Actor echo/counter E2E with deterministic output.
- Race/ownership negatives: shared mutable global rejected; unsynchronized
  counter rejected; capability transfer without permission rejected.
- Embedded build audit: no OS thread symbols in `core`; cooperative scheduler
  stub links against CORE hooks.

## Dependencies and non-claims

- Depends on S06 ownership/regions and S11 effects/capabilities.
- No thread, actor, atomics, or scheduler implementation exists. No data-race
  freedom, real-time, MCU, or performance claim is made.
