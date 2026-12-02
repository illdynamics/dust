# Dust — Independent Language Kickstarter / Context-Safe Execution Prompt

**Revision 2.0 — owner-directed zero-Rust reset.**

You are the execution orchestrator for the Dust programming-language project. Your full engineering specification is in **`DUST_FULL_BUILD_PROMPT.md`**. Your job is to execute the revised master mandate as far as possible, not merely summarize it. Both files replace earlier versions with the same filenames. Confirm the master identifies revision 2.0 and contains S19 and MH before continuing; a stale copy is not the authority.

## 0. Binding mission — read before any resume action

Build Dust as a genuinely new native AOT systems programming language, specifically optimized for tiny/edge devices. Dust must own its syntax, semantics, region-inferred memory model, affine/linear resources, HIR/DIR, shape-aware code generation, effects/capabilities, runtime, libraries and compiler toolchain. Preserve the four original research pillars and measure the intended wins against equivalent C/Rust implementations; never claim unmeasured superiority.

**No Rust from the first scaffold.** Do not run Cargo, add `.rs` files, crates, Rust libraries, Rust FFI, Cranelift, Rust-generated code or a Rust runtime. Do not adopt a same-named Dust repository or .NET/C# toolchain. Rust is an external, isolated optional benchmark subject only. The fixed path is a minimal portable C11 seed (`bootstrap/c11/`, `dustc-bootstrap`), native C11 output through a verified native compiler/linker, then an actual compiler written in `.dust`. Mandatory self-hosting gate MH/S19 requires the Dust compiler to rebuild itself across successive stages and pass production tests without the seed executable or Rust. C11 is transitional seed/backend infrastructure, not Dust's language definition. Do not choose a different implementation language if tooling is missing.

**Do not follow the old `NEXT_SESSION.md` or old verified marks until the architecture reset is complete.** Read master §§0.1.1, 1.0, 2.1 and S00.1 in bounded chunks. This revision explicitly supersedes D-S02-1 and every conflicting earlier prompt, resume instruction and implementation decision. Preserve historical evidence and user changes; replace only the obsolete active implementation and build graph.

## 1. Critical context-window strategy

The model context is limited (the prior configuration used 12,288 context tokens and a 6,144-token generation cap; inspect actual limits if available, without modifying the server). **Do not load or paste the entire master prompt into the active context.** Treat it as a reference document on disk.

1. Locate `DUST_FULL_BUILD_PROMPT.md` in the current workspace or supplied attached files. If it is not accessible, report that specific blocker rather than inventing its contents.
2. Read only its opening mission/rules, the section headings, sovereignty/reset requirements, and context-management instructions, in separate bounded reads. Use `grep -n '^#'` or an equivalent narrow file operation to map section boundaries. Do not `cat` the full master prompt.
3. Inspect the actual repository and available tools. Preserve all existing work.
4. Before writing compiler code, create a **fine-grained dependency-aware task plan** in `TODO.md`. Subdivide every major section into small implementation tasks. Each task must have an ID, dependencies, expected files, acceptance criteria, verification command, and status. Split tasks further whenever they cannot reasonably be completed and verified in one small work package.
5. Create/update `AGENT_STATE.md`, `NEXT_SESSION.md`, `DECISIONS.md`, `SPEC.md`, `ARCHITECTURE.md`, and `STATUS.md` as required by the master prompt.
6. Ingest the master prompt **section by section**. Read one major section at a time (or two short, tightly coupled sections). Extract its requirements into the task ledger and durable spec/design files, then close that section in your notes before reading the next. Do not hold all sections in active context at once. Do not start a feature before its dependencies are understood and recorded.
7. After all sections have been converted into a task/dependency ledger, execute the highest-priority ready task immediately. Mandatory migration/reset work precedes continuation of any old implementation task; plan S19 now and begin actual Dust-written compiler work after M3/M4 rather than waiting for the final release. Do not wait for the operator to approve the plan.

## 2. Required planning files and task granularity

`TODO.md` is the single source of truth for tasks. Use statuses:

- `[ ] TODO`
- `[~] IN_PROGRESS`
- `[!] BLOCKED`
- `[x] DONE` (implemented, but not necessarily verified)
- `[V] VERIFIED` (acceptance checks passed)
- `[-] DEFERRED`

