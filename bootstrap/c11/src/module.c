#include <dust/module.h>
#include <dust/lexer.h>
#include <dust/parser.h>
#include <dust/token.h>
#include <dust/util.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct ModuleLoader {
    DustSourceManager *sources;
    DustDiagnostics *diags;
    DustModuleSet *set;
    bool oom;
} ModuleLoader;

static char *file_stem(const char *path) {
    const char *base = path;
    const char *slash = strrchr(path, '/');
    size_t len;
    if (slash != NULL) {
        base = slash + 1;
    }
    len = strlen(base);
    if (len >= 5 && strcmp(base + len - 5, ".dust") == 0) {
        len -= 5;
    }
    return dust_strndup(base, len);
}

static char *dir_of(const char *path) {
    const char *slash = strrchr(path, '/');
    if (slash == NULL) {
        return dust_strndup(".", 1);
    }
    if (slash == path) {
        return dust_strndup("/", 1);
    }
    return dust_strndup(path, (size_t)(slash - path));
}

static char *resolve_import_path(const char *importer_path, const char *name) {
    char *dir = dir_of(importer_path);
    DustStrBuf sb;
    bool ok;
    if (dir == NULL) {
        return NULL;
    }
    dust_sb_init(&sb);
    ok = dust_sb_appendf(&sb, "%s/%s.dust", dir, name);
    free(dir);
    if (!ok) {
        dust_sb_free(&sb);
        return NULL;
    }
    return dust_sb_detach(&sb);
}

static size_t find_by_path(const DustModuleSet *set, const char *path) {
    size_t i;
    for (i = 0; i < set->count; i++) {
        if (strcmp(set->modules[i].path, path) == 0) {
            return i;
        }
    }
    return SIZE_MAX;
}

static size_t find_by_name(const DustModuleSet *set, const char *name) {
    size_t i;
    for (i = 0; i < set->count; i++) {
        if (strcmp(set->modules[i].name, name) == 0) {
            return i;
        }
    }
    return SIZE_MAX;
}

static DustModule *add_module(ModuleLoader *L, char *name, const char *path,
                              uint32_t file_id, DustFile *ast, bool is_root) {
    DustModuleSet *set = L->set;
    DustModule *next;
    DustModule *m;
    size_t new_cap;
    if (set->count == set->cap) {
        new_cap = set->cap == 0 ? 8 : set->cap * 2;
        if (new_cap < set->cap) {
            return NULL;
        }
        next = dust_realloc_array(set->modules, new_cap, sizeof(*set->modules));
        if (next == NULL) {
            return NULL;
        }
        set->modules = next;
        set->cap = new_cap;
    }
    m = &set->modules[set->count++];
    memset(m, 0, sizeof(*m));
    m->name = name;
    m->path = dust_strndup(path, strlen(path));
    if (m->path == NULL) {
        set->count--;
        return NULL;
    }
    m->file_id = file_id;
    m->ast = ast;
    m->is_root = is_root;
    m->state = DUST_MODULE_UNSEEN;
    return m;
}

