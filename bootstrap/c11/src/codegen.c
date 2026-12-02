#include <dust/codegen.h>

#include <inttypes.h>
#include <stdio.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

static const char *type_tag(DustSemType type);
static bool emit_function_name(DustStrBuf *out, const char *name);

/* Emits a C identifier for an internal Dust name. Internal keys use `$` to
 * separate module and item (`math$add`); C identifiers may not contain it, so
 * it is lowered to `__`. Source identifiers never contain `$`, so this mapping
 * cannot collide with a source-level item inside the same module. */
static bool append_mangled(DustStrBuf *out, const char *name) {
    size_t i;
    for (i = 0; name[i] != '\0'; i++) {
        if (name[i] == '$') {
            if (!dust_sb_append_cstr(out, "__")) {
                return false;
            }
        } else if (!dust_sb_append_char(out, name[i])) {
            return false;
        }
    }
    return true;
}

static const char *c_type_name(DustSemType type) {
    static char names[8][64];
    static unsigned next_name;
    if (type.kind == DUST_STYPE_ARRAY) {
        char *buf = names[next_name++ % 8];
        (void)snprintf(buf, sizeof(names[0]), "dust_array_%s_%u",
                       type_tag(dust_sem_type_make(type.elem_kind)),
                       type.array_len);
        return buf;
    }
    if (type.kind == DUST_STYPE_SLICE) {
        char *buf = names[next_name++ % 8];
        (void)snprintf(buf, sizeof(names[0]), "dust_slice_%s",
                       type_tag(dust_sem_type_make(type.elem_kind)));
        return buf;
    }
    if (type.kind == DUST_STYPE_STRUCT) {
        char *buf = names[next_name++ % 8];
        (void)snprintf(buf, sizeof(names[0]), "dust_struct_%u",
                       type.struct_id);
        return buf;
    }
    if (type.kind == DUST_STYPE_ENUM) {
        char *buf = names[next_name++ % 8];
        (void)snprintf(buf, sizeof(names[0]), "dust_enum_%u", type.enum_id);
        return buf;
    }
    switch (type.kind) {
        case DUST_STYPE_UNIT: return "void";
        case DUST_STYPE_BOOL: return "bool";
        case DUST_STYPE_I8: return "int8_t";
        case DUST_STYPE_I16: return "int16_t";
        case DUST_STYPE_I32: return "int32_t";
        case DUST_STYPE_I64: return "int64_t";
        case DUST_STYPE_U8: return "uint8_t";
        case DUST_STYPE_U16: return "uint16_t";
        case DUST_STYPE_U32: return "uint32_t";
        case DUST_STYPE_U64: return "uint64_t";
        case DUST_STYPE_ISIZE: return "intptr_t";
        case DUST_STYPE_USIZE: return "uintptr_t";
        case DUST_STYPE_STR: return "dust_str";
        case DUST_STYPE_BUF: return "dust_buf";
        case DUST_STYPE_HANDLE: return "dust_handle";
        case DUST_STYPE_CAP_FS: return "dust_cap_fs";
        case DUST_STYPE_CAP_ARGS: return "dust_cap_args";
        default: return "void";
    }
}

static const char *type_tag(DustSemType type) {
    switch (type.kind) {
        case DUST_STYPE_I8: return "i8";
        case DUST_STYPE_I16: return "i16";
        case DUST_STYPE_I32: return "i32";
        case DUST_STYPE_I64: return "i64";
        case DUST_STYPE_U8: return "u8";
        case DUST_STYPE_U16: return "u16";
        case DUST_STYPE_U32: return "u32";
        case DUST_STYPE_U64: return "u64";
        case DUST_STYPE_ISIZE: return "isize";
        case DUST_STYPE_USIZE: return "usize";
        case DUST_STYPE_BOOL: return "bool";
        case DUST_STYPE_STR: return "str";
        case DUST_STYPE_HANDLE: return "handle";
        case DUST_STYPE_CAP_FS: return "cap_fs";
        case DUST_STYPE_CAP_ARGS: return "cap_args";
        default: return "unknown";
    }
}

static const char *signed_min_macro(DustSemType type) {
    switch (type.kind) {
        case DUST_STYPE_I8: return "INT8_MIN";
        case DUST_STYPE_I16: return "INT16_MIN";
        case DUST_STYPE_I32: return "INT32_MIN";
        case DUST_STYPE_I64: return "INT64_MIN";
        case DUST_STYPE_ISIZE: return "INTPTR_MIN";
        default: return "0";
    }
}

static const char *signed_max_macro(DustSemType type) {
    switch (type.kind) {
        case DUST_STYPE_I8: return "INT8_MAX";
        case DUST_STYPE_I16: return "INT16_MAX";
        case DUST_STYPE_I32: return "INT32_MAX";
        case DUST_STYPE_I64: return "INT64_MAX";
        case DUST_STYPE_ISIZE: return "INTPTR_MAX";
        default: return "0";
    }
}

static const char *unsigned_max_macro(DustSemType type) {
    switch (type.kind) {
        case DUST_STYPE_U8: return "UINT8_MAX";
        case DUST_STYPE_U16: return "UINT16_MAX";
        case DUST_STYPE_U32: return "UINT32_MAX";
        case DUST_STYPE_U64: return "UINT64_MAX";
        case DUST_STYPE_USIZE: return "UINTPTR_MAX";
        default: return "0";
    }
}

static uint64_t type_mask(DustSemType type) {
    unsigned bits = dust_sem_type_bits(type);
    if (bits == 0 || bits >= 64) return UINT64_MAX;
    return (UINT64_C(1) << bits) - UINT64_C(1);
}

static int64_t signed_bits_value(uint64_t bits, DustSemType type) {
    unsigned width = dust_sem_type_bits(type);
    if (width != 0 && width < 64) {
        uint64_t mask = type_mask(type);
        uint64_t sign = UINT64_C(1) << (width - 1);
        bits &= mask;
        if ((bits & sign) != 0) {
            bits |= ~mask;
        }
    }
    return (int64_t)bits;
}

static bool emit_cast_helpers(DustStrBuf *out) {
    return dust_sb_append_cstr(out,
        "static inline int64_t dust_cast_ss(int64_t v, int64_t min, int64_t max) {\n"
        "    if (v < min || v > max) dust_rt_trap(\"integer overflow\");\n"
        "    return v;\n"
        "}\n"
        "static inline uint64_t dust_cast_su(int64_t v, uint64_t max) {\n"
        "    if (v < 0 || (uint64_t)v > max) dust_rt_trap(\"integer overflow\");\n"
        "    return (uint64_t)v;\n"
        "}\n"
        "static inline uint64_t dust_cast_uu(uint64_t v, uint64_t max) {\n"
        "    if (v > max) dust_rt_trap(\"integer overflow\");\n"
        "    return v;\n"
        "}\n"
        "static inline int64_t dust_cast_us(uint64_t v, int64_t max) {\n"
        "    if (v > (uint64_t)max) dust_rt_trap(\"integer overflow\");\n"
        "    return (int64_t)v;\n"
        "}\n"
        "\n");
}

/* Deterministic, allocation-free growth policy shared by every profile that
 * exposes an allocator. Starts at 8 elements and doubles, clamping to the
 * requested need on size_t overflow rather than wrapping. */
static bool emit_alloc_growth_helper(DustStrBuf *out) {
    return dust_sb_append_cstr(out,
        "/* Deterministic growth: start at 8, double, clamp on overflow. */\n"
        "static inline size_t dust_rt_grow_cap(size_t cap, size_t need) {\n"
        "    size_t next = cap < (size_t)8 ? (size_t)8 : cap;\n"
        "    while (next < need) {\n"
        "        if (next > ((size_t)-1) / 2) { next = need; break; }\n"
        "        next *= 2;\n"
        "    }\n"
        "    return next;\n"
        "}\n"
        "\n");
}

static bool emit_prelude(DustStrBuf *out, DustCodegenProfile profile) {
    if (profile == DUST_CODEGEN_PROFILE_CORE ||
        profile == DUST_CODEGEN_PROFILE_ALLOC) {
        if (!dust_sb_appendf(out,
            "/* Generated by dustc-bootstrap. Deterministic C11 lowering. */\n"
            "/* Profile: %s (freestanding-friendly; no libc heap/OS symbols). */\n"
            "#include <stdbool.h>\n"
            "#include <stddef.h>\n"
            "#include <stdint.h>\n"
            "\n"
            "typedef struct dust_str { const unsigned char *ptr; size_t len; } dust_str;\n"
            "typedef struct dust_buf { unsigned char *ptr; size_t len; size_t cap; } dust_buf;\n"
            "typedef struct dust_handle { uint64_t token; } dust_handle;\n"
            "\n"
            "/* Freestanding runtime hooks: supplied by the embedding environment. */\n"
            "extern _Noreturn void dust_rt_trap(const char *message);\n"
            "extern void dust_rt_print_i32(int32_t value);\n"
            "extern void dust_rt_print_u32(uint32_t value);\n"
            "extern void dust_rt_print_bool(bool value);\n"
            "extern void dust_rt_print_str(dust_str value);\n"
            "\n",
            profile == DUST_CODEGEN_PROFILE_ALLOC ? "alloc" : "core")) {
            return false;
        }
        if (profile == DUST_CODEGEN_PROFILE_ALLOC) {
            if (!dust_sb_append_cstr(out,
                "/* Profile: alloc (core runtime + explicit allocator hooks). */\n"
                "/* Explicit optional allocator interface (ALLOC profile).\n"
                " * No hidden allocator: the embedding environment must supply\n"
                " * these hooks. dust_rt_alloc returns NULL on exhaustion. */\n"
                "extern void *dust_rt_alloc(size_t size);\n"
                "extern void *dust_rt_realloc(void *ptr, size_t size);\n"
                "extern void dust_rt_free(void *ptr);\n"
                "\n")) {
                return false;
            }
        }
        if (!emit_cast_helpers(out)) {
            return false;
        }
        if (profile == DUST_CODEGEN_PROFILE_ALLOC) {
            return emit_alloc_growth_helper(out);
        }
        return true;
    }
    if (profile == DUST_CODEGEN_PROFILE_STD) {
        if (!dust_sb_append_cstr(out,
                "/* Generated by dustc-bootstrap. Deterministic C11 lowering. */\n"
                "/* Profile: std (libc standard library). */\n")) {
            return false;
        }
    } else if (!dust_sb_append_cstr(out,
        "/* Generated by dustc-bootstrap. Deterministic C11 lowering. */\n")) {
        return false;
    }
    if (!dust_sb_append_cstr(out,
        "#include <stdbool.h>\n"
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "#include <stdio.h>\n"
        "#include <stdlib.h>\n"
        "#include <string.h>\n"
        "#include <inttypes.h>\n"
        "\n"
        "typedef struct dust_str { const unsigned char *ptr; size_t len; } dust_str;\n"
            "typedef struct dust_buf { unsigned char *ptr; size_t len; size_t cap; } dust_buf;\n"
        "typedef struct dust_handle { uint64_t token; } dust_handle;\n"
        "typedef struct dust_cap_fs { uint8_t _private; } dust_cap_fs;\n"
        "typedef struct dust_cap_args { uint8_t _private; } dust_cap_args;\n"
        "\n"
        "static inline _Noreturn void dust_rt_trap(const char *message) {\n"
        "    fflush(stdout);\n"
        "    fprintf(stderr, \"dust trap: %s\\n\", message);\n"
        "    exit(101);\n"
        "}\n"
        "\n"
        "/* Explicit host allocator selection: standard allocator wrappers. */\n"
        "static inline void *dust_rt_alloc(size_t size) { return malloc(size); }\n"
        "static inline void *dust_rt_realloc(void *ptr, size_t size) {\n"
        "    return realloc(ptr, size);\n"
        "}\n"
        "static inline void dust_rt_free(void *ptr) { free(ptr); }\n"
        "\n")) {
        return false;
    }
    if (!emit_cast_helpers(out)) {
        return false;
    }
    if (!dust_sb_append_cstr(out,
        "static inline void dust_rt_print_i32(int32_t value) { printf(\"%\" PRId32, value); }\n"
        "static inline void dust_rt_print_u32(uint32_t value) { printf(\"%\" PRIu32, value); }\n"
        "static inline void dust_rt_print_bool(bool value) { fputs(value ? \"true\" : \"false\", stdout); }\n"
        "static inline void dust_rt_print_str(dust_str value) { (void)fwrite(value.ptr, 1, value.len, stdout); }\n"
        "\n"
        "/* Capability-scoped host I/O. Capability tokens are explicit, closed\n"
        " * authority values: no file or argv builtin omits one. */\n"
        "static int dust_rt_argc;\n"
        "static char **dust_rt_argv;\n"
        "static inline dust_cap_fs dust_rt_cap_fs(void) { return (dust_cap_fs){0}; }\n"
        "static inline dust_cap_args dust_rt_cap_args(void) { return (dust_cap_args){0}; }\n"
        "static inline char *dust_rt_path_copy(dust_str path) {\n"
        "    char *p;\n"
        "    if (path.len == (size_t)-1) return NULL;\n"
        "    p = (char *)malloc(path.len + 1);\n"
        "    if (p == NULL) return NULL;\n"
        "    if (path.len != 0 && path.ptr != NULL) memcpy(p, path.ptr, path.len);\n"
        "    p[path.len] = '\\0';\n"
        "    return p;\n"
        "}\n"
        "static inline int32_t dust_rt_fs_write(dust_cap_fs cap, dust_str path,\n"
        "                                       dust_str data) {\n"
        "    char *p; FILE *f; size_t w;\n"
        "    (void)cap;\n"
        "    p = dust_rt_path_copy(path);\n"
        "    if (p == NULL) return -2;\n"
        "    f = fopen(p, \"wb\");\n"
        "    free(p);\n"
        "    if (f == NULL) return -1;\n"
        "    w = fwrite(data.ptr, 1, data.len, f);\n"
        "    if (fclose(f) != 0) return -4;\n"
        "    return w == data.len ? 0 : -3;\n"
        "}\n"
        "static inline int32_t dust_rt_fs_read_print(dust_cap_fs cap,\n"
        "                                            dust_str path) {\n"
        "    char *p; FILE *f; unsigned char buf[4096]; size_t n;\n"
        "    (void)cap;\n"
        "    p = dust_rt_path_copy(path);\n"
        "    if (p == NULL) return -2;\n"
        "    f = fopen(p, \"rb\");\n"
        "    free(p);\n"
        "    if (f == NULL) return -1;\n"
        "    while ((n = fread(buf, 1, sizeof(buf), f)) != 0) {\n"
        "        if (fwrite(buf, 1, n, stdout) != n) { (void)fclose(f); return -3; }\n"
        "    }\n"
        "    if (ferror(f)) { (void)fclose(f); return -3; }\n"
        "    return fclose(f) == 0 ? 0 : -4;\n"
        "}\n"
        "#define DUST_RT_FS_READ_MAX ((size_t)1048576)\n"
        "/* Reads a whole file into an owned Buf under FsCap. On any\n"
        " * failure (open/alloc/read/close/too large) returns a Buf\n"
        " * whose len is (size_t)-1; test with buf_is_err. */\n"
        "static inline dust_buf dust_rt_fs_read(dust_cap_fs cap,\n"
        "                                     dust_str path) {\n"
        "    char *p; FILE *f; dust_buf b; size_t n;\n"
        "    (void)cap;\n"
        "    b.ptr = NULL; b.len = 0; b.cap = 0;\n"
        "    p = dust_rt_path_copy(path);\n"
        "    if (p == NULL) { b.len = (size_t)-1; return b; }\n"
        "    f = fopen(p, \"rb\");\n"
        "    free(p);\n"
        "    if (f == NULL) { b.len = (size_t)-1; return b; }\n"
        "    for (;;) {\n"
        "        if (b.len == b.cap) {\n"
        "            size_t ncap; unsigned char *np;\n"
        "            if (b.cap >= DUST_RT_FS_READ_MAX) {\n"
        "                unsigned char probe;\n"
        "                if (fread(&probe, 1, 1, f) != 0 || ferror(f)) {\n"
        "                    (void)fclose(f); dust_rt_free(b.ptr);\n"
        "                    b.ptr = NULL; b.cap = 0; b.len = (size_t)-1; return b;\n"
        "                }\n"
        "                break;\n"
        "            }\n"
        "            ncap = b.cap == 0 ? 4096 : b.cap * 2;\n"
        "            if (ncap > DUST_RT_FS_READ_MAX) ncap = DUST_RT_FS_READ_MAX;\n"
        "            np = (unsigned char *)dust_rt_realloc(b.ptr, ncap);\n"
        "            if (np == NULL) {\n"
        "                (void)fclose(f); dust_rt_free(b.ptr);\n"
        "                b.ptr = NULL; b.cap = 0; b.len = (size_t)-1; return b;\n"
        "            }\n"
        "            b.ptr = np; b.cap = ncap;\n"
        "        }\n"
        "        n = fread(b.ptr + b.len, 1, b.cap - b.len, f);\n"
        "        if (n == 0) {\n"
        "            if (ferror(f)) {\n"
        "                (void)fclose(f); dust_rt_free(b.ptr);\n"
        "                b.ptr = NULL; b.cap = 0; b.len = (size_t)-1; return b;\n"
        "            }\n"
        "            break;\n"
        "        }\n"
        "        b.len += n;\n"
        "    }\n"
        "    if (fclose(f) != 0) {\n"
        "        dust_rt_free(b.ptr);\n"
        "        b.ptr = NULL; b.cap = 0; b.len = (size_t)-1; return b;\n"
        "    }\n"
        "    return b;\n"
        "}\n")) {
        return false;
    }
    if (!dust_sb_append_cstr(out,
        "static inline int32_t dust_rt_args_count(dust_cap_args cap) {\n"
        "    (void)cap; return (int32_t)dust_rt_argc;\n"
        "}\n"
        "static inline dust_str dust_rt_args_str(dust_cap_args cap, int32_t i) {\n"
        "    const char *s;\n"
        "    (void)cap;\n"
        "    if (i < 0 || i >= dust_rt_argc) return (dust_str){NULL, 0};\n"
        "    s = dust_rt_argv[i];\n"
        "    return (dust_str){(const unsigned char *)s, strlen(s)};\n"
        "}\n"
        "\n")) {
        return false;
    }
    return emit_alloc_growth_helper(out);
}