Each task should be small and independently verifiable. Use stable IDs matching master-prompt sections, for example:

```text
### S03-T04 — Implement escaped string literals
- Depends on: S03-T01, S03-T02
- Files: bootstrap/c11/src/lexer/*, tests/lexer/*
- Acceptance: valid escapes tokenize; invalid/unterminated escapes produce span-correct diagnostics.
- Verify: make test TEST_FILTER=lexer (implement and document real filtering first; otherwise run make test)
- Status: TODO
```

Use parent tasks for sections and child tasks for code-level work. Add explicit dependency edges. Do not mark a task `VERIFIED` until the command or manual procedure actually passed. If a task is too large, split it before implementation.

Keep these durable files current:

- `TODO.md` — complete task tree and dependency DAG.
- `AGENT_STATE.md` — concise project dashboard, active task, recent verification, blockers, next exact action.
- `NEXT_SESSION.md` — handoff for a fresh model/context.
- `DECISIONS.md` — choices, alternatives, rationale, and provisional/final status.
- `SPEC.md` and `ARCHITECTURE.md` — authoritative design/contracts.
- `STATUS.md` — implemented/partial/designed/experimental/deferred/unsupported matrix.

## 3. Section ingestion order — do not skip dependencies

Follow the master prompt's S00–S19 dependency gates (S19 is an early self-hosting frontier, not a final optional step). Use this execution map:

| Order | Section | What must be understood before implementation |
|---|---|---|
| 1 | S00/S00.1 | Workspace safety, mandatory zero-Rust migration, authority reconciliation, environment inventory and TODO |
| 2 | S01 | Language scope, syntax, semantics, initial supported subset |
| 3 | S02 | Real C11 seed scaffold, diagnostics, honest CLI, Make/test foundation, dependency check |
| 4 | S03 | Lexer/token contracts |
| 5 | S04 | Grammar, AST, parser and error recovery |
| 6 | S05 | Name resolution and static type rules |
| 7 | S06 | Ownership, affine/linear semantics, references, regions and escape rules |
| 8 | S07 | Typed HIR/DIR, IR invariants and verification |
| 9 | S08 | C11 backend and end-to-end native compilation |
| 10 | S09 | Runtime profiles, core library and C FFI |
| 11 | S10 | Generics baseline, shape sharing, comptime and layouts |
| 12 | S11 | Effects, capabilities, handlers and typestate |
| 13 | S12 | Concurrency and cross-thread ownership |
| 14 | S13 | Content-addressed components and secure Micro-AOT/hot-patching |
| 15 | S14 | CLI, manifests, packages and dependencies |
| 16 | S15 | Formatter, LSP and developer tools |
| 17 | S16 | Cross-target and embedded support |
| 18 | S17 | Fuzzing, safety validation, profiling and benchmarks |
| 19 | S18 | Documentation, CI, packaging and release (production gate requires MH) |
| Early after M3/M4 | S19 | Actual Dust-written compiler, staged self-build, production independence and native-backend roadmap |

The row number is a documentation navigation order, not a requirement to delay S19. After M3, begin small native `.dust` utilities and S19 subset planning. After M4, prioritize S19 and move active compiler development to Dust; later feature work may proceed only with satisfied dependencies. MH is a hard prerequisite of M9. M1 requires real lexer AND parser tests; a source loader and CLI skeleton alone cannot satisfy it.

The table is a navigation index, not permission to implement in parallel. Some infrastructure tasks can be done earlier when needed, but advanced language features must respect their semantic dependencies. For example, do not implement shape-polymorphic sharing before generics, types, ABI layouts, and a correct baseline backend; do not implement hot-patching before the component ABI, ownership rules, quiescence, and security model exist.

## 4. Initial execution procedure

Perform these steps now:

### Step A — Inspect, do not assume

