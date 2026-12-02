#include <dust/cli.h>
#include <dust/ast.h>
#include <dust/checker.h>
#include <dust/codegen.h>
#include <dust/diagnostic.h>
#include <dust/dir.h>
#include <dust/driver.h>
#include <dust/fmt.h>
#include <dust/hir.h>
#include <dust/host.h>
#include <dust/lexer.h>
#include <dust/manifest.h>
#include <dust/module.h>
#include <dust/parser.h>
#include <dust/source.h>
#include <dust/token.h>
#include <dust/util.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DUST_EXIT_OK 0
#define DUST_EXIT_SOURCE_ERROR 1
#define DUST_EXIT_USAGE 2
#define DUST_EXIT_INTERNAL 4
#define DUST_EXIT_NATIVE_CC 5

#ifndef DUST_VERSION
#define DUST_VERSION "0.1.0-alpha"
#endif

static const char *const VERSION_TEXT =
    "dustc-bootstrap " DUST_VERSION " (C11 seed; typed core + C11 backend; "
    "Dust master revision 2.0)\n";

static const char *const HELP_TEXT =
    "dustc-bootstrap — Dust bootstrap compiler (C11 seed)\n"
    "\n"
    "Usage:\n"
    "  dustc-bootstrap --version\n"
    "  dustc-bootstrap --help\n"
    "  dustc-bootstrap lex FILE       Tokenize and dump tokens\n"
    "  dustc-bootstrap parse FILE     Parse and dump the AST\n"
    "  dustc-bootstrap hir FILE       Type-check and dump typed HIR\n"
    "  dustc-bootstrap dir FILE       Lower to DIR, verify, and dump it\n"
    "  dustc-bootstrap emit FILE [--profile host|std|core|alloc] [--lib]\n"
    "                                Emit generated C11 (host default);\n"
    "                                --lib omits the C main wrapper\n"
    "  dustc-bootstrap check FILE     Run all implemented checks\n"
    "  dustc-bootstrap build FILE [-o OUT]\n"
    "                                Emit C11 and build a native executable\n"
    "  dustc-bootstrap run FILE [ARGS...]\n"
    "                                Build and run a native executable\n"
    "  dustc-bootstrap test [TEST_DIR] Run every .dust program in TEST_DIR\n"
    "  dustc-bootstrap format [--write] FILE\n"
    "                                Print canonical formatting (or rewrite)\n"
    "  dustc-bootstrap create NAME    Scaffold a buildable Dust project\n"
    "  dustc-bootstrap manifest FILE  Parse/validate dust.toml and resolve paths\n"
    "\n"
    "The default build output is build/<source-stem>; generated C is retained\n"
    "beside it as OUTPUT.c. The native compiler is selected by DUST_CC, then\n"
    "CC, then 'cc'. No shell command is constructed from source or path text.\n"
    "\n"
    "Exit codes: 0 success, 1 source/semantic error, 2 usage error,\n"
    "4 internal/build I/O error, 5 native compiler/linker failure.\n";

static void print_usage_error(const char *message) {
    fprintf(stderr, "dustc-bootstrap: error[E9002]: %s\n", message);
    fprintf(stderr, "Try 'dustc-bootstrap --help'.\n");
}

static DustSpan no_source_span(void) {
    DustSpan span;
    span.file_id = 0;
    span.start = 0;
    span.end = 0;
    return span;
}

static int report_source_load_error(const char *path, DustSourceResult result,
                                    const DustSourceError *error) {
    DustDiagnostics diags;
    DustStrBuf out;
    const char *code = DUST_E_SOURCE_IO;
    DustDiagnostic *diag;
    dust_diagnostics_init(&diags);
    switch (result) {
        case DUST_SOURCE_ERR_UTF8: code = DUST_E_SOURCE_UTF8; break;
        case DUST_SOURCE_ERR_NUL: code = DUST_E_SOURCE_NUL; break;
        case DUST_SOURCE_ERR_TOO_LARGE: code = DUST_E_SOURCE_SIZE; break;
        case DUST_SOURCE_ERR_OOM: code = DUST_E_OOM; break;
        case DUST_SOURCE_ERR_IO:
        default: code = DUST_E_SOURCE_IO; break;
    }
    diag = dust_diag_addf(&diags, DUST_SEV_ERROR, code, no_source_span(),
                          "cannot load source '%s': %s", path,
                          dust_source_result_message(result));
    if (diag != NULL && error != NULL &&
        (result == DUST_SOURCE_ERR_UTF8 || result == DUST_SOURCE_ERR_NUL)) {
        (void)dust_diag_note(diag, "first invalid byte offset: %zu",
                             error->offset);
    }
    dust_sb_init(&out);
    if (dust_diagnostics_format(&out, NULL, &diags) && out.data != NULL) {
        (void)fwrite(out.data, 1, out.len, stderr);
    }
    dust_sb_free(&out);
    dust_diagnostics_free(&diags);
    return result == DUST_SOURCE_ERR_OOM ? DUST_EXIT_INTERNAL
                                         : DUST_EXIT_SOURCE_ERROR;
}

