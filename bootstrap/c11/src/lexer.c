#include <dust/lexer.h>
#include <dust/util.h>

#include <stdlib.h>
#include <string.h>

typedef struct KeywordEntry {
    const char *text;
    DustTokenKind kind;
} KeywordEntry;

static const KeywordEntry KEYWORDS[] = {
    {"as", DUST_TOK_KW_AS},
    {"break", DUST_TOK_KW_BREAK},
    {"capability", DUST_TOK_KW_CAPABILITY},
    {"comptime", DUST_TOK_KW_COMPTIME},
    {"const", DUST_TOK_KW_CONST},
    {"continue", DUST_TOK_KW_CONTINUE},
    {"effect", DUST_TOK_KW_EFFECT},
    {"else", DUST_TOK_KW_ELSE},
    {"enum", DUST_TOK_KW_ENUM},
    {"export", DUST_TOK_KW_EXPORT},
    {"extern", DUST_TOK_KW_EXTERN},
    {"false", DUST_TOK_KW_FALSE},
    {"fn", DUST_TOK_KW_FN},
    {"for", DUST_TOK_KW_FOR},
    {"if", DUST_TOK_KW_IF},
    {"impl", DUST_TOK_KW_IMPL},
    {"import", DUST_TOK_KW_IMPORT},
    {"in", DUST_TOK_KW_IN},
    {"let", DUST_TOK_KW_LET},
    {"loop", DUST_TOK_KW_LOOP},
    {"match", DUST_TOK_KW_MATCH},
    {"module", DUST_TOK_KW_MODULE},
    {"mut", DUST_TOK_KW_MUT},
    {"own", DUST_TOK_KW_OWN},
    {"pub", DUST_TOK_KW_PUB},
    {"return", DUST_TOK_KW_RETURN},
    {"self", DUST_TOK_KW_SELF},
    {"struct", DUST_TOK_KW_STRUCT},
    {"true", DUST_TOK_KW_TRUE},
    {"type", DUST_TOK_KW_TYPE},
    {"unsafe", DUST_TOK_KW_UNSAFE},
    {"use", DUST_TOK_KW_USE},
    {"var", DUST_TOK_KW_VAR},
    {"while", DUST_TOK_KW_WHILE}
};

typedef struct Lexer {
    const DustSourceFile *file;
    DustTokenList *tokens;
    DustDiagnostics *diags;
    size_t pos;
    bool oom;
} Lexer;

static unsigned char peek(const Lexer *lx, size_t ahead) {
    size_t at;
    if (!dust_size_add(lx->pos, ahead, &at) || at >= lx->file->len) {
        return 0;
    }
    return (unsigned char)lx->file->bytes[at];
}

static bool at_end(const Lexer *lx) {
    return lx->pos >= lx->file->len;
}

static DustSpan make_span(const Lexer *lx, size_t start, size_t end) {
    DustSpan span;
    span.file_id = lx->file->id;
    span.start = start;
    span.end = end;
    return span;
}

static void lex_error(Lexer *lx, size_t start, size_t end, const char *code,
                      const char *fmt, ...) {
    va_list args;
    DustDiagnostic *diag;
    va_start(args, fmt);
    diag = dust_diag_vaddf(lx->diags, DUST_SEV_ERROR, code,
                          make_span(lx, start, end), fmt, args);
    va_end(args);
    (void)diag;
}

static DustToken *push_token(Lexer *lx, DustTokenKind kind, size_t start,
                             size_t end) {
    DustToken *token;
    DustToken *next;
    size_t new_cap;
    if (lx->tokens->count == lx->tokens->cap) {
        new_cap = lx->tokens->cap == 0 ? 64 : lx->tokens->cap * 2;
        if (new_cap < lx->tokens->cap) {
            lx->oom = true;
            return NULL;
        }
        next = dust_realloc_array(lx->tokens->items, new_cap,
                                  sizeof(*lx->tokens->items));
        if (next == NULL) {
            lx->oom = true;
            return NULL;
        }
        lx->tokens->items = next;
        lx->tokens->cap = new_cap;
    }
    token = &lx->tokens->items[lx->tokens->count];
    memset(token, 0, sizeof(*token));
    token->kind = kind;
    token->span = make_span(lx, start, end);
    token->text = lx->file->bytes + start;
    token->text_len = end - start;
    lx->tokens->count++;
    return token;
}

