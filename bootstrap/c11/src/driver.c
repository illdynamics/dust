#include <dust/driver.h>
#include <dust/codegen.h>
#include <dust/dir.h>
#include <dust/host.h>
#include <dust/util.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static DustSpan source_file_span(const DustSourceManager *sources) {
    DustSpan span = { 0, 0, 0 };
    const DustSourceFile *file = dust_source_get(sources, 1);
    if (file != NULL) {
        span.file_id = file->id;
        span.end = file->len;
    }
    return span;
}

static bool parent_directory(const char *path, DustStrBuf *out) {
    const char *slash = strrchr(path, '/');
    if (slash == NULL) {
        return dust_sb_append_cstr(out, ".");
    }
    if (slash == path) {
        return dust_sb_append_cstr(out, "/");
    }
    return dust_sb_append_mem(out, path, (size_t)(slash - path));
}

DustBuildStatus dust_build_native(const DustHirProgram *program,
                                  const char *source_path,
                                  const char *output_path,
                                  const char *cc,
                                  const DustSourceManager *sources,
                                  DustDiagnostics *diags) {
    DustSpan span = source_file_span(sources);
    DustStrBuf c_code;
    DustStrBuf parent;
    DustStrBuf temp_c;
    DustStrBuf temp_exe;
    DustStrBuf final_c;
    char *argv[13];
    long pid = (long)getpid();
    bool ok;
    (void)source_path;

    dust_sb_init(&c_code);
    dust_sb_init(&parent);
    dust_sb_init(&temp_c);
    dust_sb_init(&temp_exe);
    dust_sb_init(&final_c);

    {
        DustDirProgram *dir = dust_dir_lower_program(program, diags);
        bool ir_ok = dir != NULL && dust_dir_run_passes(dir, diags);
        bool codegen_ok = false;
        if (ir_ok) {
            codegen_ok = dust_codegen_c11_dir(dir, &c_code);
        }
        dust_dir_program_free(dir);
        if (!ir_ok) {
            dust_sb_free(&c_code);
            dust_sb_free(&parent);
            dust_sb_free(&temp_c);
            dust_sb_free(&temp_exe);
            dust_sb_free(&final_c);
            return DUST_BUILD_ERR_IR;
        }
        if (!codegen_ok) {
            (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_CODEGEN, span,
                                 "C11 code generation failed for verified DIR");
            dust_sb_free(&c_code);
            dust_sb_free(&parent);
            dust_sb_free(&temp_c);
            dust_sb_free(&temp_exe);
            dust_sb_free(&final_c);
            return DUST_BUILD_ERR_CODEGEN;
        }
    }
    if (!parent_directory(output_path, &parent)) {
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_BUILD_IO, span,
                             "cannot determine output directory for '%s'",
                             output_path);
        dust_sb_free(&c_code);
        dust_sb_free(&parent);
        return DUST_BUILD_ERR_IO;
    }
    if (!dust_host_mkdir_p(parent.data)) {
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_BUILD_IO, span,
                             "cannot create output directory '%s'", parent.data);
        dust_sb_free(&c_code);
        dust_sb_free(&parent);
        return DUST_BUILD_ERR_IO;
    }
    if (!dust_sb_appendf(&temp_c, "%s.tmp.%ld.c", output_path, pid) ||
        !dust_sb_appendf(&temp_exe, "%s.tmp.%ld", output_path, pid) ||
        !dust_sb_appendf(&final_c, "%s.c", output_path)) {
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_OOM, span,
                             "out of memory while constructing build paths");
        dust_sb_free(&c_code);
        dust_sb_free(&parent);
        dust_sb_free(&temp_c);
        dust_sb_free(&temp_exe);
        dust_sb_free(&final_c);
        return DUST_BUILD_ERR_IO;
    }
    dust_host_remove(temp_c.data);
    dust_host_remove(temp_exe.data);
    if (!dust_host_write_file(temp_c.data, c_code.data, c_code.len)) {
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_BUILD_IO, span,
                             "cannot write generated C file '%s'", temp_c.data);
        dust_sb_free(&c_code);
        dust_sb_free(&parent);
        dust_sb_free(&temp_c);
        dust_sb_free(&temp_exe);
        dust_sb_free(&final_c);
        return DUST_BUILD_ERR_IO;
    }
    argv[0] = (char *)(cc != NULL ? cc : "cc");
    argv[1] = (char *)"-std=c11";
    argv[2] = (char *)"-O2";
    argv[3] = (char *)"-Wall";
    argv[4] = (char *)"-Wextra";
    argv[5] = (char *)"-Werror";
    argv[6] = (char *)"-Wno-unused-function";
    argv[7] = (char *)"-o";
    argv[8] = temp_exe.data;
    argv[9] = temp_c.data;
    argv[10] = NULL;
    ok = dust_host_spawn(argv);
    if (!ok) {
        DustDiagnostic *diag = dust_diag_addf(
            diags, DUST_SEV_ERROR, DUST_E_NATIVE_CC, span,
            "native C compiler/linker '%s' failed", argv[0]);
        (void)dust_diag_note(diag,
                             "no executable was written; generated C was discarded");
        dust_host_remove(temp_c.data);
        dust_host_remove(temp_exe.data);
        dust_sb_free(&c_code);
        dust_sb_free(&parent);
        dust_sb_free(&temp_c);
        dust_sb_free(&temp_exe);
        dust_sb_free(&final_c);
        return DUST_BUILD_ERR_NATIVE;
    }
    if (!dust_host_rename(temp_exe.data, output_path)) {
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_BUILD_RENAME, span,
                             "cannot move executable to '%s'", output_path);
        dust_host_remove(temp_c.data);
        dust_host_remove(temp_exe.data);
        dust_sb_free(&c_code);
        dust_sb_free(&parent);
        dust_sb_free(&temp_c);
        dust_sb_free(&temp_exe);
        dust_sb_free(&final_c);
        return DUST_BUILD_ERR_RENAME;
    }
    if (!dust_host_rename(temp_c.data, final_c.data)) {
        (void)dust_diag_addf(diags, DUST_SEV_WARNING, DUST_E_BUILD_RENAME, span,
                             "executable written but generated C could not be retained as '%s'",
                             final_c.data);
    }
    dust_sb_free(&c_code);
    dust_sb_free(&parent);
    dust_sb_free(&temp_c);
    dust_sb_free(&temp_exe);
    dust_sb_free(&final_c);
    return DUST_BUILD_OK;
}