typedef enum FrontendStage {
    FRONTEND_LEX = 0,
    FRONTEND_PARSE,
    FRONTEND_CHECK
} FrontendStage;

typedef struct Frontend {
    DustSourceManager sources;
    DustDiagnostics diags;
    DustTokenList tokens;
    DustFile *file;
    DustModuleSet *modules;
    DustHirProgram *hir;
} Frontend;

static void frontend_init(Frontend *fe) {
    dust_source_manager_init(&fe->sources);
    dust_diagnostics_init(&fe->diags);
    dust_token_list_init(&fe->tokens);
    fe->file = NULL;
    fe->modules = NULL;
    fe->hir = NULL;
}

static void frontend_free(Frontend *fe) {
    dust_hir_program_free(fe->hir);
    fe->hir = NULL;
    dust_modules_free(fe->modules);
    fe->modules = NULL;
    dust_file_free(fe->file);
    fe->file = NULL;
    dust_token_list_free(&fe->tokens);
    dust_diagnostics_free(&fe->diags);
    dust_source_manager_free(&fe->sources);
}

static void render_diags(const Frontend *fe) {
    dust_diagnostics_render(stderr, &fe->sources, &fe->diags);
}

/* 0 = success, otherwise process exit code. */
static int run_frontend(const char *path, FrontendStage stage, bool require_main,
                        Frontend *fe) {
    DustSpan span;
    DustSourceError source_error;
    DustSourceResult source_result;
    const DustSourceFile *source;
    frontend_init(fe);
    if (stage == FRONTEND_CHECK) {
        DustModuleSet *set = NULL;
        if (!dust_modules_load(&fe->sources, &fe->diags, path, &set)) {
            if (dust_diagnostics_has_errors(&fe->diags)) {
                render_diags(fe);
                frontend_free(fe);
                return DUST_EXIT_SOURCE_ERROR;
            }
            fprintf(stderr,
                    "dustc-bootstrap: internal error: could not load modules\n");
            frontend_free(fe);
            return DUST_EXIT_INTERNAL;
        }
        fe->modules = set;
        if (dust_diagnostics_has_errors(&fe->diags)) {
            render_diags(fe);
            frontend_free(fe);
            return DUST_EXIT_SOURCE_ERROR;
        }
        if (!dust_check_modules(set, require_main, &fe->diags, &fe->hir)) {
            render_diags(fe);
            frontend_free(fe);
            return DUST_EXIT_INTERNAL;
        }
        if (dust_diagnostics_has_errors(&fe->diags)) {
            render_diags(fe);
            frontend_free(fe);
            return DUST_EXIT_SOURCE_ERROR;
        }
        return DUST_EXIT_OK;
    }
    source_result = dust_source_load_file(&fe->sources, path, &span,
                                          &source_error);
    if (source_result != DUST_SOURCE_OK) {
        int rc = report_source_load_error(path, source_result, &source_error);
        frontend_free(fe);
        return rc;
    }
    source = dust_source_get(&fe->sources, span.file_id);
    if (source == NULL) {
        fprintf(stderr, "dustc-bootstrap: internal error: lost source file\n");
        frontend_free(fe);
        return DUST_EXIT_INTERNAL;
    }
    if (!dust_lex(source, &fe->tokens, &fe->diags)) {
        render_diags(fe);
        frontend_free(fe);
        return DUST_EXIT_INTERNAL;
    }
    if (dust_diagnostics_has_errors(&fe->diags)) {
        render_diags(fe);
        frontend_free(fe);
        return DUST_EXIT_SOURCE_ERROR;
    }
    if (stage == FRONTEND_LEX) {
        return DUST_EXIT_OK;
    }
    if (!dust_parse(source, &fe->tokens, &fe->diags, &fe->file)) {
        render_diags(fe);
        frontend_free(fe);
        return DUST_EXIT_INTERNAL;
    }
    if (dust_diagnostics_has_errors(&fe->diags)) {
        render_diags(fe);
        frontend_free(fe);
        return DUST_EXIT_SOURCE_ERROR;
    }
    return DUST_EXIT_OK;
}

