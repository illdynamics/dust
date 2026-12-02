#include <dust/parser.h>
#include <dust/util.h>

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define DUST_MAX_PARSE_DEPTH 256

typedef struct Parser {
    const DustTokenList *tokens;
    const DustSourceFile *source;
    DustDiagnostics *diags;
    size_t index;
    unsigned depth;
    bool oom;
    bool oom_reported;
} Parser;

static const DustToken *current(const Parser *p) {
    return &p->tokens->items[p->index];
}

static bool at(const Parser *p, DustTokenKind kind) {
    return current(p)->kind == kind;
}

static const DustToken *advance(Parser *p) {
    const DustToken *token = current(p);
    if (p->index + 1 < p->tokens->count) {
        p->index++;
    }
    return token;
}

static bool match(Parser *p, DustTokenKind kind) {
    if (at(p, kind)) {
        (void)advance(p);
        return true;
    }
    return false;
}

static DustSpan previous_span(const Parser *p) {
    if (p->index == 0) {
        return current(p)->span;
    }
    return p->tokens->items[p->index - 1].span;
}

static DustSpan span_join(DustSpan first, DustSpan second) {
    DustSpan span = first;
    if (span.file_id == 0) {
        return second;
    }
    if (second.file_id != 0) {
        if (second.start < span.start) {
            span.start = second.start;
        }
        if (second.end > span.end) {
            span.end = second.end;
        }
    }
    return span;
}

static void parser_oom(Parser *p, DustSpan span) {
    p->oom = true;
    if (!p->oom_reported) {
        p->oom_reported = true;
        (void)dust_diag_addf(p->diags, DUST_SEV_ERROR, DUST_E_OOM, span,
                             "out of memory while building the AST");
    }
}

static void error_v(Parser *p, DustSpan span, const char *code,
                    const char *fmt, va_list args) {
    (void)dust_diag_vaddf(p->diags, DUST_SEV_ERROR, code, span, fmt, args);
}

static void error_at(Parser *p, DustSpan span, const char *code,
                     const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    error_v(p, span, code, fmt, args);
    va_end(args);
}

static void error_current(Parser *p, const char *code, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    error_v(p, current(p)->span, code, fmt, args);
    va_end(args);
}

static char *copy_token_ident(const DustToken *token) {
    return dust_strndup(token->text, token->text_len);
}

static DustType *parse_type(Parser *p);

static bool enter_depth(Parser *p) {
    if (p->depth >= DUST_MAX_PARSE_DEPTH) {
        error_current(p, DUST_E_NESTING,
                      "parser nesting limit exceeded");
        return false;
    }
    p->depth++;
    return true;
}

static void leave_depth(Parser *p) {
    if (p->depth != 0) {
        p->depth--;
    }
}

static const DustToken *expect_ident(Parser *p, const char *what) {
    if (at(p, DUST_TOK_IDENT)) {
        return advance(p);
    }
    error_current(p, DUST_E_EXPECTED, "expected identifier for %s", what);
    return NULL;
}

static bool expect(Parser *p, DustTokenKind kind, const char *what) {
    if (match(p, kind)) {
        return true;
    }
    error_current(p, DUST_E_EXPECTED, "expected %s, found %s", what,
                  dust_token_kind_name(current(p)->kind));
    return false;
}

static bool is_decl_start(DustTokenKind kind) {
    return kind == DUST_TOK_KW_PUB || kind == DUST_TOK_KW_FN ||
           kind == DUST_TOK_KW_EXTERN ||
           kind == DUST_TOK_KW_STRUCT || kind == DUST_TOK_KW_ENUM ||
           kind == DUST_TOK_KW_CONST || kind == DUST_TOK_KW_MODULE ||
           kind == DUST_TOK_KW_EFFECT;
}

static void synchronize_item(Parser *p) {
    while (!at(p, DUST_TOK_EOF) && !is_decl_start(current(p)->kind)) {
        (void)advance(p);
    }
}

static void synchronize_stmt(Parser *p) {
    while (!at(p, DUST_TOK_EOF) && !at(p, DUST_TOK_RBRACE) &&
           !at(p, DUST_TOK_SEMICOLON) && !at(p, DUST_TOK_KW_LET) &&
           !at(p, DUST_TOK_KW_VAR) && !at(p, DUST_TOK_KW_RETURN)) {
        (void)advance(p);
    }
    if (at(p, DUST_TOK_SEMICOLON)) {
        (void)advance(p);
    }
}

static DustType *parse_type(Parser *p) {
    const DustToken *start = current(p);
    DustType *type = NULL;
    if (!enter_depth(p)) {
        return NULL;
    }
    if (match(p, DUST_TOK_LPAREN)) {
        if (!expect(p, DUST_TOK_RPAREN, "')' in unit type")) {
            leave_depth(p);
            return NULL;
        }
        type = dust_type_new(DUST_TYPE_UNIT, span_join(start->span, previous_span(p)));
    } else if (match(p, DUST_TOK_AMP)) {
        bool is_mut = match(p, DUST_TOK_KW_MUT);
        DustType *elem = parse_type(p);
        if (elem == NULL) {
            leave_depth(p);
            return NULL;
        }
        type = dust_type_new(DUST_TYPE_REFERENCE, span_join(start->span, elem->span));
        if (type != NULL) {
            type->elem = elem;
            type->is_mut = is_mut;
        } else {
            dust_type_free(elem);
            parser_oom(p, start->span);
        }
    } else if (match(p, DUST_TOK_LBRACKET)) {
        DustType *elem = parse_type(p);
        const DustToken *length = NULL;
        if (elem == NULL) {
            leave_depth(p);
            return NULL;
        }
        if (match(p, DUST_TOK_SEMICOLON)) {
            if (at(p, DUST_TOK_INT)) {
                length = advance(p);
            } else {
                error_current(p, DUST_E_EXPECTED,
                              "expected integer length in array type");
            }
            if (!expect(p, DUST_TOK_RBRACKET, "']' after array type")) {
                dust_type_free(elem);
                leave_depth(p);
                return NULL;
            }
            type = dust_type_new(DUST_TYPE_ARRAY,
                                 span_join(start->span, previous_span(p)));
            if (type != NULL) {
                type->elem = elem;
                type->array_len = length != NULL ? length->int_value : 0;
                if (length != NULL && length->int_overflow) {
                    error_at(p, length->span, DUST_E_BAD_NUMBER,
                             "array length integer literal overflows u64");
                }
            } else {
                dust_type_free(elem);
                parser_oom(p, start->span);
            }
        } else if (at(p, DUST_TOK_RBRACKET)) {
            (void)advance(p);
            type = dust_type_new(DUST_TYPE_SLICE,
                                 span_join(start->span, previous_span(p)));
            if (type != NULL) {
                type->elem = elem;
            } else {
                dust_type_free(elem);
                parser_oom(p, start->span);
            }
        } else {
            error_current(p, DUST_E_EXPECTED,
                          "expected '; length' or ']' in array/slice type, found %s",
                          dust_token_kind_name(current(p)->kind));
            dust_type_free(elem);
            leave_depth(p);
            return NULL;
        }
    } else if (at(p, DUST_TOK_IDENT)) {
        const DustToken *name = advance(p);
        char *text = copy_token_ident(name);
        type = dust_type_new(DUST_TYPE_NAMED, name->span);
        if (text == NULL || type == NULL) {
            free(text);
            dust_type_free(type);
            type = NULL;
            parser_oom(p, name->span);
        } else {
            type->name = text;
        }
    } else {
        error_current(p, DUST_E_EXPECTED, "expected a type, found %s",
                      dust_token_kind_name(current(p)->kind));
    }
    leave_depth(p);
    return type;
}

static DustExpr *parse_expr(Parser *p);
static DustBlock *parse_block(Parser *p);