static bool emit_buf_helpers(DustStrBuf *out) {
    return dust_sb_append_cstr(out,
        "/* Buffer helpers (require explicit allocator hooks). */\n"
        "static inline dust_buf dust_buf_new(void) {\n"
        "    return (dust_buf){NULL, 0, 0};\n"
        "}\n"
        "static inline dust_buf dust_buf_push(dust_buf b, uint8_t byte) {\n"
        "    if (b.len == (size_t)-1) dust_rt_trap(\"buffer too large\");\n"
        "    if (b.len == b.cap) {\n"
        "        size_t ncap = dust_rt_grow_cap(b.cap, b.len + 1);\n"
        "        unsigned char *np = (unsigned char *)dust_rt_realloc(b.ptr, ncap);\n"
        "        if (np == NULL) { dust_rt_free(b.ptr); dust_rt_trap(\"out of memory\"); }\n"
        "        b.ptr = np; b.cap = ncap;\n"
        "    }\n"
        "    b.ptr[b.len++] = byte;\n"
        "    return b;\n"
        "}\n"
        "static inline size_t dust_buf_len(dust_buf b) { return b.len; }\n"
        "static inline bool dust_buf_is_err(dust_buf b) { return b.len == (size_t)-1; }\n"
        "static inline uint8_t dust_buf_get(dust_buf b, size_t i) {\n"
        "    if (i >= b.len) dust_rt_trap(\"buffer index out of bounds\");\n"
        "    return b.ptr[i];\n"
        "}\n"
        "static inline dust_buf dust_buf_set(dust_buf b, size_t i, uint8_t byte) {\n"
        "    if (b.len == (size_t)-1 || i == (size_t)-1) dust_rt_trap(\"buffer index out of bounds\");\n"
        "    if (i >= b.cap) {\n"
        "        size_t ncap = dust_rt_grow_cap(b.cap, i + 1);\n"
        "        unsigned char *np = (unsigned char *)dust_rt_realloc(b.ptr, ncap);\n"
        "        if (np == NULL) { dust_rt_free(b.ptr); dust_rt_trap(\"out of memory\"); }\n"
        "        b.ptr = np; b.cap = ncap;\n"
        "    }\n"
        "    while (b.len < i) b.ptr[b.len++] = 0;\n"
        "    if (b.len == i) b.len++;\n"
        "    b.ptr[i] = byte;\n"
        "    return b;\n"
        "}\n"
        "static inline void dust_buf_free(dust_buf b) { dust_rt_free(b.ptr); }\n"
        "static inline dust_str dust_buf_as_str(dust_buf b) {\n"
        "    return (dust_str){b.ptr, b.len};\n"
        "}\n"
        "\n");
}

/* Linear Handle helpers. A Handle is an opaque, non-Copy token whose
 * exactly-once consumption is enforced by the checker; the C runtime
 * representation is a plain token with no hidden ownership. */
static bool emit_handle_helpers(DustStrBuf *out) {
    return dust_sb_append_cstr(out,
        "/* Linear handle helpers (freestanding-safe token). */\n"
        "static inline dust_handle dust_handle_new(void) {\n"
        "    return (dust_handle){7};\n"
        "}\n"
        "static inline int32_t dust_handle_use(dust_handle h) {\n"
        "    return (int32_t)h.token;\n"
        "}\n"
        "static inline void dust_handle_dispose(dust_handle h) { (void)h; }\n"
        "static inline void dust_handle_forget(dust_handle h) { (void)h; }\n"
        "\n");
}

static bool emit_signed_helpers(DustStrBuf *out, DustSemType type) {
    const char *tag = type_tag(type);
    const char *ctype = c_type_name(type);
    const char *min_macro = signed_min_macro(type);
    const char *max_macro = signed_max_macro(type);
    unsigned bits = dust_sem_type_bits(type);
    if (!dust_sb_appendf(out,
        "static inline %s dust_add_%s(%s a, %s b) {\n"
        "    if ((b > 0 && a > %s - b) || (b < 0 && a < %s - b)) dust_rt_trap(\"integer overflow\");\n"
        "    return (%s)(a + b);\n"
        "}\n"
        "static inline %s dust_sub_%s(%s a, %s b) {\n"
        "    if ((b < 0 && a > %s + b) || (b > 0 && a < %s + b)) dust_rt_trap(\"integer overflow\");\n"
        "    return (%s)(a - b);\n"
        "}\n"
        "static inline %s dust_mul_%s(%s a, %s b) {\n"
        "    if (a == 0 || b == 0) return 0;\n"
        "    if (a > 0) {\n"
        "        if (b > 0 ? a > %s / b : b < %s / a) dust_rt_trap(\"integer overflow\");\n"
        "    } else {\n"
        "        if (b > 0 ? a < %s / b : b < %s / a) dust_rt_trap(\"integer overflow\");\n"
        "    }\n"
        "    return (%s)(a * b);\n"
        "}\n"
        "static inline %s dust_div_%s(%s a, %s b) {\n"
        "    if (b == 0) dust_rt_trap(\"division by zero\");\n"
        "    if (a == %s && b == -1) dust_rt_trap(\"integer overflow\");\n"
        "    return (%s)(a / b);\n"
        "}\n"
        "static inline %s dust_rem_%s(%s a, %s b) {\n"
        "    if (b == 0) dust_rt_trap(\"division by zero\");\n"
        "    if (a == %s && b == -1) dust_rt_trap(\"integer overflow\");\n"
        "    return (%s)(a %% b);\n"
        "}\n"
        "static inline %s dust_neg_%s(%s a) {\n"
        "    if (a == %s) dust_rt_trap(\"integer overflow\");\n"
        "    return (%s)(-a);\n"
        "}\n"
        "static inline %s dust_shl_%s(%s a, %s b) {\n"
        "    if (b < 0 || (uint64_t)b >= UINT64_C(%u)) dust_rt_trap(\"shift count out of range\");\n"
        "    return (%s)((uint64_t)a << (unsigned)b);\n"
        "}\n"
        "static inline %s dust_shr_%s(%s a, %s b) {\n"
        "    if (b < 0 || (uint64_t)b >= UINT64_C(%u)) dust_rt_trap(\"shift count out of range\");\n"
        "    if (a >= 0) return (%s)((uint64_t)a >> (unsigned)b);\n"
        "    {\n"
        "        uint64_t width_mask = %s;\n"
        "        uint64_t shifted = ((uint64_t)a & width_mask) >> (unsigned)b;\n"
        "        uint64_t fill = width_mask & ~(width_mask >> (unsigned)b);\n"
        "        return (%s)(shifted | fill);\n"
        "    }\n"
        "}\n"
        "\n",
        ctype, tag, ctype, ctype, max_macro, min_macro, ctype,
        ctype, tag, ctype, ctype, max_macro, min_macro, ctype,
        ctype, tag, ctype, ctype, max_macro, min_macro, min_macro, max_macro, ctype,
        ctype, tag, ctype, ctype, min_macro, ctype,
        ctype, tag, ctype, ctype, min_macro, ctype,
        ctype, tag, ctype, min_macro, ctype,
        ctype, tag, ctype, ctype, bits, ctype,
        ctype, tag, ctype, ctype, bits, ctype,
        bits >= 64 ? "UINT64_MAX" : "((UINT64_C(1) << 63) * 2 - 1)",
        ctype)) {
        return false;
    }
    return true;
}

