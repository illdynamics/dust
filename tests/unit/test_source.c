#include <dust/source.h>

#include "test_harness.h"

static DustSourceResult add_text(DustSourceManager *sm, const char *path,
                                 const char *text, size_t len, DustSpan *span,
                                 DustSourceError *error) {
    return dust_source_add_bytes(sm, path, text, len, span, error);
}

static int test_empty_source(void) {
    DustSourceManager sm;
    DustSourceError error;
    DustSpan span;
    const DustSourceFile *file;
    const char *line_text = NULL;
    size_t len = 123;
    size_t line = 0;
    size_t column = 0;
    dust_source_manager_init(&sm);
    CHECK_SIZE_EQ(add_text(&sm, "empty.dust", "", 0, &span, &error),
                  DUST_SOURCE_OK);
    CHECK_SIZE_EQ(span.file_id, 1);
    CHECK_SIZE_EQ(span.start, 0);
    CHECK_SIZE_EQ(span.end, 0);
    file = dust_source_get(&sm, 1);
    CHECK(file != NULL);
    CHECK_SIZE_EQ(file->len, 0);
    CHECK_SIZE_EQ(file->line_count, 1);
    CHECK(dust_source_line_col(file, 0, &line, &column));
    CHECK_SIZE_EQ(line, 1);
    CHECK_SIZE_EQ(column, 1);
    CHECK(dust_source_line_text(file, 0, &line_text, &len));
    CHECK_SIZE_EQ(len, 0);
    CHECK(line_text != NULL);
    dust_source_manager_free(&sm);
    return 0;
}

static int test_line_map_lf_crlf_cr(void) {
    static const char text[] = "a\r\nb\rc\nd";
    DustSourceManager sm;
    DustSourceError error;
    DustSpan span;
    const DustSourceFile *file;
    const char *line_text = NULL;
    size_t len = 0;
    size_t line = 0;
    size_t column = 0;
    dust_source_manager_init(&sm);
    CHECK_SIZE_EQ(add_text(&sm, "lines.dust", text, sizeof(text) - 1, &span,
                           &error), DUST_SOURCE_OK);
    file = dust_source_get(&sm, span.file_id);
    CHECK(file != NULL);
    CHECK_SIZE_EQ(file->line_count, 4);
    CHECK_SIZE_EQ(file->line_starts[0], 0);
    CHECK_SIZE_EQ(file->line_starts[1], 3);
    CHECK_SIZE_EQ(file->line_starts[2], 5);
    CHECK_SIZE_EQ(file->line_starts[3], 7);
    CHECK(dust_source_line_col(file, 3, &line, &column));
    CHECK_SIZE_EQ(line, 2);
    CHECK_SIZE_EQ(column, 1);
    CHECK(dust_source_line_text(file, 0, &line_text, &len));
    CHECK_SIZE_EQ(len, 1);
    CHECK_MEM_EQ(line_text, "a", 1);
    CHECK(dust_source_line_text(file, 3, &line_text, &len));
    CHECK_SIZE_EQ(len, 1);
    CHECK_MEM_EQ(line_text, "d", 1);
    dust_source_manager_free(&sm);
    return 0;
}

static int test_utf8_columns(void) {
    static const char text[] = "a\xC3\xA9z";
    DustSourceManager sm;
    DustSourceError error;
    DustSpan span;
    const DustSourceFile *file;
    size_t line = 0;
    size_t column = 0;
    dust_source_manager_init(&sm);
    CHECK_SIZE_EQ(add_text(&sm, "utf8.dust", text, sizeof(text) - 1, &span,
                           &error), DUST_SOURCE_OK);
    file = dust_source_get(&sm, span.file_id);
    CHECK(file != NULL);
    CHECK(dust_source_line_col(file, 3, &line, &column));
    CHECK_SIZE_EQ(line, 1);
    CHECK_SIZE_EQ(column, 4);
    CHECK(dust_utf8_validate(text, sizeof(text) - 1, NULL));
    dust_source_manager_free(&sm);
    return 0;
}

static int test_valid_utf8_edges(void) {
    /* U+0080, U+07FF, U+0800, U+D7FF, U+E000, U+FFFF, U+10000, U+10FFFF. */
    static const char edges[] = {
        (char)0xC2, (char)0x80, (char)0xDF, (char)0xBF,
        (char)0xE0, (char)0xA0, (char)0x80, (char)0xED, (char)0x9F,
        (char)0xBF, (char)0xEE, (char)0x80, (char)0x80, (char)0xEF,
        (char)0xBF, (char)0xBF, (char)0xF0, (char)0x90, (char)0x80,
        (char)0x80, (char)0xF4, (char)0x8F, (char)0xBF, (char)0xBF
    };
    CHECK(dust_utf8_validate(edges, sizeof(edges), NULL));
    return 0;
}

