#ifndef DUST_DIAGNOSTIC_H
#define DUST_DIAGNOSTIC_H

#include <dust/source.h>
#include <dust/util.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef enum DustSeverity {
    DUST_SEV_ERROR = 0,
    DUST_SEV_WARNING,
    DUST_SEV_NOTE
} DustSeverity;

#define DUST_DIAGNOSTIC_LIMIT 1000

/* Stable diagnostic codes, grouped by stage. */
#define DUST_E_SOURCE_IO       "E0001"
#define DUST_E_SOURCE_UTF8     "E0002"
#define DUST_E_SOURCE_NUL      "E0003"
#define DUST_E_SOURCE_SIZE     "E0004"
#define DUST_E_OOM             "E0005"
#define DUST_E_UNEXPECTED_CHAR "E1001"
#define DUST_E_UNTERM_COMMENT  "E1002"
#define DUST_E_NON_ASCII_ID    "E1003"
#define DUST_E_BAD_NUMBER      "E1004"
#define DUST_E_BAD_FLOAT       "E1005"
#define DUST_E_BAD_ESCAPE      "E1006"
#define DUST_E_UNTERM_STRING   "E1007"
#define DUST_E_UNTERM_CHAR     "E1008"
#define DUST_E_BAD_CHAR        "E1009"
#define DUST_E_EXPECTED        "E2001"
#define DUST_E_UNEXPECTED      "E2002"
#define DUST_E_UNSUPPORTED     "E2003"
#define DUST_E_BAD_DECL        "E2004"
#define DUST_E_NESTING         "E2005"
#define DUST_E_DUPLICATE       "E3001"
#define DUST_E_UNKNOWN_TYPE    "E3002"
#define DUST_E_DUP_PARAM       "E3003"
#define DUST_E_DUP_LOCAL       "E3004"
#define DUST_E_UNRESOLVED      "E3005"
#define DUST_E_TYPE_MISMATCH   "E3006"
#define DUST_E_BAD_OPERATOR    "E3007"
#define DUST_E_IMMUTABLE       "E3008"
#define DUST_E_BAD_ASSIGN      "E3009"
#define DUST_E_UNSUPPORTED_TYPE "E3010"
#define DUST_E_ARG_COUNT       "E3011"
#define DUST_E_RETURN_TYPE     "E3012"
#define DUST_E_MISSING_RETURN  "E3013"
#define DUST_E_LITERAL_RANGE   "E3015"
#define DUST_E_DIV_ZERO        "E3016"
#define DUST_E_CONST_EVAL      "E3017"
#define DUST_E_MAIN            "E3018"
#define DUST_E_DUP_FIELD       "E3019"
#define DUST_E_CALL_TARGET     "E3020"
#define DUST_E_LOOP_CONTROL    "E3021"
#define DUST_E_NONEXHAUSTIVE   "E3022"
#define DUST_E_MATCH_ARM       "E3023"
#define DUST_E_BAD_TRY         "E3024"
#define DUST_E_USE_AFTER_MOVE  "E3027"
#define DUST_E_DOUBLE_MOVE     "E3028"
#define DUST_E_FFI_ABI         "E3025"
#define DUST_E_EXPORT_ABI      "E3026"
#define DUST_E_MODULE_PRIVATE  "E3030"
#define DUST_E_MODULE_MISSING  "E3031"
#define DUST_E_MODULE_CYCLE    "E3032"
#define DUST_E_MODULE_DUP      "E3033"
#define DUST_E_MODULE_MISMATCH "E3034"
#define DUST_E_BORROW_CONFLICT "E3035"
#define DUST_E_BORROW_MUT      "E3036"
#define DUST_E_BORROW_ESCAPE   "E3037"
#define DUST_E_DEREF           "E3038"
#define DUST_E_BORROW_MOVE     "E3039"
#define DUST_E_MISSING_LINEAR  "E3040"
#define DUST_E_LINEAR_FORGET   "E3041"
#define DUST_E_CODEGEN         "E4001"
#define DUST_E_BUILD_IO        "E4002"
#define DUST_E_NATIVE_CC       "E4003"
#define DUST_E_BUILD_RENAME    "E4004"
#define DUST_E_MANIFEST        "E4101"
#define DUST_E_MANIFEST_IO     "E4102"
#define DUST_E_DIR_SCHEMA    "E5001"
#define DUST_E_DIR_VERIFY    "E5002"
#define DUST_E_DIR_LOWER     "E5003"
#define DUST_E_DIR_PASS      "E5004"
#define DUST_E_UNSUPPORTED_STAGE "E9001"
#define DUST_E_USAGE           "E9002"
#define DUST_E_MISSING_FILE    "E9003"
#define DUST_E_FILE_NOT_FOUND  "E9004"
#define DUST_E_INTERNAL        "E9005"

typedef struct DustLabel {
    DustSpan span;
    char *message;
} DustLabel;

typedef struct DustDiagnostic {
    DustSeverity severity;
    char code[16];
    char *message;
    bool has_primary;
    DustSpan primary;
    DustLabel *labels;
    size_t label_count;
    size_t label_cap;
    char **notes;
    size_t note_count;
    size_t note_cap;
} DustDiagnostic;

typedef struct DustDiagnostics {
    DustDiagnostic *items;
    size_t count;
    size_t cap;
    bool oom;
} DustDiagnostics;

void dust_diagnostics_init(DustDiagnostics *diags);
void dust_diagnostics_free(DustDiagnostics *diags);
bool dust_diagnostics_has_errors(const DustDiagnostics *diags);
size_t dust_diagnostics_error_count(const DustDiagnostics *diags);

DustDiagnostic *dust_diag_addf(DustDiagnostics *diags, DustSeverity severity,
                               const char *code, DustSpan primary,
                               const char *fmt, ...);
DustDiagnostic *dust_diag_vaddf(DustDiagnostics *diags, DustSeverity severity,
                                const char *code, DustSpan primary,
                                const char *fmt, va_list args);
bool dust_diag_label(DustDiagnostic *diag, DustSpan span, const char *fmt, ...);
bool dust_diag_note(DustDiagnostic *diag, const char *fmt, ...);

/* Appends a deterministic rendered diagnostic. Never reads outside a span. */
bool dust_diagnostic_format(DustStrBuf *out, const DustSourceManager *sm,
                            const DustDiagnostic *diag);
bool dust_diagnostics_format(DustStrBuf *out, const DustSourceManager *sm,
                             const DustDiagnostics *diags);
void dust_diagnostics_render(FILE *stream, const DustSourceManager *sm,
                             const DustDiagnostics *diags);
const char *dust_severity_name(DustSeverity severity);

#endif