static bool load_recursive(ModuleLoader *L, const char *path,
                           const DustSpan *import_span, const char *expected_name,
                           bool is_root) {
    size_t existing = find_by_path(L->set, path);
    DustSpan span;
    DustSourceError source_error;
    DustSourceResult result;
    const DustSourceFile *source;
    DustTokenList tokens;
    DustFile *ast = NULL;
    char *name;
    DustModule *m;
    size_t i;

    if (existing != SIZE_MAX) {
        DustModule *found = &L->set->modules[existing];
        if (found->state == DUST_MODULE_LOADING) {
            if (import_span != NULL) {
                DustDiagnostic *diag = dust_diag_addf(
                    L->diags, DUST_SEV_ERROR, DUST_E_MODULE_CYCLE, *import_span,
                    "import cycle detected at module '%s'", found->name);
                if (diag != NULL) {
                    (void)dust_diag_note(diag,
                                         "module '%s' (%s) is already being loaded",
                                         found->name, found->path);
                }
            }
            return true;
        }
        if (expected_name != NULL &&
            strcmp(found->name, expected_name) != 0) {
            (void)dust_diag_addf(
                L->diags, DUST_SEV_ERROR, DUST_E_MODULE_MISMATCH,
                *import_span,
                "imported module name mismatch: '%s' resolves to module '%s'",
                expected_name, found->name);
        }
        return true;
    }

    result = dust_source_load_file(L->sources, path, &span, &source_error);
    if (result != DUST_SOURCE_OK) {
        if (import_span != NULL) {
            DustDiagnostic *diag = dust_diag_addf(
                L->diags, DUST_SEV_ERROR, DUST_E_MODULE_MISSING, *import_span,
                "cannot load imported module '%s'",
                expected_name != NULL ? expected_name : path);
            if (diag != NULL) {
                (void)dust_diag_note(diag, "resolved path '%s': %s", path,
                                     dust_source_result_message(result));
            }
        } else {
            DustSpan none = { 0, 0, 0 };
            (void)dust_diag_addf(L->diags, DUST_SEV_ERROR, DUST_E_SOURCE_IO,
                                 none, "cannot load source file '%s': %s", path,
                                 dust_source_result_message(result));
        }
        return true;
    }

    source = dust_source_get(L->sources, span.file_id);
    if (source == NULL) {
        L->oom = true;
        return false;
    }
    dust_token_list_init(&tokens);
    if (!dust_lex(source, &tokens, L->diags)) {
        dust_token_list_free(&tokens);
        L->oom = true;
        return false;
    }
    if (!dust_parse(source, &tokens, L->diags, &ast)) {
        dust_token_list_free(&tokens);
        L->oom = true;
        return false;
    }
    dust_token_list_free(&tokens);
    if (ast == NULL) {
        L->oom = true;
        return false;
    }

    if (ast->module_name != NULL) {
        name = dust_strndup(ast->module_name, strlen(ast->module_name));
    } else {
        name = file_stem(path);
    }
    if (name == NULL) {
        dust_file_free(ast);
        L->oom = true;
        return false;
    }

    if (expected_name != NULL && strcmp(name, expected_name) != 0) {
        DustDiagnostic *diag = dust_diag_addf(
            L->diags, DUST_SEV_ERROR, DUST_E_MODULE_MISMATCH, *import_span,
            "imported module name mismatch: imported '%s' but '%s' declares '%s'",
            expected_name, path, name);
        if (diag != NULL) {
            (void)dust_diag_note(diag, "rename the import or the module declaration");
        }
    }

    {
        size_t dup = find_by_name(L->set, name);
        if (dup != SIZE_MAX) {
            DustDiagnostic *diag = dust_diag_addf(
                L->diags, DUST_SEV_ERROR, DUST_E_MODULE_DUP, ast->span,
                "duplicate module name '%s'", name);
            if (diag != NULL) {
                (void)dust_diag_note(diag, "already loaded from '%s'",
                                     L->set->modules[dup].path);
            }
        }
    }

    m = add_module(L, name, path, span.file_id, ast, is_root);
    if (m == NULL) {
        free(name);
        dust_file_free(ast);
        L->oom = true;
        return false;
    }
    m->state = DUST_MODULE_LOADING;
    if (is_root) {
        L->set->root_file_id = span.file_id;
    }

    for (i = 0; i < ast->import_count; i++) {
        DustImport *imp = ast->imports[i];
        char *child = resolve_import_path(m->path, imp->name);
        bool ok;
        if (child == NULL) {
            L->oom = true;
            return false;
        }
        ok = load_recursive(L, child, &imp->span, imp->name, false);
        free(child);
        if (!ok) {
            return false;
        }
    }
    m->state = DUST_MODULE_DONE;
    return true;
}

bool dust_modules_load(DustSourceManager *sources, DustDiagnostics *diags,
                       const char *root_path, DustModuleSet **out_set) {
    DustModuleSet *set;
    ModuleLoader loader;
    *out_set = NULL;
    set = dust_alloc_array(1, sizeof(*set));
    if (set == NULL) {
        DustSpan none = { 0, 0, 0 };
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_OOM, none,
                             "out of memory while creating the module set");
        return false;
    }
    memset(set, 0, sizeof(*set));
    loader.sources = sources;
    loader.diags = diags;
    loader.set = set;
    loader.oom = false;
    if (!load_recursive(&loader, root_path, NULL, NULL, true)) {
        dust_modules_free(set);
        return false;
    }
    if (set->count == 0) {
        dust_modules_free(set);
        return false;
    }
    *out_set = set;
    return true;
}

void dust_modules_free(DustModuleSet *set) {
    size_t i;
    if (set == NULL) {
        return;
    }
    for (i = 0; i < set->count; i++) {
        free(set->modules[i].name);
        free(set->modules[i].path);
        dust_file_free(set->modules[i].ast);
    }
    free(set->modules);
    free(set);
}

const DustModule *dust_modules_root(const DustModuleSet *set) {
    if (set == NULL) {
        return NULL;
    }
    return dust_modules_find(set, NULL);
}

const DustModule *dust_modules_find(const DustModuleSet *set, const char *name) {
    size_t i;
    if (set == NULL) {
        return NULL;
    }
    for (i = 0; i < set->count; i++) {
        if (set->modules[i].is_root) {
            if (name == NULL) {
                return &set->modules[i];
            }
        }
        if (name != NULL && strcmp(set->modules[i].name, name) == 0) {
            return &set->modules[i];
        }
    }
    return NULL;
}
