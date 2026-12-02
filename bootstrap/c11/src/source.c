#include <dust/source.h>
#include <dust/util.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void dust_source_manager_init(DustSourceManager *sm) {
    sm->files = NULL;
    sm->count = 0;
    sm->cap = 0;
}

static void source_file_free(DustSourceFile *file) {
    free(file->path);
    free(file->bytes);
    free(file->line_starts);
    memset(file, 0, sizeof(*file));
}

void dust_source_manager_free(DustSourceManager *sm) {
    size_t i;
    for (i = 0; i < sm->count; i++) {
        source_file_free(&sm->files[i]);
    }
    free(sm->files);
    sm->files = NULL;
    sm->count = 0;
    sm->cap = 0;
}

const DustSourceFile *dust_source_get(const DustSourceManager *sm, uint32_t id) {
    if (id == DUST_SOURCE_INVALID_ID || (size_t)id > sm->count) {
        return NULL;
    }
    return &sm->files[(size_t)id - 1];
}

const char *dust_source_result_message(DustSourceResult result) {
    switch (result) {
        case DUST_SOURCE_OK: return "ok";
        case DUST_SOURCE_ERR_IO: return "cannot read source file";
        case DUST_SOURCE_ERR_TOO_LARGE: return "source file exceeds size limit";
        case DUST_SOURCE_ERR_UTF8: return "source is not valid UTF-8";
        case DUST_SOURCE_ERR_NUL: return "source contains a NUL byte";
        case DUST_SOURCE_ERR_OOM: return "out of memory while loading source";
        default: return "unknown source error";
    }
}

static bool decode_utf8(const unsigned char *s, size_t len, size_t i,
                        size_t *width, uint32_t *cp) {
    unsigned char b0;
    if (i >= len) {
        return false;
    }
    b0 = s[i];
    if (b0 < 0x80U) {
        *width = 1;
        *cp = b0;
        return true;
    }
    if (b0 >= 0xC2U && b0 <= 0xDFU) {
        if (i + 1 >= len || (s[i + 1] & 0xC0U) != 0x80U) {
            return false;
        }
        *width = 2;
        *cp = ((uint32_t)(b0 & 0x1FU) << 6) | (uint32_t)(s[i + 1] & 0x3FU);
        return true;
    }
    if (b0 >= 0xE0U && b0 <= 0xEFU) {
        unsigned char b1;
        if (i + 2 >= len) {
            return false;
        }
        b1 = s[i + 1];
        if ((b1 & 0xC0U) != 0x80U || (s[i + 2] & 0xC0U) != 0x80U) {
            return false;
        }
        if (b0 == 0xE0U && b1 < 0xA0U) {
            return false;
        }
        if (b0 == 0xEDU && b1 >= 0xA0U) {
            return false;
        }
        *width = 3;
        *cp = ((uint32_t)(b0 & 0x0FU) << 12) |
              ((uint32_t)(b1 & 0x3FU) << 6) |
              (uint32_t)(s[i + 2] & 0x3FU);
        return true;
    }
    if (b0 >= 0xF0U && b0 <= 0xF4U) {
        unsigned char b1;
        if (i + 3 >= len) {
            return false;
        }
        b1 = s[i + 1];
        if ((b1 & 0xC0U) != 0x80U || (s[i + 2] & 0xC0U) != 0x80U ||
            (s[i + 3] & 0xC0U) != 0x80U) {
            return false;
        }
        if (b0 == 0xF0U && b1 < 0x90U) {
            return false;
        }
        if (b0 == 0xF4U && b1 > 0x8FU) {
            return false;
        }
        *width = 4;
        *cp = ((uint32_t)(b0 & 0x07U) << 18) |
              ((uint32_t)(b1 & 0x3FU) << 12) |
              ((uint32_t)(s[i + 2] & 0x3FU) << 6) |
              (uint32_t)(s[i + 3] & 0x3FU);
        return true;
    }
    return false;
}