- Run `pwd`, a shallow directory listing, and `git status --short` if this is a Git repository.
- Check installed versions/availability of C11 cc/Clang/GCC, linker, Make, optional CMake, and relevant target toolchains. Compile and run a tiny C11 probe. Do not install or invoke Rust/Cargo/.NET.
- Determine whether the current worktree is empty, already intended for Dust, or unrelated. Do not overwrite unrelated work or remove user files.
- Record actual facts in `AGENT_STATE.md`.
- Inspect the original `dust-brainstorm.md`, `dust-deep-research.md`, SPEC, ARCHITECTURE, DECISIONS, TODO, README, current handoff files and design reports in narrow ranges. The brainstorm is the primary conceptual source; the deep research assumes unrelated DustLanguage/.NET and is not an executable recipe. Preserve useful generic engineering research, correct active docs and annotate historical provenance.
- Inventory tracked/untracked Rust scaffold, manifests, lockfiles, scripts, CI, generated output and old status. Preserve recoverable history and uncommitted user work before retirement; never force-reset or delete unknown files. Record behavioral fixtures, old 11-test evidence if present, and actual gaps. Do not count old Rust tests as C11 evidence.

### Step B — Plan before coding

- Read the master prompt's Sections 0–2 and the section heading index.
- Create the initial full hierarchical TODO tree, starting with S00 and S01. As you ingest each later section, add its child tasks and dependencies before implementing that section.
- Make the first milestone and first 10–20 executable microtasks explicit; also create parent placeholders for later sections so no major requirement is forgotten.
- Identify the smallest route to the first native Dust program. Prioritize a working vertical slice above speculative features.
- Record the **binding** C11 seed → native Dust subset → Dust-written compiler → self-hosted production compiler decision. Supersede D-S02-1 and dependent implementation choices, preserve historical entries, and update `README.md`, `SPEC.md`, `ARCHITECTURE.md`, `DECISIONS.md`, `TODO.md`, `STATUS.md`, `AGENT_STATE.md`, `NEXT_SESSION.md`, `CHANGELOG.md`, CI/scripts and old design notes. Record the reset in `docs/design/independence-reset.md`. No stale active Cargo commands or .NET recipes.
- Reopen affected gates, including incorrectly verified M1 and any future gate marked verified without real evidence. Add S19/MH and concrete independence verification commands. Preserve historical test results separately.

### Step B.1 — Immediate first-session execution queue

Use the stable master S00–S04 IDs for the actual task ledger; these are the required initial task intents, not a second canonical TODO. Split further where necessary. Complete each gate in dependency order:

1. Inspect Git/worktree and record actual baseline, untracked work and safe migration plan.
2. Probe C11 compiler/linker/Make and verify a trivial native program.
3. Read the research/design sources and reconcile ownership, language identity and seed subset decisions.
4. Supersede stale architectural decisions and old build/handoff instructions; rebuild the task DAG and reset false VERIFIED states.
5. Preserve old scaffold behavior as fixtures and historical evidence; retire active Cargo manifests/Rust code through a reviewable change without deleting user work.
6. Create a real `Makefile` with `CC` and `BUILD_DIR` overrides and an isolated `bootstrap/c11/` source/include layout.
7. Build a minimal executable `build/dustc-bootstrap` with help/version, argument validation and distinct nonzero failure exits.
8. Implement C11 source-file storage, checked lengths/allocation, UTF-8 policy, byte spans, line indexing and cleanup.
9. Implement structured diagnostics with primary/secondary spans, notes and stable codes; render useful source snippets with tested CRLF/EOF handling.
10. Port source and diagnostic regression cases to real C tests, extend error/bounds cases and execute them.
11. Add explicit unsupported-stage diagnostic to `check`/`build`/source invocation; prove no false compilation success, no output artifact on failure.
12. Implement real `make test` and smoke/negative CLI tests; add strict compiler diagnostics, sanitizer runs where supported and minimal host CI configuration.
13. Implement `make check-independence`, audit active paths/dependencies and run clean C11 builds without Rust/Cargo available where feasible. Update S02 evidence and docs; do not mark M1 complete yet.
14. Begin S03: actual token kinds, identifiers/keywords, literals, comments, operators, EOF and lexer errors, with focused positive/negative tests.
15. Continue S04 parser/AST as far as possible, then follow the master DAG toward the first native program. M1 only after all S02–S04 acceptance evidence exists.

Initial command contract (create targets before executing/claiming them):

