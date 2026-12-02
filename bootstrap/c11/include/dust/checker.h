#ifndef DUST_CHECKER_H
#define DUST_CHECKER_H

#include <dust/ast.h>
#include <dust/diagnostic.h>
#include <dust/hir.h>
#include <dust/module.h>

#include <stdbool.h>

/* Checks the supported typed subset and lowers it to typed HIR. Returns false
 * only for internal allocation failure. Semantic errors are reported in diags. */
bool dust_check_program(const DustFile *file, bool require_main,
                        DustDiagnostics *diags, DustHirProgram **out_program);

/* Checks a loaded module set. Each module gets its own namespace keyed
 * `module$item`; only `pub` items cross module boundaries; the root `main`
 * stays plain so the entry point lowering is unchanged. */
bool dust_check_modules(const DustModuleSet *set, bool require_main,
                        DustDiagnostics *diags, DustHirProgram **out_program);

#endif