static bool emit_unsigned_helpers(DustStrBuf *out, DustSemType type) {
    const char *tag = type_tag(type);
    const char *ctype = c_type_name(type);
    const char *max_macro = unsigned_max_macro(type);
    unsigned bits = dust_sem_type_bits(type);
    return dust_sb_appendf(out,
        "static inline %s dust_add_%s(%s a, %s b) {\n"
        "    if (a > %s - b) dust_rt_trap(\"integer overflow\");\n"
        "    return (%s)(a + b);\n"
        "}\n"
        "static inline %s dust_sub_%s(%s a, %s b) {\n"
        "    if (a < b) dust_rt_trap(\"integer underflow\");\n"
        "    return (%s)(a - b);\n"
        "}\n"
        "static inline %s dust_mul_%s(%s a, %s b) {\n"
        "    if (a != 0 && b > %s / a) dust_rt_trap(\"integer overflow\");\n"
        "    return (%s)(a * b);\n"
        "}\n"
        "static inline %s dust_div_%s(%s a, %s b) {\n"
        "    if (b == 0) dust_rt_trap(\"division by zero\");\n"
        "    return (%s)(a / b);\n"
        "}\n"
        "static inline %s dust_rem_%s(%s a, %s b) {\n"
        "    if (b == 0) dust_rt_trap(\"division by zero\");\n"
        "    return (%s)(a %% b);\n"
        "}\n"
        "static inline %s dust_shl_%s(%s a, %s b) {\n"
        "    if ((uint64_t)b >= UINT64_C(%u)) dust_rt_trap(\"shift count out of range\");\n"
        "    return (%s)((uint64_t)a << (unsigned)b);\n"
        "}\n"
        "static inline %s dust_shr_%s(%s a, %s b) {\n"
        "    if ((uint64_t)b >= UINT64_C(%u)) dust_rt_trap(\"shift count out of range\");\n"
        "    return (%s)(a >> (unsigned)b);\n"
        "}\n"
        "\n",
        ctype, tag, ctype, ctype, max_macro, ctype,
        ctype, tag, ctype, ctype, ctype,
        ctype, tag, ctype, ctype, max_macro, ctype,
        ctype, tag, ctype, ctype, ctype,
        ctype, tag, ctype, ctype, ctype,
        ctype, tag, ctype, ctype, bits, ctype,
        ctype, tag, ctype, ctype, bits, ctype);
}

static bool emit_index_helpers(DustStrBuf *out) {
    static const DustSemTypeKind types[] = {
        DUST_STYPE_BOOL, DUST_STYPE_I8, DUST_STYPE_I16, DUST_STYPE_I32,
        DUST_STYPE_I64, DUST_STYPE_ISIZE, DUST_STYPE_U8, DUST_STYPE_U16,
        DUST_STYPE_U32, DUST_STYPE_U64, DUST_STYPE_USIZE
    };
    size_t i;
    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        DustSemType type = dust_sem_type_make(types[i]);
        if (!dust_sb_appendf(out,
            "static inline %s *dust_index_ptr_%s(%s *base, uint64_t index, size_t len) {\n"
            "    if (index >= (uint64_t)len) dust_rt_trap(\"index out of bounds\");\n"
            "    return &base[index];\n"
            "}\n",
            c_type_name(type), type_tag(type), c_type_name(type))) {
            return false;
        }
    }
    return dust_sb_append_char(out, '\n');
}

static bool emit_helpers(DustStrBuf *out) {
    static const DustSemTypeKind signed_types[] = {
        DUST_STYPE_I8, DUST_STYPE_I16, DUST_STYPE_I32, DUST_STYPE_I64,
        DUST_STYPE_ISIZE
    };
    static const DustSemTypeKind unsigned_types[] = {
        DUST_STYPE_U8, DUST_STYPE_U16, DUST_STYPE_U32, DUST_STYPE_U64,
        DUST_STYPE_USIZE
    };
    size_t i;
    for (i = 0; i < sizeof(signed_types) / sizeof(signed_types[0]); i++) {
        if (!emit_signed_helpers(out, dust_sem_type_make(signed_types[i]))) {
            return false;
        }
    }
    for (i = 0; i < sizeof(unsigned_types) / sizeof(unsigned_types[0]); i++) {
        if (!emit_unsigned_helpers(out, dust_sem_type_make(unsigned_types[i]))) {
            return false;
        }
    }
    return true;
}

static bool emit_expr(DustStrBuf *out, const DustHirProgram *program,
                      const DustHirExpr *expr);

static bool emit_int_literal(DustStrBuf *out, const DustHirExpr *expr) {
    DustSemType type = expr->type;
    uint64_t bits = expr->as.int_lit.bits & type_mask(type);
    if (!dust_sem_type_is_integer(type)) {
        return dust_sb_append_cstr(out, "0");
    }
    if (!dust_sem_type_is_signed(type)) {
        if (type.kind == DUST_STYPE_U64) {
            return dust_sb_appendf(out, "((uint64_t)UINT64_C(%" PRIu64 "))", bits);
        }
        return dust_sb_appendf(out, "((%s)%" PRIu64 "u)", c_type_name(type), bits);
    }
    {
        int64_t value = signed_bits_value(bits, type);
        unsigned width = dust_sem_type_bits(type);
        int64_t min = width >= 64 ? INT64_MIN
                                  : -((int64_t)UINT64_C(1) << (width - 1));
        if (value == min) {
            return dust_sb_appendf(out, "((%s)%s)", c_type_name(type),
                                   signed_min_macro(type));
        }
        return dust_sb_appendf(out, "((%s)%" PRId64 ")", c_type_name(type),
                               value);
    }
}

static bool emit_c_string(DustStrBuf *out, const char *bytes, size_t len) {
    size_t i;
    if (!dust_sb_append_char(out, '"')) return false;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)bytes[i];
        if (c == '"') {
            if (!dust_sb_append_cstr(out, "\\\"")) return false;
        } else if (c == '\\') {
            if (!dust_sb_append_cstr(out, "\\\\")) return false;
        } else if (c >= 0x20U && c < 0x7FU) {
            if (!dust_sb_append_char(out, (char)c)) return false;
        } else {
            if (!dust_sb_appendf(out, "\\%03o", (unsigned)c)) return false;
        }
    }
    return dust_sb_append_char(out, '"');
}

static const char *binary_helper(DustTokenKind op) {
    switch (op) {
        case DUST_TOK_PLUS: return "add";
        case DUST_TOK_MINUS: return "sub";
        case DUST_TOK_STAR: return "mul";
        case DUST_TOK_SLASH: return "div";
        case DUST_TOK_PERCENT: return "rem";
        case DUST_TOK_SHL: return "shl";
        case DUST_TOK_SHR: return "shr";
        default: return NULL;
    }
}

static const char *binary_c_operator(DustTokenKind op) {
    switch (op) {
        case DUST_TOK_AMP: return "&";
        case DUST_TOK_PIPE: return "|";
        case DUST_TOK_CARET: return "^";
        case DUST_TOK_EQEQ: return "==";
        case DUST_TOK_NE: return "!=";
        case DUST_TOK_LT: return "<";
        case DUST_TOK_LE: return "<=";
        case DUST_TOK_GT: return ">";
        case DUST_TOK_GE: return ">=";
        case DUST_TOK_ANDAND: return "&&";
        case DUST_TOK_OROR: return "||";
        default: return NULL;
    }
}

static bool emit_call(DustStrBuf *out, const DustHirProgram *program,
                      const DustHirExpr *expr, const char *callee) {
    size_t i;
    if (!dust_sb_appendf(out, "%s(", callee)) return false;
    for (i = 0; i < expr->as.call.arg_count; i++) {
        if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
        if (!emit_expr(out, program, expr->as.call.args[i])) return false;
    }
    return dust_sb_append_char(out, ')');
}

static bool emit_expr(DustStrBuf *out, const DustHirProgram *program,
                      const DustHirExpr *expr) {
    switch (expr->kind) {
        case DUST_HIR_INT:
            return emit_int_literal(out, expr);
        case DUST_HIR_BOOL:
            return dust_sb_append_cstr(out, expr->as.bool_lit.value ? "true"
                                                                   : "false");
        case DUST_HIR_STRING:
            if (!dust_sb_append_cstr(out, "((dust_str){(const unsigned char *)") ||
                !emit_c_string(out, expr->as.string_lit.bytes,
                               expr->as.string_lit.len) ||
                !dust_sb_appendf(out, ", %zu})", expr->as.string_lit.len)) {
                return false;
            }
            return true;
        case DUST_HIR_LOCAL:
            return dust_sb_appendf(out, "dust_l%zu", expr->as.local.slot);
        case DUST_HIR_UNARY:
            if (expr->as.unary.op == DUST_TOK_BANG) {
                if (!dust_sb_append_cstr(out, "(!(")) return false;
                if (!emit_expr(out, program, expr->as.unary.operand)) return false;
                return dust_sb_append_cstr(out, "))");
            }
            if (expr->as.unary.op == DUST_TOK_TILDE) {
                if (!dust_sb_appendf(out, "((%s)(~(", c_type_name(expr->type))) {
                    return false;
                }
                if (!emit_expr(out, program, expr->as.unary.operand)) return false;
                return dust_sb_append_cstr(out, ")))");
            }
            if (expr->as.unary.op == DUST_TOK_MINUS) {
                if (!dust_sb_appendf(out, "dust_neg_%s(", type_tag(expr->type))) {
                    return false;
                }
                if (!emit_expr(out, program, expr->as.unary.operand)) return false;
                return dust_sb_append_char(out, ')');
            }
            return false;
        case DUST_HIR_BINARY: {
            const char *helper = binary_helper(expr->as.binary.op);
            const char *cop = binary_c_operator(expr->as.binary.op);
            if (helper != NULL) {
                if (!dust_sb_appendf(out, "dust_%s_%s(", helper,
                                     type_tag(expr->as.binary.lhs->type))) {
                    return false;
                }
                if (!emit_expr(out, program, expr->as.binary.lhs) ||
                    !dust_sb_append_cstr(out, ", ") ||
                    !emit_expr(out, program, expr->as.binary.rhs) ||
                    !dust_sb_append_char(out, ')')) {
                    return false;
                }
                return true;
            }
            if (cop != NULL) {
                bool is_compare = expr->as.binary.op == DUST_TOK_EQEQ ||
                                  expr->as.binary.op == DUST_TOK_NE ||
                                  expr->as.binary.op == DUST_TOK_LT ||
                                  expr->as.binary.op == DUST_TOK_LE ||
                                  expr->as.binary.op == DUST_TOK_GT ||
                                  expr->as.binary.op == DUST_TOK_GE;
                bool is_logical = expr->as.binary.op == DUST_TOK_ANDAND ||
                                  expr->as.binary.op == DUST_TOK_OROR;
                if (!is_compare && !is_logical) {
                    if (!dust_sb_appendf(out, "((%s)(",
                                         c_type_name(expr->as.binary.lhs->type))) {
                        return false;
                    }
                } else if (!dust_sb_append_char(out, '(')) {
                    return false;
                }
                if (!emit_expr(out, program, expr->as.binary.lhs) ||
                    !dust_sb_appendf(out, " %s ", cop) ||
                    !emit_expr(out, program, expr->as.binary.rhs)) {
                    return false;
                }
                return dust_sb_append_cstr(out, (is_compare || is_logical)
                                                    ? ")"
                                                    : "))");
            }
            return false;
        }
        case DUST_HIR_CALL:
            if (expr->as.call.is_builtin) {
                switch (expr->as.call.builtin) {
                    case DUST_BUILTIN_PRINT_I32:
                        return emit_call(out, program, expr, "dust_rt_print_i32");
                    case DUST_BUILTIN_PRINT_U32:
                        return emit_call(out, program, expr, "dust_rt_print_u32");
                    case DUST_BUILTIN_PRINT_BOOL:
                        return emit_call(out, program, expr, "dust_rt_print_bool");
                    case DUST_BUILTIN_PRINT_STR:
                        return emit_call(out, program, expr, "dust_rt_print_str");
                    case DUST_BUILTIN_BUF_NEW:
                        return emit_call(out, program, expr, "dust_buf_new");
                    case DUST_BUILTIN_BUF_PUSH:
                        return emit_call(out, program, expr, "dust_buf_push");
                    case DUST_BUILTIN_BUF_LEN:
                        return emit_call(out, program, expr, "dust_buf_len");
                    case DUST_BUILTIN_BUF_GET:
                        return emit_call(out, program, expr, "dust_buf_get");
                    case DUST_BUILTIN_BUF_SET:
                        return emit_call(out, program, expr, "dust_buf_set");
                    case DUST_BUILTIN_BUF_FREE:
                        return emit_call(out, program, expr, "dust_buf_free");
                    case DUST_BUILTIN_BUF_AS_STR:
                        return emit_call(out, program, expr, "dust_buf_as_str");
                    case DUST_BUILTIN_BUF_IS_ERR:
                        return emit_call(out, program, expr, "dust_buf_is_err");
                    case DUST_BUILTIN_CAP_FS:
                        return emit_call(out, program, expr, "dust_rt_cap_fs");
                    case DUST_BUILTIN_CAP_ARGS:
                        return emit_call(out, program, expr, "dust_rt_cap_args");
                    case DUST_BUILTIN_FS_READ_PRINT:
                        return emit_call(out, program, expr, "dust_rt_fs_read_print");
                    case DUST_BUILTIN_FS_READ:
                        return emit_call(out, program, expr, "dust_rt_fs_read");
                    case DUST_BUILTIN_FS_WRITE:
                        return emit_call(out, program, expr, "dust_rt_fs_write");
                    case DUST_BUILTIN_ARGS_COUNT:
                        return emit_call(out, program, expr, "dust_rt_args_count");
                    case DUST_BUILTIN_ARGS_STR:
                        return emit_call(out, program, expr, "dust_rt_args_str");
                    case DUST_BUILTIN_HANDLE_NEW:
                        return emit_call(out, program, expr, "dust_handle_new");
                    case DUST_BUILTIN_HANDLE_USE:
                        return emit_call(out, program, expr, "dust_handle_use");
                    case DUST_BUILTIN_HANDLE_DISPOSE:
                        return emit_call(out, program, expr, "dust_handle_dispose");
                    case DUST_BUILTIN_FORGET:
                        return emit_call(out, program, expr, "dust_handle_forget");
                    default:
                        return false;
                }
            }
            if (expr->as.call.function_index >= program->count) {
                return false;
            }
            {
                const DustHirFunction *callee =
                    program->functions[expr->as.call.function_index];
                size_t i;
                if (!(callee->is_extern
                          ? dust_sb_append_cstr(out, callee->name)
                          : emit_function_name(out, callee->name)) ||
                    !dust_sb_append_char(out, '(')) {
                    return false;
                }
                for (i = 0; i < expr->as.call.arg_count; i++) {
                    if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
                    if (!emit_expr(out, program, expr->as.call.args[i])) return false;
                }
                return dust_sb_append_char(out, ')');
            }
        case DUST_HIR_CAST: {
            DustSemType src = expr->as.cast.operand->type;
            DustSemType dst = expr->type;
            const char *helper;
            const char *bound;
            if (dust_sem_type_is_signed(src)) {
                helper = dust_sem_type_is_signed(dst) ? "dust_cast_ss"
                                                       : "dust_cast_su";
            } else {
                helper = dust_sem_type_is_signed(dst) ? "dust_cast_us"
                                                       : "dust_cast_uu";
            }
            bound = dust_sem_type_is_signed(dst) ? signed_max_macro(dst)
                                                 : unsigned_max_macro(dst);
            if (!dust_sb_appendf(out, "((%s)%s((%s)(", c_type_name(dst),
                                 helper,
                                 dust_sem_type_is_signed(src) ? "int64_t"
                                                              : "uint64_t")) {
                return false;
            }
            if (!emit_expr(out, program, expr->as.cast.operand)) return false;
            if (dust_sem_type_is_signed(src) && dust_sem_type_is_signed(dst)) {
                if (!dust_sb_appendf(out, "), %s, %s))",
                                     signed_min_macro(dst), bound)) {
                    return false;
                }
            } else if (!dust_sb_appendf(out, "), %s))", bound)) {
                return false;
            }
            return true;
        }
        case DUST_HIR_ARRAY: {
            size_t i;
            if (!dust_sb_appendf(out, "((%s){{", c_type_name(expr->type))) {
                return false;
            }
            for (i = 0; i < expr->as.array.count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
                if (!emit_expr(out, program, expr->as.array.elements[i])) {
                    return false;
                }
            }
            return dust_sb_append_cstr(out, "}})");
        }
        case DUST_HIR_INDEX:
            if (!dust_sb_appendf(out, "(*dust_index_ptr_%s(dust_l%zu.data, (uint64_t)(",
                                 type_tag(expr->type), expr->as.index.slot) ||
                !emit_expr(out, program, expr->as.index.index) ||
                !dust_sb_appendf(out, "), %u))", expr->as.index.array_len)) {
                return false;
            }
            return true;
        default:
            return false;
    }
}