static bool is_ascii_digit(unsigned char c) {
    return c >= '0' && c <= '9';
}

static bool is_ascii_alpha(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool is_ident_start(unsigned char c) {
    return is_ascii_alpha(c) || c == '_';
}

static bool is_ident_continue(unsigned char c) {
    return is_ident_start(c) || is_ascii_digit(c);
}

static bool is_space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' ||
           c == '\v';
}

static int hex_value(unsigned char c) {
    if (c >= '0' && c <= '9') {
        return (int)(c - '0');
    }
    if (c >= 'a' && c <= 'f') {
        return (int)(c - 'a') + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return (int)(c - 'A') + 10;
    }
    return -1;
}

static size_t utf8_width(unsigned char c) {
    if (c < 0x80U) {
        return 1;
    }
    if ((c & 0xE0U) == 0xC0U) {
        return 2;
    }
    if ((c & 0xF0U) == 0xE0U) {
        return 3;
    }
    if ((c & 0xF8U) == 0xF0U) {
        return 4;
    }
    return 1;
}

static DustTokenKind keyword_kind(const char *text, size_t len) {
    size_t i;
    for (i = 0; i < sizeof(KEYWORDS) / sizeof(KEYWORDS[0]); i++) {
        if (strlen(KEYWORDS[i].text) == len &&
            memcmp(KEYWORDS[i].text, text, len) == 0) {
            return KEYWORDS[i].kind;
        }
    }
    return DUST_TOK_IDENT;
}

static void scan_block_comment(Lexer *lx) {
    size_t start = lx->pos;
    size_t depth = 1;
    lx->pos += 2;
    while (!at_end(lx)) {
        if (peek(lx, 0) == '/' && peek(lx, 1) == '*') {
            depth++;
            lx->pos += 2;
        } else if (peek(lx, 0) == '*' && peek(lx, 1) == '/') {
            depth--;
            lx->pos += 2;
            if (depth == 0) {
                return;
            }
        } else {
            lx->pos++;
        }
    }
    lex_error(lx, start, lx->file->len, DUST_E_UNTERM_COMMENT,
              "unterminated block comment");
}

static void scan_line_comment(Lexer *lx) {
    lx->pos += 2;
    while (!at_end(lx) && peek(lx, 0) != '\n' && peek(lx, 0) != '\r') {
        lx->pos++;
    }
}

typedef struct DigitRun {
    bool saw_digit;
    bool previous_separator;
    bool bad_separator;
    uint64_t value;
    bool overflow;
} DigitRun;

static void scan_digit_run(Lexer *lx, unsigned radix, DigitRun *run) {
    memset(run, 0, sizeof(*run));
    while (!at_end(lx)) {
        unsigned char c = peek(lx, 0);
        int digit = hex_value(c);
        if (digit >= 0 && (unsigned)digit < radix) {
            run->saw_digit = true;
            run->previous_separator = false;
            if (!run->overflow) {
                if (run->value > (UINT64_MAX - (uint64_t)digit) / (uint64_t)radix) {
                    run->overflow = true;
                } else {
                    run->value = run->value * (uint64_t)radix + (uint64_t)digit;
                }
            }
            lx->pos++;
        } else if (c == '_') {
            if (!run->saw_digit || run->previous_separator) {
                run->bad_separator = true;
            }
            run->previous_separator = true;
            lx->pos++;
        } else {
            break;
        }
    }
    if (!run->saw_digit || run->previous_separator) {
        run->bad_separator = true;
    }
}

static void consume_ident_tail(Lexer *lx) {
    while (!at_end(lx) && is_ident_continue(peek(lx, 0))) {
        lx->pos++;
    }
}

static void scan_radix_number(Lexer *lx, unsigned radix, size_t start) {
    DigitRun run;
    bool bad = false;
    lx->pos += 2;
    scan_digit_run(lx, radix, &run);
    if (run.bad_separator || !run.saw_digit) {
        bad = true;
    }
    if (!at_end(lx) && is_ident_continue(peek(lx, 0))) {
        bad = true;
        consume_ident_tail(lx);
    }
    if (bad) {
        lex_error(lx, start, lx->pos, DUST_E_BAD_NUMBER,
                  "malformed base-%u integer literal", radix);
    }
    {
        DustToken *token = push_token(lx, DUST_TOK_INT, start, lx->pos);
        if (token != NULL) {
            token->int_value = run.value;
            token->int_radix = radix;
            token->int_overflow = run.overflow;
        }
    }
}

