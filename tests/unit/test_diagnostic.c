#include <dust/diagnostic.h>
#include <dust/source.h>
#include <dust/util.h>

#include "test_harness.h"

static DustSpan add_source(DustSourceManager *sm, const char *text) {
    DustSpan span = { 0, 0, 0 };
    DustSourceError error;
    (void)dust_source_add_bytes(sm, "test.dust", text, strlen(text), &span,
                                &error);
    return span;
}

static int contains(const char *text, const char *needle) {
    return text != NULL && strstr(text, needle) != NULL;
}

static int test_render_primary_snippet(void) {
    static const char source[] = "let x = 1\n";
    DustSourceManager sm;
    DustDiagnostics diags;
    DustDiagnostic *diag;
    DustSpan span;
    DustSpan eof;
    DustStrBuf out;
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    span = add_source(&sm, source);
    (void)span;
    eof.file_id = 1;
    eof.start = sizeof(source) - 1;
    eof.end = sizeof(source) - 1;
    diag = dust_diag_addf(&diags, DUST_SEV_ERROR, DUST_E_EXPECTED, eof,
                          "expected ';'");
    CHECK(diag != NULL);
    CHECK(dust_diag_label(diag, eof, "insert ';' here"));
    CHECK(dust_diag_note(diag, "statements require a semicolon"));
    dust_sb_init(&out);
    CHECK(dust_diagnostic_format(&out, &sm, diag));
    CHECK(out.data != NULL);
    CHECK(contains(out.data, "test.dust:2:1: error[E2001]: expected ';'"));
    CHECK(contains(out.data, "  |\n2 | \n  | ^"));
    CHECK(contains(out.data, "^ insert ';' here"));
    CHECK(contains(out.data, "= note: statements require a semicolon"));
    CHECK(dust_diagnostics_has_errors(&diags));
    CHECK_SIZE_EQ(dust_diagnostics_error_count(&diags), 1);
    dust_sb_free(&out);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    return 0;
}

static int test_crlf_and_multiline(void) {
    static const char source[] = "a\r\nb";
    DustSourceManager sm;
    DustDiagnostics diags;
    DustDiagnostic *diag;
    DustSpan span;
    DustStrBuf out;
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    span = add_source(&sm, source);
    (void)span;
    {
        DustSpan target = { 1, 3, 4 };
        diag = dust_diag_addf(&diags, DUST_SEV_ERROR, DUST_E_UNEXPECTED, target,
                              "unexpected token");
    }
    CHECK(diag != NULL);
    dust_sb_init(&out);
    CHECK(dust_diagnostic_format(&out, &sm, diag));
    CHECK(contains(out.data, "test.dust:2:1: error[E2002]: unexpected token"));
    CHECK(contains(out.data, "2 | b\n  | ^"));
    dust_sb_free(&out);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    return 0;
}

static int test_eof_column(void) {
    static const char source[] = "abc\n";
    DustSourceManager sm;
    DustDiagnostics diags;
    DustDiagnostic *diag;
    DustSpan span;
    DustSpan eof;
    DustStrBuf out;
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    span = add_source(&sm, source);
    (void)span;
    eof.file_id = 1;
    eof.start = sizeof(source) - 1;
    eof.end = sizeof(source) - 1;
    diag = dust_diag_addf(&diags, DUST_SEV_ERROR, DUST_E_EXPECTED, eof,
                          "unexpected end of file");
    CHECK(diag != NULL);
    dust_sb_init(&out);
    CHECK(dust_diagnostic_format(&out, &sm, diag));
    CHECK(contains(out.data, "test.dust:2:1: error[E2001]"));
    CHECK(contains(out.data, "2 | \n  | ^"));
    dust_sb_free(&out);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    return 0;
}

static int test_out_of_range_span_is_safe(void) {
    static const char source[] = "abc";
    DustSourceManager sm;
    DustDiagnostics diags;
    DustDiagnostic *diag;
    DustSpan span;
    DustSpan bad = { 1, 2, 99 };
    DustStrBuf out;
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    span = add_source(&sm, source);
    (void)span;
    diag = dust_diag_addf(&diags, DUST_SEV_ERROR, DUST_E_INTERNAL, bad,
                          "bad span");
    CHECK(diag != NULL);
    dust_sb_init(&out);
    CHECK(dust_diagnostic_format(&out, &sm, diag));
    CHECK(contains(out.data, "invalid source span 2..99"));
    dust_sb_free(&out);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    return 0;
}

static int test_no_file_and_deterministic(void) {
    DustDiagnostics diags;
    DustDiagnostic *diag;
    DustSpan none = { 0, 0, 0 };
    DustStrBuf first;
    DustStrBuf second;
    dust_diagnostics_init(&diags);
    diag = dust_diag_addf(&diags, DUST_SEV_WARNING, DUST_E_SOURCE_IO, none,
                          "synthetic");
    CHECK(diag != NULL);
    dust_sb_init(&first);
    dust_sb_init(&second);
    CHECK(dust_diagnostic_format(&first, NULL, diag));
    CHECK(dust_diagnostic_format(&second, NULL, diag));
    CHECK_STR_EQ(first.data, "?: warning[E0001]: synthetic\n");
    CHECK_STR_EQ(first.data, second.data);
    CHECK(!dust_diagnostics_has_errors(&diags));
    CHECK_SIZE_EQ(dust_diagnostics_error_count(&diags), 0);
    dust_sb_free(&first);
    dust_sb_free(&second);
    dust_diagnostics_free(&diags);
    return 0;
}

static int test_tabs_render_with_display_caret(void) {
    static const char source[] = "\tx\n";
    DustSourceManager sm;
    DustDiagnostics diags;
    DustDiagnostic *diag;
    DustSpan span;
    DustSpan target = { 1, 1, 2 };
    DustStrBuf out;
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    span = add_source(&sm, source);
    (void)span;
    diag = dust_diag_addf(&diags, DUST_SEV_ERROR, DUST_E_UNEXPECTED, target,
                          "tab target");
    CHECK(diag != NULL);
    dust_sb_init(&out);
    CHECK(dust_diagnostic_format(&out, &sm, diag));
    CHECK(contains(out.data, "1 |     x"));
    CHECK(contains(out.data, "  |     ^"));
    dust_sb_free(&out);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    return 0;
}

int main(void) {
    static const DustTestCase tests[] = {
        { "render_primary_snippet", test_render_primary_snippet },
        { "crlf_and_multiline", test_crlf_and_multiline },
        { "eof_column", test_eof_column },
        { "out_of_range_span_is_safe", test_out_of_range_span_is_safe },
        { "no_file_and_deterministic", test_no_file_and_deterministic },
        { "tabs_render_with_display_caret", test_tabs_render_with_display_caret }
    };
    return dust_run_tests("test_diagnostic", tests,
                          sizeof(tests) / sizeof(tests[0]));
}
