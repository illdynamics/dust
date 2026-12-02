#ifndef DUST_TOKEN_H
#define DUST_TOKEN_H

#include <dust/source.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum DustTokenKind {
    DUST_TOK_EOF = 0,
    DUST_TOK_IDENT,
    DUST_TOK_INT,
    DUST_TOK_FLOAT,
    DUST_TOK_STRING,
    DUST_TOK_CHAR,

    DUST_TOK_KW_AS,
    DUST_TOK_KW_BREAK,
    DUST_TOK_KW_CAPABILITY,
    DUST_TOK_KW_CONST,
    DUST_TOK_KW_COMPTIME,
    DUST_TOK_KW_CONTINUE,
    DUST_TOK_KW_EFFECT,
    DUST_TOK_KW_ELSE,
    DUST_TOK_KW_ENUM,
    DUST_TOK_KW_EXPORT,
    DUST_TOK_KW_EXTERN,
    DUST_TOK_KW_FALSE,
    DUST_TOK_KW_FN,
    DUST_TOK_KW_FOR,
    DUST_TOK_KW_IF,
    DUST_TOK_KW_IMPL,
    DUST_TOK_KW_IMPORT,
    DUST_TOK_KW_IN,
    DUST_TOK_KW_LET,
    DUST_TOK_KW_LOOP,
    DUST_TOK_KW_MATCH,
    DUST_TOK_KW_MODULE,
    DUST_TOK_KW_MUT,
    DUST_TOK_KW_OWN,
    DUST_TOK_KW_PUB,
    DUST_TOK_KW_RETURN,
    DUST_TOK_KW_SELF,
    DUST_TOK_KW_STRUCT,
    DUST_TOK_KW_TRUE,
    DUST_TOK_KW_TYPE,
    DUST_TOK_KW_UNSAFE,
    DUST_TOK_KW_USE,
    DUST_TOK_KW_VAR,
    DUST_TOK_KW_WHILE,

    DUST_TOK_LPAREN,
    DUST_TOK_RPAREN,
    DUST_TOK_LBRACE,
    DUST_TOK_RBRACE,
    DUST_TOK_LBRACKET,
    DUST_TOK_RBRACKET,
    DUST_TOK_COMMA,
    DUST_TOK_SEMICOLON,
    DUST_TOK_COLON,
    DUST_TOK_COLONCOLON,
    DUST_TOK_DOT,
    DUST_TOK_DOTDOT,
    DUST_TOK_DOTDOTEQ,
    DUST_TOK_ARROW,
    DUST_TOK_FATARROW,
    DUST_TOK_QUESTION,
    DUST_TOK_AT,
    DUST_TOK_HASH,
    DUST_TOK_UNDERSCORE,

    DUST_TOK_PLUS,
    DUST_TOK_MINUS,
    DUST_TOK_STAR,
    DUST_TOK_SLASH,
    DUST_TOK_PERCENT,
    DUST_TOK_AMP,
    DUST_TOK_PIPE,
    DUST_TOK_CARET,
    DUST_TOK_BANG,
    DUST_TOK_TILDE,
    DUST_TOK_EQ,
    DUST_TOK_EQEQ,
    DUST_TOK_NE,
    DUST_TOK_LT,
    DUST_TOK_LE,
    DUST_TOK_GT,
    DUST_TOK_GE,
    DUST_TOK_SHL,
    DUST_TOK_SHR,
    DUST_TOK_ANDAND,
    DUST_TOK_OROR,
    DUST_TOK_PLUSEQ,
    DUST_TOK_MINUSEQ,
    DUST_TOK_STAREQ,
    DUST_TOK_SLASHEQ,
    DUST_TOK_PERCENTEQ,
    DUST_TOK_AMPEQ,
    DUST_TOK_PIPEEQ,
    DUST_TOK_CARETEQ,
    DUST_TOK_SHLEQ,
    DUST_TOK_SHREQ
} DustTokenKind;

typedef struct DustToken {
    DustTokenKind kind;
    DustSpan span;
    const char *text;
    size_t text_len;

    /* Integer literal payload. Overflow is reported by the type checker. */
    uint64_t int_value;
    unsigned int_radix;
    bool int_overflow;

    /* Decoded string/character literal bytes, owned by the token list. */
    char *value;
    size_t value_len;
    size_t scalar_count;
} DustToken;

typedef struct DustTokenList {
    DustToken *items;
    size_t count;
    size_t cap;
} DustTokenList;

void dust_token_list_init(DustTokenList *list);
void dust_token_list_free(DustTokenList *list);
const char *dust_token_kind_name(DustTokenKind kind);
bool dust_token_is_keyword(DustTokenKind kind);

#endif