bool dust_utf8_validate(const char *bytes, size_t len, size_t *bad_offset) {
    const unsigned char *s = (const unsigned char *)bytes;
    size_t i = 0;
    if (bad_offset != NULL) {
        *bad_offset = 0;
    }
    while (i < len) {
        size_t width = 0;
        uint32_t cp = 0;
        if (!decode_utf8(s, len, i, &width, &cp)) {
            if (bad_offset != NULL) {
                *bad_offset = i;
            }
            return false;
        }
        if (cp == 0) {
            if (bad_offset != NULL) {
                *bad_offset = i;
            }
            return false;
        }
        i += width;
    }
    return true;
}

static bool build_line_map(DustSourceFile *file) {
    size_t capacity = 16;
    size_t count = 0;
    size_t i;
    size_t *starts = dust_alloc_array(capacity, sizeof(*starts));
    if (starts == NULL) {
        return false;
    }
    starts[count++] = 0;
    for (i = 0; i < file->len; i++) {
        unsigned char c = (unsigned char)file->bytes[i];
        bool terminator = false;
        if (c == '\r') {
            terminator = true;
            if (i + 1 < file->len && file->bytes[i + 1] == '\n') {
                i++;
            }
        } else if (c == '\n') {
            terminator = true;
        }
        if (terminator) {
            if (count == capacity) {
                size_t next_cap;
                size_t *next;
                if (capacity > SIZE_MAX / 2) {
                    free(starts);
                    return false;
                }
                next_cap = capacity * 2;
                next = dust_realloc_array(starts, next_cap, sizeof(*starts));
                if (next == NULL) {
                    free(starts);
                    return false;
                }
                starts = next;
                capacity = next_cap;
            }
            starts[count++] = i + 1;
        }
    }
    file->line_starts = starts;
    file->line_count = count;
    return true;
}

DustSourceResult dust_source_add_bytes(DustSourceManager *sm, const char *path,
                                       const char *bytes, size_t len,
                                       DustSpan *out_span,
                                       DustSourceError *out_error) {
    DustSourceFile *next_files;
    DustSourceFile *file;
    DustSourceError local_error = { DUST_SOURCE_OK, 0 };
    size_t bad_offset = 0;
    size_t new_cap;
    uint32_t id;

    if (out_error != NULL) {
        *out_error = local_error;
    }
    if (len > (size_t)DUST_MAX_SOURCE_BYTES) {
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_TOO_LARGE;
        }
        return DUST_SOURCE_ERR_TOO_LARGE;
    }
    if (memchr(bytes, '\0', len) != NULL) {
        size_t nul_offset = (size_t)((const char *)memchr(bytes, '\0', len) - bytes);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_NUL;
            out_error->offset = nul_offset;
        }
        return DUST_SOURCE_ERR_NUL;
    }
    if (!dust_utf8_validate(bytes, len, &bad_offset)) {
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_UTF8;
            out_error->offset = bad_offset;
        }
        return DUST_SOURCE_ERR_UTF8;
    }
    if (sm->count == sm->cap) {
        new_cap = sm->cap == 0 ? 4 : sm->cap * 2;
        if (new_cap < sm->cap) {
            if (out_error != NULL) {
                out_error->result = DUST_SOURCE_ERR_OOM;
            }
            return DUST_SOURCE_ERR_OOM;
        }
        next_files = dust_realloc_array(sm->files, new_cap, sizeof(*sm->files));
        if (next_files == NULL) {
            if (out_error != NULL) {
                out_error->result = DUST_SOURCE_ERR_OOM;
            }
            return DUST_SOURCE_ERR_OOM;
        }
        sm->files = next_files;
        sm->cap = new_cap;
    }
    file = &sm->files[sm->count];
    memset(file, 0, sizeof(*file));
    file->path = dust_strndup(path != NULL ? path : "<memory>",
                              strlen(path != NULL ? path : "<memory>"));
    file->bytes = dust_strndup(bytes, len);
    if (file->path == NULL || file->bytes == NULL) {
        source_file_free(file);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_OOM;
        }
        return DUST_SOURCE_ERR_OOM;
    }
    file->len = len;
    if (!build_line_map(file)) {
        source_file_free(file);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_OOM;
        }
        return DUST_SOURCE_ERR_OOM;
    }
    id = (uint32_t)(sm->count + 1);
    file->id = id;
    sm->count++;
    if (out_span != NULL) {
        out_span->file_id = id;
        out_span->start = 0;
        out_span->end = len;
    }
    return DUST_SOURCE_OK;
}