static bool emit_function_name(DustStrBuf *out, const char *name) {
    return dust_sb_append_cstr(out, "dust_fn_") && append_mangled(out, name);
}

static DustTokenKind compound_binary_op(DustTokenKind op) {
    switch (op) {
        case DUST_TOK_PLUSEQ: return DUST_TOK_PLUS;
        case DUST_TOK_MINUSEQ: return DUST_TOK_MINUS;
        case DUST_TOK_STAREQ: return DUST_TOK_STAR;
        case DUST_TOK_SLASHEQ: return DUST_TOK_SLASH;
        case DUST_TOK_PERCENTEQ: return DUST_TOK_PERCENT;
        case DUST_TOK_AMPEQ: return DUST_TOK_AMP;
        case DUST_TOK_PIPEEQ: return DUST_TOK_PIPE;
        case DUST_TOK_CARETEQ: return DUST_TOK_CARET;
        case DUST_TOK_SHLEQ: return DUST_TOK_SHL;
        case DUST_TOK_SHREQ: return DUST_TOK_SHR;
        default: return DUST_TOK_EOF;
    }
}

static bool emit_index_ptr(DustStrBuf *out, DustSemType elem_type, size_t slot,
                           const char *index_text, uint32_t len) {
    return dust_sb_appendf(out, "*dust_index_ptr_%s(dust_l%zu.data, %s, %u)",
                           type_tag(elem_type), slot, index_text, len);
}

static bool emit_compound(DustStrBuf *out, const DustHirProgram *program,
                          size_t slot, DustTokenKind op,
                          const DustHirExpr *value, DustSemType type) {
    DustTokenKind bin = DUST_TOK_EOF;
    const char *helper;
    const char *cop;
    switch (op) {
        case DUST_TOK_PLUSEQ: bin = DUST_TOK_PLUS; break;
        case DUST_TOK_MINUSEQ: bin = DUST_TOK_MINUS; break;
        case DUST_TOK_STAREQ: bin = DUST_TOK_STAR; break;
        case DUST_TOK_SLASHEQ: bin = DUST_TOK_SLASH; break;
        case DUST_TOK_PERCENTEQ: bin = DUST_TOK_PERCENT; break;
        case DUST_TOK_AMPEQ: bin = DUST_TOK_AMP; break;
        case DUST_TOK_PIPEEQ: bin = DUST_TOK_PIPE; break;
        case DUST_TOK_CARETEQ: bin = DUST_TOK_CARET; break;
        case DUST_TOK_SHLEQ: bin = DUST_TOK_SHL; break;
        case DUST_TOK_SHREQ: bin = DUST_TOK_SHR; break;
        default: return false;
    }
    helper = binary_helper(bin);
    if (helper != NULL) {
        if (!dust_sb_appendf(out, "dust_l%zu = dust_%s_%s(dust_l%zu, ",
                             slot, helper, type_tag(type), slot) ||
            !emit_expr(out, program, value) ||
            !dust_sb_append_cstr(out, ");\n")) {
            return false;
        }
        return true;
    }
    cop = binary_c_operator(bin);
    if (cop == NULL) return false;
    if (!dust_sb_appendf(out, "dust_l%zu = (%s)(dust_l%zu %s ", slot,
                         c_type_name(type), slot, cop) ||
        !emit_expr(out, program, value) ||
        !dust_sb_append_cstr(out, ");\n")) {
        return false;
    }
    return true;
}

static bool emit_indent(DustStrBuf *out, size_t indent) {
    size_t i;
    for (i = 0; i < indent * 4; i++) {
        if (!dust_sb_append_char(out, ' ')) return false;
    }
    return true;
}

static bool emit_stmt(DustStrBuf *out, const DustHirProgram *program,
                      const DustHirFunction *fn, const DustHirStmt *stmt,
                      size_t indent);

static bool emit_block(DustStrBuf *out, const DustHirProgram *program,
                       const DustHirFunction *fn, const DustHirBlock *block,
                       size_t indent) {
    size_t i;
    for (i = 0; i < block->count; i++) {
        if (!emit_stmt(out, program, fn, block->items[i], indent)) {
            return false;
        }
    }
    return true;
}

static bool emit_stmt(DustStrBuf *out, const DustHirProgram *program,
                      const DustHirFunction *fn, const DustHirStmt *stmt,
                      size_t indent) {
    if (!emit_indent(out, indent)) return false;
    switch (stmt->kind) {
        case DUST_HIR_STMT_LET:
        case DUST_HIR_STMT_VAR: {
            const DustHirLocal *local = &fn->locals[stmt->as.binding.slot];
            if (!dust_sb_appendf(out, "%s dust_l%zu = ",
                                 c_type_name(local->type),
                                 stmt->as.binding.slot) ||
                !emit_expr(out, program, stmt->as.binding.init) ||
                !dust_sb_append_cstr(out, ";\n")) {
                return false;
            }
            return true;
        }
        case DUST_HIR_STMT_ASSIGN:
            if (stmt->as.assign.is_index) {
                DustSemType array_type = fn->locals[stmt->as.assign.slot].type;
                DustSemType elem_type =
                    dust_sem_type_array_elem(array_type);
                uint32_t len = array_type.array_len;
                if (stmt->as.assign.op == DUST_TOK_EQ) {
                    DustStrBuf idx_name;
                    dust_sb_init(&idx_name);
                    if (!dust_sb_appendf(&idx_name, "dust_idx_%zu",
                                         stmt->span.start)) {
                        dust_sb_free(&idx_name);
                        return false;
                    }
                    if (!dust_sb_appendf(out, "{ uint64_t %s = (uint64_t)(",
                                         idx_name.data) ||
                        !emit_expr(out, program, stmt->as.assign.index) ||
                        !dust_sb_append_cstr(out, ");\n") ||
                        !emit_indent(out, indent + 1) ||
                        !emit_index_ptr(out, elem_type, stmt->as.assign.slot,
                                        idx_name.data, len) ||
                        !dust_sb_append_cstr(out, " = ") ||
                        !emit_expr(out, program, stmt->as.assign.value) ||
                        !dust_sb_append_cstr(out, ";\n") ||
                        !emit_indent(out, indent) ||
                        !dust_sb_append_cstr(out, "}\n")) {
                        dust_sb_free(&idx_name);
                        return false;
                    }
                    dust_sb_free(&idx_name);
                    return true;
                }
                {
                    DustTokenKind bin = compound_binary_op(stmt->as.assign.op);
                    const char *h = binary_helper(bin);
                    const char *cop = binary_c_operator(bin);
                    DustStrBuf idx_name;
                    dust_sb_init(&idx_name);
                    if (!dust_sb_appendf(&idx_name, "dust_idx_%zu",
                                         stmt->span.start)) {
                        dust_sb_free(&idx_name);
                        return false;
                    }
                    if (!dust_sb_appendf(out, "{ uint64_t %s = (uint64_t)(",
                                         idx_name.data) ||
                        !emit_expr(out, program, stmt->as.assign.index) ||
                        !dust_sb_append_cstr(out, ");\n")) {
                        dust_sb_free(&idx_name);
                        return false;
                    }
                    if (!emit_indent(out, indent + 1) ||
                        !emit_index_ptr(out, elem_type, stmt->as.assign.slot,
                                        idx_name.data, len) ||
                        !dust_sb_append_cstr(out, " = ")) {
                        dust_sb_free(&idx_name);
                        return false;
                    }
                    if (h != NULL) {
                        if (!dust_sb_appendf(out, "dust_%s_%s(", h,
                                             type_tag(elem_type)) ||
                            !emit_index_ptr(out, elem_type,
                                            stmt->as.assign.slot,
                                            idx_name.data, len) ||
                            !dust_sb_append_cstr(out, ", ") ||
                            !emit_expr(out, program, stmt->as.assign.value) ||
                            !dust_sb_append_cstr(out, ");\n")) {
                            dust_sb_free(&idx_name);
                            return false;
                        }
                    } else if (cop != NULL) {
                        if (!dust_sb_appendf(out, "(%s)(",
                                             c_type_name(elem_type)) ||
                            !emit_index_ptr(out, elem_type,
                                            stmt->as.assign.slot,
                                            idx_name.data, len) ||
                            !dust_sb_appendf(out, " %s ", cop) ||
                            !emit_expr(out, program, stmt->as.assign.value) ||
                            !dust_sb_append_cstr(out, ");\n")) {
                            dust_sb_free(&idx_name);
                            return false;
                        }
                    } else {
                        dust_sb_free(&idx_name);
                        return false;
                    }
                    if (!emit_indent(out, indent) ||
                        !dust_sb_append_cstr(out, "}\n")) {
                        dust_sb_free(&idx_name);
                        return false;
                    }
                    dust_sb_free(&idx_name);
                    return true;
                }
            }
            if (stmt->as.assign.op == DUST_TOK_EQ) {
                if (!dust_sb_appendf(out, "dust_l%zu = ",
                                     stmt->as.assign.slot) ||
                    !emit_expr(out, program, stmt->as.assign.value) ||
                    !dust_sb_append_cstr(out, ";\n")) {
                    return false;
                }
                return true;
            }
            return emit_compound(out, program, stmt->as.assign.slot,
                                 stmt->as.assign.op, stmt->as.assign.value,
                                 fn->locals[stmt->as.assign.slot].type);
        case DUST_HIR_STMT_RETURN:
            if (stmt->as.ret.value == NULL) {
                return dust_sb_append_cstr(out, "return;\n");
            }
            if (!dust_sb_append_cstr(out, "return ") ||
                !emit_expr(out, program, stmt->as.ret.value) ||
                !dust_sb_append_cstr(out, ";\n")) {
                return false;
            }
            return true;
        case DUST_HIR_STMT_EXPR:
            if (!dust_sb_append_cstr(out, "(void)(") ||
                !emit_expr(out, program, stmt->as.expr.value) ||
                !dust_sb_append_cstr(out, ");\n")) {
                return false;
            }
            return true;
        case DUST_HIR_STMT_IF:
            if (!dust_sb_append_cstr(out, "if (") ||
                !emit_expr(out, program, stmt->as.if_stmt.condition) ||
                !dust_sb_append_cstr(out, ") {\n") ||
                !emit_block(out, program, fn, stmt->as.if_stmt.then_block,
                            indent + 1)) {
                return false;
            }
            if (stmt->as.if_stmt.else_branch != NULL) {
                if (!emit_indent(out, indent) ||
                    !dust_sb_append_cstr(out, "} else {\n") ||
                    !emit_stmt(out, program, fn, stmt->as.if_stmt.else_branch,
                               indent + 1)) {
                    return false;
                }
            }
            return emit_indent(out, indent) && dust_sb_append_cstr(out, "}\n");
        case DUST_HIR_STMT_WHILE:
            if (!dust_sb_append_cstr(out, "while (") ||
                !emit_expr(out, program, stmt->as.while_stmt.condition) ||
                !dust_sb_append_cstr(out, ") {\n") ||
                !emit_block(out, program, fn, stmt->as.while_stmt.body,
                            indent + 1)) {
                return false;
            }
            return emit_indent(out, indent) && dust_sb_append_cstr(out, "}\n");
        case DUST_HIR_STMT_LOOP:
            if (!dust_sb_append_cstr(out, "for (;;) {\n") ||
                !emit_block(out, program, fn, stmt->as.loop_stmt.body,
                            indent + 1)) {
                return false;
            }
            return emit_indent(out, indent) && dust_sb_append_cstr(out, "}\n");
        case DUST_HIR_STMT_BLOCK:
            if (!dust_sb_append_cstr(out, "{\n") ||
                !emit_block(out, program, fn, stmt->as.block_stmt.block,
                            indent + 1)) {
                return false;
            }
            return emit_indent(out, indent) && dust_sb_append_cstr(out, "}\n");
        case DUST_HIR_STMT_BREAK:
            return dust_sb_append_cstr(out, "break;\n");
        case DUST_HIR_STMT_CONTINUE:
            return dust_sb_append_cstr(out, "continue;\n");
        default:
            return false;
    }
}