static void scan_decimal_number(Lexer *lx) {
    size_t start = lx->pos;
    DigitRun run;
    bool is_float = false;
    bool bad = false;
    scan_digit_run(lx, 10, &run);
    if (run.bad_separator) {
        bad = true;
    }
    if (!at_end(lx) && peek(lx, 0) == '.' && is_ascii_digit(peek(lx, 1))) {
        is_float = true;
        lx->pos++;
        scan_digit_run(lx, 10, &run);
        if (run.bad_separator) {
            bad = true;
        }
    }
    if (!at_end(lx) && (peek(lx, 0) == 'e' || peek(lx, 0) == 'E')) {
        is_float = true;
        lx->pos++;
        if (!at_end(lx) && (peek(lx, 0) == '+' || peek(lx, 0) == '-')) {
            lx->pos++;
        }
        scan_digit_run(lx, 10, &run);
        if (!run.saw_digit || run.bad_separator) {
            bad = true;
        }
    }
    if (!at_end(lx) && is_ident_continue(peek(lx, 0))) {
        bad = true;
        if (is_float) {
            lex_error(lx, start, lx->pos + 1, DUST_E_BAD_FLOAT,
                      "malformed floating literal");
        } else {
            lex_error(lx, start, lx->pos + 1, DUST_E_BAD_NUMBER,
                      "malformed decimal integer literal");
        }
        consume_ident_tail(lx);
        (void)push_token(lx, is_float ? DUST_TOK_FLOAT : DUST_TOK_INT, start,
                         lx->pos);
        return;
    }
    if (bad) {
        if (is_float) {
            lex_error(lx, start, lx->pos, DUST_E_BAD_FLOAT,
                      "malformed floating literal");
        } else {
            lex_error(lx, start, lx->pos, DUST_E_BAD_NUMBER,
                      "malformed decimal integer literal");
        }
    }
    {
        DustToken *token = push_token(lx, is_float ? DUST_TOK_FLOAT
                                                   : DUST_TOK_INT,
                                      start, lx->pos);
        if (token != NULL && !is_float) {
            token->int_value = run.value;
            token->int_radix = 10;
            token->int_overflow = run.overflow;
        }
    }
}

static void scan_number(Lexer *lx) {
    if (peek(lx, 0) == '0') {
        unsigned char base = peek(lx, 1);
        if (base == 'x' || base == 'X') {
            scan_radix_number(lx, 16, lx->pos);
            return;
        }
        if (base == 'b' || base == 'B') {
            scan_radix_number(lx, 2, lx->pos);
            return;
        }
        if (base == 'o' || base == 'O') {
            scan_radix_number(lx, 8, lx->pos);
            return;
        }
    }
    scan_decimal_number(lx);
}

static uint32_t decode_scalar_at(const Lexer *lx, size_t at, size_t *width) {
    const unsigned char *s = (const unsigned char *)lx->file->bytes;
    unsigned char b0 = s[at];
    if (b0 < 0x80U) {
        *width = 1;
        return b0;
    }
    if ((b0 & 0xE0U) == 0xC0U && at + 1 < lx->file->len) {
        *width = 2;
        return ((uint32_t)(b0 & 0x1FU) << 6) |
               (uint32_t)(s[at + 1] & 0x3FU);
    }
    if ((b0 & 0xF0U) == 0xE0U && at + 2 < lx->file->len) {
        *width = 3;
        return ((uint32_t)(b0 & 0x0FU) << 12) |
               ((uint32_t)(s[at + 1] & 0x3FU) << 6) |
               (uint32_t)(s[at + 2] & 0x3FU);
    }
    if ((b0 & 0xF8U) == 0xF0U && at + 3 < lx->file->len) {
        *width = 4;
        return ((uint32_t)(b0 & 0x07U) << 18) |
               ((uint32_t)(s[at + 1] & 0x3FU) << 12) |
               ((uint32_t)(s[at + 2] & 0x3FU) << 6) |
               (uint32_t)(s[at + 3] & 0x3FU);
    }
    *width = 1;
    return b0;
}

