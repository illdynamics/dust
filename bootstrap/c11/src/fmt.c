#include <dust/fmt.h>

#include <string.h>

typedef struct FmtState {
    DustStrBuf *out;
    int indent;
    int paren_depth;
    int bracket_depth;
    bool at_line_start;
    bool oom;
} FmtState;

static void fmt_space(FmtState *f) {
    if (f->oom || f->at_line_start) {
        return;
    }
    if (!dust_sb_append_char(f->out, ' ')) {
        f->oom = true;
    }
}

static void fmt_newline(FmtState *f) {
    if (f->oom) {
        return;
    }
    if (!f->at_line_start) {
        if (!dust_sb_append_char(f->out, '\n')) {
            f->oom = true;
            return;
        }
        f->at_line_start = true;
    }
}

static void fmt_put(FmtState *f, const char *text, size_t len) {
    int i;
    if (f->oom || len == 0) {
        return;
    }
    if (f->at_line_start) {
        for (i = 0; i < f->indent; i++) {
            if (!dust_sb_append_cstr(f->out, "    ")) {
                f->oom = true;
                return;
            }
        }
        f->at_line_start = false;
    }
    if (!dust_sb_append_mem(f->out, text, len)) {
        f->oom = true;
    }
}

static void fmt_put_kind_text(FmtState *f, const DustSourceFile *source,
                              const DustToken *token) {
    if (token->span.start > token->span.end ||
        token->span.end > source->len) {
        f->oom = true;
        return;
    }
    fmt_put(f, source->bytes + token->span.start,
            token->span.end - token->span.start);
}

/* Emit every comment contained in source bytes [start, end), each on its own
 * line at the current indentation. Non-comment bytes are whitespace/trivia. */
static void fmt_gap_comments(FmtState *f, const DustSourceFile *source,
                             size_t start, size_t end) {
    size_t i = start;
    if (end > source->len) {
        end = source->len;
    }
    while (i < end && !f->oom) {
        if (i + 1 < end && source->bytes[i] == '/' &&
            source->bytes[i + 1] == '/') {
            size_t j = i + 2;
            while (j < end && source->bytes[j] != '\n' &&
                   source->bytes[j] != '\r') {
                j++;
            }
            fmt_newline(f);
            fmt_put(f, source->bytes + i, j - i);
            fmt_newline(f);
            i = j;
        } else if (i + 1 < end && source->bytes[i] == '/' &&
                   source->bytes[i + 1] == '*') {
            size_t j = i + 2;
            while (j + 1 < end &&
                   !(source->bytes[j] == '*' && source->bytes[j + 1] == '/')) {
                j++;
            }
            j = (j + 1 < end) ? j + 2 : end;
            fmt_newline(f);
            fmt_put(f, source->bytes + i, j - i);
            fmt_newline(f);
            i = j;
        } else {
            i++;
        }
    }
}

static bool kind_is_identish(DustTokenKind kind) {
    return kind == DUST_TOK_IDENT || kind == DUST_TOK_UNDERSCORE ||
           kind == DUST_TOK_KW_SELF;
}

static bool kind_is_operator(DustTokenKind kind) {
    switch (kind) {
        case DUST_TOK_PLUS:
        case DUST_TOK_MINUS:
        case DUST_TOK_STAR:
        case DUST_TOK_SLASH:
        case DUST_TOK_PERCENT:
        case DUST_TOK_AMP:
        case DUST_TOK_PIPE:
        case DUST_TOK_CARET:
        case DUST_TOK_BANG:
        case DUST_TOK_TILDE:
        case DUST_TOK_EQ:
        case DUST_TOK_EQEQ:
        case DUST_TOK_NE:
        case DUST_TOK_LT:
        case DUST_TOK_LE:
        case DUST_TOK_GT:
        case DUST_TOK_GE:
        case DUST_TOK_SHL:
        case DUST_TOK_SHR:
        case DUST_TOK_ANDAND:
        case DUST_TOK_OROR:
        case DUST_TOK_PLUSEQ:
        case DUST_TOK_MINUSEQ:
        case DUST_TOK_STAREQ:
        case DUST_TOK_SLASHEQ:
        case DUST_TOK_PERCENTEQ:
        case DUST_TOK_AMPEQ:
        case DUST_TOK_PIPEEQ:
        case DUST_TOK_CARETEQ:
        case DUST_TOK_SHLEQ:
        case DUST_TOK_SHREQ:
            return true;
        default:
            return false;
    }
}

/* True when a value/expression is expected next, i.e. a following operator is
 * in prefix position. */