static int test_invalid_utf8(void) {
    static const char truncated[] = { 'a', (char)0xC3 };
    static const char overlong[] = { (char)0xC0, (char)0xAF };
    static const char surrogate[] = { (char)0xED, (char)0xA0, (char)0x80 };
    static const char above_max[] = {
        (char)0xF4, (char)0x90, (char)0x80, (char)0x80
    };
    static const char lone_cont[] = { (char)0x80 };
    static const char bad_cont[] = { (char)0xC2, (char)0x20 };
    DustSourceManager sm;
    DustSourceError error;
    DustSpan span;
    size_t bad = 99;
    dust_source_manager_init(&sm);
    CHECK_SIZE_EQ(add_text(&sm, "bad.dust", truncated, sizeof(truncated), &span,
                           &error), DUST_SOURCE_ERR_UTF8);
    CHECK_SIZE_EQ(error.offset, 1);
    CHECK_SIZE_EQ(sm.count, 0);
    CHECK_SIZE_EQ(add_text(&sm, "bad.dust", overlong, sizeof(overlong), &span,
                           &error), DUST_SOURCE_ERR_UTF8);
    CHECK_SIZE_EQ(error.offset, 0);
    CHECK_SIZE_EQ(add_text(&sm, "bad.dust", surrogate, sizeof(surrogate), &span,
                           &error), DUST_SOURCE_ERR_UTF8);
    CHECK_SIZE_EQ(error.offset, 0);
    CHECK_SIZE_EQ(add_text(&sm, "bad.dust", above_max, sizeof(above_max), &span,
                           &error), DUST_SOURCE_ERR_UTF8);
    CHECK_SIZE_EQ(error.offset, 0);
    CHECK_SIZE_EQ(add_text(&sm, "bad.dust", lone_cont, sizeof(lone_cont), &span,
                           &error), DUST_SOURCE_ERR_UTF8);
    CHECK_SIZE_EQ(error.offset, 0);
    CHECK_SIZE_EQ(add_text(&sm, "bad.dust", bad_cont, sizeof(bad_cont), &span,
                           &error), DUST_SOURCE_ERR_UTF8);
    CHECK_SIZE_EQ(error.offset, 0);
    CHECK(!dust_utf8_validate(truncated, sizeof(truncated), &bad));
    CHECK_SIZE_EQ(bad, 1);
    dust_source_manager_free(&sm);
    return 0;
}

static int test_nul_rejected(void) {
    static const char text[] = { 'a', '\0', 'b' };
    DustSourceManager sm;
    DustSourceError error;
    DustSpan span;
    dust_source_manager_init(&sm);
    CHECK_SIZE_EQ(add_text(&sm, "nul.dust", text, sizeof(text), &span, &error),
                  DUST_SOURCE_ERR_NUL);
    CHECK_SIZE_EQ(error.offset, 1);
    dust_source_manager_free(&sm);
    return 0;
}

static int test_file_ids_and_span_validation(void) {
    DustSourceManager sm;
    DustSourceError error;
    DustSpan first;
    DustSpan second;
    DustSpan invalid;
    dust_source_manager_init(&sm);
    CHECK_SIZE_EQ(add_text(&sm, "one.dust", "abc", 3, &first, &error),
                  DUST_SOURCE_OK);
    CHECK_SIZE_EQ(add_text(&sm, "two.dust", "defg", 4, &second, &error),
                  DUST_SOURCE_OK);
    CHECK_SIZE_EQ(first.file_id, 1);
    CHECK_SIZE_EQ(second.file_id, 2);
    CHECK(dust_source_get(&sm, 1) != NULL);
    CHECK(dust_source_get(&sm, 2) != NULL);
    CHECK(dust_source_get(&sm, 3) == NULL);
    invalid.file_id = 1;
    invalid.start = 0;
    invalid.end = 3;
    CHECK(dust_span_is_valid(&sm, invalid));
    invalid.start = 3;
    invalid.end = 3;
    CHECK(dust_span_is_valid(&sm, invalid));
    invalid.start = 0;
    invalid.end = 4;
    CHECK(!dust_span_is_valid(&sm, invalid));
    invalid.start = 2;
    invalid.end = 1;
    CHECK(!dust_span_is_valid(&sm, invalid));
    invalid.file_id = 99;
    invalid.start = 0;
    invalid.end = 0;
    CHECK(!dust_span_is_valid(&sm, invalid));
    dust_source_manager_free(&sm);
    return 0;
}

int main(void) {
    static const DustTestCase tests[] = {
        { "empty_source", test_empty_source },
        { "line_map_lf_crlf_cr", test_line_map_lf_crlf_cr },
        { "utf8_columns", test_utf8_columns },
        { "valid_utf8_edges", test_valid_utf8_edges },
        { "invalid_utf8", test_invalid_utf8 },
        { "nul_rejected", test_nul_rejected },
        { "file_ids_and_span_validation", test_file_ids_and_span_validation }
    };
    return dust_run_tests("test_source", tests, sizeof(tests) / sizeof(tests[0]));
}