static bool append_utf8_codepoint(DustStrBuf *sb, uint32_t cp) {
    char bytes[4];
    size_t len;
    if (cp <= 0x7FU) {
        bytes[0] = (char)cp;
        len = 1;
    } else if (cp <= 0x7FFU) {
        bytes[0] = (char)(0xC0U | (cp >> 6));
        bytes[1] = (char)(0x80U | (cp & 0x3FU));
        len = 2;
    } else if (cp <= 0xFFFFU) {
        bytes[0] = (char)(0xE0U | (cp >> 12));
        bytes[1] = (char)(0x80U | ((cp >> 6) & 0x3FU));
        bytes[2] = (char)(0x80U | (cp & 0x3FU));
        len = 3;
    } else if (cp <= 0x10FFFFU) {
        bytes[0] = (char)(0xF0U | (cp >> 18));
        bytes[1] = (char)(0x80U | ((cp >> 12) & 0x3FU));
        bytes[2] = (char)(0x80U | ((cp >> 6) & 0x3FU));
        bytes[3] = (char)(0x80U | (cp & 0x3FU));
        len = 4;
    } else {
        return false;
    }
    return dust_sb_append_mem(sb, bytes, len);
}

static bool scan_escape(Lexer *lx, DustStrBuf *sb, size_t *scalars) {
    size_t start = lx->pos;
    unsigned char c;
    lx->pos++;
    if (at_end(lx)) {
        lex_error(lx, start, lx->pos, DUST_E_BAD_ESCAPE,
                  "unterminated escape sequence");
        return true;
    }
    c = peek(lx, 0);
    switch (c) {
        case 'n': lx->pos++; (*scalars)++; return dust_sb_append_char(sb, '\n');
        case 'r': lx->pos++; (*scalars)++; return dust_sb_append_char(sb, '\r');
        case 't': lx->pos++; (*scalars)++; return dust_sb_append_char(sb, '\t');
        case '\\': lx->pos++; (*scalars)++; return dust_sb_append_char(sb, '\\');
        case '"': lx->pos++; (*scalars)++; return dust_sb_append_char(sb, '"');
        case '\'': lx->pos++; (*scalars)++; return dust_sb_append_char(sb, '\'');
        case '0':
            lx->pos++;
            (*scalars)++;
            return dust_sb_append_char(sb, '\0');
        case 'x': {
            int hi;
            int lo;
            lx->pos++;
            hi = at_end(lx) ? -1 : hex_value(peek(lx, 0));
            lo = at_end(lx) ? -1 : hex_value(peek(lx, 1));
            if (hi < 0) {
                lex_error(lx, start, lx->pos, DUST_E_BAD_ESCAPE,
                          "\\x escape requires two hexadecimal digits");
                return true;
            }
            lx->pos++;
            if (lo < 0) {
                lex_error(lx, start, lx->pos, DUST_E_BAD_ESCAPE,
                          "\\x escape requires two hexadecimal digits");
                return true;
            }
            lx->pos++;
            (*scalars)++;
            return dust_sb_append_char(sb, (char)((hi << 4) | lo));
        }
        case 'u': {
            uint32_t cp = 0;
            size_t digits = 0;
            size_t hex_start;
            lx->pos++;
            if (at_end(lx) || peek(lx, 0) != '{') {
                lex_error(lx, start, lx->pos, DUST_E_BAD_ESCAPE,
                          "\\u escape requires '{'");
                return true;
            }
            lx->pos++;
            hex_start = lx->pos;
            while (!at_end(lx) && peek(lx, 0) != '}') {
                int digit = hex_value(peek(lx, 0));
                if (digit < 0) {
                    lex_error(lx, hex_start, lx->pos + 1, DUST_E_BAD_ESCAPE,
                              "invalid hexadecimal digit in \\u escape");
                    lx->pos++;
                    return true;
                }
                if (digits >= 6) {
                    lex_error(lx, hex_start, lx->pos + 1, DUST_E_BAD_ESCAPE,
                              "\\u escape has more than six digits");
                    lx->pos++;
                    return true;
                }
                cp = (cp << 4) | (uint32_t)digit;
                digits++;
                lx->pos++;
            }
            if (at_end(lx) || peek(lx, 0) != '}') {
                lex_error(lx, start, lx->pos, DUST_E_BAD_ESCAPE,
                          "unterminated \\u escape");
                return true;
            }
            lx->pos++;
            if (digits == 0 || cp > 0x10FFFFU ||
                (cp >= 0xD800U && cp <= 0xDFFFU)) {
                lex_error(lx, start, lx->pos, DUST_E_BAD_ESCAPE,
                          "invalid Unicode scalar in \\u escape");
                return true;
            }
            (*scalars)++;
            return append_utf8_codepoint(sb, cp);
        }
        default:
            lx->pos++;
            lex_error(lx, start, lx->pos, DUST_E_BAD_ESCAPE,
                      "unknown escape sequence");
            return true;
    }
}

