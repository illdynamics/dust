#ifndef DUST_PARSER_H
#define DUST_PARSER_H

#include <dust/ast.h>
#include <dust/diagnostic.h>
#include <dust/source.h>
#include <dust/token.h>

#include <stdbool.h>

/* Returns false only for an internal allocation failure. Syntax errors are
 * reported in diagnostics and may still produce a recovery AST in out_file. */
bool dust_parse(const DustSourceFile *source, const DustTokenList *tokens,
                DustDiagnostics *diags, DustFile **out_file);

#endif
