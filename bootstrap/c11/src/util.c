#include <dust/util.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool dust_size_add(size_t a, size_t b, size_t *out) {
    if (a > SIZE_MAX - b) {
        return false;
    }
    *out = a + b;
    return true;
}

bool dust_size_mul(size_t a, size_t b, size_t *out) {
    if (a != 0 && b > SIZE_MAX / a) {
        return false;
    }
    *out = a * b;
    return true;
}

void *dust_alloc_array(size_t count, size_t size) {
    size_t total;
    if (count == 0 || size == 0) {
        return malloc(1);
    }
    if (!dust_size_mul(count, size, &total)) {
        return NULL;
    }
    return malloc(total);
}

void *dust_realloc_array(void *ptr, size_t count, size_t size) {
    size_t total;
    if (count == 0 || size == 0) {
        return realloc(ptr, 1);
    }
    if (!dust_size_mul(count, size, &total)) {
        return NULL;
    }
    return realloc(ptr, total);
}

char *dust_strndup(const char *data, size_t len) {
    size_t total;
    char *copy;
    if (!dust_size_add(len, 1, &total)) {
        return NULL;
    }
    copy = malloc(total);
    if (copy == NULL) {
        return NULL;
    }
    if (len != 0) {
        memcpy(copy, data, len);
    }
    copy[len] = '\0';
    return copy;
}

bool dust_ptr_append(void ***items, size_t *count, size_t *cap, void *item) {
    size_t new_cap;
    void **next;
    if (*count == *cap) {
        new_cap = *cap == 0 ? 8 : *cap * 2;
        if (new_cap < *cap) {
            return false;
        }
        next = dust_realloc_array(*items, new_cap, sizeof(**items));
        if (next == NULL) {
            return false;
        }
        *items = next;
        *cap = new_cap;
    }
    (*items)[(*count)++] = item;
    return true;
}

void dust_sb_init(DustStrBuf *sb) {
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

void dust_sb_free(DustStrBuf *sb) {
    free(sb->data);
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

bool dust_sb_reserve(DustStrBuf *sb, size_t extra) {
    size_t needed;
    size_t cap;
    char *next;
    if (!dust_size_add(sb->len, extra, &needed) ||
        !dust_size_add(needed, 1, &needed)) {
        return false;
    }
    if (needed <= sb->cap) {
        return true;
    }
    cap = sb->cap == 0 ? 64 : sb->cap;
    while (cap < needed) {
        if (cap > SIZE_MAX / 2) {
            cap = needed;
            break;
        }
        cap *= 2;
    }
    next = realloc(sb->data, cap);
    if (next == NULL) {
        return false;
    }
    sb->data = next;
    sb->cap = cap;
    return true;
}

bool dust_sb_append_mem(DustStrBuf *sb, const char *data, size_t len) {
    if (!dust_sb_reserve(sb, len)) {
        return false;
    }
    if (len != 0) {
        memcpy(sb->data + sb->len, data, len);
    }
    sb->len += len;
    sb->data[sb->len] = '\0';
    return true;
}

bool dust_sb_append_cstr(DustStrBuf *sb, const char *text) {
    return dust_sb_append_mem(sb, text, strlen(text));
}

bool dust_sb_append_char(DustStrBuf *sb, char c) {
    return dust_sb_append_mem(sb, &c, 1);
}

bool dust_sb_vappendf(DustStrBuf *sb, const char *fmt, va_list args) {
    va_list copy;
    int needed;
    size_t amount;
    size_t capacity;

    va_copy(copy, args);
    needed = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (needed < 0) {
        return false;
    }
    amount = (size_t)needed;
    if (!dust_sb_reserve(sb, amount)) {
        return false;
    }
    capacity = sb->cap - sb->len;
    {
        int written = vsnprintf(sb->data + sb->len, capacity, fmt, args);
        if (written < 0 || (size_t)written != amount) {
            return false;
        }
    }
    sb->len += amount;
    return true;
}

bool dust_sb_appendf(DustStrBuf *sb, const char *fmt, ...) {
    va_list args;
    bool ok;
    va_start(args, fmt);
    ok = dust_sb_vappendf(sb, fmt, args);
    va_end(args);
    return ok;
}

char *dust_sb_detach(DustStrBuf *sb) {
    char *data = sb->data;
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
    return data;
}
