#include <dust/diagnostic.h>
#include <dust/fmt.h>
#include <dust/lexer.h>
#include <dust/source.h>
#include <dust/token.h>
#include <dust/util.h>

#include "test_harness.h"

#include <stdlib.h>
#include <string.h>

/* Formats text; returns 0 on success and fills out (owned by caller). */
static int format_text(const char *text, DustStrBuf *out) {
    DustSourceManager sm;
    DustDiagnostics diags;
    DustTokenList tokens;
    DustSpan span;
    DustSourceError error;
    const DustSourceFile *source;
    int rc = 1;
    dust_source_manager_init(&sm);
    dust_diagnostics_init(&diags);
    dust_token_list_init(&tokens);
    dust_sb_init(out);
    if (dust_source_add_bytes(&sm, "fmt.dust", text, strlen(text), &span,
                              &error) != DUST_SOURCE_OK) {
        goto done;
    }
    source = dust_source_get(&sm, span.file_id);
    if (source == NULL || !dust_lex(source, &tokens, &diags)) {
        goto done;
    }
    if (dust_diagnostics_has_errors(&diags)) {
        goto done;
    }
    if (!dust_format_tokens(source, &tokens, out)) {
        goto done;
    }
    rc = 0;
done:
    dust_token_list_free(&tokens);
    dust_diagnostics_free(&diags);
    dust_source_manager_free(&sm);
    return rc;
}

static int test_basic_layout(void) {
    DustStrBuf out;
    static const char *const expected =
        "fn main() -> i32 {\n"
        "    let x: i32 = 1;\n"
        "    return x;\n"
        "}\n";
    CHECK_INT_EQ(format_text("fn main()->i32{let x:i32=1;return x;}", &out), 0);
    CHECK_STR_EQ(out.data, expected);
    dust_sb_free(&out);
    return 0;
}

static int test_idempotent(void) {
    static const char text[] =
        "fn main()->i32{let x:i32=1;if x>0{return x;}else{return 0;}}";
    DustStrBuf first;
    DustStrBuf second;
    CHECK_INT_EQ(format_text(text, &first), 0);
    CHECK_INT_EQ(format_text(first.data, &second), 0);
    CHECK_STR_EQ(second.data, first.data);
    dust_sb_free(&first);
    dust_sb_free(&second);
    return 0;
}

static int test_comments_and_literals(void) {
    DustStrBuf out;
    static const char text[] =
        "// header\nfn main(){/* block */print(\"a  b\\\\n\");// tail\n}\n";
    CHECK_INT_EQ(format_text(text, &out), 0);
    CHECK(strstr(out.data, "// header\n") != NULL);
    CHECK(strstr(out.data, "/* block */") != NULL);
    CHECK(strstr(out.data, "// tail\n") != NULL);
    CHECK(strstr(out.data, "\"a  b\\\\n\"") != NULL);
    CHECK(strstr(out.data, "    print(") != NULL);
    dust_sb_free(&out);
    return 0;
}

static int test_unary_and_binary(void) {
    DustStrBuf out;
    static const char text[] =
        "fn f(a:i32)->i32{let b:i32=-a;return b+1;}";
    CHECK_INT_EQ(format_text(text, &out), 0);
    CHECK(strstr(out.data, "let b: i32 = -a;") != NULL);
    CHECK(strstr(out.data, "return b + 1;") != NULL);
    dust_sb_free(&out);
    return 0;
}

static int test_empty_and_whitespace(void) {
    DustStrBuf out;
    CHECK_INT_EQ(format_text("", &out), 0);
    CHECK_SIZE_EQ(out.len, 0);
    dust_sb_free(&out);
    CHECK_INT_EQ(format_text("   \n\t\n", &out), 0);
    CHECK_SIZE_EQ(out.len, 0);
    dust_sb_free(&out);
    return 0;
}

int main(void) {
    static const DustTestCase tests[] = {
        { "basic_layout", test_basic_layout },
        { "idempotent", test_idempotent },
        { "comments_and_literals", test_comments_and_literals },
        { "unary_and_binary", test_unary_and_binary },
        { "empty_and_whitespace", test_empty_and_whitespace }
    };
    return dust_run_tests("test_fmt", tests, sizeof(tests) / sizeof(tests[0]));
}