static int cmd_lex(const char *path) {
    Frontend fe;
    DustStrBuf out;
    int rc = run_frontend(path, FRONTEND_LEX, false, &fe);
    if (rc != DUST_EXIT_OK) {
        return rc;
    }
    dust_sb_init(&out);
    if (!dust_token_list_dump(&fe.tokens, &out)) {
        dust_sb_free(&out);
        frontend_free(&fe);
        return DUST_EXIT_INTERNAL;
    }
    if (out.data != NULL) {
        (void)fwrite(out.data, 1, out.len, stdout);
    }
    dust_sb_free(&out);
    frontend_free(&fe);
    return DUST_EXIT_OK;
}

static int cmd_parse(const char *path) {
    Frontend fe;
    DustStrBuf out;
    int rc = run_frontend(path, FRONTEND_PARSE, false, &fe);
    if (rc != DUST_EXIT_OK) {
        return rc;
    }
    dust_sb_init(&out);
    if (!dust_ast_dump_file(fe.file, &out)) {
        dust_sb_free(&out);
        frontend_free(&fe);
        return DUST_EXIT_INTERNAL;
    }
    if (out.data != NULL) {
        (void)fwrite(out.data, 1, out.len, stdout);
    }
    dust_sb_free(&out);
    frontend_free(&fe);
    return DUST_EXIT_OK;
}

static int cmd_check(const char *path) {
    Frontend fe;
    int rc = run_frontend(path, FRONTEND_CHECK, false, &fe);
    if (rc != DUST_EXIT_OK) {
        return rc;
    }
    frontend_free(&fe);
    return DUST_EXIT_OK;
}

static int cmd_hir(const char *path) {
    Frontend fe;
    DustStrBuf out;
    int rc = run_frontend(path, FRONTEND_CHECK, false, &fe);
    if (rc != DUST_EXIT_OK) {
        return rc;
    }
    dust_sb_init(&out);
    if (!dust_hir_dump_program(fe.hir, &out)) {
        dust_sb_free(&out);
        frontend_free(&fe);
        return DUST_EXIT_INTERNAL;
    }
    if (out.data != NULL) {
        (void)fwrite(out.data, 1, out.len, stdout);
    }
    dust_sb_free(&out);
    frontend_free(&fe);
    return DUST_EXIT_OK;
}

static int cmd_dir(const char *path) {
    Frontend fe;
    DustDirProgram *dir;
    DustStrBuf out;
    int rc = run_frontend(path, FRONTEND_CHECK, false, &fe);
    if (rc != DUST_EXIT_OK) {
        return rc;
    }
    dir = dust_dir_lower_program(fe.hir, &fe.diags);
    if (dir == NULL || !dust_dir_run_passes(dir, &fe.diags)) {
        if (fe.diags.count != 0) {
            render_diags(&fe);
        }
        dust_dir_program_free(dir);
        frontend_free(&fe);
        return DUST_EXIT_INTERNAL;
    }
    dust_sb_init(&out);
    if (!dust_dir_dump_program(dir, &out)) {
        dust_sb_free(&out);
        dust_dir_program_free(dir);
        frontend_free(&fe);
        return DUST_EXIT_INTERNAL;
    }
    if (out.data != NULL) {
        (void)fwrite(out.data, 1, out.len, stdout);
    }
    dust_sb_free(&out);
    dust_dir_program_free(dir);
    frontend_free(&fe);
    return DUST_EXIT_OK;
}

static bool parse_profile(const char *text, DustCodegenProfile *out) {
    if (text == NULL) {
        return false;
    }
    if (strcmp(text, "host") == 0) {
        *out = DUST_CODEGEN_PROFILE_HOST;
        return true;
    }
    if (strcmp(text, "core") == 0) {
        *out = DUST_CODEGEN_PROFILE_CORE;
        return true;
    }
    if (strcmp(text, "alloc") == 0) {
        *out = DUST_CODEGEN_PROFILE_ALLOC;
        return true;
    }
    if (strcmp(text, "std") == 0) {
        *out = DUST_CODEGEN_PROFILE_STD;
        return true;
    }
    return false;
}

