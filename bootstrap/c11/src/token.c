#include <dust/token.h>

#include <stdlib.h>
#include <string.h>

void dust_token_list_init(DustTokenList *list) {
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

void dust_token_list_free(DustTokenList *list) {
    size_t i;
    for (i = 0; i < list->count; i++) {
        free(list->items[i].value);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

const char *dust_token_kind_name(DustTokenKind kind) {
    switch (kind) {
        case DUST_TOK_EOF: return "EOF";
        case DUST_TOK_IDENT: return "IDENT";
        case DUST_TOK_INT: return "INT";
        case DUST_TOK_FLOAT: return "FLOAT";
        case DUST_TOK_STRING: return "STRING";
        case DUST_TOK_CHAR: return "CHAR";
        case DUST_TOK_KW_AS: return "kw_as";
        case DUST_TOK_KW_BREAK: return "kw_break";
        case DUST_TOK_KW_CAPABILITY: return "kw_capability";
        case DUST_TOK_KW_CONST: return "kw_const";
        case DUST_TOK_KW_COMPTIME: return "kw_comptime";
        case DUST_TOK_KW_CONTINUE: return "kw_continue";
        case DUST_TOK_KW_EFFECT: return "kw_effect";
        case DUST_TOK_KW_ELSE: return "kw_else";
        case DUST_TOK_KW_ENUM: return "kw_enum";
        case DUST_TOK_KW_EXPORT: return "kw_export";
        case DUST_TOK_KW_EXTERN: return "kw_extern";
        case DUST_TOK_KW_FALSE: return "kw_false";
        case DUST_TOK_KW_FN: return "kw_fn";
        case DUST_TOK_KW_FOR: return "kw_for";
        case DUST_TOK_KW_IF: return "kw_if";
        case DUST_TOK_KW_IMPL: return "kw_impl";
        case DUST_TOK_KW_IMPORT: return "kw_import";
        case DUST_TOK_KW_IN: return "kw_in";
        case DUST_TOK_KW_LET: return "kw_let";
        case DUST_TOK_KW_LOOP: return "kw_loop";
        case DUST_TOK_KW_MATCH: return "kw_match";
        case DUST_TOK_KW_MODULE: return "kw_module";
        case DUST_TOK_KW_MUT: return "kw_mut";
        case DUST_TOK_KW_OWN: return "kw_own";
        case DUST_TOK_KW_PUB: return "kw_pub";
        case DUST_TOK_KW_RETURN: return "kw_return";
        case DUST_TOK_KW_SELF: return "kw_self";
        case DUST_TOK_KW_STRUCT: return "kw_struct";
        case DUST_TOK_KW_TRUE: return "kw_true";
        case DUST_TOK_KW_TYPE: return "kw_type";
        case DUST_TOK_KW_UNSAFE: return "kw_unsafe";
        case DUST_TOK_KW_USE: return "kw_use";
        case DUST_TOK_KW_VAR: return "kw_var";
        case DUST_TOK_KW_WHILE: return "kw_while";
        case DUST_TOK_LPAREN: return "LPAREN";
        case DUST_TOK_RPAREN: return "RPAREN";
        case DUST_TOK_LBRACE: return "LBRACE";
        case DUST_TOK_RBRACE: return "RBRACE";
        case DUST_TOK_LBRACKET: return "LBRACKET";
        case DUST_TOK_RBRACKET: return "RBRACKET";
        case DUST_TOK_COMMA: return "COMMA";
        case DUST_TOK_SEMICOLON: return "SEMICOLON";
        case DUST_TOK_COLON: return "COLON";
        case DUST_TOK_COLONCOLON: return "COLONCOLON";
        case DUST_TOK_DOT: return "DOT";
        case DUST_TOK_DOTDOT: return "DOTDOT";
        case DUST_TOK_DOTDOTEQ: return "DOTDOTEQ";
        case DUST_TOK_ARROW: return "ARROW";
        case DUST_TOK_FATARROW: return "FATARROW";
        case DUST_TOK_QUESTION: return "QUESTION";
        case DUST_TOK_AT: return "AT";
        case DUST_TOK_HASH: return "HASH";
        case DUST_TOK_UNDERSCORE: return "UNDERSCORE";
        case DUST_TOK_PLUS: return "PLUS";
        case DUST_TOK_MINUS: return "MINUS";
        case DUST_TOK_STAR: return "STAR";
        case DUST_TOK_SLASH: return "SLASH";
        case DUST_TOK_PERCENT: return "PERCENT";
        case DUST_TOK_AMP: return "AMP";
        case DUST_TOK_PIPE: return "PIPE";
        case DUST_TOK_CARET: return "CARET";
        case DUST_TOK_BANG: return "BANG";
        case DUST_TOK_TILDE: return "TILDE";
        case DUST_TOK_EQ: return "EQ";
        case DUST_TOK_EQEQ: return "EQEQ";
        case DUST_TOK_NE: return "NE";
        case DUST_TOK_LT: return "LT";
        case DUST_TOK_LE: return "LE";
        case DUST_TOK_GT: return "GT";
        case DUST_TOK_GE: return "GE";
        case DUST_TOK_SHL: return "SHL";
        case DUST_TOK_SHR: return "SHR";
        case DUST_TOK_ANDAND: return "ANDAND";
        case DUST_TOK_OROR: return "OROR";
        case DUST_TOK_PLUSEQ: return "PLUSEQ";
        case DUST_TOK_MINUSEQ: return "MINUSEQ";
        case DUST_TOK_STAREQ: return "STAREQ";
        case DUST_TOK_SLASHEQ: return "SLASHEQ";
        case DUST_TOK_PERCENTEQ: return "PERCENTEQ";
        case DUST_TOK_AMPEQ: return "AMPEQ";
        case DUST_TOK_PIPEEQ: return "PIPEEQ";
        case DUST_TOK_CARETEQ: return "CARETEQ";
        case DUST_TOK_SHLEQ: return "SHLEQ";
        case DUST_TOK_SHREQ: return "SHREQ";
        default: return "UNKNOWN";
    }
}

bool dust_token_is_keyword(DustTokenKind kind) {
    return kind >= DUST_TOK_KW_AS && kind <= DUST_TOK_KW_WHILE;
}
