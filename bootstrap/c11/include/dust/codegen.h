#ifndef DUST_CODEGEN_H
#define DUST_CODEGEN_H

#include <dust/dir.h>
#include <dust/hir.h>
#include <dust/util.h>

#include <stdbool.h>

/* Legacy reference emitter: emits deterministic C11 directly from typed HIR.
 * Retained for historical comparison; the active build path uses
 * dust_codegen_c11_dir below. Returns false for unsupported HIR/OOM. */
bool dust_codegen_c11(const DustHirProgram *program, DustStrBuf *out);

/* Runtime profile for the generated translation unit.
 *
 * HOST: self-contained POSIX-host lowering using stdio for print/trap. This is
 * the default and remains the only profile usable for a directly linked host
 * executable today. The host profile also provides the allocator hooks as
 * explicit wrappers over the selected standard allocator.
 *
 * CORE: freestanding-friendly lowering. The generated unit includes only
 * <stdbool.h>/<stddef.h>/<stdint.h> and declares trap/print as extern hooks;
 * it references no libc heap or OS symbols. A core unit is compiled with
 * -ffreestanding and linked by an embedding environment that supplies the
 * hooks. CORE deliberately provides NO allocator.
 *
 * ALLOC: CORE plus an explicit, optional allocator interface. The unit still
 * includes only <stdbool.h>/<stddef.h>/<stdint.h> and references no libc heap
 * or OS symbols; allocation goes through the extern hooks dust_rt_alloc,
 * dust_rt_realloc and dust_rt_free, which the embedding environment must
 * supply. Deterministic growth is provided by the pure inline helper
 * dust_rt_grow_cap. There is no hidden always-on allocator: a program that
 * allocates must be built for ALLOC (or HOST) and linked against real hooks. */
typedef enum DustCodegenProfile {
    DUST_CODEGEN_PROFILE_HOST = 0,
    DUST_CODEGEN_PROFILE_CORE = 1,
    DUST_CODEGEN_PROFILE_ALLOC = 2,
    DUST_CODEGEN_PROFILE_STD = 3
} DustCodegenProfile;

/* Active backend (S08): emits deterministic, self-contained C11 from verified,
 * optimized DIR using the host runtime profile. Returns false for malformed
 * DIR or allocation failure. */
bool dust_codegen_c11_dir(const DustDirProgram *program, DustStrBuf *out);

/* Active backend with an explicit runtime profile (S09). Same DIR contract as
 * dust_codegen_c11_dir; profile selects the generated runtime boundary. */
bool dust_codegen_c11_dir_profile(const DustDirProgram *program,
                                  DustCodegenProfile profile,
                                  DustStrBuf *out);

/* Emit a C11 translation unit WITHOUT a C `main` wrapper. Used for libraries
 * built from `export fn` declarations and linked by a C host. Unexported Dust
 * functions remain `static`. */
bool dust_codegen_c11_dir_lib(const DustDirProgram *program, DustStrBuf *out);

/* True if the verified DIR uses the explicit allocator (e.g. Buf values or
 * buffer builtins). Used to reject CORE (no allocator) with a clear
 * diagnostic instead of emitting an unbuildable translation unit. */
bool dust_codegen_dir_requires_allocator(const DustDirProgram *program);

/* True if the verified DIR uses capability-scoped host I/O or argv builtins.
 * These builtins require the HOST runtime profile; CORE/ALLOC must reject the
 * program rather than emit an unbuildable freestanding unit. */
bool dust_codegen_dir_requires_host(const DustDirProgram *program);

#endif