static int cmd_emit(const char *path, DustCodegenProfile profile, bool lib) {
    Frontend fe;
    DustDirProgram *dir;
    DustStrBuf out;
    int rc = run_frontend(path, FRONTEND_CHECK, false, &fe);
    if (rc != DUST_EXIT_OK) {
        return rc;
    }
    dir = dust_dir_lower_program(fe.hir, &fe.diags);
    if (dir == NULL || !dust_dir_run_passes(dir, &fe.diags)) {
        if (fe.diags.count != 0) {
            render_diags(&fe);
        }
        dust_dir_program_free(dir);
        frontend_free(&fe);
        return DUST_EXIT_INTERNAL;
    }
    if (profile == DUST_CODEGEN_PROFILE_CORE &&
        dust_codegen_dir_requires_allocator(dir)) {
        fprintf(stderr,
                "dustc-bootstrap: error[E9003]: core profile provides no "
                "allocator; this program uses Buf. Build with --profile alloc "
                "or host.\n");
        dust_dir_program_free(dir);
        frontend_free(&fe);
        return DUST_EXIT_SOURCE_ERROR;
    }
    if ((profile == DUST_CODEGEN_PROFILE_CORE ||
         profile == DUST_CODEGEN_PROFILE_ALLOC) &&
        dust_codegen_dir_requires_host(dir)) {
        fprintf(stderr,
                "dustc-bootstrap: error[E9003]: this program uses "
                "capability-scoped host I/O or argv, which the %s profile "
                "does not provide. Build with --profile host.\n",
                profile == DUST_CODEGEN_PROFILE_ALLOC ? "alloc" : "core");
        dust_dir_program_free(dir);
        frontend_free(&fe);
        return DUST_EXIT_SOURCE_ERROR;
    }
    dust_sb_init(&out);
    if (lib ? !dust_codegen_c11_dir_lib(dir, &out)
            : !dust_codegen_c11_dir_profile(dir, profile, &out)) {
        fprintf(stderr,
                "dustc-bootstrap: internal error: C11 code generation failed\n");
        dust_sb_free(&out);
        dust_dir_program_free(dir);
        frontend_free(&fe);
        return DUST_EXIT_INTERNAL;
    }
    if (out.data != NULL) {
        (void)fwrite(out.data, 1, out.len, stdout);
    }
    dust_sb_free(&out);
    dust_dir_program_free(dir);
    frontend_free(&fe);
    return DUST_EXIT_OK;
}

static char *default_output_path(const char *source_path) {
    const char *base = strrchr(source_path, '/');
    const char *stem;
    size_t stem_len;
    DustStrBuf out;
    base = base != NULL ? base + 1 : source_path;
    stem = base;
    stem_len = strlen(stem);
    if (stem_len > 5 && strcmp(stem + stem_len - 5, ".dust") == 0) {
        stem_len -= 5;
    }
    if (stem_len == 0) {
        return NULL;
    }
    dust_sb_init(&out);
    if (!dust_sb_append_cstr(&out, "build/") ||
        !dust_sb_append_mem(&out, stem, stem_len)) {
        dust_sb_free(&out);
        return NULL;
    }
    return dust_sb_detach(&out);
}

static const char *select_native_cc(void) {
    const char *cc = getenv("DUST_CC");
    if (cc == NULL || cc[0] == '\0') {
        cc = getenv("CC");
    }
    if (cc == NULL || cc[0] == '\0') {
        cc = "cc";
    }
    return cc;
}

static int cmd_build(const char *path, const char *output_path) {
    Frontend fe;
    DustBuildStatus status;
    char *generated_output = NULL;
    int rc = run_frontend(path, FRONTEND_CHECK, true, &fe);
    if (rc != DUST_EXIT_OK) {
        return rc;
    }
    if (output_path == NULL) {
        generated_output = default_output_path(path);
        if (generated_output == NULL) {
            frontend_free(&fe);
            print_usage_error("cannot derive a default output path");
            return DUST_EXIT_USAGE;
        }
        output_path = generated_output;
    }
    if (strcmp(path, output_path) == 0) {
        free(generated_output);
        frontend_free(&fe);
        print_usage_error("output path must differ from the input source");
        return DUST_EXIT_USAGE;
    }
    status = dust_build_native(fe.hir, path, output_path, select_native_cc(),
                               &fe.sources, &fe.diags);
    if (fe.diags.count != 0) {
        render_diags(&fe);
    }
    free(generated_output);
    frontend_free(&fe);
    switch (status) {
        case DUST_BUILD_OK: return DUST_EXIT_OK;
        case DUST_BUILD_ERR_NATIVE: return DUST_EXIT_NATIVE_CC;
        case DUST_BUILD_ERR_CODEGEN:
        case DUST_BUILD_ERR_IR:
        case DUST_BUILD_ERR_IO:
        case DUST_BUILD_ERR_RENAME:
        default: return DUST_EXIT_INTERNAL;
    }
}


