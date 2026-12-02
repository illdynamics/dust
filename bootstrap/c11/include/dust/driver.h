#ifndef DUST_DRIVER_H
#define DUST_DRIVER_H

#include <dust/diagnostic.h>
#include <dust/hir.h>
#include <dust/source.h>

#include <stdbool.h>

typedef enum DustBuildStatus {
    DUST_BUILD_OK = 0,
    DUST_BUILD_ERR_CODEGEN,
    DUST_BUILD_ERR_IR,
    DUST_BUILD_ERR_IO,
    DUST_BUILD_ERR_NATIVE,
    DUST_BUILD_ERR_RENAME
} DustBuildStatus;

/* Emits C11, invokes the native compiler/linker directly, and atomically
 * renames the executable into place on success. The generated C is retained as
 * OUTPUT.c after success. */
DustBuildStatus dust_build_native(const DustHirProgram *program,
                                  const char *source_path,
                                  const char *output_path,
                                  const char *cc,
                                  const DustSourceManager *sources,
                                  DustDiagnostics *diags);

#endif