static void scan_quoted(Lexer *lx, unsigned char quote, DustTokenKind kind,
                        const char *unterminated_code,
                        const char *unterminated_message) {
    size_t start = lx->pos;
    size_t scalar_count = 0;
    DustStrBuf sb;
    bool terminated = false;
    bool bad = false;
    bool literal_error = false;
    dust_sb_init(&sb);
    lx->pos++;
    while (!at_end(lx)) {
        unsigned char c = peek(lx, 0);
        if (c == quote) {
            lx->pos++;
            terminated = true;
            break;
        }
        if (c == '\n' || c == '\r') {
            break;
        }
        if (c == '\\') {
            size_t errors_before = dust_diagnostics_error_count(lx->diags);
            if (!scan_escape(lx, &sb, &scalar_count)) {
                bad = true;
                break;
            }
            if (dust_diagnostics_error_count(lx->diags) > errors_before) {
                literal_error = true;
            }
            continue;
        }
        if (c >= 0x80U) {
            size_t width = 0;
            (void)decode_scalar_at(lx, lx->pos, &width);
            if (!dust_sb_append_mem(&sb, lx->file->bytes + lx->pos, width)) {
                bad = true;
                break;
            }
            scalar_count++;
            lx->pos += width;
            continue;
        }
        if (!dust_sb_append_char(&sb, (char)c)) {
            bad = true;
            break;
        }
        scalar_count++;
        lx->pos++;
    }
    if (!terminated) {
        literal_error = true;
        lex_error(lx, start, lx->pos, unterminated_code, "%s",
                  unterminated_message);
    }
    if (bad) {
        lex_error(lx, start, lx->pos, DUST_E_OOM,
                  "out of memory while decoding literal");
    }
    if (kind == DUST_TOK_CHAR && scalar_count != 1 && !literal_error) {
        lex_error(lx, start, lx->pos, DUST_E_BAD_CHAR,
                  "character literal must contain exactly one scalar");
    }
    {
        size_t value_len = sb.len;
        DustToken *token = push_token(lx, kind, start, lx->pos);
        if (token != NULL) {
            token->value = dust_sb_detach(&sb);
            if (token->value == NULL) {
                token->value = dust_strndup("", 0);
            }
            token->value_len = value_len;
            token->scalar_count = scalar_count;
        }
    }
    dust_sb_free(&sb);
}

static void scan_ident_or_keyword(Lexer *lx) {
    size_t start = lx->pos;
    DustTokenKind kind;
    if (peek(lx, 0) == '_' && !is_ident_continue(peek(lx, 1))) {
        lx->pos++;
        (void)push_token(lx, DUST_TOK_UNDERSCORE, start, lx->pos);
        return;
    }
    lx->pos++;
    while (!at_end(lx) && is_ident_continue(peek(lx, 0))) {
        lx->pos++;
    }
    kind = keyword_kind(lx->file->bytes + start, lx->pos - start);
    (void)push_token(lx, kind, start, lx->pos);
}

static void push_fixed(Lexer *lx, DustTokenKind kind, size_t start,
                       size_t length) {
    lx->pos += length;
    (void)push_token(lx, kind, start, lx->pos);
}