static bool kind_starts_expression(DustTokenKind kind) {
    switch (kind) {
        case DUST_TOK_LPAREN:
        case DUST_TOK_LBRACKET:
        case DUST_TOK_LBRACE:
        case DUST_TOK_COMMA:
        case DUST_TOK_SEMICOLON:
        case DUST_TOK_COLON:
        case DUST_TOK_ARROW:
        case DUST_TOK_FATARROW:
        case DUST_TOK_EQ:
        case DUST_TOK_KW_RETURN:
        case DUST_TOK_KW_IN:
        case DUST_TOK_DOTDOT:
        case DUST_TOK_PLUSEQ:
        case DUST_TOK_MINUSEQ:
        case DUST_TOK_STAREQ:
        case DUST_TOK_SLASHEQ:
        case DUST_TOK_PERCENTEQ:
        case DUST_TOK_AMPEQ:
        case DUST_TOK_PIPEEQ:
        case DUST_TOK_CARETEQ:
        case DUST_TOK_SHLEQ:
        case DUST_TOK_SHREQ:
            return true;
        default:
            return false;
    }
}

static bool needs_space(DustTokenKind prev, DustTokenKind cur,
                        bool prev_is_prefix) {
    switch (cur) {
        case DUST_TOK_RPAREN:
        case DUST_TOK_RBRACKET:
        case DUST_TOK_COMMA:
        case DUST_TOK_SEMICOLON:
        case DUST_TOK_DOT:
        case DUST_TOK_COLONCOLON:
        case DUST_TOK_QUESTION:
        case DUST_TOK_COLON:
        case DUST_TOK_DOTDOT:
            return false;
        case DUST_TOK_LPAREN:
            return !(kind_is_identish(prev) || prev == DUST_TOK_RPAREN ||
                     prev == DUST_TOK_RBRACKET);
        case DUST_TOK_LBRACKET:
            return !(kind_is_identish(prev) || prev == DUST_TOK_RPAREN ||
                     prev == DUST_TOK_RBRACKET);
        default:
            break;
    }
    switch (prev) {
        case DUST_TOK_LPAREN:
        case DUST_TOK_LBRACKET:
        case DUST_TOK_DOT:
        case DUST_TOK_COLONCOLON:
            return false;
        default:
            break;
    }
    if (prev_is_prefix) {
        return false;
    }
    return true;
}

bool dust_format_tokens(const DustSourceFile *source,
                        const DustTokenList *tokens, DustStrBuf *out) {
    FmtState f;
    DustTokenKind prev = DUST_TOK_EOF;
    bool have_prev = false;
    bool prev_is_prefix = false;
    size_t prev_end = 0;
    size_t i;

    if (source == NULL || tokens == NULL || out == NULL) {
        return false;
    }
    f.out = out;
    f.indent = 0;
    f.paren_depth = 0;
    f.bracket_depth = 0;
    f.at_line_start = true;
    f.oom = false;

    for (i = 0; i < tokens->count && !f.oom; i++) {
        const DustToken *token = &tokens->items[i];
        bool is_prefix = false;
        if (token->kind == DUST_TOK_EOF) {
            break;
        }
        fmt_gap_comments(&f, source, prev_end, token->span.start);
        if (token->kind == DUST_TOK_RBRACE) {
            if (f.indent > 0) {
                f.indent--;
            }
            fmt_newline(&f);
        } else if (have_prev) {
            if (prev == DUST_TOK_LBRACE || prev == DUST_TOK_SEMICOLON) {
                fmt_newline(&f);
            } else if (prev == DUST_TOK_RBRACE &&
                       token->kind != DUST_TOK_KW_ELSE) {
                fmt_newline(&f);
            } else if (prev == DUST_TOK_COMMA && f.paren_depth == 0 &&
                       f.bracket_depth == 0 && f.indent > 0) {
                fmt_newline(&f);
            }
        }
        if (have_prev && needs_space(prev, token->kind, prev_is_prefix)) {
            fmt_space(&f);
        }
        fmt_put_kind_text(&f, source, token);

        if (kind_is_operator(token->kind)) {
            is_prefix = !have_prev || kind_starts_expression(prev) ||
                        prev_is_prefix;
        }
        if (token->kind == DUST_TOK_LBRACE) {
            f.indent++;
        } else if (token->kind == DUST_TOK_LPAREN) {
            f.paren_depth++;
        } else if (token->kind == DUST_TOK_RPAREN) {
            if (f.paren_depth > 0) {
                f.paren_depth--;
            }
        } else if (token->kind == DUST_TOK_LBRACKET) {
            f.bracket_depth++;
        } else if (token->kind == DUST_TOK_RBRACKET) {
            if (f.bracket_depth > 0) {
                f.bracket_depth--;
            }
        }
        prev = token->kind;
        prev_is_prefix = is_prefix;
        have_prev = true;
        prev_end = token->span.end;
    }
    if (!f.oom) {
        fmt_gap_comments(&f, source, prev_end, source->len);
        fmt_newline(&f);
    }
    return !f.oom;
}