static DustExpr *parse_primary(Parser *p) {
    const DustToken *token = current(p);
    DustExpr *expr = NULL;
    if (at(p, DUST_TOK_INT)) {
        (void)advance(p);
        expr = dust_expr_new(DUST_EXPR_INT, token->span);
        if (expr != NULL) {
            expr->as.int_lit.value = token->int_value;
            expr->as.int_lit.radix = token->int_radix;
            expr->as.int_lit.overflow = token->int_overflow;
        }
    } else if (at(p, DUST_TOK_FLOAT)) {
        (void)advance(p);
        expr = dust_expr_new(DUST_EXPR_FLOAT, token->span);
        if (expr != NULL) {
            expr->as.float_lit.text = dust_strndup(token->text, token->text_len);
            if (expr->as.float_lit.text == NULL) {
                dust_expr_free(expr);
                expr = NULL;
            }
        }
    } else if (at(p, DUST_TOK_STRING) || at(p, DUST_TOK_CHAR)) {
        bool is_char = at(p, DUST_TOK_CHAR);
        (void)advance(p);
        expr = dust_expr_new(is_char ? DUST_EXPR_CHAR : DUST_EXPR_STRING,
                             token->span);
        if (expr != NULL) {
            char *bytes = dust_strndup(token->value != NULL ? token->value : "",
                                       token->value_len);
            if (bytes == NULL) {
                dust_expr_free(expr);
                expr = NULL;
            } else if (is_char) {
                expr->as.char_lit.bytes = bytes;
                expr->as.char_lit.len = token->value_len;
                expr->as.char_lit.scalar_count = token->scalar_count;
            } else {
                expr->as.string_lit.bytes = bytes;
                expr->as.string_lit.len = token->value_len;
            }
        }
    } else if (at(p, DUST_TOK_KW_TRUE) || at(p, DUST_TOK_KW_FALSE)) {
        bool value = at(p, DUST_TOK_KW_TRUE);
        (void)advance(p);
        expr = dust_expr_new(DUST_EXPR_BOOL, token->span);
        if (expr != NULL) {
            expr->as.bool_lit.value = value;
        }
    } else if (at(p, DUST_TOK_IDENT)) {
        (void)advance(p);
        expr = dust_expr_new(DUST_EXPR_IDENT, token->span);
        if (expr != NULL) {
            expr->as.ident.name = copy_token_ident(token);
            if (expr->as.ident.name == NULL) {
                dust_expr_free(expr);
                expr = NULL;
            }
        }
    } else if (at(p, DUST_TOK_LPAREN)) {
        const DustToken *open = advance(p);
        DustExpr *inner = parse_expr(p);
        const DustToken *close = current(p);
        if (inner == NULL) {
            if (at(p, DUST_TOK_RPAREN)) {
                (void)advance(p);
            }
            return NULL;
        }
        if (!expect(p, DUST_TOK_RPAREN, "')' after grouped expression")) {
            dust_expr_free(inner);
            return NULL;
        }
        expr = dust_expr_new(DUST_EXPR_GROUP, span_join(open->span, close->span));
        if (expr != NULL) {
            expr->as.group.inner = inner;
        } else {
            dust_expr_free(inner);
        }
    } else if (at(p, DUST_TOK_LBRACE)) {
        DustBlock *block = parse_block(p);
        if (block == NULL) {
            return NULL;
        }
        expr = dust_expr_new(DUST_EXPR_BLOCK, block->span);
        if (expr != NULL) {
            expr->as.block.block = block;
        } else {
            dust_block_free(block);
        }
    } else if (at(p, DUST_TOK_LBRACKET)) {
        const DustToken *open = advance(p);
        DustExpr **elements = NULL;
        size_t count = 0;
        size_t cap = 0;
        if (!at(p, DUST_TOK_RBRACKET)) {
            while (true) {
                DustExpr *element = parse_expr(p);
                if (element == NULL) {
                    size_t i;
                    for (i = 0; i < count; i++) dust_expr_free(elements[i]);
                    free(elements);
                    return NULL;
                }
                if (!dust_ptr_append((void ***)&elements, &count, &cap, element)) {
                    size_t i;
                    dust_expr_free(element);
                    for (i = 0; i < count; i++) dust_expr_free(elements[i]);
                    free(elements);
                    parser_oom(p, element->span);
                    return NULL;
                }
                if (!match(p, DUST_TOK_COMMA)) break;
                if (at(p, DUST_TOK_RBRACKET)) break;
            }
        }
        if (!expect(p, DUST_TOK_RBRACKET, "']' after array literal")) {
            size_t i;
            for (i = 0; i < count; i++) dust_expr_free(elements[i]);
            free(elements);
            return NULL;
        }
        expr = dust_expr_new(DUST_EXPR_ARRAY,
                             span_join(open->span, previous_span(p)));
        if (expr != NULL) {
            expr->as.array.elements = elements;
            expr->as.array.count = count;
            expr->as.array.cap = cap;
        } else {
            size_t i;
            for (i = 0; i < count; i++) dust_expr_free(elements[i]);
            free(elements);
        }
    } else if (at(p, DUST_TOK_KW_IF) || at(p, DUST_TOK_KW_WHILE) ||
               at(p, DUST_TOK_KW_LOOP) || at(p, DUST_TOK_KW_FOR) ||
               at(p, DUST_TOK_KW_MATCH) || at(p, DUST_TOK_KW_COMPTIME) ||
               at(p, DUST_TOK_KW_CAPABILITY) || at(p, DUST_TOK_KW_EFFECT)) {
        error_current(p, DUST_E_UNSUPPORTED,
                      "%s is reserved but not supported in the initial subset",
                      dust_token_kind_name(token->kind));
        return NULL;
    } else {
        error_current(p, DUST_E_EXPECTED, "expected expression, found %s",
                      dust_token_kind_name(token->kind));
        return NULL;
    }
    if (expr == NULL) {
        parser_oom(p, token->span);
    }
    return expr;
}

static bool struct_lit_ahead(const Parser *p) {
    size_t i = p->index;
    if (i + 2 >= p->tokens->count) return false;
    if (p->tokens->items[i].kind != DUST_TOK_LBRACE) return false;
    if (p->tokens->items[i + 1].kind != DUST_TOK_IDENT) return false;
    if (p->tokens->items[i + 2].kind != DUST_TOK_COLON) return false;
    return true;
}

static DustExpr *parse_struct_literal(Parser *p, DustExpr *ident) {
    char *type_name = ident->as.ident.name;
    DustSpan start_span = ident->span;
    char **names = NULL;
    DustExpr **values = NULL;
    size_t count = 0;
    size_t cap = 0;
    DustExpr *lit = NULL;
    size_t i;
    ident->as.ident.name = NULL;
    dust_expr_free(ident);
    (void)advance(p); /* consume '{' */
    while (!at(p, DUST_TOK_EOF) && !at(p, DUST_TOK_RBRACE)) {
        const DustToken *name_token = expect_ident(p, "struct field name");
        char *field_name;
        DustExpr *value;
        if (name_token == NULL) goto fail;
        field_name = copy_token_ident(name_token);
        if (field_name == NULL) {
            parser_oom(p, name_token->span);
            goto fail;
        }
        if (!expect(p, DUST_TOK_COLON, "':' after struct field name")) {
            free(field_name);
            goto fail;
        }
        value = parse_expr(p);
        if (value == NULL) {
            free(field_name);
            goto fail;
        }
        if (count == cap) {
            size_t new_cap = cap == 0 ? 4 : cap * 2;
            char **next_names;
            DustExpr **next_values;
            if (new_cap < cap) {
                free(field_name);
                dust_expr_free(value);
                goto fail;
            }
            next_names = dust_realloc_array(names, new_cap, sizeof(*names));
            if (next_names == NULL) {
                free(field_name);
                dust_expr_free(value);
                goto fail;
            }
            names = next_names;
            next_values = dust_realloc_array(values, new_cap, sizeof(*values));
            if (next_values == NULL) {
                free(field_name);
                dust_expr_free(value);
                goto fail;
            }
            values = next_values;
            cap = new_cap;
        }
        names[count] = field_name;
        values[count] = value;
        count++;
        if (!match(p, DUST_TOK_COMMA)) break;
        if (at(p, DUST_TOK_RBRACE)) break;
    }
    if (!expect(p, DUST_TOK_RBRACE, "'}' after struct literal")) goto fail;
    lit = dust_expr_new(DUST_EXPR_STRUCT_LIT,
                        span_join(start_span, previous_span(p)));
    if (lit == NULL) {
        parser_oom(p, start_span);
        goto fail;
    }
    lit->as.struct_lit.type_name = type_name;
    lit->as.struct_lit.field_names = names;
    lit->as.struct_lit.values = values;
    lit->as.struct_lit.count = count;
    lit->as.struct_lit.cap = cap;
    return lit;
fail:
    free(type_name);
    for (i = 0; i < count; i++) {
        free(names[i]);
        dust_expr_free(values[i]);
    }
    free(names);
    free(values);
    return NULL;
}

