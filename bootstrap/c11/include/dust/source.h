#ifndef DUST_SOURCE_H
#define DUST_SOURCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DUST_SOURCE_INVALID_ID UINT32_C(0)
#define DUST_MAX_SOURCE_BYTES (UINT64_C(64) * UINT64_C(1024) * UINT64_C(1024))

typedef struct DustSourceFile {
    uint32_t id;
    char *path;
    char *bytes;
    size_t len;
    size_t *line_starts;
    size_t line_count;
} DustSourceFile;

typedef struct DustSourceManager {
    DustSourceFile *files;
    size_t count;
    size_t cap;
} DustSourceManager;

/* Half-open byte range in a source file. A zero-width span is valid. */
typedef struct DustSpan {
    uint32_t file_id;
    size_t start;
    size_t end;
} DustSpan;

typedef enum DustSourceResult {
    DUST_SOURCE_OK = 0,
    DUST_SOURCE_ERR_IO,
    DUST_SOURCE_ERR_TOO_LARGE,
    DUST_SOURCE_ERR_UTF8,
    DUST_SOURCE_ERR_NUL,
    DUST_SOURCE_ERR_OOM
} DustSourceResult;

typedef struct DustSourceError {
    DustSourceResult result;
    size_t offset;
} DustSourceError;

void dust_source_manager_init(DustSourceManager *sm);
void dust_source_manager_free(DustSourceManager *sm);

/* Copies the bytes and assigns a stable 1-based file id on success. */
DustSourceResult dust_source_add_bytes(DustSourceManager *sm, const char *path,
                                       const char *bytes, size_t len,
                                       DustSpan *out_span,
                                       DustSourceError *out_error);
DustSourceResult dust_source_load_file(DustSourceManager *sm, const char *path,
                                       DustSpan *out_span,
                                       DustSourceError *out_error);

const DustSourceFile *dust_source_get(const DustSourceManager *sm, uint32_t id);
const char *dust_source_result_message(DustSourceResult result);

bool dust_span_is_valid(const DustSourceManager *sm, DustSpan span);
bool dust_utf8_validate(const char *bytes, size_t len, size_t *bad_offset);

/* line and column are 1-based; column counts bytes. offset may equal len. */
bool dust_source_line_col(const DustSourceFile *file, size_t offset,
                          size_t *line, size_t *column);

/* line0 is 0-based. Returns the line without its terminator. */
bool dust_source_line_text(const DustSourceFile *file, size_t line0,
                           const char **text, size_t *len);

#endif