static bool emit_prototype(DustStrBuf *out, const DustHirFunction *fn) {
    size_t i;
    if (fn->is_extern) {
        if (!dust_sb_appendf(out, "extern %s %s(",
                             c_type_name(fn->return_type), fn->name)) {
            return false;
        }
        if (fn->param_count == 0) {
            if (!dust_sb_append_cstr(out, "void")) return false;
        } else {
            for (i = 0; i < fn->param_count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
                if (!dust_sb_append_cstr(out,
                                         c_type_name(fn->locals[i].type))) {
                    return false;
                }
            }
        }
        return dust_sb_append_cstr(out, ");\n");
    }
    if (!dust_sb_appendf(out, "static %s ", c_type_name(fn->return_type)) ||
        !emit_function_name(out, fn->name) ||
        !dust_sb_append_char(out, '(')) {
        return false;
    }
    if (fn->param_count == 0) {
        if (!dust_sb_append_cstr(out, "void")) return false;
    } else {
        for (i = 0; i < fn->param_count; i++) {
            if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
            if (!dust_sb_appendf(out, "%s dust_l%zu",
                                 c_type_name(fn->locals[i].type), i)) {
                return false;
            }
        }
    }
    return dust_sb_append_cstr(out, ");\n");
}

static bool emit_function(DustStrBuf *out, const DustHirProgram *program,
                          const DustHirFunction *fn) {
    size_t i;
    if (fn->is_extern) {
        return true;
    }
    if (!dust_sb_appendf(out, "static %s ", c_type_name(fn->return_type)) ||
        !emit_function_name(out, fn->name) ||
        !dust_sb_append_char(out, '(')) {
        return false;
    }
    if (fn->param_count == 0) {
        if (!dust_sb_append_cstr(out, "void")) return false;
    } else {
        for (i = 0; i < fn->param_count; i++) {
            if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
            if (!dust_sb_appendf(out, "%s dust_l%zu",
                                 c_type_name(fn->locals[i].type), i)) {
                return false;
            }
        }
    }
    if (!dust_sb_append_cstr(out, ") {\n")) return false;
    for (i = 0; i < fn->body_count; i++) {
        if (!emit_stmt(out, program, fn, fn->body[i], 1)) return false;
    }
    return dust_sb_append_cstr(out, "}\n\n");
}

static const DustHirFunction *find_main(const DustHirProgram *program) {
    size_t i;
    for (i = 0; i < program->count; i++) {
        if (strcmp(program->functions[i]->name, "main") == 0) {
            return program->functions[i];
        }
    }
    return NULL;
}

typedef struct ArrayTypeSet {
    DustSemType *items;
    size_t count;
    size_t cap;
} ArrayTypeSet;

static bool array_set_add(ArrayTypeSet *set, DustSemType type) {
    size_t i;
    DustSemType *next;
    size_t new_cap;
    if (!dust_sem_type_is_array(type)) return true;
    for (i = 0; i < set->count; i++) {
        if (dust_sem_type_equal(set->items[i], type)) return true;
    }
    if (set->count == set->cap) {
        new_cap = set->cap == 0 ? 4 : set->cap * 2;
        if (new_cap < set->cap) return false;
        next = dust_realloc_array(set->items, new_cap, sizeof(*set->items));
        if (next == NULL) return false;
        set->items = next;
        set->cap = new_cap;
    }
    set->items[set->count++] = type;
    return true;
}

static bool scan_expr_array_types(const DustHirExpr *expr, ArrayTypeSet *set);

static bool scan_block_array_types(const DustHirBlock *block, ArrayTypeSet *set);

static bool scan_stmt_array_types(const DustHirStmt *stmt, ArrayTypeSet *set) {
    switch (stmt->kind) {
        case DUST_HIR_STMT_LET:
        case DUST_HIR_STMT_VAR:
            return scan_expr_array_types(stmt->as.binding.init, set);
        case DUST_HIR_STMT_ASSIGN:
            if (!scan_expr_array_types(stmt->as.assign.index, set) ||
                !scan_expr_array_types(stmt->as.assign.value, set)) return false;
            return true;
        case DUST_HIR_STMT_RETURN:
            return scan_expr_array_types(stmt->as.ret.value, set);
        case DUST_HIR_STMT_EXPR:
            return scan_expr_array_types(stmt->as.expr.value, set);
        case DUST_HIR_STMT_IF:
            return scan_expr_array_types(stmt->as.if_stmt.condition, set) &&
                   scan_block_array_types(stmt->as.if_stmt.then_block, set) &&
                   (stmt->as.if_stmt.else_branch == NULL ||
                    scan_stmt_array_types(stmt->as.if_stmt.else_branch, set));
        case DUST_HIR_STMT_WHILE:
            return scan_expr_array_types(stmt->as.while_stmt.condition, set) &&
                   scan_block_array_types(stmt->as.while_stmt.body, set);
        case DUST_HIR_STMT_LOOP:
            return scan_block_array_types(stmt->as.loop_stmt.body, set);
        case DUST_HIR_STMT_BLOCK:
            return scan_block_array_types(stmt->as.block_stmt.block, set);
        case DUST_HIR_STMT_BREAK:
        case DUST_HIR_STMT_CONTINUE:
            return true;
        default:
            return true;
    }
}

static bool scan_block_array_types(const DustHirBlock *block, ArrayTypeSet *set) {
    size_t i;
    for (i = 0; i < block->count; i++) {
        if (!scan_stmt_array_types(block->items[i], set)) return false;
    }
    return true;
}

static bool scan_expr_array_types(const DustHirExpr *expr, ArrayTypeSet *set) {
    size_t i;
    if (expr == NULL) return true;
    if (!array_set_add(set, expr->type)) return false;
    switch (expr->kind) {
        case DUST_HIR_UNARY:
            return scan_expr_array_types(expr->as.unary.operand, set);
        case DUST_HIR_BINARY:
            return scan_expr_array_types(expr->as.binary.lhs, set) &&
                   scan_expr_array_types(expr->as.binary.rhs, set);
        case DUST_HIR_CALL:
            for (i = 0; i < expr->as.call.arg_count; i++) {
                if (!scan_expr_array_types(expr->as.call.args[i], set)) return false;
            }
            return true;
        case DUST_HIR_ARRAY:
            for (i = 0; i < expr->as.array.count; i++) {
                if (!scan_expr_array_types(expr->as.array.elements[i], set)) return false;
            }
            return true;
        case DUST_HIR_INDEX:
            return scan_expr_array_types(expr->as.index.index, set);
        default:
            return true;
    }
}

static bool emit_array_typedefs(DustStrBuf *out, const DustHirProgram *program) {
    ArrayTypeSet set;
    size_t i;
    memset(&set, 0, sizeof(set));
    for (i = 0; i < program->count; i++) {
        const DustHirFunction *fn = program->functions[i];
        size_t j;
        if (!array_set_add(&set, fn->return_type)) goto fail;
        for (j = 0; j < fn->local_count; j++) {
            if (!array_set_add(&set, fn->locals[j].type)) goto fail;
        }
        for (j = 0; j < fn->body_count; j++) {
            if (!scan_stmt_array_types(fn->body[j], &set)) goto fail;
        }
    }
    for (i = 0; i < set.count; i++) {
        DustSemType type = set.items[i];
        if (!dust_sb_appendf(out, "typedef struct { %s data[%u]; } %s;\n",
                             c_type_name(dust_sem_type_make(type.elem_kind)),
                             type.array_len, c_type_name(type))) {
            free(set.items);
            return false;
        }
    }
    if (set.count != 0 && !dust_sb_append_char(out, '\n')) {
        free(set.items);
        return false;
    }
    free(set.items);
    return true;
fail:
    free(set.items);
    return false;
}

