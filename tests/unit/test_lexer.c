#include <dust/diagnostic.h>
#include <dust/lexer.h>
#include <dust/source.h>
#include <dust/token.h>
#include <dust/util.h>

#include "test_harness.h"

typedef struct LexFixture {
    DustSourceManager sources;
    DustDiagnostics diags;
    DustTokenList tokens;
} LexFixture;

static int fixture_init(LexFixture *fx, const char *text, size_t len) {
    DustSpan span;
    DustSourceError error;
    dust_source_manager_init(&fx->sources);
    dust_diagnostics_init(&fx->diags);
    dust_token_list_init(&fx->tokens);
    if (dust_source_add_bytes(&fx->sources, "lex.dust", text, len, &span,
                              &error) != DUST_SOURCE_OK) {
        return 1;
    }
    if (!dust_lex(dust_source_get(&fx->sources, span.file_id), &fx->tokens,
                  &fx->diags)) {
        return 1;
    }
    return 0;
}

static int fixture_init_cstr(LexFixture *fx, const char *text) {
    return fixture_init(fx, text, strlen(text));
}

static void fixture_free(LexFixture *fx) {
    dust_token_list_free(&fx->tokens);
    dust_diagnostics_free(&fx->diags);
    dust_source_manager_free(&fx->sources);
}