DustSourceResult dust_source_load_file(DustSourceManager *sm, const char *path,
                                       DustSpan *out_span,
                                       DustSourceError *out_error) {
    FILE *f;
    long end;
    char *bytes;
    size_t len;
    DustSourceResult result;
    if (out_error != NULL) {
        out_error->result = DUST_SOURCE_OK;
        out_error->offset = 0;
    }
    f = fopen(path, "rb");
    if (f == NULL) {
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_IO;
        }
        return DUST_SOURCE_ERR_IO;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_IO;
        }
        return DUST_SOURCE_ERR_IO;
    }
    end = ftell(f);
    if (end < 0) {
        fclose(f);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_IO;
        }
        return DUST_SOURCE_ERR_IO;
    }
    if ((unsigned long)end > (unsigned long)DUST_MAX_SOURCE_BYTES) {
        fclose(f);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_TOO_LARGE;
        }
        return DUST_SOURCE_ERR_TOO_LARGE;
    }
    len = (size_t)end;
    bytes = dust_alloc_array(len == 0 ? 1 : len, 1);
    if (bytes == NULL) {
        fclose(f);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_OOM;
        }
        return DUST_SOURCE_ERR_OOM;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        free(bytes);
        fclose(f);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_IO;
        }
        return DUST_SOURCE_ERR_IO;
    }
    if (len != 0 && fread(bytes, 1, len, f) != len) {
        free(bytes);
        fclose(f);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_IO;
        }
        return DUST_SOURCE_ERR_IO;
    }
    if (fclose(f) != 0) {
        free(bytes);
        if (out_error != NULL) {
            out_error->result = DUST_SOURCE_ERR_IO;
        }
        return DUST_SOURCE_ERR_IO;
    }
    result = dust_source_add_bytes(sm, path, bytes, len, out_span, out_error);
    free(bytes);
    return result;
}

bool dust_span_is_valid(const DustSourceManager *sm, DustSpan span) {
    const DustSourceFile *file = dust_source_get(sm, span.file_id);
    return file != NULL && span.start <= span.end && span.end <= file->len;
}

bool dust_source_line_col(const DustSourceFile *file, size_t offset,
                          size_t *line, size_t *column) {
    size_t lo = 0;
    size_t hi;
    if (file == NULL || offset > file->len || file->line_count == 0) {
        return false;
    }
    hi = file->line_count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (file->line_starts[mid] <= offset) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    if (line != NULL) {
        *line = lo + 1;
    }
    if (column != NULL) {
        *column = offset - file->line_starts[lo] + 1;
    }
    return true;
}

bool dust_source_line_text(const DustSourceFile *file, size_t line0,
                           const char **text, size_t *len) {
    size_t start;
    size_t end;
    if (file == NULL || line0 >= file->line_count) {
        return false;
    }
    start = file->line_starts[line0];
    end = line0 + 1 < file->line_count ? file->line_starts[line0 + 1] : file->len;
    if (end > file->len) {
        end = file->len;
    }
    while (end > start &&
           (file->bytes[end - 1] == '\n' || file->bytes[end - 1] == '\r')) {
        end--;
    }
    if (text != NULL) {
        *text = file->bytes + start;
    }
    if (len != NULL) {
        *len = end - start;
    }
    return true;
}
