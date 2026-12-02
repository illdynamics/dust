#ifndef DUST_FMT_H
#define DUST_FMT_H

#include <dust/source.h>
#include <dust/token.h>
#include <dust/util.h>

#include <stdbool.h>

/* Canonical, comment-preserving pretty printer over the token stream.
 *
 * The formatter is purely token-driven: it never changes token order or token
 * text (string/char/number literals are emitted verbatim from the source), so
 * formatting is idempotent. Comments found in inter-token source gaps are
 * emitted on their own lines at the current indentation. Scripts and the CLI
 * use this for `format [--write] FILE`.
 *
 * Returns false only on allocation failure. Lexical errors must be handled by
 * the caller before formatting (the token stream may be a recovery stream). */
bool dust_format_tokens(const DustSourceFile *source,
                        const DustTokenList *tokens, DustStrBuf *out);

#endif