static void scan_operator(Lexer *lx) {
    size_t start = lx->pos;
    unsigned char c = peek(lx, 0);
    unsigned char c1 = peek(lx, 1);
    unsigned char c2 = peek(lx, 2);
    switch (c) {
        case '(':
        case ')':
        case '{':
        case '}':
        case '[':
        case ']':
        case ',':
        case ';':
        case '~':
        case '?':
        case '@':
        case '#': {
            DustTokenKind kind = DUST_TOK_EOF;
            switch (c) {
                case '(': kind = DUST_TOK_LPAREN; break;
                case ')': kind = DUST_TOK_RPAREN; break;
                case '{': kind = DUST_TOK_LBRACE; break;
                case '}': kind = DUST_TOK_RBRACE; break;
                case '[': kind = DUST_TOK_LBRACKET; break;
                case ']': kind = DUST_TOK_RBRACKET; break;
                case ',': kind = DUST_TOK_COMMA; break;
                case ';': kind = DUST_TOK_SEMICOLON; break;
                case '~': kind = DUST_TOK_TILDE; break;
                case '?': kind = DUST_TOK_QUESTION; break;
                case '@': kind = DUST_TOK_AT; break;
                case '#': kind = DUST_TOK_HASH; break;
                default: break;
            }
            push_fixed(lx, kind, start, 1);
            return;
        }
        case ':':
            push_fixed(lx, c1 == ':' ? DUST_TOK_COLONCOLON : DUST_TOK_COLON,
                       start, c1 == ':' ? 2 : 1);
            return;
        case '.':
            if (c1 == '.' && c2 == '=') {
                push_fixed(lx, DUST_TOK_DOTDOTEQ, start, 3);
            } else if (c1 == '.') {
                push_fixed(lx, DUST_TOK_DOTDOT, start, 2);
            } else {
                push_fixed(lx, DUST_TOK_DOT, start, 1);
            }
            return;
        case '-':
            if (c1 == '>') {
                push_fixed(lx, DUST_TOK_ARROW, start, 2);
            } else if (c1 == '=') {
                push_fixed(lx, DUST_TOK_MINUSEQ, start, 2);
            } else {
                push_fixed(lx, DUST_TOK_MINUS, start, 1);
            }
            return;
        case '=':
            if (c1 == '=') {
                push_fixed(lx, DUST_TOK_EQEQ, start, 2);
            } else if (c1 == '>') {
                push_fixed(lx, DUST_TOK_FATARROW, start, 2);
            } else {
                push_fixed(lx, DUST_TOK_EQ, start, 1);
            }
            return;
        case '+':
            push_fixed(lx, c1 == '=' ? DUST_TOK_PLUSEQ : DUST_TOK_PLUS, start,
                       c1 == '=' ? 2 : 1);
            return;
        case '*':
            push_fixed(lx, c1 == '=' ? DUST_TOK_STAREQ : DUST_TOK_STAR, start,
                       c1 == '=' ? 2 : 1);
            return;
        case '/':
            push_fixed(lx, c1 == '=' ? DUST_TOK_SLASHEQ : DUST_TOK_SLASH, start,
                       c1 == '=' ? 2 : 1);
            return;
        case '%':
            push_fixed(lx, c1 == '=' ? DUST_TOK_PERCENTEQ : DUST_TOK_PERCENT,
                       start, c1 == '=' ? 2 : 1);
            return;
        case '^':
            push_fixed(lx, c1 == '=' ? DUST_TOK_CARETEQ : DUST_TOK_CARET, start,
                       c1 == '=' ? 2 : 1);
            return;
        case '&':
            if (c1 == '&') {
                push_fixed(lx, DUST_TOK_ANDAND, start, 2);
            } else if (c1 == '=') {
                push_fixed(lx, DUST_TOK_AMPEQ, start, 2);
            } else {
                push_fixed(lx, DUST_TOK_AMP, start, 1);
            }
            return;
        case '|':
            if (c1 == '|') {
                push_fixed(lx, DUST_TOK_OROR, start, 2);
            } else if (c1 == '=') {
                push_fixed(lx, DUST_TOK_PIPEEQ, start, 2);
            } else {
                push_fixed(lx, DUST_TOK_PIPE, start, 1);
            }
            return;
        case '!':
            push_fixed(lx, c1 == '=' ? DUST_TOK_NE : DUST_TOK_BANG, start,
                       c1 == '=' ? 2 : 1);
            return;
        case '<':
            if (c1 == '<' && c2 == '=') {
                push_fixed(lx, DUST_TOK_SHLEQ, start, 3);
            } else if (c1 == '<') {
                push_fixed(lx, DUST_TOK_SHL, start, 2);
            } else if (c1 == '=') {
                push_fixed(lx, DUST_TOK_LE, start, 2);
            } else {
                push_fixed(lx, DUST_TOK_LT, start, 1);
            }
            return;
        case '>':
            if (c1 == '>' && c2 == '=') {
                push_fixed(lx, DUST_TOK_SHREQ, start, 3);
            } else if (c1 == '>') {
                push_fixed(lx, DUST_TOK_SHR, start, 2);
            } else if (c1 == '=') {
                push_fixed(lx, DUST_TOK_GE, start, 2);
            } else {
                push_fixed(lx, DUST_TOK_GT, start, 1);
            }
            return;
        default:
            if (c >= 0x80U) {
                size_t width = utf8_width(c);
                lex_error(lx, start, start + width, DUST_E_NON_ASCII_ID,
                          "non-ASCII character is not allowed outside a string or comment");
                lx->pos += width;
            } else {
                lex_error(lx, start, start + 1, DUST_E_UNEXPECTED_CHAR,
                          "unexpected character");
                lx->pos++;
            }
            return;
    }
}

