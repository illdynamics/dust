#include <dust/diagnostic.h>

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

void dust_diagnostics_init(DustDiagnostics *diags) {
    diags->items = NULL;
    diags->count = 0;
    diags->cap = 0;
    diags->oom = false;
}

static void diagnostic_free(DustDiagnostic *diag) {
    size_t i;
    free(diag->message);
    for (i = 0; i < diag->label_count; i++) {
        free(diag->labels[i].message);
    }
    free(diag->labels);
    for (i = 0; i < diag->note_count; i++) {
        free(diag->notes[i]);
    }
    free(diag->notes);
    memset(diag, 0, sizeof(*diag));
}

void dust_diagnostics_free(DustDiagnostics *diags) {
    size_t i;
    for (i = 0; i < diags->count; i++) {
        diagnostic_free(&diags->items[i]);
    }
    free(diags->items);
    diags->items = NULL;
    diags->count = 0;
    diags->cap = 0;
    diags->oom = false;
}

bool dust_diagnostics_has_errors(const DustDiagnostics *diags) {
    size_t i;
    for (i = 0; i < diags->count; i++) {
        if (diags->items[i].severity == DUST_SEV_ERROR) {
            return true;
        }
    }
    return false;
}

size_t dust_diagnostics_error_count(const DustDiagnostics *diags) {
    size_t i;
    size_t count = 0;
    for (i = 0; i < diags->count; i++) {
        if (diags->items[i].severity == DUST_SEV_ERROR) {
            count++;
        }
    }
    return count;
}

const char *dust_severity_name(DustSeverity severity) {
    switch (severity) {
        case DUST_SEV_ERROR: return "error";
        case DUST_SEV_WARNING: return "warning";
        case DUST_SEV_NOTE: return "note";
        default: return "unknown";
    }
}

static char *format_message(const char *fmt, va_list args) {
    DustStrBuf sb;
    char *result;
    dust_sb_init(&sb);
    if (!dust_sb_vappendf(&sb, fmt, args)) {
        dust_sb_free(&sb);
        return NULL;
    }
    if (sb.data == NULL) {
        result = dust_strndup("", 0);
    } else {
        result = dust_sb_detach(&sb);
    }
    return result;
}

DustDiagnostic *dust_diag_vaddf(DustDiagnostics *diags, DustSeverity severity,
                                const char *code, DustSpan primary,
                                const char *fmt, va_list args) {
    DustDiagnostic *diag;
    DustDiagnostic *next;
    size_t new_cap;
    if (diags->count >= DUST_DIAGNOSTIC_LIMIT) {
        return NULL;
    }
    if (diags->count == diags->cap) {
        new_cap = diags->cap == 0 ? 8 : diags->cap * 2;
        if (new_cap < diags->cap) {
            diags->oom = true;
            return NULL;
        }
        next = dust_realloc_array(diags->items, new_cap, sizeof(*diags->items));
        if (next == NULL) {
            diags->oom = true;
            return NULL;
        }
        diags->items = next;
        diags->cap = new_cap;
    }
    diag = &diags->items[diags->count];
    memset(diag, 0, sizeof(*diag));
    diag->severity = severity;
    (void)snprintf(diag->code, sizeof(diag->code), "%s", code);
    diag->message = format_message(fmt, args);
    if (diag->message == NULL) {
        diags->oom = true;
        return NULL;
    }
    diag->has_primary = true;
    diag->primary = primary;
    diags->count++;
    return diag;
}

DustDiagnostic *dust_diag_addf(DustDiagnostics *diags, DustSeverity severity,
                               const char *code, DustSpan primary,
                               const char *fmt, ...) {
    DustDiagnostic *diag;
    va_list args;
    va_start(args, fmt);
    diag = dust_diag_vaddf(diags, severity, code, primary, fmt, args);
    va_end(args);
    return diag;
}

bool dust_diag_label(DustDiagnostic *diag, DustSpan span, const char *fmt, ...) {
    DustLabel *next;
    char *message;
    va_list args;
    size_t new_cap;
    if (diag == NULL) {
        return false;
    }
    if (diag->label_count == diag->label_cap) {
        new_cap = diag->label_cap == 0 ? 2 : diag->label_cap * 2;
        if (new_cap < diag->label_cap) {
            return false;
        }
        next = dust_realloc_array(diag->labels, new_cap, sizeof(*diag->labels));
        if (next == NULL) {
            return false;
        }
        diag->labels = next;
        diag->label_cap = new_cap;
    }
    va_start(args, fmt);
    message = format_message(fmt, args);
    va_end(args);
    if (message == NULL) {
        return false;
    }
    diag->labels[diag->label_count].span = span;
    diag->labels[diag->label_count].message = message;
    diag->label_count++;
    return true;
}

bool dust_diag_note(DustDiagnostic *diag, const char *fmt, ...) {
    char **next;
    char *message;
    va_list args;
    size_t new_cap;
    if (diag == NULL) {
        return false;
    }
    if (diag->note_count == diag->note_cap) {
        new_cap = diag->note_cap == 0 ? 2 : diag->note_cap * 2;
        if (new_cap < diag->note_cap) {
            return false;
        }
        next = dust_realloc_array(diag->notes, new_cap, sizeof(*diag->notes));
        if (next == NULL) {
            return false;
        }
        diag->notes = next;
        diag->note_cap = new_cap;
    }
    va_start(args, fmt);
    message = format_message(fmt, args);
    va_end(args);
    if (message == NULL) {
        return false;
    }
    diag->notes[diag->note_count++] = message;
    return true;
}

static bool append_repeat(DustStrBuf *out, char c, size_t count) {
    size_t i;
    for (i = 0; i < count; i++) {
        if (!dust_sb_append_char(out, c)) {
            return false;
        }
    }
    return true;
}