static void free_name_list(char **names, size_t count) {
    size_t i;
    for (i = 0; i < count; i++) {
        free(names[i]);
    }
    free(names);
}

/* Parse a parenthesized comma-separated expression list, starting at '('.
 * Used for enum payload construction. */
static bool parse_payload_values(Parser *p, DustExpr ***out_values,
                                 size_t *out_count, size_t *out_cap,
                                 DustSpan *out_end) {
    DustExpr **values = NULL;
    size_t count = 0;
    size_t cap = 0;
    if (!match(p, DUST_TOK_LPAREN)) {
        return false;
    }
    if (!at(p, DUST_TOK_RPAREN)) {
        while (true) {
            DustExpr *value = parse_expr(p);
            if (value == NULL) {
                size_t i;
                for (i = 0; i < count; i++) {
                    dust_expr_free(values[i]);
                }
                free(values);
                return false;
            }
            if (!dust_ptr_append((void ***)&values, &count, &cap, value)) {
                DustSpan value_span = value->span;
                dust_expr_free(value);
                {
                    size_t i;
                    for (i = 0; i < count; i++) {
                        dust_expr_free(values[i]);
                    }
                }
                free(values);
                parser_oom(p, value_span);
                return false;
            }
            if (!match(p, DUST_TOK_COMMA)) {
                break;
            }
            if (at(p, DUST_TOK_RPAREN)) {
                break;
            }
        }
    }
    if (!expect(p, DUST_TOK_RPAREN, "')' after enum payload arguments")) {
        size_t i;
        for (i = 0; i < count; i++) {
            dust_expr_free(values[i]);
        }
        free(values);
        return false;
    }
    *out_values = values;
    *out_count = count;
    *out_cap = cap;
    *out_end = previous_span(p);
    return true;
}

static DustExpr *parse_postfix(Parser *p) {
    DustExpr *expr = parse_primary(p);
    if (expr == NULL) {
        return NULL;
    }
    if (expr->kind == DUST_EXPR_IDENT && struct_lit_ahead(p)) {
        expr = parse_struct_literal(p, expr);
        if (expr == NULL) {
            return NULL;
        }
    }
    if (expr->kind == DUST_EXPR_IDENT && at(p, DUST_TOK_COLONCOLON)) {
        char *type_name = expr->as.ident.name;
        DustSpan start_span = expr->span;
        const DustToken *variant_token;
        char *variant_name;
        DustExpr *ctor;
        expr->as.ident.name = NULL;
        dust_expr_free(expr);
        (void)advance(p); /* '::' */
        variant_token = expect_ident(p, "enum variant name");
        if (variant_token == NULL) {
            free(type_name);
            return NULL;
        }
        variant_name = copy_token_ident(variant_token);
        if (variant_name == NULL) {
            free(type_name);
            parser_oom(p, variant_token->span);
            return NULL;
        }
        ctor = dust_expr_new(DUST_EXPR_ENUM_CTOR,
                             span_join(start_span, variant_token->span));
        if (ctor == NULL) {
            free(type_name);
            free(variant_name);
            parser_oom(p, start_span);
            return NULL;
        }
        ctor->as.enum_ctor.type_name = type_name;
        ctor->as.enum_ctor.variant_name = variant_name;
        if (at(p, DUST_TOK_LPAREN)) {
            DustSpan payload_end;
            if (!parse_payload_values(p,
                                      &ctor->as.enum_ctor.payload_values,
                                      &ctor->as.enum_ctor.payload_count,
                                      &ctor->as.enum_ctor.payload_cap,
                                      &payload_end)) {
                dust_expr_free(ctor);
                return NULL;
            }
            ctor->span = span_join(start_span, payload_end);
        }
        expr = ctor;
    }
    while (true) {
        if (match(p, DUST_TOK_LPAREN)) {
            DustExpr *call;
            DustExpr **args = NULL;
            size_t arg_count = 0;
            size_t arg_cap = 0;
            DustSpan end_span;
            if (!at(p, DUST_TOK_RPAREN)) {
                while (true) {
                    DustExpr *arg = parse_expr(p);
                    if (arg == NULL) {
                        size_t i;
                        for (i = 0; i < arg_count; i++) {
                            dust_expr_free(args[i]);
                        }
                        free(args);
                        dust_expr_free(expr);
                        return NULL;
                    }
                    if (!dust_ptr_append((void ***)&args, &arg_count, &arg_cap, arg)) {
                        dust_expr_free(arg);
                        {
                            size_t i;
                            for (i = 0; i < arg_count; i++) {
                                dust_expr_free(args[i]);
                            }
                        }
                        free(args);
                        dust_expr_free(expr);
                        parser_oom(p, arg->span);
                        return NULL;
                    }
                    if (!match(p, DUST_TOK_COMMA)) {
                        break;
                    }
                    if (at(p, DUST_TOK_RPAREN)) {
                        break;
                    }
                }
            }
            if (!expect(p, DUST_TOK_RPAREN, "')' after call arguments")) {
                size_t i;
                for (i = 0; i < arg_count; i++) {
                    dust_expr_free(args[i]);
                }
                free(args);
                dust_expr_free(expr);
                return NULL;
            }
            end_span = previous_span(p);
            call = dust_expr_new(DUST_EXPR_CALL, span_join(expr->span, end_span));
            if (call == NULL) {
                size_t i;
                for (i = 0; i < arg_count; i++) {
                    dust_expr_free(args[i]);
                }
                free(args);
                dust_expr_free(expr);
                parser_oom(p, end_span);
                return NULL;
            }
            call->as.call.callee = expr;
            call->as.call.args = args;
            call->as.call.arg_count = arg_count;
            call->as.call.arg_cap = arg_cap;
            expr = call;
        } else if (match(p, DUST_TOK_DOT)) {
            const DustToken *field_token = expect_ident(p, "field access");
            DustExpr *field;
            char *name;
            if (field_token == NULL) {
                dust_expr_free(expr);
                return NULL;
            }
            name = copy_token_ident(field_token);
            if (name == NULL) {
                dust_expr_free(expr);
                parser_oom(p, field_token->span);
                return NULL;
            }
            field = dust_expr_new(DUST_EXPR_FIELD,
                                  span_join(expr->span, field_token->span));
            if (field == NULL) {
                free(name);
                dust_expr_free(expr);
                parser_oom(p, field_token->span);
                return NULL;
            }
            field->as.field.base = expr;
            field->as.field.field = name;
            expr = field;
        } else if (match(p, DUST_TOK_LBRACKET)) {
            DustExpr *first = NULL;
            DustExpr *second = NULL;
            DustExpr *node;
            if (!at(p, DUST_TOK_DOTDOT)) {
                first = parse_expr(p);
                if (first == NULL) {
                    dust_expr_free(expr);
                    return NULL;
                }
            }
            if (match(p, DUST_TOK_DOTDOT)) {
                /* Slice syntax: base[lo..hi] or base[lo..] or base[..hi]. */
                if (!at(p, DUST_TOK_RBRACKET)) {
                    second = parse_expr(p);
                    if (second == NULL) {
                        dust_expr_free(first);
                        dust_expr_free(expr);
                        return NULL;
                    }
                }
                if (!expect(p, DUST_TOK_RBRACKET, "']' after slice range")) {
                    dust_expr_free(first);
                    dust_expr_free(second);
                    dust_expr_free(expr);
                    return NULL;
                }
                node = dust_expr_new(DUST_EXPR_SLICE,
                                     span_join(expr->span, previous_span(p)));
                if (node == NULL) {
                    dust_expr_free(first);
                    dust_expr_free(second);
                    dust_expr_free(expr);
                    parser_oom(p, expr->span);
                    return NULL;
                }
                node->as.slice.base = expr;
                node->as.slice.lo = first;
                node->as.slice.hi = second;
                expr = node;
                continue;
            }
            if (first == NULL) {
                error_current(p, DUST_E_EXPECTED,
                              "expected index expression or '..'");
                dust_expr_free(expr);
                return NULL;
            }
            if (!expect(p, DUST_TOK_RBRACKET, "']' after index expression")) {
                dust_expr_free(first);
                dust_expr_free(expr);
                return NULL;
            }
            node = dust_expr_new(DUST_EXPR_INDEX,
                                 span_join(expr->span, previous_span(p)));
            if (node == NULL) {
                dust_expr_free(first);
                dust_expr_free(expr);
                parser_oom(p, expr->span);
                return NULL;
            }
            node->as.index.base = expr;
            node->as.index.index = first;
            expr = node;
        } else if (match(p, DUST_TOK_KW_AS)) {
            DustType *type = parse_type(p);
            DustExpr *cast;
            if (type == NULL) {
                dust_expr_free(expr);
                return NULL;
            }
            cast = dust_expr_new(DUST_EXPR_CAST, span_join(expr->span, type->span));
            if (cast == NULL) {
                dust_type_free(type);
                dust_expr_free(expr);
                parser_oom(p, expr->span);
                return NULL;
            }
            cast->as.cast.operand = expr;
            cast->as.cast.type = type;
            expr = cast;
        } else if (match(p, DUST_TOK_QUESTION)) {
            DustSpan base_span = expr->span;
            DustExpr *try_expr = dust_expr_new(
                DUST_EXPR_TRY, span_join(base_span, previous_span(p)));
            if (try_expr == NULL) {
                dust_expr_free(expr);
                parser_oom(p, base_span);
                return NULL;
            }
            try_expr->as.try_expr.operand = expr;
            expr = try_expr;
        } else {
            break;
        }
    }
    return expr;
}