bool dust_codegen_c11(const DustHirProgram *program, DustStrBuf *out) {
    const DustHirFunction *main_fn;
    size_t i;
    if (program == NULL || out == NULL) {
        return false;
    }
    main_fn = find_main(program);
    if (main_fn == NULL) {
        return false;
    }
    if (!emit_prelude(out, DUST_CODEGEN_PROFILE_HOST) || !emit_helpers(out) ||
        !emit_handle_helpers(out) ||
        !emit_index_helpers(out) || !emit_array_typedefs(out, program)) {
        return false;
    }
    for (i = 0; i < program->count; i++) {
        if (!emit_prototype(out, program->functions[i])) {
            return false;
        }
    }
    if (!dust_sb_append_char(out, '\n')) return false;
    for (i = 0; i < program->count; i++) {
        if (!emit_function(out, program, program->functions[i])) {
            return false;
        }
    }
    if (!dust_sb_append_cstr(out, "int main(void) {\n")) return false;
    if (main_fn->return_type.kind == DUST_STYPE_UNIT) {
        if (!dust_sb_append_cstr(out, "    dust_fn_main();\n    return 0;\n}\n")) {
            return false;
        }
    } else {
        if (!dust_sb_append_cstr(out, "    return (int)dust_fn_main();\n}\n")) {
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------------------- */
/* S08: verified DIR -> C11 emitter (active backend)                         */
/* ------------------------------------------------------------------------- */

static bool emit_dir_value(DustStrBuf *out, uint32_t value) {
    return dust_sb_appendf(out, "dust_v%u", value);
}

static bool emit_dir_int_value(DustStrBuf *out, DustSemType type,
                               uint64_t raw_bits) {
    uint64_t bits = raw_bits & type_mask(type);
    if (!dust_sem_type_is_integer(type)) {
        return dust_sb_append_cstr(out, "0");
    }
    if (!dust_sem_type_is_signed(type)) {
        if (type.kind == DUST_STYPE_U64) {
            return dust_sb_appendf(out, "((uint64_t)UINT64_C(%" PRIu64 "))",
                                   bits);
        }
        return dust_sb_appendf(out, "((%s)%" PRIu64 "u)", c_type_name(type),
                               bits);
    }
    {
        int64_t value = signed_bits_value(bits, type);
        unsigned width = dust_sem_type_bits(type);
        int64_t min = width >= 64 ? INT64_MIN
                                  : -((int64_t)UINT64_C(1) << (width - 1));
        if (value == min) {
            return dust_sb_appendf(out, "((%s)%s)", c_type_name(type),
                                   signed_min_macro(type));
        }
        return dust_sb_appendf(out, "((%s)%" PRId64 ")", c_type_name(type),
                               value);
    }
}

static bool emit_dir_inst_expr(DustStrBuf *out, const DustDirProgram *program,
                               const DustDirFunction *fn,
                               const DustDirInst *inst) {
    size_t i;
    switch (inst->kind) {
        case DUST_DIR_INST_CONST_INT:
            return emit_dir_int_value(out, inst->type, inst->as.const_int.bits);
        case DUST_DIR_INST_CONST_BOOL:
            return dust_sb_append_cstr(out, inst->as.const_bool.value
                                                ? "true" : "false");
        case DUST_DIR_INST_CONST_STR:
            if (!dust_sb_append_cstr(out,
                                     "((dust_str){(const unsigned char *)") ||
                !emit_c_string(out, inst->as.const_str.bytes,
                               inst->as.const_str.len) ||
                !dust_sb_appendf(out, ", %zu})", inst->as.const_str.len)) {
                return false;
            }
            return true;
        case DUST_DIR_INST_LOAD:
            return dust_sb_appendf(out, "dust_l%u", inst->as.load.slot);
        case DUST_DIR_INST_UNARY:
            if (inst->as.unary.op == DUST_TOK_BANG) {
                if (!dust_sb_append_cstr(out, "(!(")) return false;
                if (!emit_dir_value(out, inst->as.unary.operand)) return false;
                return dust_sb_append_cstr(out, "))");
            }
            if (inst->as.unary.op == DUST_TOK_TILDE) {
                if (!dust_sb_appendf(out, "((%s)(~(", c_type_name(inst->type))) {
                    return false;
                }
                if (!emit_dir_value(out, inst->as.unary.operand)) return false;
                return dust_sb_append_cstr(out, ")))");
            }
            if (inst->as.unary.op == DUST_TOK_MINUS) {
                if (!dust_sb_appendf(out, "dust_neg_%s(", type_tag(inst->type))) {
                    return false;
                }
                if (!emit_dir_value(out, inst->as.unary.operand)) return false;
                return dust_sb_append_char(out, ')');
            }
            return false;
        case DUST_DIR_INST_BINARY: {
            const char *helper = binary_helper(inst->as.binary.op);
            const char *cop = binary_c_operator(inst->as.binary.op);
            DustSemType operand_type = fn->values[inst->as.binary.lhs].type;
            if (helper != NULL) {
                if (!dust_sb_appendf(out, "dust_%s_%s(", helper,
                                     type_tag(operand_type))) {
                    return false;
                }
                if (!emit_dir_value(out, inst->as.binary.lhs) ||
                    !dust_sb_append_cstr(out, ", ") ||
                    !emit_dir_value(out, inst->as.binary.rhs) ||
                    !dust_sb_append_char(out, ')')) {
                    return false;
                }
                return true;
            }
            if (cop != NULL) {
                bool is_compare = inst->as.binary.op == DUST_TOK_EQEQ ||
                                  inst->as.binary.op == DUST_TOK_NE ||
                                  inst->as.binary.op == DUST_TOK_LT ||
                                  inst->as.binary.op == DUST_TOK_LE ||
                                  inst->as.binary.op == DUST_TOK_GT ||
                                  inst->as.binary.op == DUST_TOK_GE;
                bool is_logical = inst->as.binary.op == DUST_TOK_ANDAND ||
                                  inst->as.binary.op == DUST_TOK_OROR;
                if (!is_compare && !is_logical) {
                    if (!dust_sb_appendf(out, "((%s)(",
                                         c_type_name(operand_type))) {
                        return false;
                    }
                } else if (!dust_sb_append_char(out, '(')) {
                    return false;
                }
                if (!emit_dir_value(out, inst->as.binary.lhs) ||
                    !dust_sb_appendf(out, " %s ", cop) ||
                    !emit_dir_value(out, inst->as.binary.rhs)) {
                    return false;
                }
                return dust_sb_append_cstr(out, (is_compare || is_logical)
                                                    ? ")"
                                                    : "))");
            }
            return false;
        }
        case DUST_DIR_INST_CALL: {
            const char *callee = NULL;
            if (inst->as.call.is_builtin) {
                switch (inst->as.call.builtin) {
                    case DUST_BUILTIN_PRINT_I32: callee = "dust_rt_print_i32"; break;
                    case DUST_BUILTIN_PRINT_U32: callee = "dust_rt_print_u32"; break;
                    case DUST_BUILTIN_PRINT_BOOL: callee = "dust_rt_print_bool"; break;
                    case DUST_BUILTIN_PRINT_STR: callee = "dust_rt_print_str"; break;
                    case DUST_BUILTIN_BUF_NEW: callee = "dust_buf_new"; break;
                    case DUST_BUILTIN_BUF_PUSH: callee = "dust_buf_push"; break;
                    case DUST_BUILTIN_BUF_LEN: callee = "dust_buf_len"; break;
                    case DUST_BUILTIN_BUF_GET: callee = "dust_buf_get"; break;
                    case DUST_BUILTIN_BUF_SET: callee = "dust_buf_set"; break;
                    case DUST_BUILTIN_BUF_FREE: callee = "dust_buf_free"; break;
                    case DUST_BUILTIN_BUF_AS_STR: callee = "dust_buf_as_str"; break;
                    case DUST_BUILTIN_BUF_IS_ERR: callee = "dust_buf_is_err"; break;
                    case DUST_BUILTIN_CAP_FS: callee = "dust_rt_cap_fs"; break;
                    case DUST_BUILTIN_CAP_ARGS: callee = "dust_rt_cap_args"; break;
                    case DUST_BUILTIN_FS_READ_PRINT: callee = "dust_rt_fs_read_print"; break;
                    case DUST_BUILTIN_FS_READ: callee = "dust_rt_fs_read"; break;
                    case DUST_BUILTIN_FS_WRITE: callee = "dust_rt_fs_write"; break;
                    case DUST_BUILTIN_ARGS_COUNT: callee = "dust_rt_args_count"; break;
                    case DUST_BUILTIN_ARGS_STR: callee = "dust_rt_args_str"; break;
                    case DUST_BUILTIN_HANDLE_NEW: callee = "dust_handle_new"; break;
                    case DUST_BUILTIN_HANDLE_USE: callee = "dust_handle_use"; break;
                    case DUST_BUILTIN_HANDLE_DISPOSE: callee = "dust_handle_dispose"; break;
                    case DUST_BUILTIN_FORGET: callee = "dust_handle_forget"; break;
                    default: return false;
                }
            } else {
                if (inst->as.call.function >= program->count) {
                    return false;
                }
                {
                    const DustDirFunction *callee =
                        program->functions[inst->as.call.function];
                    if (!(callee->is_extern
                              ? dust_sb_append_cstr(out, callee->name)
                              : emit_function_name(out, callee->name)) ||
                        !dust_sb_append_char(out, '(')) {
                        return false;
                    }
                }
            }
            if (callee != NULL &&
                !dust_sb_appendf(out, "%s(", callee)) {
                return false;
            }
            for (i = 0; i < inst->as.call.arg_count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
                if (!emit_dir_value(out, inst->as.call.args[i])) return false;
            }
            return dust_sb_append_char(out, ')');
        }
        case DUST_DIR_INST_INDEX_LOAD:
            if (inst->as.index_load.base_is_slice) {
                if (!dust_sb_appendf(
                        out, "(*dust_slice_ptr_%s(dust_l%u.ptr, dust_l%u.len, (uint64_t)(",
                        type_tag(inst->type), inst->as.index_load.slot,
                        inst->as.index_load.slot) ||
                    !emit_dir_value(out, inst->as.index_load.index) ||
                    !dust_sb_append_cstr(out, ")))")) {
                    return false;
                }
                return true;
            }
            if (!dust_sb_appendf(
                    out, "(*dust_index_ptr_%s(dust_l%u.data, (uint64_t)(",
                    type_tag(inst->type), inst->as.index_load.slot) ||
                !emit_dir_value(out, inst->as.index_load.index) ||
                !dust_sb_appendf(out, "), %u))",
                                 inst->as.index_load.array_len)) {
                return false;
            }
            return true;
        case DUST_DIR_INST_SLICE: {
            DustSemType elem = dust_sem_type_slice_elem(inst->type);
            const char *tag = type_tag(elem);
            uint32_t slot = inst->as.slice.slot;
            if (!dust_sb_appendf(out, "dust_slice_make_%s(", tag)) {
                return false;
            }
            if (inst->as.slice.base_is_slice) {
                if (!dust_sb_appendf(out, "dust_l%u.ptr, dust_l%u.len, ",
                                     slot, slot)) {
                    return false;
                }
            } else if (!dust_sb_appendf(out, "dust_l%u.data, %uu, ",
                                        slot, inst->as.slice.array_len)) {
                return false;
            }
            if (inst->as.slice.lo == DUST_DIR_NO_VALUE) {
                if (!dust_sb_append_cstr(out, "0, ")) return false;
            } else {
                if (!dust_sb_append_cstr(out, "(uintptr_t)(") ||
                    !emit_dir_value(out, inst->as.slice.lo) ||
                    !dust_sb_append_cstr(out, "), ")) {
                    return false;
                }
            }
            if (inst->as.slice.hi == DUST_DIR_NO_VALUE) {
                if (inst->as.slice.base_is_slice) {
                    if (!dust_sb_appendf(out, "dust_l%u.len", slot)) {
                        return false;
                    }
                } else if (!dust_sb_appendf(out, "%uu",
                                            inst->as.slice.array_len)) {
                    return false;
                }
            } else {
                if (!dust_sb_append_cstr(out, "(uintptr_t)(") ||
                    !emit_dir_value(out, inst->as.slice.hi) ||
                    !dust_sb_append_char(out, ')')) {
                    return false;
                }
            }
            return dust_sb_append_char(out, ')');
        }
        case DUST_DIR_INST_CAST: {
            DustSemType src = fn->values[inst->as.cast.operand].type;
            DustSemType dst = inst->type;
            const char *helper;
            const char *bound;
            if (dust_sem_type_is_signed(src)) {
                helper = dust_sem_type_is_signed(dst) ? "dust_cast_ss"
                                                       : "dust_cast_su";
            } else {
                helper = dust_sem_type_is_signed(dst) ? "dust_cast_us"
                                                       : "dust_cast_uu";
            }
            bound = dust_sem_type_is_signed(dst) ? signed_max_macro(dst)
                                                 : unsigned_max_macro(dst);
            if (!dust_sb_appendf(out, "((%s)%s((%s)(", c_type_name(dst),
                                 helper,
                                 dust_sem_type_is_signed(src) ? "int64_t"
                                                              : "uint64_t")) {
                return false;
            }
            if (!emit_dir_value(out, inst->as.cast.operand)) return false;
            if (dust_sem_type_is_signed(src) && dust_sem_type_is_signed(dst)) {
                if (!dust_sb_appendf(out, "), %s, %s))",
                                     signed_min_macro(dst), bound)) {
                    return false;
                }
            } else if (!dust_sb_appendf(out, "), %s))", bound)) {
                return false;
            }
            return true;
        }
        case DUST_DIR_INST_ARRAY_LITERAL:
            if (!dust_sb_appendf(out, "((%s){{", c_type_name(inst->type))) {
                return false;
            }
            for (i = 0; i < inst->as.array_lit.count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
                if (!emit_dir_value(out, inst->as.array_lit.elements[i])) {
                    return false;
                }
            }
            return dust_sb_append_cstr(out, "}})");
        case DUST_DIR_INST_STRUCT_LITERAL: {
            const DustHirStruct *st =
                dust_dir_find_struct(program, inst->type.struct_id);
            if (st == NULL) return false;
            if (!dust_sb_appendf(out, "((%s){", c_type_name(inst->type))) {
                return false;
            }
            if (inst->as.struct_lit.count == 0) {
                if (!dust_sb_append_cstr(out, "0")) return false;
            }
            for (i = 0; i < inst->as.struct_lit.count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
                if (!emit_dir_value(out, inst->as.struct_lit.fields[i])) {
                    return false;
                }
            }
            return dust_sb_append_cstr(out, "})");
        }
        case DUST_DIR_INST_FIELD_LOAD: {
            const DustHirStruct *st = dust_dir_find_struct(
                program, fn->slots[inst->as.field_load.slot].type.struct_id);
            if (st == NULL ||
                inst->as.field_load.field_index >= st->field_count) {
                return false;
            }
            return dust_sb_appendf(
                out, "dust_l%u.f_%s", inst->as.field_load.slot,
                st->fields[inst->as.field_load.field_index].name);
        }
        case DUST_DIR_INST_ENUM_MAKE: {
            const DustHirEnum *en =
                dust_dir_find_enum(program, inst->as.enum_make.enum_id);
            if (en == NULL ||
                inst->as.enum_make.variant_index >= en->variant_count) {
                return false;
            }
            if (!dust_sb_appendf(out, "((%s){ .tag = %u",
                                 c_type_name(inst->type),
                                 inst->as.enum_make.variant_index)) {
                return false;
            }
            if (inst->as.enum_make.count != 0) {
                if (!dust_sb_appendf(out, ", .payload.v%u = { ",
                                     inst->as.enum_make.variant_index)) {
                    return false;
                }
                for (i = 0; i < inst->as.enum_make.count; i++) {
                    if (i != 0 && !dust_sb_append_cstr(out, ", ")) {
                        return false;
                    }
                    if (!dust_sb_appendf(out, ".f%zu = ", i) ||
                        !emit_dir_value(out, inst->as.enum_make.fields[i])) {
                        return false;
                    }
                }
                if (!dust_sb_append_cstr(out, " }")) {
                    return false;
                }
            }
            return dust_sb_append_cstr(out, " })");
        }
        case DUST_DIR_INST_ENUM_TAG:
            if (!dust_sb_append_char(out, '(') ||
                !emit_dir_value(out, inst->as.enum_tag.operand) ||
                !dust_sb_append_cstr(out, ").tag")) {
                return false;
            }
            return true;
        case DUST_DIR_INST_ENUM_PAYLOAD:
            if (!dust_sb_append_char(out, '(') ||
                !emit_dir_value(out, inst->as.enum_payload.operand) ||
                !dust_sb_appendf(out, ").payload.v%u.f%u",
                                 inst->as.enum_payload.variant_index,
                                 inst->as.enum_payload.field_index)) {
                return false;
            }
            return true;
        default:
            return false;
    }
}

static bool dir_mark_use(bool *used, size_t count, uint32_t value) {
    if (value == DUST_DIR_NO_VALUE || value >= count) {
        return false;
    }
    used[value] = true;
    return true;
}

static bool dir_collect_uses(const DustDirFunction *fn, bool *used,
                             size_t count) {
    size_t b;
    for (b = 0; b < fn->block_count; b++) {
        const DustDirBlock *block = fn->blocks[b];
        size_t i;
        for (i = 0; i < block->inst_count; i++) {
            const DustDirInst *inst = &block->insts[i];
            size_t k;
            switch (inst->kind) {
                case DUST_DIR_INST_STORE:
                    if (!dir_mark_use(used, count, inst->as.store.value)) return false;
                    break;
                case DUST_DIR_INST_UNARY:
                    if (!dir_mark_use(used, count, inst->as.unary.operand)) return false;
                    break;
                case DUST_DIR_INST_BINARY:
                    if (!dir_mark_use(used, count, inst->as.binary.lhs) ||
                        !dir_mark_use(used, count, inst->as.binary.rhs)) {
                        return false;
                    }
                    break;
                case DUST_DIR_INST_CALL:
                    for (k = 0; k < inst->as.call.arg_count; k++) {
                        if (!dir_mark_use(used, count, inst->as.call.args[k])) {
                            return false;
                        }
                    }
                    break;
                case DUST_DIR_INST_INDEX_LOAD:
                    if (!dir_mark_use(used, count, inst->as.index_load.index)) {
                        return false;
                    }
                    break;
                case DUST_DIR_INST_INDEX_STORE:
                    if (!dir_mark_use(used, count, inst->as.index_store.index) ||
                        !dir_mark_use(used, count, inst->as.index_store.value)) {
                        return false;
                    }
                    break;
                case DUST_DIR_INST_SLICE:
                    if (inst->as.slice.lo != DUST_DIR_NO_VALUE &&
                        !dir_mark_use(used, count, inst->as.slice.lo)) {
                        return false;
                    }
                    if (inst->as.slice.hi != DUST_DIR_NO_VALUE &&
                        !dir_mark_use(used, count, inst->as.slice.hi)) {
                        return false;
                    }
                    break;
                case DUST_DIR_INST_ARRAY_LITERAL:
                    for (k = 0; k < inst->as.array_lit.count; k++) {
                        if (!dir_mark_use(used, count,
                                          inst->as.array_lit.elements[k])) {
                            return false;
                        }
                    }
                    break;
                case DUST_DIR_INST_CAST:
                    if (!dir_mark_use(used, count, inst->as.cast.operand)) {
                        return false;
                    }
                    break;
                case DUST_DIR_INST_STRUCT_LITERAL:
                    for (k = 0; k < inst->as.struct_lit.count; k++) {
                        if (!dir_mark_use(used, count,
                                          inst->as.struct_lit.fields[k])) {
                            return false;
                        }
                    }
                    break;
                case DUST_DIR_INST_FIELD_STORE:
                    if (!dir_mark_use(used, count,
                                      inst->as.field_store.value)) {
                        return false;
                    }
                    break;
                case DUST_DIR_INST_ENUM_MAKE:
                    for (k = 0; k < inst->as.enum_make.count; k++) {
                        if (!dir_mark_use(used, count,
                                          inst->as.enum_make.fields[k])) {
                            return false;
                        }
                    }
                    break;
                case DUST_DIR_INST_ENUM_TAG:
                    if (!dir_mark_use(used, count,
                                      inst->as.enum_tag.operand)) {
                        return false;
                    }
                    break;
                case DUST_DIR_INST_ENUM_PAYLOAD:
                    if (!dir_mark_use(used, count,
                                      inst->as.enum_payload.operand)) {
                        return false;
                    }
                    break;
                default:
                    break;
            }
        }
        if ((block->term_kind == DUST_DIR_TERM_RETURN ||
             block->term_kind == DUST_DIR_TERM_BRANCH) &&
            block->term_value != DUST_DIR_NO_VALUE) {
            if (!dir_mark_use(used, count, block->term_value)) return false;
        }
    }
    return true;
}

static bool emit_dir_term(DustStrBuf *out, const DustDirBlock *block) {
    switch (block->term_kind) {
        case DUST_DIR_TERM_RETURN:
            if (block->term_value == DUST_DIR_NO_VALUE) {
                return dust_sb_append_cstr(out, "        return;\n");
            }
            if (!dust_sb_append_cstr(out, "        return ")) return false;
            if (!emit_dir_value(out, block->term_value)) return false;
            return dust_sb_append_cstr(out, ";\n");
        case DUST_DIR_TERM_BRANCH:
            if (!dust_sb_append_cstr(out, "        if (")) return false;
            if (!emit_dir_value(out, block->term_value)) return false;
            return dust_sb_appendf(out, ") goto b%u;\n        goto b%u;\n",
                                   block->term_target, block->term_target2);
        case DUST_DIR_TERM_JUMP:
            return dust_sb_appendf(out, "        goto b%u;\n",
                                   block->term_target);
        case DUST_DIR_TERM_TRAP: {
            const char *message = "explicit trap";
            if ((block->term_traps & DUST_DIR_TRAP_OVERFLOW) != 0) {
                message = "integer overflow";
            } else if ((block->term_traps & DUST_DIR_TRAP_UNDERFLOW) != 0) {
                message = "integer underflow";
            } else if ((block->term_traps & DUST_DIR_TRAP_DIV_ZERO) != 0) {
                message = "division by zero";
            } else if ((block->term_traps & DUST_DIR_TRAP_SHIFT_RANGE) != 0) {
                message = "shift count out of range";
            } else if ((block->term_traps & DUST_DIR_TRAP_BOUNDS) != 0) {
                message = "index out of bounds";
            }
            return dust_sb_appendf(out, "        dust_rt_trap(\"%s\");\n",
                                   message);
        }
        case DUST_DIR_TERM_UNREACHABLE:
            return dust_sb_append_cstr(
                out, "        dust_rt_trap(\"unreachable code\");\n");
        case DUST_DIR_TERM_NONE:
        default:
            return false;
    }
}

static bool emit_dir_block(DustStrBuf *out, const DustDirProgram *program,
                           const DustDirFunction *fn,
                           const DustDirBlock *block, const bool *used) {
    size_t i;
    if (!dust_sb_appendf(out, "b%u: {\n", block->id)) {
        return false;
    }
    for (i = 0; i < block->inst_count; i++) {
        const DustDirInst *inst = &block->insts[i];
        if (inst->kind == DUST_DIR_INST_STORE) {
            if (!dust_sb_appendf(out, "        dust_l%u = ",
                                 inst->as.store.slot) ||
                !emit_dir_value(out, inst->as.store.value) ||
                !dust_sb_append_cstr(out, ";\n")) {
                return false;
            }
            continue;
        }
        if (inst->kind == DUST_DIR_INST_INDEX_STORE) {
            if (!dust_sb_appendf(
                    out,
                    "        (*dust_index_ptr_%s(dust_l%u.data, (uint64_t)(",
                    type_tag(inst->type), inst->as.index_store.slot) ||
                !emit_dir_value(out, inst->as.index_store.index) ||
                !dust_sb_appendf(out, "), %u)) = ",
                                 inst->as.index_store.array_len) ||
                !emit_dir_value(out, inst->as.index_store.value) ||
                !dust_sb_append_cstr(out, ";\n")) {
                return false;
            }
            continue;
        }
        if (inst->kind == DUST_DIR_INST_FIELD_STORE) {
            const DustHirStruct *st = dust_dir_find_struct(
                program, fn->slots[inst->as.field_store.slot].type.struct_id);
            if (st == NULL ||
                inst->as.field_store.field_index >= st->field_count) {
                return false;
            }
            if (!dust_sb_appendf(out, "        dust_l%u.f_%s = ",
                                 inst->as.field_store.slot,
                                 st->fields[inst->as.field_store.field_index]
                                     .name) ||
                !emit_dir_value(out, inst->as.field_store.value) ||
                !dust_sb_append_cstr(out, ";\n")) {
                return false;
            }
            continue;
        }
        {
            bool assigned = inst->result != DUST_DIR_NO_VALUE &&
                            inst->result < fn->value_count &&
                            used[inst->result];
            if (assigned) {
                if (!dust_sb_appendf(out, "        dust_v%u = ", inst->result)) {
                    return false;
                }
            } else {
                if (!dust_sb_append_cstr(out, "        (void)(")) return false;
            }
            if (!emit_dir_inst_expr(out, program, fn, inst)) return false;
            if (!dust_sb_append_cstr(out, assigned ? ";\n" : ");\n")) {
                return false;
            }
        }
    }
    if (!emit_dir_term(out, block)) return false;
    return dust_sb_append_cstr(out, "}\n");
}

static bool emit_dir_prototype(DustStrBuf *out, const DustDirFunction *fn) {
    size_t i;
    if (fn->is_extern) {
        if (!dust_sb_appendf(out, "extern %s %s(",
                             c_type_name(fn->return_type), fn->name)) {
            return false;
        }
        if (fn->param_count == 0) {
            if (!dust_sb_append_cstr(out, "void")) return false;
        } else {
            for (i = 0; i < fn->param_count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
                if (!dust_sb_append_cstr(out,
                                         c_type_name(fn->slots[i].type))) {
                    return false;
                }
            }
        }
        return dust_sb_append_cstr(out, ");\n");
    }
    if (!dust_sb_appendf(out, "static %s ", c_type_name(fn->return_type)) ||
        !emit_function_name(out, fn->name) ||
        !dust_sb_append_char(out, '(')) {
        return false;
    }
    if (fn->param_count == 0) {
        if (!dust_sb_append_cstr(out, "void")) return false;
    } else {
        for (i = 0; i < fn->param_count; i++) {
            if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
            if (!dust_sb_appendf(out, "%s dust_l%zu",
                                 c_type_name(fn->slots[i].type), i)) {
                return false;
            }
        }
    }
    return dust_sb_append_cstr(out, ");\n");
}

static bool emit_dir_function(DustStrBuf *out, const DustDirProgram *program,
                              const DustDirFunction *fn) {
    size_t n;
    if (fn->is_extern) {
        return true; /* declared in the prototype section only */
    }
    n = fn->value_count != 0 ? fn->value_count : 1;
    bool *used = (bool *)calloc(n, sizeof(*used));
    size_t i;
    if (used == NULL) {
        return false;
    }
    if (!dir_collect_uses(fn, used, n)) {
        free(used);
        return false;
    }
    if (!dust_sb_appendf(out, "static %s ", c_type_name(fn->return_type)) ||
        !emit_function_name(out, fn->name) ||
        !dust_sb_append_char(out, '(')) {
        free(used);
        return false;
    }
    if (fn->param_count == 0) {
        if (!dust_sb_append_cstr(out, "void")) {
            free(used);
            return false;
        }
    } else {
        for (i = 0; i < fn->param_count; i++) {
            if (i != 0 && !dust_sb_append_cstr(out, ", ")) {
                free(used);
                return false;
            }
            if (!dust_sb_appendf(out, "%s dust_l%zu",
                                 c_type_name(fn->slots[i].type), i)) {
                free(used);
                return false;
            }
        }
    }
    if (!dust_sb_append_cstr(out, ") {\n")) {
        free(used);
        return false;
    }
    for (i = fn->param_count; i < fn->slot_count; i++) {
        if (!dust_sb_appendf(out, "    %s dust_l%zu = {0};\n",
                             c_type_name(fn->slots[i].type), i)) {
            free(used);
            return false;
        }
    }
    for (i = 0; i < fn->value_count; i++) {
        if (used[i] && !dust_sb_appendf(out, "    %s dust_v%zu = {0};\n",
                                        c_type_name(fn->values[i].type), i)) {
            free(used);
            return false;
        }
    }
    for (i = 0; i < fn->slot_count; i++) {
        if (!dust_sb_appendf(out, "    (void)dust_l%zu;\n", i)) {
            free(used);
            return false;
        }
    }
    for (i = 0; i < fn->param_count; i++) {
        uint32_t value = fn->params[i].value;
        if (value < fn->value_count && used[value] &&
            !dust_sb_appendf(out, "    dust_v%u = dust_l%zu;\n", value, i)) {
            free(used);
            return false;
        }
    }
    if (!dust_sb_append_cstr(out, "    goto b0;\n")) {
        free(used);
        return false;
    }
    for (i = 0; i < fn->block_count; i++) {
        if (!emit_dir_block(out, program, fn, fn->blocks[i], used)) {
            free(used);
            return false;
        }
    }
    free(used);
    return dust_sb_append_cstr(out, "}\n\n");
}

static bool emit_dir_enum_defs(DustStrBuf *out,
                               const DustDirProgram *program) {
    size_t i;
    for (i = 0; i < program->enum_count; i++) {
        const DustHirEnum *en = &program->enums[i];
        size_t j;
        bool any_payload = false;
        if (!dust_sb_appendf(out, "typedef struct dust_enum_%zu {\n", i) ||
            !dust_sb_append_cstr(out, "    uint32_t tag;\n") ||
            !dust_sb_append_cstr(out, "    union {\n")) {
            return false;
        }
        for (j = 0; j < en->variant_count; j++) {
            const DustHirEnumVariant *variant = &en->variants[j];
            size_t k;
            if (variant->payload_count == 0) {
                continue;
            }
            any_payload = true;
            if (!dust_sb_appendf(out, "        struct {\n")) {
                return false;
            }
            for (k = 0; k < variant->payload_count; k++) {
                if (!dust_sb_appendf(out, "            %s f%zu;\n",
                                     c_type_name(variant->payload[k]), k)) {
                    return false;
                }
            }
            if (!dust_sb_appendf(out, "        } v%zu;\n", j)) {
                return false;
            }
        }
        if (!any_payload &&
            !dust_sb_append_cstr(out, "        unsigned char dust_empty;\n")) {
            return false;
        }
        if (!dust_sb_appendf(out, "    } payload;\n} dust_enum_%zu;\n", i) ||
            !dust_sb_appendf(
                out,
                "_Static_assert(offsetof(dust_enum_%zu, tag) == 0, "
                "\"dust_enum_%zu tag offset\");\n",
                i, i)) {
            return false;
        }
    }
    if (program->enum_count != 0 && !dust_sb_append_char(out, '\n')) {
        return false;
    }
    return true;
}

static bool emit_dir_struct_defs(DustStrBuf *out,
                                 const DustDirProgram *program) {
    size_t i;
    for (i = 0; i < program->struct_count; i++) {
        const DustHirStruct *st = &program->structs[i];
        size_t j;
        if (!dust_sb_appendf(out, "typedef struct dust_struct_%zu {\n", i)) {
            return false;
        }
        if (st->field_count == 0) {
            if (!dust_sb_append_cstr(out,
                                     "    unsigned char dust_empty;\n")) {
                return false;
            }
        }
        for (j = 0; j < st->field_count; j++) {
            if (!dust_sb_appendf(out, "    %s f_%s;\n",
                                 c_type_name(st->fields[j].type),
                                 st->fields[j].name)) {
                return false;
            }
        }
        if (!dust_sb_appendf(out, "} dust_struct_%zu;\n", i)) {
            return false;
        }
    }
    if (program->struct_count != 0 &&
        !dust_sb_append_char(out, '\n')) {
        return false;
    }
    return true;
}

static bool emit_dir_array_typedefs(DustStrBuf *out,
                                    const DustDirProgram *program) {
    ArrayTypeSet set;
    size_t i;
    memset(&set, 0, sizeof(set));
    for (i = 0; i < program->count; i++) {
        const DustDirFunction *fn = program->functions[i];
        size_t j;
        if (!array_set_add(&set, fn->return_type)) goto fail;
        for (j = 0; j < fn->slot_count; j++) {
            if (!array_set_add(&set, fn->slots[j].type)) goto fail;
        }
        for (j = 0; j < fn->value_count; j++) {
            if (!array_set_add(&set, fn->values[j].type)) goto fail;
        }
    }
    for (i = 0; i < set.count; i++) {
        DustSemType type = set.items[i];
        if (!dust_sb_appendf(out, "typedef struct { %s data[%u]; } %s;\n",
                             c_type_name(dust_sem_type_make(type.elem_kind)),
                             type.array_len, c_type_name(type))) {
            free(set.items);
            return false;
        }
    }
    if (set.count != 0 && !dust_sb_append_char(out, '\n')) {
        free(set.items);
        return false;
    }
    free(set.items);
    return true;
fail:
    free(set.items);
    return false;
}

static bool slice_set_add(ArrayTypeSet *set, DustSemType type) {
    size_t i;
    DustSemType *next;
    size_t new_cap;
    if (!dust_sem_type_is_slice(type)) return true;
    for (i = 0; i < set->count; i++) {
        if (set->items[i].elem_kind == type.elem_kind) return true;
    }
    if (set->count == set->cap) {
        new_cap = set->cap == 0 ? 4 : set->cap * 2;
        if (new_cap < set->cap) return false;
        next = dust_realloc_array(set->items, new_cap, sizeof(*set->items));
        if (next == NULL) return false;
        set->items = next;
        set->cap = new_cap;
    }
    set->items[set->count++] = type;
    return true;
}

static bool emit_dir_slice_defs(DustStrBuf *out,
                                const DustDirProgram *program) {
    ArrayTypeSet set;
    size_t i;
    memset(&set, 0, sizeof(set));
    for (i = 0; i < program->count; i++) {
        const DustDirFunction *fn = program->functions[i];
        size_t j;
        if (!slice_set_add(&set, fn->return_type)) goto fail;
        for (j = 0; j < fn->slot_count; j++) {
            if (!slice_set_add(&set, fn->slots[j].type)) goto fail;
        }
        for (j = 0; j < fn->value_count; j++) {
            if (!slice_set_add(&set, fn->values[j].type)) goto fail;
        }
    }
    for (i = 0; i < set.count; i++) {
        const char *elem = c_type_name(dust_sem_type_make(set.items[i].elem_kind));
        const char *tag = type_tag(dust_sem_type_make(set.items[i].elem_kind));
        if (!dust_sb_appendf(out,
            "typedef struct { %s *ptr; uintptr_t len; } dust_slice_%s;\n"
            "static inline %s *dust_slice_ptr_%s(%s *base, uintptr_t len, uint64_t index) {\n"
            "    if (index >= (uint64_t)len) dust_rt_trap(\"slice index out of bounds\");\n"
            "    return base + index;\n"
            "}\n"
            "static inline dust_slice_%s dust_slice_make_%s(%s *base, uintptr_t base_len, uintptr_t lo, uintptr_t hi) {\n"
            "    if (lo > hi || hi > base_len) dust_rt_trap(\"slice range out of bounds\");\n"
            "    return (dust_slice_%s){ base + lo, hi - lo };\n"
            "}\n",
            elem, tag, elem, tag, elem, tag, tag, elem, tag)) {
            free(set.items);
            return false;
        }
    }
    if (set.count != 0 && !dust_sb_append_char(out, '\n')) {
        free(set.items);
        return false;
    }
    free(set.items);
    return true;
fail:
    free(set.items);
    return false;
}

static bool dir_builtin_uses_allocator(DustBuiltin builtin) {
    switch (builtin) {
        case DUST_BUILTIN_BUF_NEW:
        case DUST_BUILTIN_BUF_PUSH:
        case DUST_BUILTIN_BUF_LEN:
        case DUST_BUILTIN_BUF_GET:
        case DUST_BUILTIN_BUF_SET:
        case DUST_BUILTIN_BUF_FREE:
        case DUST_BUILTIN_BUF_AS_STR:
            return true;
        default:
            return false;
    }
}

bool dust_codegen_dir_requires_allocator(const DustDirProgram *program) {
    size_t i, j, b;
    if (program == NULL) {
        return false;
    }
    for (i = 0; i < program->count; i++) {
        const DustDirFunction *fn = program->functions[i];
        if (fn == NULL) {
            continue;
        }
        if (fn->is_extern) {
            continue; /* extern signatures never allocate */
        }
        if (fn->return_type.kind == DUST_STYPE_BUF) {
            return true;
        }
        for (j = 0; j < fn->value_count; j++) {
            if (fn->values[j].type.kind == DUST_STYPE_BUF) {
                return true;
            }
        }
        for (j = 0; j < fn->slot_count; j++) {
            if (fn->slots[j].type.kind == DUST_STYPE_BUF) {
                return true;
            }
        }
        for (j = 0; j < fn->param_count; j++) {
            if (fn->params[j].type.kind == DUST_STYPE_BUF) {
                return true;
            }
        }
        for (b = 0; b < fn->block_count; b++) {
            const DustDirBlock *blk = fn->blocks[b];
            if (blk == NULL) {
                continue;
            }
            for (j = 0; j < blk->inst_count; j++) {
                const DustDirInst *inst = &blk->insts[j];
                if (inst->type.kind == DUST_STYPE_BUF) {
                    return true;
                }
                if (inst->kind == DUST_DIR_INST_CALL &&
                    inst->as.call.is_builtin &&
                    dir_builtin_uses_allocator(inst->as.call.builtin)) {
                    return true;
                }
            }
        }
    }
    return false;
}

static bool dir_builtin_requires_host(DustBuiltin builtin) {
    switch (builtin) {
        case DUST_BUILTIN_CAP_FS:
        case DUST_BUILTIN_CAP_ARGS:
        case DUST_BUILTIN_FS_READ_PRINT:
        case DUST_BUILTIN_FS_READ:
        case DUST_BUILTIN_FS_WRITE:
        case DUST_BUILTIN_ARGS_COUNT:
        case DUST_BUILTIN_ARGS_STR:
            return true;
        default:
            return false;
    }
}

bool dust_codegen_dir_requires_host(const DustDirProgram *program) {
    size_t i, b, j;
    if (program == NULL) {
        return false;
    }
    for (i = 0; i < program->count; i++) {
        const DustDirFunction *fn = program->functions[i];
        if (fn == NULL || fn->is_extern) {
            continue;
        }
        for (b = 0; b < fn->block_count; b++) {
            const DustDirBlock *blk = fn->blocks[b];
            if (blk == NULL) {
                continue;
            }
            for (j = 0; j < blk->inst_count; j++) {
                const DustDirInst *inst = &blk->insts[j];
                if (inst->kind == DUST_DIR_INST_CALL &&
                    inst->as.call.is_builtin &&
                    dir_builtin_requires_host(inst->as.call.builtin)) {
                    return true;
                }
            }
        }
    }
    return false;
}

static bool emit_dir_export_wrapper(DustStrBuf *out, const DustDirFunction *fn) {
    size_t i;
    if (!fn->is_export || fn->is_extern) {
        return true;
    }
    if (!dust_sb_appendf(out, "%s %s(", c_type_name(fn->return_type), fn->name)) {
        return false;
    }
    if (fn->param_count == 0) {
        if (!dust_sb_append_cstr(out, "void")) return false;
    } else {
        for (i = 0; i < fn->param_count; i++) {
            if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
            if (!dust_sb_appendf(out, "%s dust_l%zu",
                                 c_type_name(fn->slots[i].type), i)) {
                return false;
            }
        }
    }
    if (!dust_sb_append_cstr(out, ") {\n    ")) return false;
    if (fn->return_type.kind != DUST_STYPE_UNIT &&
        !dust_sb_append_cstr(out, "return ")) {
        return false;
    }
    if (!emit_function_name(out, fn->name) ||
        !dust_sb_append_char(out, '(')) return false;
    for (i = 0; i < fn->param_count; i++) {
        if (i != 0 && !dust_sb_append_cstr(out, ", ")) return false;
        if (!dust_sb_appendf(out, "dust_l%zu", i)) return false;
    }
    return dust_sb_append_cstr(out, ");\n}\n");
}

static bool emit_dir_unit(DustStrBuf *out, const DustDirProgram *program,
                          DustCodegenProfile profile, bool include_main) {
    const DustDirFunction *main_fn = NULL;
    size_t i;
    if (program == NULL || out == NULL) {
        return false;
    }
    for (i = 0; i < program->count; i++) {
        if (strcmp(program->functions[i]->name, "main") == 0) {
            main_fn = program->functions[i];
            break;
        }
    }
    if (include_main && main_fn == NULL) {
        return false;
    }
    if (!emit_prelude(out, profile) || !emit_helpers(out) ||
        !emit_handle_helpers(out) ||
        (profile != DUST_CODEGEN_PROFILE_CORE && !emit_buf_helpers(out)) ||
        !emit_index_helpers(out) || !emit_dir_enum_defs(out, program) ||
        !emit_dir_struct_defs(out, program) ||
        !emit_dir_array_typedefs(out, program) ||
        !emit_dir_slice_defs(out, program)) {
        return false;
    }
    for (i = 0; i < program->count; i++) {
        if (!emit_dir_prototype(out, program->functions[i])) {
            return false;
        }
    }
    if (!dust_sb_append_char(out, '\n')) return false;
    for (i = 0; i < program->count; i++) {
        if (!emit_dir_function(out, program, program->functions[i])) {
            return false;
        }
    }
    for (i = 0; i < program->count; i++) {
        if (!emit_dir_export_wrapper(out, program->functions[i])) {
            return false;
        }
    }
    if (!include_main) {
        return true;
    }
    if (profile == DUST_CODEGEN_PROFILE_HOST ||
        profile == DUST_CODEGEN_PROFILE_STD) {
        if (!dust_sb_append_cstr(out,
                "int main(int argc, char **argv) {\n"
                "    dust_rt_argc = argc;\n"
                "    dust_rt_argv = argv;\n")) {
            return false;
        }
    } else if (!dust_sb_append_cstr(out, "int main(void) {\n")) {
        return false;
    }
    if (main_fn->return_type.kind == DUST_STYPE_UNIT) {
        if (!dust_sb_append_cstr(out, "    dust_fn_main();\n    return 0;\n}\n")) {
            return false;
        }
    } else {
        if (!dust_sb_append_cstr(out, "    return (int)dust_fn_main();\n}\n")) {
            return false;
        }
    }
    return true;
}

bool dust_codegen_c11_dir_profile(const DustDirProgram *program,
                                  DustCodegenProfile profile,
                                  DustStrBuf *out) {
    return emit_dir_unit(out, program, profile, true);
}

/* Emit a translation unit without the C `main` wrapper. Intended for
 * `export fn` libraries linked by a C host program; no unexported symbol is
 * made visible because every Dust function remains `static`. */
bool dust_codegen_c11_dir_lib(const DustDirProgram *program, DustStrBuf *out) {
    return emit_dir_unit(out, program, DUST_CODEGEN_PROFILE_HOST, false);
}

bool dust_codegen_c11_dir(const DustDirProgram *program, DustStrBuf *out) {
    return dust_codegen_c11_dir_profile(program, DUST_CODEGEN_PROFILE_HOST,
                                        out);
}