bool dust_lex(const DustSourceFile *file, DustTokenList *out_tokens,
              DustDiagnostics *diags) {
    Lexer lx;
    lx.file = file;
    lx.tokens = out_tokens;
    lx.diags = diags;
    lx.pos = 0;
    lx.oom = false;
    while (lx.pos < file->len && !lx.oom) {
        unsigned char c = peek(&lx, 0);
        if (is_space(c)) {
            lx.pos++;
            continue;
        }
        if (c == '/' && peek(&lx, 1) == '/') {
            scan_line_comment(&lx);
            continue;
        }
        if (c == '/' && peek(&lx, 1) == '*') {
            scan_block_comment(&lx);
            continue;
        }
        if (is_ident_start(c)) {
            scan_ident_or_keyword(&lx);
            continue;
        }
        if (is_ascii_digit(c)) {
            scan_number(&lx);
            continue;
        }
        if (c == '"') {
            scan_quoted(&lx, '"', DUST_TOK_STRING, DUST_E_UNTERM_STRING,
                        "unterminated string literal");
            continue;
        }
        if (c == '\'') {
            scan_quoted(&lx, '\'', DUST_TOK_CHAR, DUST_E_UNTERM_CHAR,
                        "unterminated character literal");
            continue;
        }
        scan_operator(&lx);
    }
    if (lx.oom) {
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_OOM,
                             make_span(&lx, lx.pos, lx.pos),
                             "out of memory while lexing");
        return false;
    }
    (void)push_token(&lx, DUST_TOK_EOF, file->len, file->len);
    return !lx.oom;
}

static bool append_escaped_text(DustStrBuf *out, const char *text, size_t len) {
    size_t i;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)text[i];
        switch (c) {
            case '\\': if (!dust_sb_append_cstr(out, "\\\\")) return false; break;
            case '\n': if (!dust_sb_append_cstr(out, "\\n")) return false; break;
            case '\r': if (!dust_sb_append_cstr(out, "\\r")) return false; break;
            case '\t': if (!dust_sb_append_cstr(out, "\\t")) return false; break;
            case '"': if (!dust_sb_append_cstr(out, "\\\"")) return false; break;
            default:
                if (c < 0x20U || c == 0x7FU) {
                    if (!dust_sb_appendf(out, "\\x%02X", (unsigned)c)) return false;
                } else if (!dust_sb_append_char(out, (char)c)) {
                    return false;
                }
                break;
        }
    }
    return true;
}

bool dust_token_list_dump(const DustTokenList *tokens, DustStrBuf *out) {
    size_t i;
    for (i = 0; i < tokens->count; i++) {
        const DustToken *token = &tokens->items[i];
        if (!dust_sb_appendf(out, "%zu:%zu..%zu %s", i, token->span.start,
                             token->span.end,
                             dust_token_kind_name(token->kind))) {
            return false;
        }
        if (token->text_len != 0) {
            if (!dust_sb_append_cstr(out, " \"") ||
                !append_escaped_text(out, token->text, token->text_len) ||
                !dust_sb_append_char(out, '"')) {
                return false;
            }
        }
        if (!dust_sb_append_char(out, '\n')) {
            return false;
        }
    }
    return true;
}