/* ------------------------------------------------------------------------- */
/* S14-T04: project scaffolding and run/test commands.                       */
/* ------------------------------------------------------------------------- */

static bool valid_project_name(const char *name) {
    return dust_manifest_valid_name(name);
}

static int cmd_create(const char *name) {
    char dir[128], src[160], tests[160], build[160];
    char manifest[192], main_src[192], smoke[192], readme[192], ignore[192];
    static const char *manifest_fmt =
        "[package]\n"
        "name = \"%s\"\n"
        "version = \"%s\"\n"
        "edition = \"2026\"\n"
        "profile = \"host\"\n"
        "\n[targets]\n"
        "main = \"src/main.dust\"\n"
        "tests = [\"tests/smoke.dust\"]\n";
    static const char *main_fmt =
        "module %s;\n"
        "\n"
        "fn main() -> i32 {\n"
        "    print_str(\"hello from %s\\n\");\n"
        "    return 0;\n"
        "}\n";
    static const char *smoke_fmt =
        "fn main() -> i32 {\n"
        "    print_str(\"smoke ok\\n\");\n"
        "    return 0;\n"
        "}\n";
    static const char *readme_fmt =
        "# %s\n"
        "\n"
        "A Dust project created by `dustc-bootstrap create %s`.\n"
        "\n"
        "```sh\n"
        "dustc-bootstrap build %s/src/main.dust\n"
        "dustc-bootstrap run %s/src/main.dust\n"
        "dustc-bootstrap test %s/tests\n"
        "```\n";
    (void)manifest_fmt;
    (void)readme_fmt;
    if (!valid_project_name(name)) {
        print_usage_error("project name must be a Dust identifier (1..64 chars: A-Z a-z 0-9 _)");
        return DUST_EXIT_USAGE;
    }
    if (dust_host_path_exists(name)) {
        fprintf(stderr,
                "dustc-bootstrap: error[E4002]: '%s' already exists; refusing "
                "to overwrite project files\n", name);
        return DUST_EXIT_INTERNAL;
    }
    if (snprintf(dir, sizeof(dir), "%s", name) < 0 ||
        snprintf(src, sizeof(src), "%s/src", name) < 0 ||
        snprintf(tests, sizeof(tests), "%s/tests", name) < 0 ||
        snprintf(build, sizeof(build), "%s/build", name) < 0 ||
        snprintf(manifest, sizeof(manifest), "%s/dust.toml", name) < 0 ||
        snprintf(main_src, sizeof(main_src), "%s/src/main.dust", name) < 0 ||
        snprintf(smoke, sizeof(smoke), "%s/tests/smoke.dust", name) < 0 ||
        snprintf(readme, sizeof(readme), "%s/README.md", name) < 0 ||
        snprintf(ignore, sizeof(ignore), "%s/.gitignore", name) < 0) {
        print_usage_error("project path is too long");
        return DUST_EXIT_USAGE;
    }
    if (!dust_host_mkdir_p(dir) || !dust_host_mkdir_p(src) ||
        !dust_host_mkdir_p(tests) || !dust_host_mkdir_p(build)) {
        fprintf(stderr, "dustc-bootstrap: error[E4002]: cannot create project directories for '%s'\n", name);
        return DUST_EXIT_INTERNAL;
    }
    {
        char data[2048];
        int n = snprintf(data, sizeof(data), manifest_fmt, name, DUST_VERSION);
        if (n < 0 || (size_t)n >= sizeof(data) ||
            !dust_host_write_file(manifest, data, (size_t)n)) {
            fprintf(stderr, "dustc-bootstrap: error[E4002]: cannot write '%s'\n", manifest);
            return DUST_EXIT_INTERNAL;
        }
        {
            DustManifest check_manifest;
            DustManifestError manifest_error;
            if (!dust_manifest_load_file(manifest, &check_manifest,
                                         &manifest_error)) {
                fprintf(stderr,
                        "dustc-bootstrap: error[%s]: generated manifest is "
                        "invalid: %s\n",
                        manifest_error.kind == DUST_MANIFEST_ERR_IO
                            ? DUST_E_MANIFEST_IO
                            : DUST_E_MANIFEST,
                        manifest_error.message);
                return DUST_EXIT_INTERNAL;
            }
            dust_manifest_free(&check_manifest);
        }
        n = snprintf(data, sizeof(data), main_fmt, name, name);
        if (n < 0 || (size_t)n >= sizeof(data) ||
            !dust_host_write_file(main_src, data, (size_t)n)) {
            fprintf(stderr, "dustc-bootstrap: error[E4002]: cannot write '%s'\n", main_src);
            return DUST_EXIT_INTERNAL;
        }
        n = snprintf(data, sizeof(data), smoke_fmt, name, name);
        if (n < 0 || (size_t)n >= sizeof(data) ||
            !dust_host_write_file(smoke, data, (size_t)n)) {
            fprintf(stderr, "dustc-bootstrap: error[E4002]: cannot write '%s'\n", smoke);
            return DUST_EXIT_INTERNAL;
        }
        n = snprintf(data, sizeof(data), readme_fmt, name, name, name, name, name);
        if (n < 0 || (size_t)n >= sizeof(data) ||
            !dust_host_write_file(readme, data, (size_t)n)) {
            fprintf(stderr, "dustc-bootstrap: error[E4002]: cannot write '%s'\n", readme);
            return DUST_EXIT_INTERNAL;
        }
        n = snprintf(data, sizeof(data), "build/\n");
        if (n < 0 || !dust_host_write_file(ignore, data, (size_t)n)) {
            fprintf(stderr, "dustc-bootstrap: error[E4002]: cannot write '%s'\n", ignore);
            return DUST_EXIT_INTERNAL;
        }
    }
    printf("created project %s\n", name);
    printf("  %s\n  %s\n  %s\n", manifest, main_src, smoke);
    return DUST_EXIT_OK;
}

