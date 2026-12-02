#ifndef DUST_MODULE_H
#define DUST_MODULE_H

#include <dust/ast.h>
#include <dust/diagnostic.h>
#include <dust/source.h>

#include <stdbool.h>
#include <stdint.h>

typedef enum DustModuleState {
    DUST_MODULE_UNSEEN = 0,
    DUST_MODULE_LOADING,
    DUST_MODULE_DONE
} DustModuleState;

/* One loaded source module. `name` is the declared module name when present,
 * otherwise the file stem. `file_id` indexes the shared source manager. */
typedef struct DustModule {
    char *name;
    char *path;
    uint32_t file_id;
    DustFile *ast;
    bool is_root;
    DustModuleState state;
} DustModule;

typedef struct DustModuleSet {
    DustModule *modules;
    size_t count;
    size_t cap;
    uint32_t root_file_id;
    bool oom;
} DustModuleSet;

/* Loads `root_path` and, transitively, every `import NAME;` resolved as
 * NAME.dust in the importing file's directory. Import/identity/cycle problems
 * are reported in `diags`; a set is still returned so callers can inspect it.
 * Returns false only for an internal allocation failure. */
bool dust_modules_load(DustSourceManager *sources, DustDiagnostics *diags,
                       const char *root_path, DustModuleSet **out_set);
void dust_modules_free(DustModuleSet *set);

const DustModule *dust_modules_root(const DustModuleSet *set);
const DustModule *dust_modules_find(const DustModuleSet *set, const char *name);

#endif