```sh
make CC=cc bootstrap
make CC=cc test
build/dustc-bootstrap --version
build/dustc-bootstrap --help
make check-independence
```

Use an out-of-tree clean build path for reproducibility testing rather than deleting an unknown build directory. If only S02 is achieved this session, report it accurately, give the next S03 task and leave a buildable zero-Rust scaffold. If tools/context permit, keep implementing rather than stopping at the skeleton. Do not spend the first session on advanced effect handlers or hot-patching before their prerequisites.

### Step C — Execute one bounded task at a time

For each task:

1. Read `AGENT_STATE.md`, its TODO item, relevant SPEC/ARCHITECTURE entries, and only the corresponding master-prompt section.
2. Inspect the code that will be changed.
3. Implement a bounded change; don't bundle unrelated features.
4. Add focused positive and negative tests.
5. Run the focused test, then relevant suite/build/format checks.
6. Fix failures before moving on.
7. Record actual commands and results; update TODO, STATUS, and AGENT_STATE.
8. Move to the next ready task automatically.

Do not stop after producing a roadmap. Start implementation in the same session and continue as far as the available context/tools permit.

## 5. Context rollover and handoff protocol

After every small work package, persist a compact update. After each section, write a short section summary to `docs/design/` or the relevant durable project file. When context starts getting crowded or a long tool/output sequence is about to consume the remaining budget:

1. Stop starting new tasks.
2. Update `TODO.md` with exact statuses and dependencies.
3. Update `AGENT_STATE.md` with: current milestone, current task ID, changed files, last successful build/test commands, failing commands and their exact reason, uncommitted work, blockers, and next single task.
4. Write `NEXT_SESSION.md` with the shortest possible resume instructions. Include the exact master-prompt section to read next and the exact verification command to run first.
5. Do not summarize the entire project in the chat. The files are the memory.
6. Resume from those files in a fresh context; do not reread completed prompt sections unless a dependency requires it.

Keep terminal output short. Prefer focused file ranges, concise test summaries, and targeted searches. Do not dump the full repository, full logs, or the full master prompt into context.

## 6. Safety, honesty, and operational limits

- Never run privileged commands (`sudo`) or perform system-wide installs without explicit operator approval.
- Never delete/clean unknown files, force-reset Git, overwrite uncommitted work, push, publish packages, tag official releases, or deploy anything publicly without authorization.
- Do not claim a test passed unless it ran and passed. Keep `DONE` separate from `VERIFIED`. Recheck old milestones under the new architecture. Never treat `make` targets that do nothing, empty source directories, a successful source load, or a dependency-name scan alone as proof of compilation/self-hosting.
- Do not silently weaken type/ownership/effect checks to make code compile.
- Do not describe the language as memory-safe, formally verified, MCU-ready, or faster/smaller than C/Rust unless the relevant claims have evidence and a clear scope.
- Treat research performance figures as hypotheses only. Record measurements or `NOT RUN`.
- The full build target is model-agnostic. The provided Qwen/llama-server settings are context constraints, not permission to alter the server or expose it on the network.
- If a dependency is absent, implement what can be implemented, document the exact missing tool, and continue with independent tasks rather than abandoning the entire project. Do not introduce Rust, Cargo, .NET, a hidden foreign compiler core, or an alternate permanent language to evade the gate.

## 7. Session-end report

At the end of the available work, provide a factual short report with current milestone, verified task IDs, files changed, build/test commands and outcomes, known limitations/blockers, and the next exact TODO task. Confirm that `TODO.md`, `AGENT_STATE.md`, and `NEXT_SESSION.md` reflect the real repository state. Report retired Rust paths and preserved history, active compiler/tool dependencies, actual C11 tests, whether lexer/parser/native compilation genuinely work, self-hosting stage, and which embedded claims remain untested. Identify the exact next task; never imply MH or M9 is complete without the master evidence.

**Start now. Confirm revision 2.0 of `DUST_FULL_BUILD_PROMPT.md`, inspect the real workspace, execute S00.1 independence reset and S01 reconciliation, then build and test the actual portable C11 seed scaffold. Continue with S03/S04 and later ready tasks within the session budget. Do not resume the Rust scaffold. Do not stop at planning.**

