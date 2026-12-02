#define _POSIX_C_SOURCE 200809L
#include <dust/checker.h>
#include <dust/diagnostic.h>
#include <dust/hir.h>
#include <dust/lexer.h>
#include <dust/module.h>
#include <dust/parser.h>
#include <dust/source.h>
#include <dust/token.h>

#include "test_harness.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int has_code(const DustDiagnostics *diags, const char *code) {
    size_t i;
    for (i = 0; i < diags->count; i++) {
        if (strcmp(diags->items[i].code, code) == 0) {
            return 1;
        }
    }
    return 0;
}

static int write_file(const char *dir, const char *name, const char *text) {
    char path[1024];
    FILE *f;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    f = fopen(path, "wb");
    if (f == NULL) {
        return 0;
    }
    if (fwrite(text, 1, strlen(text), f) != strlen(text)) {
        fclose(f);
        return 0;
    }
    fclose(f);
    return 1;
}

static char *make_temp_dir(void) {
    char *dir = strdup("/tmp/dustmodXXXXXX");
    if (dir == NULL) {
        return NULL;
    }
    if (mkdtemp(dir) == NULL) {
        free(dir);
        return NULL;
    }
    return dir;
}

static void cleanup_dir(const char *dir) {
    char cmd[1100];
    (void)snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
    if (system(cmd) != 0) {
        /* best effort */
    }
}

static int load_into(DustSourceManager *sm, DustDiagnostics *diags,
                     const char *root, DustModuleSet **out) {
    *out = NULL;
    return dust_modules_load(sm, diags, root, out) ? 0 : 1;
}

static int test_parser_imports(void) {
    DustSourceManager sm;
    DustDiagnostics diags;
    DustTokenList tokens;
    DustFile *file = NULL;
    const DustSourceFile *source = NULL;
    DustSpan span;
    DustSourceError error;
    static const char text[] =
        "module main;\n"
        "import math;\n"
        "import util;\n"
        "fn main() -> i32 { return 0; }\n";
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    dust_token_list_init(&tokens);
    CHECK_SIZE_EQ(dust_source_add_bytes(&sm, "main.dust", text,
                                        sizeof(text) - 1, &span, &error),
                  DUST_SOURCE_OK);
    source = dust_source_get(&sm, span.file_id);
    CHECK(source != NULL);
    CHECK(dust_lex(source, &tokens, &diags));
    CHECK(!dust_diagnostics_has_errors(&diags));
    CHECK(dust_parse(source, &tokens, &diags, &file));
    CHECK(!dust_diagnostics_has_errors(&diags));
    CHECK(file != NULL);
    CHECK_STR_EQ(file->module_name, "main");
    CHECK_SIZE_EQ(file->import_count, 2);
    CHECK_STR_EQ(file->imports[0]->name, "math");
    CHECK_STR_EQ(file->imports[1]->name, "util");
    dust_file_free(file);
    dust_token_list_free(&tokens);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    return 0;
}

static int test_loader_two_modules(void) {
    char *dir = make_temp_dir();
    DustSourceManager sm;
    DustDiagnostics diags;
    DustModuleSet *set = NULL;
    char root[1024];
    const DustModule *math;
    CHECK(dir != NULL);
    CHECK(write_file(dir, "main.dust",
                     "module main;\nimport math;\n"
                     "fn main() -> i32 { return 0; }\n"));
    CHECK(write_file(dir, "math.dust",
                     "module math;\n"
                     "pub fn add(a: i32, b: i32) -> i32 { return a + b; }\n"));
    snprintf(root, sizeof(root), "%s/main.dust", dir);
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    CHECK_INT_EQ(load_into(&sm, &diags, root, &set), 0);
    CHECK(!dust_diagnostics_has_errors(&diags));
    CHECK(set != NULL);
    CHECK_SIZE_EQ(set->count, 2);
    CHECK(dust_modules_root(set) != NULL);
    CHECK_STR_EQ(dust_modules_root(set)->name, "main");
    math = dust_modules_find(set, "math");
    CHECK(math != NULL);
    CHECK_STR_EQ(math->name, "math");
    CHECK(math->ast != NULL);
    CHECK(has_code(&diags, DUST_E_MODULE_MISSING) == 0);
    dust_modules_free(set);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    cleanup_dir(dir);
    free(dir);
    return 0;
}