static int test_identifiers_and_keywords(void) {
    LexFixture fx;
    static const DustTokenKind expected[] = {
        DUST_TOK_KW_FN, DUST_TOK_IDENT, DUST_TOK_UNDERSCORE, DUST_TOK_IDENT,
        DUST_TOK_KW_IF, DUST_TOK_IDENT, DUST_TOK_EOF
    };
    size_t i;
    CHECK_INT_EQ(fixture_init_cstr(&fx, "fn main _ _x if iffy"), 0);
    CHECK(!dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(fx.tokens.count, sizeof(expected) / sizeof(expected[0]));
    for (i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        CHECK_INT_EQ(fx.tokens.items[i].kind, expected[i]);
    }
    CHECK_SIZE_EQ(fx.tokens.items[0].span.start, 0);
    CHECK_SIZE_EQ(fx.tokens.items[0].span.end, 2);
    CHECK_SIZE_EQ(fx.tokens.items[1].span.start, 3);
    CHECK_SIZE_EQ(fx.tokens.items[1].span.end, 7);
    CHECK_SIZE_EQ(fx.tokens.items[2].span.start, 8);
    CHECK_SIZE_EQ(fx.tokens.items[2].span.end, 9);
    CHECK_SIZE_EQ(fx.tokens.items[3].span.start, 10);
    CHECK_SIZE_EQ(fx.tokens.items[3].span.end, 12);
    CHECK_SIZE_EQ(fx.tokens.items[6].span.start, 20);
    CHECK_SIZE_EQ(fx.tokens.items[6].span.end, 20);
    fixture_free(&fx);
    return 0;
}

static int test_integer_literals(void) {
    LexFixture fx;
    static const uint64_t values[] = { 0, 42, 1000, 42, 10, 42 };
    size_t i;
    CHECK_INT_EQ(fixture_init_cstr(&fx, "0 42 1_000 0x2A 0b1010 0o52"), 0);
    CHECK(!dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(fx.tokens.count, 7);
    for (i = 0; i < 6; i++) {
        CHECK_INT_EQ(fx.tokens.items[i].kind, DUST_TOK_INT);
        CHECK(fx.tokens.items[i].int_value == values[i]);
        CHECK(!fx.tokens.items[i].int_overflow);
    }
    CHECK_SIZE_EQ(fx.tokens.items[3].int_radix, 16);
    CHECK_SIZE_EQ(fx.tokens.items[4].int_radix, 2);
    CHECK_SIZE_EQ(fx.tokens.items[5].int_radix, 8);
    fixture_free(&fx);
    return 0;
}

static int test_malformed_numbers(void) {
    LexFixture fx;
    CHECK_INT_EQ(fixture_init_cstr(&fx, "0x 0b102 1__2 1e"), 0);
    CHECK(dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(dust_diagnostics_error_count(&fx.diags), 4);
    CHECK(dust_diagnostics_error_count(&fx.diags) == 4);
    CHECK(fx.tokens.items[0].kind == DUST_TOK_INT);
    fixture_free(&fx);
    return 0;
}

static int test_float_literals(void) {
    LexFixture fx;
    CHECK_INT_EQ(fixture_init_cstr(&fx, "1.5 1e2 2.5e-3"), 0);
    CHECK(!dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(fx.tokens.count, 4);
    CHECK_INT_EQ(fx.tokens.items[0].kind, DUST_TOK_FLOAT);
    CHECK_INT_EQ(fx.tokens.items[1].kind, DUST_TOK_FLOAT);
    CHECK_INT_EQ(fx.tokens.items[2].kind, DUST_TOK_FLOAT);
    CHECK_INT_EQ(fx.tokens.items[3].kind, DUST_TOK_EOF);
    fixture_free(&fx);
    return 0;
}

static int test_string_escapes(void) {
    LexFixture fx;
    static const char source[] = "\"a\\n\\t\\x41\\u{1F600}\"";
    static const unsigned char expected[] = {
        'a', '\n', '\t', 'A', 0xF0, 0x9F, 0x98, 0x80
    };
    CHECK_INT_EQ(fixture_init(&fx, source, sizeof(source) - 1), 0);
    CHECK(!dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(fx.tokens.count, 2);
    CHECK_INT_EQ(fx.tokens.items[0].kind, DUST_TOK_STRING);
    CHECK_SIZE_EQ(fx.tokens.items[0].value_len, sizeof(expected));
    CHECK_MEM_EQ(fx.tokens.items[0].value, expected, sizeof(expected));
    CHECK_SIZE_EQ(fx.tokens.items[0].scalar_count, 5);
    fixture_free(&fx);
    return 0;
}

static int test_char_literals(void) {
    LexFixture fx;
    static const char source[] = "'\\n' 'é' '\\u{41}'";
    CHECK_INT_EQ(fixture_init(&fx, source, sizeof(source) - 1), 0);
    CHECK(!dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(fx.tokens.count, 4);
    CHECK_INT_EQ(fx.tokens.items[0].kind, DUST_TOK_CHAR);
    CHECK_SIZE_EQ(fx.tokens.items[0].value_len, 1);
    CHECK_SIZE_EQ(fx.tokens.items[0].scalar_count, 1);
    CHECK_SIZE_EQ(fx.tokens.items[1].value_len, 2);
    CHECK_SIZE_EQ(fx.tokens.items[1].scalar_count, 1);
    CHECK_SIZE_EQ(fx.tokens.items[2].value_len, 1);
    CHECK_INT_EQ(fx.tokens.items[2].value[0], 'A');
    fixture_free(&fx);
    return 0;
}

static int test_bad_literals(void) {
    LexFixture fx;
    CHECK_INT_EQ(fixture_init_cstr(&fx, "\"\\q\" 'ab' '\\u{110000}'"), 0);
    CHECK(dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(dust_diagnostics_error_count(&fx.diags), 3);
    fixture_free(&fx);

    CHECK_INT_EQ(fixture_init_cstr(&fx, "\"abc"), 0);
    CHECK(dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(dust_diagnostics_error_count(&fx.diags), 1);
    fixture_free(&fx);
    return 0;
}

static int test_comments(void) {
    LexFixture fx;
    CHECK_INT_EQ(fixture_init_cstr(&fx,
        "/* outer /* nested */ done */ // line\n fn"), 0);
    CHECK(!dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(fx.tokens.count, 2);
    CHECK_INT_EQ(fx.tokens.items[0].kind, DUST_TOK_KW_FN);
    fixture_free(&fx);

    CHECK_INT_EQ(fixture_init_cstr(&fx, "/* unterminated"), 0);
    CHECK(dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(dust_diagnostics_error_count(&fx.diags), 1);
    fixture_free(&fx);
    return 0;
}

static int test_operators_longest_match(void) {
    LexFixture fx;
    static const char source[] =
        "( ) { } [ ] , ; : :: . .. ..= -> => ? @ # _ "
        "+ - * / % & | ^ ! ~ = == != < <= > >= << >> && || "
        "+= -= *= /= %= &= |= ^= <<= >>=";
    static const DustTokenKind expected[] = {
        DUST_TOK_LPAREN, DUST_TOK_RPAREN, DUST_TOK_LBRACE, DUST_TOK_RBRACE,
        DUST_TOK_LBRACKET, DUST_TOK_RBRACKET, DUST_TOK_COMMA,
        DUST_TOK_SEMICOLON, DUST_TOK_COLON, DUST_TOK_COLONCOLON,
        DUST_TOK_DOT, DUST_TOK_DOTDOT, DUST_TOK_DOTDOTEQ, DUST_TOK_ARROW,
        DUST_TOK_FATARROW, DUST_TOK_QUESTION, DUST_TOK_AT, DUST_TOK_HASH,
        DUST_TOK_UNDERSCORE, DUST_TOK_PLUS, DUST_TOK_MINUS, DUST_TOK_STAR,
        DUST_TOK_SLASH, DUST_TOK_PERCENT, DUST_TOK_AMP, DUST_TOK_PIPE,
        DUST_TOK_CARET, DUST_TOK_BANG, DUST_TOK_TILDE, DUST_TOK_EQ,
        DUST_TOK_EQEQ, DUST_TOK_NE, DUST_TOK_LT, DUST_TOK_LE, DUST_TOK_GT,
        DUST_TOK_GE, DUST_TOK_SHL, DUST_TOK_SHR, DUST_TOK_ANDAND,
        DUST_TOK_OROR, DUST_TOK_PLUSEQ, DUST_TOK_MINUSEQ, DUST_TOK_STAREQ,
        DUST_TOK_SLASHEQ, DUST_TOK_PERCENTEQ, DUST_TOK_AMPEQ,
        DUST_TOK_PIPEEQ, DUST_TOK_CARETEQ, DUST_TOK_SHLEQ, DUST_TOK_SHREQ,
        DUST_TOK_EOF
    };
    size_t i;
    CHECK_INT_EQ(fixture_init(&fx, source, sizeof(source) - 1), 0);
    CHECK(!dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(fx.tokens.count, sizeof(expected) / sizeof(expected[0]));
    for (i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        CHECK_INT_EQ(fx.tokens.items[i].kind, expected[i]);
    }
    fixture_free(&fx);
    return 0;
}

static int test_non_ascii_identifier_rejected(void) {
    LexFixture fx;
    static const char source[] = "é";
    CHECK_INT_EQ(fixture_init(&fx, source, sizeof(source) - 1), 0);
    CHECK(dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(dust_diagnostics_error_count(&fx.diags), 1);
    CHECK_SIZE_EQ(fx.tokens.count, 1);
    CHECK_INT_EQ(fx.tokens.items[0].kind, DUST_TOK_EOF);
    fixture_free(&fx);
    return 0;
}

static int test_unexpected_control_byte(void) {
    LexFixture fx;
    static const char source[] = { 1 };
    CHECK_INT_EQ(fixture_init(&fx, source, sizeof(source)), 0);
    CHECK(dust_diagnostics_has_errors(&fx.diags));
    CHECK_SIZE_EQ(dust_diagnostics_error_count(&fx.diags), 1);
    fixture_free(&fx);
    return 0;
}

static int test_token_dump_deterministic(void) {
    LexFixture fx;
    DustStrBuf first;
    DustStrBuf second;
    CHECK_INT_EQ(fixture_init_cstr(&fx, "fn main ( )"), 0);
    dust_sb_init(&first);
    dust_sb_init(&second);
    CHECK(dust_token_list_dump(&fx.tokens, &first));
    CHECK(dust_token_list_dump(&fx.tokens, &second));
    CHECK(first.data != NULL);
    CHECK_STR_EQ(first.data, second.data);
    CHECK(strstr(first.data, "0:0..2 kw_fn") != NULL);
    CHECK(strstr(first.data, "4:11..11 EOF") != NULL);
    dust_sb_free(&first);
    dust_sb_free(&second);
    fixture_free(&fx);
    return 0;
}

int main(void) {
    static const DustTestCase tests[] = {
        { "identifiers_and_keywords", test_identifiers_and_keywords },
        { "integer_literals", test_integer_literals },
        { "malformed_numbers", test_malformed_numbers },
        { "float_literals", test_float_literals },
        { "string_escapes", test_string_escapes },
        { "char_literals", test_char_literals },
        { "bad_literals", test_bad_literals },
        { "comments", test_comments },
        { "operators_longest_match", test_operators_longest_match },
        { "non_ascii_identifier_rejected", test_non_ascii_identifier_rejected },
        { "unexpected_control_byte", test_unexpected_control_byte },
        { "token_dump_deterministic", test_token_dump_deterministic }
    };
    return dust_run_tests("test_lexer", tests, sizeof(tests) / sizeof(tests[0]));
}
