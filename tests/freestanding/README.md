# Freestanding boundary tests (S09-T05)

The `core` and `alloc` profiles emit C11 units that reference no libc heap or
OS symbols. These tests prove the boundary rather than only inspecting text:

- `scripts/check-core-profile.sh` compiles the CORE unit with `-ffreestanding`
  and scans the generated C for forbidden libc/OS names.
- `scripts/check-freestanding.sh` additionally audits the object file's
  undefined symbols: only `dust_rt_*` hooks may appear. It then links the
  freestanding object against `core_hooks.c` and runs it.
- `scripts/check-alloc-profile.sh` repeats the compile/link/run flow for the
  ALLOC allocator hooks, including a buffer-growth program.

`core_hooks.c` is a test harness, not a Dust runtime. It supplies print/trap
hooks using host stdio so the linked probe can be executed.