static int cmd_run(const char *path, int extra_argc, char **extra_argv) {
    char *out;
    char *child_argv[64];
    int code = 0;
    int i;
    int rc = cmd_build(path, NULL);
    if (rc != DUST_EXIT_OK) {
        return rc;
    }
    out = default_output_path(path);
    if (out == NULL) {
        print_usage_error("cannot derive a run output path");
        return DUST_EXIT_USAGE;
    }
    child_argv[0] = out;
    for (i = 0; i < extra_argc && i < 63; i++) {
        child_argv[i + 1] = extra_argv[i];
    }
    child_argv[i + 1] = NULL;
    if (!dust_host_run(child_argv, &code)) {
        fprintf(stderr,
                "dustc-bootstrap: error[E4002]: failed to run '%s'\n", out);
        free(out);
        return DUST_EXIT_INTERNAL;
    }
    free(out);
    return code;
}

typedef struct TestRunCtx {
    int passed;
    int failed;
} TestRunCtx;

static bool run_test_file(const char *path, void *ctx_ptr) {
    TestRunCtx *ctx = (TestRunCtx *)ctx_ptr;
    char *out;
    char *child_argv[2];
    int code = 0;
    int rc = cmd_build(path, NULL);
    if (rc != DUST_EXIT_OK) {
        fprintf(stderr, "test %s: build failed\n", path);
        ctx->failed++;
        return true;
    }
    out = default_output_path(path);
    if (out == NULL) {
        ctx->failed++;
        return true;
    }
    child_argv[0] = out;
    child_argv[1] = NULL;
    if (!dust_host_run(child_argv, &code) || code != 0) {
        fprintf(stderr, "test %s: failed (exit %d)\n", path, code);
        ctx->failed++;
    } else {
        printf("test %s: ok\n", path);
        ctx->passed++;
    }
    free(out);
    return true;
}

static int cmd_test(const char *dir) {
    TestRunCtx ctx;
    size_t count = 0;
    ctx.passed = 0;
    ctx.failed = 0;
    if (!dust_host_for_each_file(dir, ".dust", run_test_file, &ctx, &count)) {
        fprintf(stderr,
                "dustc-bootstrap: error[E4002]: cannot scan test directory '%s'\n",
                dir);
        return DUST_EXIT_INTERNAL;
    }
    if (count == 0) {
        fprintf(stderr,
                "dustc-bootstrap: error[E9004]: no .dust tests found in '%s'\n",
                dir);
        return DUST_EXIT_SOURCE_ERROR;
    }
    printf("tests: %d passed, %d failed\n", ctx.passed, ctx.failed);
    return ctx.failed == 0 ? DUST_EXIT_OK : DUST_EXIT_SOURCE_ERROR;
}