static bool is_unary_op(DustTokenKind kind) {
    return kind == DUST_TOK_BANG || kind == DUST_TOK_MINUS ||
           kind == DUST_TOK_TILDE || kind == DUST_TOK_AMP ||
           kind == DUST_TOK_STAR;
}

static DustExpr *parse_unary(Parser *p) {
    if (is_unary_op(current(p)->kind)) {
        const DustToken *op = advance(p);
        bool is_mut = false;
        DustExpr *operand;
        DustExpr *expr;
        if (op->kind == DUST_TOK_AMP && match(p, DUST_TOK_KW_MUT)) {
            is_mut = true;
        }
        if (!enter_depth(p)) {
            return NULL;
        }
        operand = parse_unary(p);
        leave_depth(p);
        if (operand == NULL) {
            return NULL;
        }
        expr = dust_expr_new(DUST_EXPR_UNARY, span_join(op->span, operand->span));
        if (expr == NULL) {
            dust_expr_free(operand);
            parser_oom(p, op->span);
            return NULL;
        }
        expr->as.unary.op = op->kind;
        expr->as.unary.operand = operand;
        expr->as.unary.is_mut = is_mut;
        return expr;
    }
    return parse_postfix(p);
}

static DustExpr *parse_binary_level(Parser *p,
                                    DustExpr *(*next)(Parser *),
                                    const DustTokenKind *ops, size_t op_count) {
    DustExpr *lhs = next(p);
    if (lhs == NULL) {
        return NULL;
    }
    while (true) {
        size_t i;
        bool matched = false;
        DustTokenKind op = DUST_TOK_EOF;
        for (i = 0; i < op_count; i++) {
            if (at(p, ops[i])) {
                op = ops[i];
                matched = true;
                break;
            }
        }
        if (!matched) {
            break;
        }
        (void)advance(p);
        {
            DustExpr *rhs = next(p);
            DustExpr *binary;
            if (rhs == NULL) {
                dust_expr_free(lhs);
                return NULL;
            }
            binary = dust_expr_new(DUST_EXPR_BINARY,
                                   span_join(lhs->span, rhs->span));
            if (binary == NULL) {
                dust_expr_free(lhs);
                dust_expr_free(rhs);
                parser_oom(p, lhs->span);
                return NULL;
            }
            binary->as.binary.op = op;
            binary->as.binary.lhs = lhs;
            binary->as.binary.rhs = rhs;
            lhs = binary;
        }
    }
    return lhs;
}

static DustExpr *parse_mul(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_STAR, DUST_TOK_SLASH,
                                         DUST_TOK_PERCENT };
    return parse_binary_level(p, parse_unary, ops, 3);
}

static DustExpr *parse_add(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_PLUS, DUST_TOK_MINUS };
    return parse_binary_level(p, parse_mul, ops, 2);
}

static DustExpr *parse_shift(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_SHL, DUST_TOK_SHR };
    return parse_binary_level(p, parse_add, ops, 2);
}

static DustExpr *parse_bitand(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_AMP };
    return parse_binary_level(p, parse_shift, ops, 1);
}

static DustExpr *parse_bitxor(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_CARET };
    return parse_binary_level(p, parse_bitand, ops, 1);
}

static DustExpr *parse_bitor(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_PIPE };
    return parse_binary_level(p, parse_bitxor, ops, 1);
}

static DustExpr *parse_compare(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_LT, DUST_TOK_LE,
                                         DUST_TOK_GT, DUST_TOK_GE };
    return parse_binary_level(p, parse_bitor, ops, 4);
}

static DustExpr *parse_equality(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_EQEQ, DUST_TOK_NE };
    return parse_binary_level(p, parse_compare, ops, 2);
}

static DustExpr *parse_logic_and(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_ANDAND };
    return parse_binary_level(p, parse_equality, ops, 1);
}

static DustExpr *parse_logic_or(Parser *p) {
    static const DustTokenKind ops[] = { DUST_TOK_OROR };
    return parse_binary_level(p, parse_logic_and, ops, 1);
}