static int test_loader_nested(void) {
    char *dir = make_temp_dir();
    DustSourceManager sm;
    DustDiagnostics diags;
    DustModuleSet *set = NULL;
    char root[1024];
    CHECK(dir != NULL);
    CHECK(write_file(dir, "main.dust",
                     "module main;\nimport a;\n"
                     "fn main() -> i32 { return 0; }\n"));
    CHECK(write_file(dir, "a.dust", "module a;\nimport b;\npub fn f() -> i32 { return 0; }\n"));
    CHECK(write_file(dir, "b.dust", "module b;\npub fn g() -> i32 { return 1; }\n"));
    snprintf(root, sizeof(root), "%s/main.dust", dir);
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    CHECK_INT_EQ(load_into(&sm, &diags, root, &set), 0);
    CHECK(!dust_diagnostics_has_errors(&diags));
    CHECK(set != NULL);
    CHECK_SIZE_EQ(set->count, 3);
    CHECK(dust_modules_find(set, "a") != NULL);
    CHECK(dust_modules_find(set, "b") != NULL);
    dust_modules_free(set);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    cleanup_dir(dir);
    free(dir);
    return 0;
}

static int test_loader_missing(void) {
    char *dir = make_temp_dir();
    DustSourceManager sm;
    DustDiagnostics diags;
    DustModuleSet *set = NULL;
    char root[1024];
    CHECK(dir != NULL);
    CHECK(write_file(dir, "main.dust",
                     "module main;\nimport nope;\n"
                     "fn main() -> i32 { return 0; }\n"));
    snprintf(root, sizeof(root), "%s/main.dust", dir);
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    CHECK_INT_EQ(load_into(&sm, &diags, root, &set), 0);
    CHECK(has_code(&diags, DUST_E_MODULE_MISSING));
    CHECK(dust_diagnostics_has_errors(&diags));
    if (set != NULL) {
        dust_modules_free(set);
    }
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    cleanup_dir(dir);
    free(dir);
    return 0;
}

static int test_loader_cycle(void) {
    char *dir = make_temp_dir();
    DustSourceManager sm;
    DustDiagnostics diags;
    DustModuleSet *set = NULL;
    char root[1024];
    CHECK(dir != NULL);
    CHECK(write_file(dir, "a.dust", "module a;\nimport b;\n"));
    CHECK(write_file(dir, "b.dust", "module b;\nimport a;\n"));
    snprintf(root, sizeof(root), "%s/a.dust", dir);
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    CHECK_INT_EQ(load_into(&sm, &diags, root, &set), 0);
    CHECK(has_code(&diags, DUST_E_MODULE_CYCLE));
    CHECK(dust_diagnostics_has_errors(&diags));
    if (set != NULL) {
        dust_modules_free(set);
    }
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    cleanup_dir(dir);
    free(dir);
    return 0;
}

static int test_loader_duplicate_name(void) {
    char *dir = make_temp_dir();
    DustSourceManager sm;
    DustDiagnostics diags;
    DustModuleSet *set = NULL;
    char root[1024];
    CHECK(dir != NULL);
    CHECK(write_file(dir, "main.dust",
                     "module main;\nimport a;\nimport b;\n"));
    CHECK(write_file(dir, "a.dust", "module same;\n"));
    CHECK(write_file(dir, "b.dust", "module same;\n"));
    snprintf(root, sizeof(root), "%s/main.dust", dir);
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    CHECK_INT_EQ(load_into(&sm, &diags, root, &set), 0);
    CHECK(has_code(&diags, DUST_E_MODULE_DUP));
    CHECK(dust_diagnostics_has_errors(&diags));
    if (set != NULL) {
        dust_modules_free(set);
    }
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    cleanup_dir(dir);
    free(dir);
    return 0;
}

static int test_loader_mismatch(void) {
    char *dir = make_temp_dir();
    DustSourceManager sm;
    DustDiagnostics diags;
    DustModuleSet *set = NULL;
    char root[1024];
    CHECK(dir != NULL);
    CHECK(write_file(dir, "main.dust", "module main;\nimport foo;\n"));
    CHECK(write_file(dir, "foo.dust", "module bar;\n"));
    snprintf(root, sizeof(root), "%s/main.dust", dir);
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    CHECK_INT_EQ(load_into(&sm, &diags, root, &set), 0);
    CHECK(has_code(&diags, DUST_E_MODULE_MISMATCH));
    CHECK(dust_diagnostics_has_errors(&diags));
    if (set != NULL) {
        dust_modules_free(set);
    }
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    cleanup_dir(dir);
    free(dir);
    return 0;
}