static int cmd_format(const char *path, bool write_back) {
    Frontend fe;
    DustStrBuf out;
    const DustSourceFile *source;
    bool ok;
    int rc = run_frontend(path, FRONTEND_LEX, false, &fe);
    if (rc != DUST_EXIT_OK) {
        return rc;
    }
    source = dust_source_get(&fe.sources, 1);
    dust_sb_init(&out);
    ok = source != NULL && dust_format_tokens(source, &fe.tokens, &out);
    if (!ok) {
        dust_sb_free(&out);
        frontend_free(&fe);
        fprintf(stderr, "dustc-bootstrap: error[E9005]: cannot format '%s'\n",
                path);
        return DUST_EXIT_INTERNAL;
    }
    if (write_back) {
        if (!dust_host_write_file(path, out.data != NULL ? out.data : "",
                                  out.len)) {
            dust_sb_free(&out);
            frontend_free(&fe);
            fprintf(stderr,
                    "dustc-bootstrap: error[E9006]: cannot write formatted '%s'\n",
                    path);
            return DUST_EXIT_INTERNAL;
        }
    } else if (out.data != NULL) {
        (void)fwrite(out.data, 1, out.len, stdout);
    }
    dust_sb_free(&out);
    frontend_free(&fe);
    return DUST_EXIT_OK;
}

static int report_manifest_error(const char *path,
                                  const DustManifestError *error) {
    const char *code = error->kind == DUST_MANIFEST_ERR_IO
                           ? DUST_E_MANIFEST_IO
                           : DUST_E_MANIFEST;
    if (error->line != 0) {
        fprintf(stderr, "dustc-bootstrap: error[%s]: %s:%zu:%zu: %s\n", code,
                path, error->line, error->column, error->message);
    } else {
        fprintf(stderr, "dustc-bootstrap: error[%s]: %s\n", code,
                error->message);
    }
    return DUST_EXIT_SOURCE_ERROR;
}

static int cmd_manifest(const char *path) {
    DustManifest manifest;
    DustManifestError error;
    char *resolved;
    size_t i;
    dust_manifest_init(&manifest);
    if (!dust_manifest_load_file(path, &manifest, &error)) {
        return report_manifest_error(path, &error);
    }
    printf("name=%s\n", manifest.name);
    printf("version=%s\n", manifest.version);
    printf("edition=%s\n", manifest.edition != NULL ? manifest.edition : "");
    printf("profile=%s\n", manifest.profile);
    printf("main=%s\n", manifest.main_path);
    resolved = dust_manifest_resolve_path(path, manifest.main_path);
    if (resolved == NULL) {
        fprintf(stderr,
                "dustc-bootstrap: error[E9005]: cannot resolve targets.main\n");
        dust_manifest_free(&manifest);
        return DUST_EXIT_INTERNAL;
    }
    printf("main_resolved=%s\n", resolved);
    free(resolved);
    printf("tests=%zu\n", manifest.test_count);
    for (i = 0; i < manifest.test_count; i++) {
        printf("test[%zu]=%s\n", i, manifest.test_paths[i]);
        resolved = dust_manifest_resolve_path(path, manifest.test_paths[i]);
        if (resolved == NULL) {
            fprintf(stderr,
                    "dustc-bootstrap: error[E9005]: cannot resolve a test "
                    "target\n");
            dust_manifest_free(&manifest);
            return DUST_EXIT_INTERNAL;
        }
        printf("test_resolved[%zu]=%s\n", i, resolved);
        free(resolved);
    }
    dust_manifest_free(&manifest);
    return DUST_EXIT_OK;
}