static size_t decimal_width(size_t value) {
    size_t width = 1;
    while (value >= 10) {
        value /= 10;
        width++;
    }
    return width;
}

static size_t display_width_of(const char *text, size_t len) {
    size_t width = 0;
    size_t i;
    for (i = 0; i < len; i++) {
        if (text[i] == '\t') {
            width += 4;
        } else {
            width++;
        }
    }
    return width;
}

static bool append_display_line(DustStrBuf *out, const char *text, size_t len) {
    size_t i;
    for (i = 0; i < len; i++) {
        if (text[i] == '\t') {
            if (!append_repeat(out, ' ', 4)) {
                return false;
            }
        } else if (!dust_sb_append_char(out, text[i])) {
            return false;
        }
    }
    return true;
}

static bool format_snippet(DustStrBuf *out, const DustSourceFile *file,
                           DustSpan span, const char *label, size_t line_number,
                           size_t width) {
    size_t line = 0;
    size_t column = 0;
    size_t line0;
    const char *text = NULL;
    size_t text_len = 0;
    size_t byte_col0;
    size_t caret_prefix;
    size_t caret_count;
    size_t line_start;
    if (!dust_source_line_col(file, span.start, &line, &column)) {
        return true;
    }
    (void)line_number;
    line0 = line - 1;
    if (!dust_source_line_text(file, line0, &text, &text_len)) {
        return true;
    }
    line_start = file->line_starts[line0];
    byte_col0 = span.start - line_start;
    if (byte_col0 > text_len) {
        byte_col0 = text_len;
    }
    caret_prefix = display_width_of(text, byte_col0);
    if (span.end > span.start && span.end <= file->len) {
        size_t line_end = line_start + text_len;
        size_t caret_end = span.end < line_end ? span.end : line_end;
        if (caret_end > span.start) {
            caret_count = display_width_of(text + byte_col0, caret_end - span.start);
        } else {
            caret_count = 1;
        }
    } else {
        caret_count = 1;
    }
    if (caret_count == 0) {
        caret_count = 1;
    }
    if (!dust_sb_appendf(out, "%*s |\n", (int)width, "") ||
        !dust_sb_appendf(out, "%zu | ", line) ||
        !append_display_line(out, text, text_len) ||
        !dust_sb_append_cstr(out, "\n") ||
        !dust_sb_appendf(out, "%*s | ", (int)width, "") ||
        !append_repeat(out, ' ', caret_prefix) ||
        !append_repeat(out, '^', caret_count)) {
        return false;
    }
    if (label != NULL && label[0] != '\0') {
        if (!dust_sb_append_char(out, ' ') || !dust_sb_append_cstr(out, label)) {
            return false;
        }
    }
    return dust_sb_append_char(out, '\n');
}

bool dust_diagnostic_format(DustStrBuf *out, const DustSourceManager *sm,
                            const DustDiagnostic *diag) {
    const DustSourceFile *file = NULL;
    const char *path = "?";
    size_t line = 0;
    size_t column = 0;
    size_t width = 1;
    size_t i;
    if (diag == NULL) {
        return false;
    }
    if (diag->has_primary) {
        file = dust_source_get(sm, diag->primary.file_id);
    }
    if (file != NULL) {
        path = file->path;
        if (dust_source_line_col(file, diag->primary.start, &line, &column)) {
            width = decimal_width(line);
        }
    }
    if (file != NULL && dust_source_line_col(file, diag->primary.start,
                                             &line, &column)) {
        if (!dust_sb_appendf(out, "%s:%zu:%zu: %s[%s]: %s\n", path, line,
                             column, dust_severity_name(diag->severity),
                             diag->code, diag->message)) {
            return false;
        }
        if (dust_span_is_valid(sm, diag->primary)) {
            if (!format_snippet(out, file, diag->primary, NULL, line, width)) {
                return false;
            }
        } else {
            if (!dust_sb_appendf(out, "%*s = note: invalid source span %zu..%zu\n",
                                 (int)width, "", diag->primary.start,
                                 diag->primary.end)) {
                return false;
            }
        }
    } else {
        if (!dust_sb_appendf(out, "%s: %s[%s]: %s\n", path,
                             dust_severity_name(diag->severity), diag->code,
                             diag->message)) {
            return false;
        }
    }
    for (i = 0; i < diag->label_count; i++) {
        const DustLabel *label = &diag->labels[i];
        const DustSourceFile *label_file = dust_source_get(sm, label->span.file_id);
        if (label_file != NULL && dust_span_is_valid(sm, label->span)) {
            size_t label_line = 0;
            (void)dust_source_line_col(label_file, label->span.start,
                                       &label_line, NULL);
            if (!format_snippet(out, label_file, label->span, label->message,
                                label_line, width)) {
                return false;
            }
        }
    }
    for (i = 0; i < diag->note_count; i++) {
        if (!dust_sb_appendf(out, "%*s = note: %s\n", (int)width, "",
                             diag->notes[i])) {
            return false;
        }
    }
    return true;
}

bool dust_diagnostics_format(DustStrBuf *out, const DustSourceManager *sm,
                             const DustDiagnostics *diags) {
    size_t i;
    for (i = 0; i < diags->count; i++) {
        if (!dust_diagnostic_format(out, sm, &diags->items[i])) {
            return false;
        }
    }
    return true;
}

void dust_diagnostics_render(FILE *stream, const DustSourceManager *sm,
                             const DustDiagnostics *diags) {
    DustStrBuf out;
    dust_sb_init(&out);
    if (dust_diagnostics_format(&out, sm, diags) && out.data != NULL) {
        (void)fwrite(out.data, 1, out.len, stream);
    }
    dust_sb_free(&out);
}
