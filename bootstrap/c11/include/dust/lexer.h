#ifndef DUST_LEXER_H
#define DUST_LEXER_H

#include <dust/diagnostic.h>
#include <dust/source.h>
#include <dust/token.h>

#include <stdbool.h>

/* Lexes the complete file. On lexical errors the token list is still a
 * deterministic recovery stream and diagnostics contains span-correct errors. */
bool dust_lex(const DustSourceFile *file, DustTokenList *out_tokens,
              DustDiagnostics *diags);

bool dust_token_list_dump(const DustTokenList *tokens, DustStrBuf *out);

#endif