int dust_cli_main(int argc, char **argv) {
    const char *command;
    if (argc <= 1) {
        print_usage_error("missing command");
        return DUST_EXIT_USAGE;
    }
    command = argv[1];
    if (strcmp(command, "--version") == 0 || strcmp(command, "-V") == 0) {
        if (argc != 2) {
            print_usage_error("--version does not accept arguments");
            return DUST_EXIT_USAGE;
        }
        fputs(VERSION_TEXT, stdout);
        return DUST_EXIT_OK;
    }
    if (strcmp(command, "--help") == 0 || strcmp(command, "-h") == 0) {
        if (argc != 2) {
            print_usage_error("--help does not accept arguments");
            return DUST_EXIT_USAGE;
        }
        fputs(HELP_TEXT, stdout);
        return DUST_EXIT_OK;
    }
    if (strcmp(command, "lex") == 0) {
        if (argc != 3) {
            print_usage_error("lex requires exactly one FILE");
            return DUST_EXIT_USAGE;
        }
        return cmd_lex(argv[2]);
    }
    if (strcmp(command, "parse") == 0) {
        if (argc != 3) {
            print_usage_error("parse requires exactly one FILE");
            return DUST_EXIT_USAGE;
        }
        return cmd_parse(argv[2]);
    }
    if (strcmp(command, "hir") == 0) {
        if (argc != 3) {
            print_usage_error("hir requires exactly one FILE");
            return DUST_EXIT_USAGE;
        }
        return cmd_hir(argv[2]);
    }
    if (strcmp(command, "dir") == 0) {
        if (argc != 3) {
            print_usage_error("dir requires exactly one FILE");
            return DUST_EXIT_USAGE;
        }
        return cmd_dir(argv[2]);
    }
    if (strcmp(command, "emit") == 0) {
        DustCodegenProfile profile = DUST_CODEGEN_PROFILE_HOST;
        bool lib = false;
        int i;
        if (argc < 3) {
            print_usage_error("usage: emit FILE [--profile host|std|core|alloc] [--lib]");
            return DUST_EXIT_USAGE;
        }
        for (i = 3; i < argc; i++) {
            if (strcmp(argv[i], "--lib") == 0) {
                lib = true;
            } else if (strcmp(argv[i], "--profile") == 0 && i + 1 < argc) {
                if (!parse_profile(argv[++i], &profile)) {
                    print_usage_error("invalid --profile (expected host, std, core or alloc)");
                    return DUST_EXIT_USAGE;
                }
            } else {
                print_usage_error("usage: emit FILE [--profile host|std|core|alloc] [--lib]");
                return DUST_EXIT_USAGE;
            }
        }
        return cmd_emit(argv[2], profile, lib);
    }
    if (strcmp(command, "check") == 0) {
        if (argc != 3) {
            print_usage_error("check requires exactly one FILE");
            return DUST_EXIT_USAGE;
        }
        return cmd_check(argv[2]);
    }
    if (strcmp(command, "build") == 0) {
        if (argc == 3) {
            return cmd_build(argv[2], NULL);
        }
        if (argc == 5 && strcmp(argv[3], "-o") == 0) {
            return cmd_build(argv[2], argv[4]);
        }
        print_usage_error("usage: build FILE [-o OUT]");
        return DUST_EXIT_USAGE;
    }
    if (strcmp(command, "format") == 0) {
        if (argc == 3) {
            return cmd_format(argv[2], false);
        }
        if (argc == 4 && strcmp(argv[2], "--write") == 0) {
            return cmd_format(argv[3], true);
        }
        print_usage_error("usage: format [--write] FILE");
        return DUST_EXIT_USAGE;
    }
    if (strcmp(command, "create") == 0) {
        if (argc != 3) {
            print_usage_error("create requires exactly one PROJECT name");
            return DUST_EXIT_USAGE;
        }
        return cmd_create(argv[2]);
    }
    if (strcmp(command, "manifest") == 0) {
        if (argc != 3) {
            print_usage_error("manifest requires exactly one FILE");
            return DUST_EXIT_USAGE;
        }
        return cmd_manifest(argv[2]);
    }
    if (strcmp(command, "run") == 0) {
        if (argc < 3) {
            print_usage_error("run requires FILE [ARGS...]");
            return DUST_EXIT_USAGE;
        }
        return cmd_run(argv[2], argc - 3, argc > 3 ? &argv[3] : NULL);
    }
    if (strcmp(command, "test") == 0) {
        if (argc == 2) {
            return cmd_test("tests");
        }
        if (argc == 3) {
            return cmd_test(argv[2]);
        }
        print_usage_error("test requires at most one TEST_DIR");
        return DUST_EXIT_USAGE;
    }
    if (command[0] != '-') {
        if (argc == 2) {
            print_usage_error("direct source compilation is not supported; use check or build");
        } else {
            print_usage_error("unexpected extra arguments");
        }
        return DUST_EXIT_USAGE;
    }
    print_usage_error("unknown command or option");
    return DUST_EXIT_USAGE;
}