static int hir_has_fn(const DustHirProgram *program, const char *name) {
    size_t i;
    for (i = 0; i < program->count; i++) {
        if (strcmp(program->functions[i]->name, name) == 0) {
            return 1;
        }
    }
    return 0;
}

static int test_check_two_modules(void) {
    char *dir = make_temp_dir();
    DustSourceManager sm;
    DustDiagnostics diags;
    DustModuleSet *set = NULL;
    DustHirProgram *program = NULL;
    char root[1024];
    CHECK(dir != NULL);
    CHECK(write_file(dir, "main.dust",
                     "module main;\nimport math;\n"
                     "fn main() -> i32 { return math.add(2, 3); }\n"));
    CHECK(write_file(dir, "math.dust",
                     "module math;\n"
                     "pub fn add(a: i32, b: i32) -> i32 { return a + b; }\n"));
    snprintf(root, sizeof(root), "%s/main.dust", dir);
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    CHECK_INT_EQ(load_into(&sm, &diags, root, &set), 0);
    CHECK(!dust_diagnostics_has_errors(&diags));
    CHECK(dust_check_modules(set, true, &diags, &program));
    CHECK(!dust_diagnostics_has_errors(&diags));
    CHECK(program != NULL);
    CHECK(hir_has_fn(program, "main"));
    CHECK(hir_has_fn(program, "math$add"));
    dust_hir_program_free(program);
    dust_modules_free(set);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    cleanup_dir(dir);
    free(dir);
    return 0;
}

static int test_check_private_leak(void) {
    char *dir = make_temp_dir();
    DustSourceManager sm;
    DustDiagnostics diags;
    DustModuleSet *set = NULL;
    DustHirProgram *program = NULL;
    char root[1024];
    CHECK(dir != NULL);
    CHECK(write_file(dir, "main.dust",
                     "module main;\nimport math;\n"
                     "fn main() -> i32 { return math.hidden(1); }\n"));
    CHECK(write_file(dir, "math.dust",
                     "module math;\n"
                     "fn hidden(x: i32) -> i32 { return x; }\n"
                     "pub fn add(a: i32, b: i32) -> i32 { return a + b; }\n"));
    snprintf(root, sizeof(root), "%s/main.dust", dir);
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    CHECK_INT_EQ(load_into(&sm, &diags, root, &set), 0);
    CHECK(!dust_diagnostics_has_errors(&diags));
    (void)dust_check_modules(set, true, &diags, &program);
    CHECK(has_code(&diags, DUST_E_MODULE_PRIVATE));
    CHECK(dust_diagnostics_has_errors(&diags));
    dust_hir_program_free(program);
    dust_modules_free(set);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    cleanup_dir(dir);
    free(dir);
    return 0;
}

static int test_check_unqualified_isolation(void) {
    char *dir = make_temp_dir();
    DustSourceManager sm;
    DustDiagnostics diags;
    DustModuleSet *set = NULL;
    DustHirProgram *program = NULL;
    char root[1024];
    CHECK(dir != NULL);
    CHECK(write_file(dir, "main.dust",
                     "module main;\nimport math;\n"
                     "fn main() -> i32 { return add(2, 3); }\n"));
    CHECK(write_file(dir, "math.dust",
                     "module math;\n"
                     "pub fn add(a: i32, b: i32) -> i32 { return a + b; }\n"));
    snprintf(root, sizeof(root), "%s/main.dust", dir);
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    CHECK_INT_EQ(load_into(&sm, &diags, root, &set), 0);
    CHECK(!dust_diagnostics_has_errors(&diags));
    (void)dust_check_modules(set, true, &diags, &program);
    CHECK(has_code(&diags, DUST_E_UNRESOLVED));
    CHECK(dust_diagnostics_has_errors(&diags));
    dust_hir_program_free(program);
    dust_modules_free(set);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    cleanup_dir(dir);
    free(dir);
    return 0;
}

int main(void) {
    static const DustTestCase tests[] = {
        { "parser_imports", test_parser_imports },
        { "loader_two_modules", test_loader_two_modules },
        { "loader_nested", test_loader_nested },
        { "loader_missing", test_loader_missing },
        { "loader_cycle", test_loader_cycle },
        { "loader_duplicate_name", test_loader_duplicate_name },
        { "loader_mismatch", test_loader_mismatch },
        { "check_two_modules", test_check_two_modules },
        { "check_private_leak", test_check_private_leak },
        { "check_unqualified_isolation", test_check_unqualified_isolation }
    };
    return dust_run_tests("test_module", tests,
                          sizeof(tests) / sizeof(tests[0]));
}
