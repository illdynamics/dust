#ifndef DUST_UTIL_H
#define DUST_UTIL_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Checked size arithmetic. Returns false on overflow. */
bool dust_size_add(size_t a, size_t b, size_t *out);
bool dust_size_mul(size_t a, size_t b, size_t *out);

/* Allocation with checked multiplication. Zero-sized requests still return a
 * unique non-NULL pointer when possible so NULL consistently means failure. */
void *dust_alloc_array(size_t count, size_t size);
void *dust_realloc_array(void *ptr, size_t count, size_t size);
char *dust_strndup(const char *data, size_t len);

/* Appends an owned pointer to a growable pointer array. */
bool dust_ptr_append(void ***items, size_t *count, size_t *cap, void *item);

/* Growable byte/string buffer. Always NUL-terminates when data is non-NULL. */
typedef struct DustStrBuf {
    char *data;
    size_t len;
    size_t cap;
} DustStrBuf;

void dust_sb_init(DustStrBuf *sb);
void dust_sb_free(DustStrBuf *sb);
bool dust_sb_reserve(DustStrBuf *sb, size_t extra);
bool dust_sb_append_mem(DustStrBuf *sb, const char *data, size_t len);
bool dust_sb_append_cstr(DustStrBuf *sb, const char *text);
bool dust_sb_append_char(DustStrBuf *sb, char c);
bool dust_sb_appendf(DustStrBuf *sb, const char *fmt, ...);
bool dust_sb_vappendf(DustStrBuf *sb, const char *fmt, va_list args);
char *dust_sb_detach(DustStrBuf *sb);

#endif