static bool is_assign_op(DustTokenKind kind) {
    switch (kind) {
        case DUST_TOK_EQ:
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

static DustExpr *parse_assignment(Parser *p) {
    DustExpr *lhs;
    if (!enter_depth(p)) {
        return NULL;
    }
    lhs = parse_logic_or(p);
    if (lhs == NULL) {
        leave_depth(p);
        return NULL;
    }
    if (is_assign_op(current(p)->kind)) {
        const DustToken *op = advance(p);
        DustExpr *rhs = parse_assignment(p);
        DustExpr *assign;
        if (rhs == NULL) {
            dust_expr_free(lhs);
            leave_depth(p);
            return NULL;
        }
        assign = dust_expr_new(DUST_EXPR_ASSIGN, span_join(lhs->span, rhs->span));
        if (assign == NULL) {
            dust_expr_free(lhs);
            dust_expr_free(rhs);
            parser_oom(p, op->span);
            leave_depth(p);
            return NULL;
        }
        assign->as.assign.op = op->kind;
        assign->as.assign.target = lhs;
        assign->as.assign.value = rhs;
        lhs = assign;
    }
    leave_depth(p);
    return lhs;
}

static DustExpr *parse_expr(Parser *p) {
    return parse_assignment(p);
}

typedef struct FieldBuilder {
    DustField *items;
    size_t count;
    size_t cap;
} FieldBuilder;

typedef struct VariantBuilder {
    DustVariant *items;
    size_t count;
    size_t cap;
} VariantBuilder;

static bool append_param(Parser *p, DustFunction *fn, DustParam param) {
    DustParam *next;
    size_t new_cap;
    if (fn->param_count == fn->param_cap) {
        new_cap = fn->param_cap == 0 ? 4 : fn->param_cap * 2;
        next = dust_realloc_array(fn->params, new_cap, sizeof(*fn->params));
        if (next == NULL) {
            parser_oom(p, param.span);
            return false;
        }
        fn->params = next;
        fn->param_cap = new_cap;
    }
    fn->params[fn->param_count++] = param;
    return true;
}

static bool append_field(Parser *p, FieldBuilder *builder, DustField field) {
    DustField *next;
    size_t new_cap;
    if (builder->count == builder->cap) {
        new_cap = builder->cap == 0 ? 4 : builder->cap * 2;
        next = dust_realloc_array(builder->items, new_cap,
                                  sizeof(*builder->items));
        if (next == NULL) {
            parser_oom(p, field.span);
            return false;
        }
        builder->items = next;
        builder->cap = new_cap;
    }
    builder->items[builder->count++] = field;
    return true;
}

static bool append_variant(Parser *p, VariantBuilder *builder,
                           DustVariant variant) {
    DustVariant *next;
    size_t new_cap;
    if (builder->count == builder->cap) {
        new_cap = builder->cap == 0 ? 4 : builder->cap * 2;
        next = dust_realloc_array(builder->items, new_cap,
                                  sizeof(*builder->items));
        if (next == NULL) {
            parser_oom(p, variant.span);
            return false;
        }
        builder->items = next;
        builder->cap = new_cap;
    }
    builder->items[builder->count++] = variant;
    return true;
}

static bool parse_fn_signature(Parser *p, DustItem *item,
                               const DustToken *start, bool has_body) {
    const DustToken *name_token;
    DustFunction *fn = &item->as.fn;
    name_token = expect_ident(p, "function name");
    if (name_token == NULL) {
        return false;
    }
    fn->name = copy_token_ident(name_token);
    if (fn->name == NULL) {
        parser_oom(p, name_token->span);
        return false;
    }
    if (!expect(p, DUST_TOK_LPAREN, "'(' after function name")) {
        return false;
    }
    if (!at(p, DUST_TOK_RPAREN)) {
        while (true) {
            DustParam param;
            memset(&param, 0, sizeof(param));
            if (at(p, DUST_TOK_IDENT)) {
                const DustToken *param_name = advance(p);
                param.name = copy_token_ident(param_name);
                param.span = param_name->span;
                if (param.name == NULL) {
                    parser_oom(p, param_name->span);
                    return false;
                }
                if (expect(p, DUST_TOK_COLON, "':' after parameter name")) {
                    param.is_own = match(p, DUST_TOK_KW_OWN);
                    param.type = parse_type(p);
                }
                if (param.type == NULL) {
                    free(param.name);
                    return false;
                }
                param.span = span_join(param.span, param.type->span);
                if (!append_param(p, fn, param)) {
                    free(param.name);
                    dust_type_free(param.type);
                    return false;
                }
            } else {
                error_current(p, DUST_E_EXPECTED,
                              "expected parameter name");
                while (!at(p, DUST_TOK_EOF) && !at(p, DUST_TOK_RPAREN) &&
                       !at(p, DUST_TOK_COMMA)) {
                    (void)advance(p);
                }
            }
            if (!match(p, DUST_TOK_COMMA)) {
                break;
            }
            if (at(p, DUST_TOK_RPAREN)) {
                break;
            }
        }
    }
    if (!expect(p, DUST_TOK_RPAREN, "')' after parameters")) {
        return false;
    }
    if (match(p, DUST_TOK_ARROW)) {
        fn->return_type = parse_type(p);
        if (fn->return_type == NULL) {
            return false;
        }
    }
    if (has_body) {
        fn->body = parse_block(p);
        if (fn->body == NULL) {
            return false;
        }
        item->span = span_join(start->span, fn->body->span);
    } else {
        fn->body = NULL;
        if (!expect(p, DUST_TOK_SEMICOLON,
                    "';' after extern function declaration")) {
            return false;
        }
        item->span = span_join(start->span, previous_span(p));
    }
    return true;
}

static bool parse_fn(Parser *p, DustItem *item) {
    const DustToken *start = advance(p); /* 'fn' */
    return parse_fn_signature(p, item, start, true);
}

static bool parse_extern(Parser *p, DustItem *item) {
    const DustToken *start = advance(p); /* 'extern' */
    if (!expect(p, DUST_TOK_KW_FN, "'fn' after 'extern'")) {
        return false;
    }
    return parse_fn_signature(p, item, start, false);
}

static bool parse_struct(Parser *p, DustItem *item) {
    const DustToken *start = advance(p);
    const DustToken *name_token = expect_ident(p, "struct name");
    FieldBuilder builder;
    DustStructDecl *decl = &item->as.struct_decl;
    memset(&builder, 0, sizeof(builder));
    if (name_token == NULL) {
        return false;
    }
    decl->name = copy_token_ident(name_token);
    if (decl->name == NULL) {
        parser_oom(p, name_token->span);
        return false;
    }
    if (!expect(p, DUST_TOK_LBRACE, "'{' after struct name")) {
        return false;
    }
    while (!at(p, DUST_TOK_EOF) && !at(p, DUST_TOK_RBRACE)) {
        DustField field;
        memset(&field, 0, sizeof(field));
        if (at(p, DUST_TOK_IDENT)) {
            const DustToken *field_name = advance(p);
            field.name = copy_token_ident(field_name);
            field.span = field_name->span;
            if (field.name == NULL) {
                parser_oom(p, field_name->span);
                return false;
            }
            if (!expect(p, DUST_TOK_COLON, "':' after field name")) {
                free(field.name);
                while (!at(p, DUST_TOK_EOF) && !at(p, DUST_TOK_COMMA) &&
                       !at(p, DUST_TOK_RBRACE)) {
                    (void)advance(p);
                }
            } else {
                field.type = parse_type(p);
                if (field.type == NULL) {
                    free(field.name);
                    while (!at(p, DUST_TOK_EOF) && !at(p, DUST_TOK_COMMA) &&
                           !at(p, DUST_TOK_RBRACE)) {
                        (void)advance(p);
                    }
                } else {
                    field.span = span_join(field.span, field.type->span);
                    if (!append_field(p, &builder, field)) {
                        free(field.name);
                        dust_type_free(field.type);
                        return false;
                    }
                }
            }
        } else {
            error_current(p, DUST_E_EXPECTED, "expected struct field name");
            (void)advance(p);
        }
        if (!match(p, DUST_TOK_COMMA)) {
            break;
        }
    }
    if (!expect(p, DUST_TOK_RBRACE, "'}' after struct fields")) {
        decl->fields = builder.items;
        decl->field_count = builder.count;
        decl->field_cap = builder.cap;
        return false;
    }
    decl->fields = builder.items;
    decl->field_count = builder.count;
    decl->field_cap = builder.cap;
    item->span = span_join(start->span, previous_span(p));
    return true;
}

static bool append_variant_type(Parser *p, DustVariant *variant,
                                DustType *type) {
    DustType **next;
    size_t new_cap;
    if (variant->payload_count == variant->payload_cap) {
        new_cap = variant->payload_cap == 0 ? 2 : variant->payload_cap * 2;
        next = dust_realloc_array(variant->payload, new_cap,
                                  sizeof(*variant->payload));
        if (next == NULL) {
            parser_oom(p, type->span);
            return false;
        }
        variant->payload = next;
        variant->payload_cap = new_cap;
    }
    variant->payload[variant->payload_count++] = type;
    return true;
}

static bool parse_enum(Parser *p, DustItem *item) {
    const DustToken *start = advance(p);
    const DustToken *name_token = expect_ident(p, "enum name");
    VariantBuilder builder;
    DustEnumDecl *decl = &item->as.enum_decl;
    memset(&builder, 0, sizeof(builder));
    if (name_token == NULL) {
        return false;
    }
    decl->name = copy_token_ident(name_token);
    if (decl->name == NULL) {
        parser_oom(p, name_token->span);
        return false;
    }
    if (!expect(p, DUST_TOK_LBRACE, "'{' after enum name")) {
        return false;
    }
    while (!at(p, DUST_TOK_EOF) && !at(p, DUST_TOK_RBRACE)) {
        DustVariant variant;
        memset(&variant, 0, sizeof(variant));
        if (at(p, DUST_TOK_IDENT)) {
            const DustToken *variant_name = advance(p);
            variant.name = copy_token_ident(variant_name);
            variant.span = variant_name->span;
            if (variant.name == NULL) {
                parser_oom(p, variant_name->span);
                return false;
            }
            if (match(p, DUST_TOK_LPAREN)) {
                if (!at(p, DUST_TOK_RPAREN)) {
                    while (true) {
                        DustType *payload = parse_type(p);
                        if (payload == NULL) {
                            free(variant.name);
                            {
                                size_t i;
                                for (i = 0; i < variant.payload_count; i++) {
                                    dust_type_free(variant.payload[i]);
                                }
                            }
                            free(variant.payload);
                            return false;
                        }
                        if (!append_variant_type(p, &variant, payload)) {
                            dust_type_free(payload);
                            free(variant.name);
                            {
                                size_t i;
                                for (i = 0; i < variant.payload_count; i++) {
                                    dust_type_free(variant.payload[i]);
                                }
                            }
                            free(variant.payload);
                            return false;
                        }
                        if (!match(p, DUST_TOK_COMMA)) {
                            break;
                        }
                        if (at(p, DUST_TOK_RPAREN)) {
                            break;
                        }
                    }
                }
                if (!expect(p, DUST_TOK_RPAREN, "')' after enum payload")) {
                    free(variant.name);
                    {
                        size_t i;
                        for (i = 0; i < variant.payload_count; i++) {
                            dust_type_free(variant.payload[i]);
                        }
                    }
                    free(variant.payload);
                    return false;
                }
                variant.span = span_join(variant.span, previous_span(p));
            }
            if (!append_variant(p, &builder, variant)) {
                free(variant.name);
                {
                    size_t i;
                    for (i = 0; i < variant.payload_count; i++) {
                        dust_type_free(variant.payload[i]);
                    }
                }
                free(variant.payload);
                return false;
            }
        } else {
            error_current(p, DUST_E_EXPECTED, "expected enum variant name");
            (void)advance(p);
        }
        if (!match(p, DUST_TOK_COMMA)) {
            break;
        }
    }
    if (!expect(p, DUST_TOK_RBRACE, "'}' after enum variants")) {
        decl->variants = builder.items;
        decl->variant_count = builder.count;
        decl->variant_cap = builder.cap;
        return false;
    }
    decl->variants = builder.items;
    decl->variant_count = builder.count;
    decl->variant_cap = builder.cap;
    item->span = span_join(start->span, previous_span(p));
    return true;
}

static bool parse_const(Parser *p, DustItem *item) {
    const DustToken *start = advance(p);
    const DustToken *name_token = expect_ident(p, "constant name");
    DustConstDecl *decl = &item->as.const_decl;
    if (name_token == NULL) {
        return false;
    }
    decl->name = copy_token_ident(name_token);
    if (decl->name == NULL) {
        parser_oom(p, name_token->span);
        return false;
    }
    if (!expect(p, DUST_TOK_COLON, "':' after constant name")) {
        return false;
    }
    decl->type = parse_type(p);
    if (decl->type == NULL) {
        return false;
    }
    if (!expect(p, DUST_TOK_EQ, "'=' in constant declaration")) {
        return false;
    }
    decl->value = parse_expr(p);
    if (decl->value == NULL) {
        return false;
    }
    if (!expect(p, DUST_TOK_SEMICOLON, "';' after constant declaration")) {
        return false;
    }
    item->span = span_join(start->span, previous_span(p));
    return true;
}

static bool parse_effect(Parser *p, DustItem *item) {
    const DustToken *start = advance(p);
    const DustToken *name_token = expect_ident(p, "effect name");
    if (name_token == NULL) {
        return false;
    }
    item->as.effect_decl.name = copy_token_ident(name_token);
    if (item->as.effect_decl.name == NULL) {
        parser_oom(p, name_token->span);
        return false;
    }
    if (!expect(p, DUST_TOK_SEMICOLON, "';' after effect declaration")) {
        return false;
    }
    item->span = span_join(start->span, previous_span(p));
    return true;
}

static DustItem *parse_item(Parser *p) {
    const DustToken *start = current(p);
    bool is_pub = false;
    bool is_export = false;
    DustItem *item = NULL;
    if (match(p, DUST_TOK_KW_PUB)) {
        is_pub = true;
    }
    if (match(p, DUST_TOK_KW_EXPORT)) {
        is_export = true;
    }
    if (at(p, DUST_TOK_KW_FN)) {
        item = dust_item_new(DUST_ITEM_FN, start->span);
        if (item == NULL || !parse_fn(p, item)) {
            dust_item_free(item);
            return NULL;
        }
    } else if (at(p, DUST_TOK_KW_EXTERN)) {
        item = dust_item_new(DUST_ITEM_EXTERN, start->span);
        if (item == NULL || !parse_extern(p, item)) {
            dust_item_free(item);
            return NULL;
        }
    } else if (at(p, DUST_TOK_KW_STRUCT)) {
        item = dust_item_new(DUST_ITEM_STRUCT, start->span);
        if (item == NULL || !parse_struct(p, item)) {
            dust_item_free(item);
            return NULL;
        }
    } else if (at(p, DUST_TOK_KW_ENUM)) {
        item = dust_item_new(DUST_ITEM_ENUM, start->span);
        if (item == NULL || !parse_enum(p, item)) {
            dust_item_free(item);
            return NULL;
        }
    } else if (at(p, DUST_TOK_KW_CONST)) {
        item = dust_item_new(DUST_ITEM_CONST, start->span);
        if (item == NULL || !parse_const(p, item)) {
            dust_item_free(item);
            return NULL;
        }
    } else if (at(p, DUST_TOK_KW_EFFECT)) {
        item = dust_item_new(DUST_ITEM_EFFECT, start->span);
        if (item == NULL || !parse_effect(p, item)) {
            dust_item_free(item);
            return NULL;
        }
    } else {
        error_current(p, DUST_E_BAD_DECL,
                      "expected function, extern, struct, enum, const, or effect declaration");
        return NULL;
    }
    if (is_export && item->kind != DUST_ITEM_FN) {
        error_current(p, DUST_E_BAD_DECL,
                      "'export' is only valid on a function declaration");
        dust_item_free(item);
        return NULL;
    }
    if (item->kind == DUST_ITEM_EFFECT && is_pub) {
        error_current(p, DUST_E_BAD_DECL,
                      "'pub' is not valid on an effect declaration");
        dust_item_free(item);
        return NULL;
    }
    item->is_pub = is_pub;
    item->is_export = is_export;
    return item;
}

static DustStmt *parse_block_statement(Parser *p) {
    const DustToken *start = current(p);
    DustBlock *block = parse_block(p);
    DustStmt *stmt;
    if (block == NULL) {
        return NULL;
    }
    stmt = dust_stmt_new(DUST_STMT_BLOCK, block->span);
    if (stmt == NULL) {
        dust_block_free(block);
        parser_oom(p, start->span);
        return NULL;
    }
    stmt->as.block_stmt.block = block;
    return stmt;
}

static DustStmt *parse_if_after_keyword(Parser *p, const DustToken *start) {
    DustStmt *stmt;
    DustStmt *else_branch = NULL;
    DustExpr *condition;
    DustBlock *then_block;
    if (!enter_depth(p)) {
        return NULL;
    }
    condition = parse_expr(p);
    if (condition == NULL) {
        (void)parse_block(p);
        leave_depth(p);
        return NULL;
    }
    then_block = parse_block(p);
    if (then_block == NULL) {
        dust_expr_free(condition);
        leave_depth(p);
        return NULL;
    }
    if (match(p, DUST_TOK_KW_ELSE)) {
        if (at(p, DUST_TOK_KW_IF)) {
            const DustToken *nested = advance(p);
            else_branch = parse_if_after_keyword(p, nested);
        } else if (at(p, DUST_TOK_LBRACE)) {
            else_branch = parse_block_statement(p);
        } else {
            error_current(p, DUST_E_EXPECTED,
                          "expected 'if' or block after 'else'");
        }
    }
    stmt = dust_stmt_new(DUST_STMT_IF, span_join(start->span, previous_span(p)));
    if (stmt == NULL) {
        dust_expr_free(condition);
        dust_block_free(then_block);
        dust_stmt_free(else_branch);
        parser_oom(p, start->span);
        leave_depth(p);
        return NULL;
    }
    stmt->as.if_stmt.condition = condition;
    stmt->as.if_stmt.then_block = then_block;
    stmt->as.if_stmt.else_branch = else_branch;
    leave_depth(p);
    return stmt;
}

static DustStmt *parse_match_stmt(Parser *p) {
    const DustToken *start = advance(p); /* 'match' */
    DustExpr *scrutinee = NULL;
    DustMatchArm *arms = NULL;
    size_t count = 0;
    size_t cap = 0;
    DustStmt *stmt = NULL;
    size_t i;
    scrutinee = parse_expr(p);
    if (scrutinee == NULL) {
        return NULL;
    }
    if (!expect(p, DUST_TOK_LBRACE, "'{' after match scrutinee")) goto fail;
    while (!at(p, DUST_TOK_EOF) && !at(p, DUST_TOK_RBRACE)) {
        const DustToken *enum_token = expect_ident(p, "enum name in match pattern");
        const DustToken *variant_token;
        char **bindings = NULL;
        size_t binding_count = 0;
        size_t binding_cap = 0;
        DustBlock *body;
        DustMatchArm arm;
        if (enum_token == NULL) goto fail;
        if (!expect(p, DUST_TOK_COLONCOLON, "'::' in match pattern")) goto fail;
        variant_token = expect_ident(p, "enum variant in match pattern");
        if (variant_token == NULL) goto fail;
        if (match(p, DUST_TOK_LPAREN)) {
            if (!at(p, DUST_TOK_RPAREN)) {
                while (true) {
                    const DustToken *binding_token =
                        expect_ident(p, "payload binding name in match pattern");
                    char *binding_name;
                    if (binding_token == NULL) {
                        free_name_list(bindings, binding_count);
                        goto fail;
                    }
                    binding_name = copy_token_ident(binding_token);
                    if (binding_name == NULL ||
                        !dust_ptr_append((void ***)&bindings, &binding_count,
                                         &binding_cap, binding_name)) {
                        free(binding_name);
                        free_name_list(bindings, binding_count);
                        parser_oom(p, binding_token->span);
                        goto fail;
                    }
                    if (!match(p, DUST_TOK_COMMA)) {
                        break;
                    }
                    if (at(p, DUST_TOK_RPAREN)) {
                        break;
                    }
                }
            }
            if (!expect(p, DUST_TOK_RPAREN,
                        "')' after match payload bindings")) {
                free_name_list(bindings, binding_count);
                goto fail;
            }
        }
        if (!expect(p, DUST_TOK_FATARROW, "'=>' after match pattern")) {
            free_name_list(bindings, binding_count);
            goto fail;
        }
        body = parse_block(p);
        if (body == NULL) {
            free_name_list(bindings, binding_count);
            goto fail;
        }
        if (count == cap) {
            size_t new_cap = cap == 0 ? 4 : cap * 2;
            DustMatchArm *next;
            if (new_cap < cap) {
                free_name_list(bindings, binding_count);
                dust_block_free(body);
                goto fail;
            }
            next = dust_realloc_array(arms, new_cap, sizeof(*arms));
            if (next == NULL) {
                free_name_list(bindings, binding_count);
                dust_block_free(body);
                parser_oom(p, variant_token->span);
                goto fail;
            }
            arms = next;
            cap = new_cap;
        }
        arm.enum_name = copy_token_ident(enum_token);
        arm.variant_name = copy_token_ident(variant_token);
        arm.binding_names = bindings;
        arm.binding_count = binding_count;
        arm.binding_cap = binding_cap;
        arm.body = body;
        arm.span = span_join(enum_token->span, previous_span(p));
        if (arm.enum_name == NULL || arm.variant_name == NULL) {
            free(arm.enum_name);
            free(arm.variant_name);
            free_name_list(bindings, binding_count);
            dust_block_free(body);
            parser_oom(p, enum_token->span);
            goto fail;
        }
        arms[count++] = arm;
        (void)match(p, DUST_TOK_COMMA);
    }
    if (!expect(p, DUST_TOK_RBRACE, "'}' after match arms")) goto fail;
    stmt = dust_stmt_new(DUST_STMT_MATCH,
                         span_join(start->span, previous_span(p)));
    if (stmt == NULL) {
        parser_oom(p, start->span);
        goto fail;
    }
    stmt->as.match_stmt.scrutinee = scrutinee;
    stmt->as.match_stmt.arms = arms;
    stmt->as.match_stmt.arm_count = count;
    stmt->as.match_stmt.arm_cap = cap;
    return stmt;
fail:
    dust_expr_free(scrutinee);
    for (i = 0; i < count; i++) {
        free(arms[i].enum_name);
        free(arms[i].variant_name);
        free_name_list(arms[i].binding_names, arms[i].binding_count);
        dust_block_free(arms[i].body);
    }
    free(arms);
    return NULL;
}

static DustStmt *parse_stmt(Parser *p) {
    const DustToken *start = current(p);
    if (at(p, DUST_TOK_KW_LET) || at(p, DUST_TOK_KW_VAR)) {
        bool is_let = at(p, DUST_TOK_KW_LET);
        DustStmt *stmt;
        const DustToken *name_token;
        (void)advance(p);
        stmt = dust_stmt_new(is_let ? DUST_STMT_LET : DUST_STMT_VAR,
                             start->span);
        if (stmt == NULL) {
            parser_oom(p, start->span);
            return NULL;
        }
        name_token = expect_ident(p, "binding name");
        if (name_token == NULL) {
            dust_stmt_free(stmt);
            synchronize_stmt(p);
            return NULL;
        }
        stmt->as.binding.name = copy_token_ident(name_token);
        if (stmt->as.binding.name == NULL) {
            dust_stmt_free(stmt);
            parser_oom(p, name_token->span);
            return NULL;
        }
        if (match(p, DUST_TOK_COLON)) {
            stmt->as.binding.type = parse_type(p);
            if (stmt->as.binding.type == NULL) {
                dust_stmt_free(stmt);
                synchronize_stmt(p);
                return NULL;
            }
        }
        if (!expect(p, DUST_TOK_EQ, "'=' in binding")) {
            dust_stmt_free(stmt);
            synchronize_stmt(p);
            return NULL;
        }
        stmt->as.binding.init = parse_expr(p);
        if (stmt->as.binding.init == NULL) {
            dust_stmt_free(stmt);
            synchronize_stmt(p);
            return NULL;
        }
        if (!expect(p, DUST_TOK_SEMICOLON, "';' after binding")) {
            dust_stmt_free(stmt);
            synchronize_stmt(p);
            return NULL;
        }
        stmt->span = span_join(start->span, previous_span(p));
        return stmt;
    }
    if (at(p, DUST_TOK_KW_RETURN)) {
        DustStmt *stmt;
        (void)advance(p);
        stmt = dust_stmt_new(DUST_STMT_RETURN, start->span);
        if (stmt == NULL) {
            parser_oom(p, start->span);
            return NULL;
        }
        if (!at(p, DUST_TOK_SEMICOLON)) {
            stmt->as.ret.value = parse_expr(p);
            if (stmt->as.ret.value == NULL) {
                dust_stmt_free(stmt);
                synchronize_stmt(p);
                return NULL;
            }
        }
        if (!expect(p, DUST_TOK_SEMICOLON, "';' after return")) {
            dust_stmt_free(stmt);
            synchronize_stmt(p);
            return NULL;
        }
        stmt->span = span_join(start->span, previous_span(p));
        return stmt;
    }
    if (match(p, DUST_TOK_SEMICOLON)) {
        DustStmt *stmt = dust_stmt_new(DUST_STMT_EMPTY, start->span);
        if (stmt == NULL) {
            parser_oom(p, start->span);
        }
        return stmt;
    }
    if (at(p, DUST_TOK_KW_IF)) {
        const DustToken *keyword = advance(p);
        return parse_if_after_keyword(p, keyword);
    }
    if (at(p, DUST_TOK_KW_WHILE)) {
        const DustToken *keyword = advance(p);
        DustExpr *condition;
        DustBlock *body;
        DustStmt *stmt;
        if (!enter_depth(p)) return NULL;
        condition = parse_expr(p);
        if (condition == NULL) {
            (void)parse_block(p);
            leave_depth(p);
            return NULL;
        }
        body = parse_block(p);
        if (body == NULL) {
            dust_expr_free(condition);
            leave_depth(p);
            return NULL;
        }
        stmt = dust_stmt_new(DUST_STMT_WHILE,
                             span_join(keyword->span, previous_span(p)));
        if (stmt == NULL) {
            dust_expr_free(condition);
            dust_block_free(body);
            parser_oom(p, keyword->span);
            leave_depth(p);
            return NULL;
        }
        stmt->as.while_stmt.condition = condition;
        stmt->as.while_stmt.body = body;
        leave_depth(p);
        return stmt;
    }
    if (at(p, DUST_TOK_KW_LOOP)) {
        const DustToken *keyword = advance(p);
        DustBlock *body = parse_block(p);
        DustStmt *stmt;
        if (body == NULL) return NULL;
        stmt = dust_stmt_new(DUST_STMT_LOOP,
                             span_join(keyword->span, previous_span(p)));
        if (stmt == NULL) {
            dust_block_free(body);
            parser_oom(p, keyword->span);
            return NULL;
        }
        stmt->as.loop_stmt.body = body;
        return stmt;
    }
    if (at(p, DUST_TOK_KW_BREAK) || at(p, DUST_TOK_KW_CONTINUE)) {
        bool is_break = at(p, DUST_TOK_KW_BREAK);
        DustStmt *stmt = dust_stmt_new(is_break ? DUST_STMT_BREAK
                                                : DUST_STMT_CONTINUE,
                                       start->span);
        if (stmt == NULL) {
            parser_oom(p, start->span);
            return NULL;
        }
        (void)advance(p);
        if (!expect(p, DUST_TOK_SEMICOLON, "';' after loop control statement")) {
            dust_stmt_free(stmt);
            synchronize_stmt(p);
            return NULL;
        }
        stmt->span = span_join(start->span, previous_span(p));
        return stmt;
    }
    if (at(p, DUST_TOK_LBRACE)) {
        return parse_block_statement(p);
    }
    if (at(p, DUST_TOK_KW_MATCH)) {
        return parse_match_stmt(p);
    }
    if (at(p, DUST_TOK_KW_FOR)) {
        error_current(p, DUST_E_UNSUPPORTED,
                      "%s is reserved but not supported in the initial subset",
                      dust_token_kind_name(start->kind));
        synchronize_stmt(p);
        return NULL;
    }
    {
        DustStmt *stmt = dust_stmt_new(DUST_STMT_EXPR, start->span);
        if (stmt == NULL) {
            parser_oom(p, start->span);
            return NULL;
        }
        stmt->as.expr.value = parse_expr(p);
        if (stmt->as.expr.value == NULL) {
            dust_stmt_free(stmt);
            synchronize_stmt(p);
            return NULL;
        }
        if (!expect(p, DUST_TOK_SEMICOLON, "';' after expression")) {
            dust_stmt_free(stmt);
            synchronize_stmt(p);
            return NULL;
        }
        stmt->span = span_join(start->span, previous_span(p));
        return stmt;
    }
}

static DustBlock *parse_block(Parser *p) {
    const DustToken *open = current(p);
    DustBlock *block;
    if (!expect(p, DUST_TOK_LBRACE, "'{' to start block")) {
        return NULL;
    }
    if (!enter_depth(p)) {
        return NULL;
    }
    block = dust_block_new(open->span);
    if (block == NULL) {
        parser_oom(p, open->span);
        leave_depth(p);
        return NULL;
    }
    while (!at(p, DUST_TOK_EOF) && !at(p, DUST_TOK_RBRACE)) {
        size_t before = p->index;
        DustStmt *stmt = parse_stmt(p);
        if (stmt != NULL) {
            if (!dust_ptr_append((void ***)&block->items, &block->count,
                                 &block->cap, stmt)) {
                dust_stmt_free(stmt);
                parser_oom(p, current(p)->span);
                break;
            }
        } else {
            if (p->index == before && !at(p, DUST_TOK_RBRACE) &&
                !at(p, DUST_TOK_EOF)) {
                (void)advance(p);
            }
            if (p->oom) {
                break;
            }
        }
    }
    if (!expect(p, DUST_TOK_RBRACE, "'}' after block")) {
        block->span = span_join(open->span, current(p)->span);
        leave_depth(p);
        return block;
    }
    block->span = span_join(open->span, previous_span(p));
    leave_depth(p);
    return block;
}

bool dust_parse(const DustSourceFile *source, const DustTokenList *tokens,
                DustDiagnostics *diags, DustFile **out_file) {
    Parser p;
    DustFile *file;
    DustSpan file_span;
    *out_file = NULL;
    p.tokens = tokens;
    p.source = source;
    p.diags = diags;
    p.index = 0;
    p.depth = 0;
    p.oom = false;
    p.oom_reported = false;
    file_span.file_id = source->id;
    file_span.start = 0;
    file_span.end = source->len;
    file = dust_file_new(file_span);
    if (file == NULL) {
        parser_oom(&p, file_span);
        return false;
    }
    if (match(&p, DUST_TOK_KW_MODULE)) {
        const DustToken *name = expect_ident(&p, "module name");
        if (name != NULL) {
            file->module_name = copy_token_ident(name);
            if (file->module_name == NULL) {
                parser_oom(&p, name->span);
            }
        }
        (void)match(&p, DUST_TOK_SEMICOLON);
    }
    while (at(&p, DUST_TOK_KW_IMPORT) && !p.oom) {
        const DustToken *kw = advance(&p);
        const DustToken *name = expect_ident(&p, "import name");
        DustImport *imp = NULL;
        if (name != NULL) {
            imp = dust_alloc_array(1, sizeof(*imp));
            if (imp == NULL) {
                parser_oom(&p, name->span);
            }
        }
        if (imp != NULL) {
            imp->name = copy_token_ident(name);
            imp->span = span_join(kw->span, name->span);
            if (imp->name == NULL) {
                free(imp);
                parser_oom(&p, name->span);
            } else if (!dust_ptr_append((void ***)&file->imports,
                                        &file->import_count,
                                        &file->import_cap, imp)) {
                free(imp->name);
                free(imp);
                parser_oom(&p, name->span);
            }
        }
        if (!match(&p, DUST_TOK_SEMICOLON)) {
            error_current(&p, DUST_E_EXPECTED, "expected ';' after import");
        }
    }
    while (!at(&p, DUST_TOK_EOF) && !p.oom) {
        size_t before = p.index;
        DustItem *item = parse_item(&p);
        if (item != NULL) {
            if (!dust_ptr_append((void ***)&file->items, &file->count,
                                 &file->cap, item)) {
                dust_item_free(item);
                parser_oom(&p, current(&p)->span);
                break;
            }
        } else {
            if (p.oom) {
                break;
            }
            synchronize_item(&p);
            if (p.index == before) {
                (void)advance(&p);
            }
        }
    }
    if (p.oom) {
        dust_file_free(file);
        return false;
    }
    *out_file = file;
    return true;
}
