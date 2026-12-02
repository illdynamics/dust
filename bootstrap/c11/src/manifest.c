#include <dust/manifest.h>
#include <dust/source.h>
#include <dust/util.h>

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum ManifestSection {
    MANIFEST_SEC_NONE = 0,
    MANIFEST_SEC_PACKAGE,
    MANIFEST_SEC_TARGETS,
    MANIFEST_SEC_UNKNOWN
} ManifestSection;

typedef struct ManifestParser {
    const char *bytes;
    size_t len;
    size_t line;
    ManifestSection section;
    DustManifest *m;
    DustManifestError *error;
    bool seen_package;
    bool seen_targets;
    bool seen_name;
    bool seen_version;
    bool seen_edition;
    bool seen_profile;
    bool seen_main;
    bool seen_tests;
} ManifestParser;

static bool parser_fail(ManifestParser *p, size_t line, size_t column,
                        const char *fmt, ...) {
    va_list args;
    if (p->error != NULL) {
        p->error->kind = DUST_MANIFEST_ERR_PARSE;
        p->error->line = line;
        p->error->column = column;
        va_start(args, fmt);
        (void)vsnprintf(p->error->message, sizeof(p->error->message), fmt, args);
        va_end(args);
    }
    return false;
}

static bool parser_oom(ManifestParser *p) {
    return parser_fail(p, 0, 0, "out of memory while parsing manifest");
}

static bool is_space(char c) {
    return c == ' ' || c == '\t';
}

static void skip_space(const char *s, size_t *i, size_t end) {
    while (*i < end && is_space(s[*i])) {
        (*i)++;
    }
}

static bool is_ident_start(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

static bool is_ident_continue(char c) {
    return is_ident_start(c) || (c >= '0' && c <= '9') || c == '-';
}

bool dust_manifest_valid_name(const char *name) {
    size_t i;
    size_t len;
    if (name == NULL) {
        return false;
    }
    len = strlen(name);
    if (len == 0 || len > 64 || !is_ident_start(name[0])) {
        return false;
    }
    for (i = 1; i < len; i++) {
        if (!is_ident_continue(name[i]) || name[i] == '-') {
            /* Package names use Dust identifiers, not TOML bare-key syntax. */
            if (!((name[i] >= 'A' && name[i] <= 'Z') ||
                  (name[i] >= 'a' && name[i] <= 'z') ||
                  (name[i] >= '0' && name[i] <= '9') || name[i] == '_')) {
                return false;
            }
        }
    }
    return true;
}

static bool parse_string(ManifestParser *p, const char *s, size_t *i,
                         size_t end, char **out) {
    DustStrBuf sb;
    size_t start_col = *i + 1;
    char *result;
    dust_sb_init(&sb);
    if (*i >= end || s[*i] != '"') {
        dust_sb_free(&sb);
        return parser_fail(p, p->line, start_col, "expected a quoted string");
    }
    (*i)++;
    while (*i < end) {
        unsigned char c = (unsigned char)s[*i];
        if (c == (unsigned char)'"') {
            (*i)++;
            result = dust_sb_detach(&sb);
            if (result == NULL) {
                result = dust_strndup("", 0);
            }
            if (result == NULL) {
                return parser_oom(p);
            }
            *out = result;
            return true;
        }
        if (c == (unsigned char)'\\') {
            char esc;
            if (*i + 1 >= end) {
                dust_sb_free(&sb);
                return parser_fail(p, p->line, *i + 1,
                                   "unterminated escape sequence");
            }
            esc = s[*i + 1];
            switch (esc) {
                case '"': c = (unsigned char)'"'; break;
                case '\\': c = (unsigned char)'\\'; break;
                case 'n': c = (unsigned char)'\n'; break;
                case 't': c = (unsigned char)'\t'; break;
                case 'r': c = (unsigned char)'\r'; break;
                default:
                    dust_sb_free(&sb);
                    return parser_fail(p, p->line, *i + 1,
                                       "unsupported escape '\\%c'", esc);
            }
            if (!dust_sb_append_char(&sb, (char)c)) {
                dust_sb_free(&sb);
                return parser_oom(p);
            }
            *i += 2;
            continue;
        }
        if (c < 0x20U) {
            dust_sb_free(&sb);
            return parser_fail(p, p->line, *i + 1,
                               "control character in string");
        }
        if (!dust_sb_append_char(&sb, (char)c)) {
            dust_sb_free(&sb);
            return parser_oom(p);
        }
        (*i)++;
    }
    dust_sb_free(&sb);
    return parser_fail(p, p->line, start_col, "unterminated string");
}

static void free_string_list(char **items, size_t count) {
    size_t i;
    for (i = 0; i < count; i++) {
        free(items[i]);
    }
    free(items);
}

static bool parse_string_array(ManifestParser *p, const char *s, size_t *i,
                               size_t end, char ***out_items,
                               size_t *out_count) {
    void **items = NULL;
    size_t count = 0;
    size_t cap = 0;
    if (*i >= end || s[*i] != '[') {
        return parser_fail(p, p->line, *i + 1, "expected an array of strings");
    }
    (*i)++;
    skip_space(s, i, end);
    if (*i < end && s[*i] == ']') {
        (*i)++;
        *out_items = NULL;
        *out_count = 0;
        return true;
    }
    for (;;) {
        char *item = NULL;
        skip_space(s, i, end);
        if (!parse_string(p, s, i, end, &item)) {
            free_string_list((char **)items, count);
            return false;
        }
        if (!dust_ptr_append(&items, &count, &cap, item)) {
            free(item);
            free_string_list((char **)items, count);
            return parser_oom(p);
        }
        skip_space(s, i, end);
        if (*i < end && s[*i] == ',') {
            (*i)++;
            continue;
        }
        if (*i < end && s[*i] == ']') {
            (*i)++;
            break;
        }
        free_string_list((char **)items, count);
        return parser_fail(p, p->line, *i + 1,
                           "expected ',' or ']' in string array");
    }
    *out_items = (char **)items;
    *out_count = count;
    return true;
}

static bool skip_value(ManifestParser *p, const char *s, size_t *i,
                       size_t end) {
    skip_space(s, i, end);
    if (*i >= end || s[*i] == '#') {
        return parser_fail(p, p->line, *i + 1, "expected a value");
    }
    if (s[*i] == '"') {
        char *discard = NULL;
        if (!parse_string(p, s, i, end, &discard)) {
            return false;
        }
        free(discard);
        return true;
    }
    if (s[*i] == '[') {
        char **items = NULL;
        size_t count = 0;
        if (!parse_string_array(p, s, i, end, &items, &count)) {
            return false;
        }
        free_string_list(items, count);
        return true;
    }
    while (*i < end && !is_space(s[*i]) && s[*i] != '#') {
        (*i)++;
    }
    return true;
}

static bool finish_line(ManifestParser *p, const char *s, size_t *i,
                        size_t end) {
    skip_space(s, i, end);
    if (*i < end && s[*i] != '#') {
        return parser_fail(p, p->line, *i + 1,
                           "unexpected characters after value");
    }
    return true;
}

static bool parse_section(ManifestParser *p, const char *s, size_t *i,
                          size_t end) {
    size_t start;
    size_t stop;
    size_t column = *i + 1;
    (*i)++;
    start = *i;
    while (*i < end && s[*i] != ']') {
        (*i)++;
    }
    if (*i >= end) {
        return parser_fail(p, p->line, column, "unterminated section header");
    }
    stop = *i;
    (*i)++;
    while (start < stop && is_space(s[start])) {
        start++;
    }
    while (stop > start && is_space(s[stop - 1])) {
        stop--;
    }
    if (start == stop) {
        return parser_fail(p, p->line, column, "empty section name");
    }
    if (!finish_line(p, s, i, end)) {
        return false;
    }
    if (stop - start == 7 && memcmp(s + start, "package", 7) == 0) {
        if (p->seen_package) {
            return parser_fail(p, p->line, column,
                               "duplicate [package] section");
        }
        p->seen_package = true;
        p->section = MANIFEST_SEC_PACKAGE;
        return true;
    }
    if (stop - start == 7 && memcmp(s + start, "targets", 7) == 0) {
        if (p->seen_targets) {
            return parser_fail(p, p->line, column,
                               "duplicate [targets] section");
        }
        p->seen_targets = true;
        p->section = MANIFEST_SEC_TARGETS;
        return true;
    }
    p->section = MANIFEST_SEC_UNKNOWN;
    return true;
}

static bool parse_package_key(ManifestParser *p, const char *s, size_t *i,
                              size_t end, const char *key) {
    char **slot = NULL;
    bool *seen = NULL;
    char *value = NULL;
    if (strcmp(key, "name") == 0) {
        slot = &p->m->name;
        seen = &p->seen_name;
    } else if (strcmp(key, "version") == 0) {
        slot = &p->m->version;
        seen = &p->seen_version;
    } else if (strcmp(key, "edition") == 0) {
        slot = &p->m->edition;
        seen = &p->seen_edition;
    } else if (strcmp(key, "profile") == 0) {
        slot = &p->m->profile;
        seen = &p->seen_profile;
    } else {
        bool ok = skip_value(p, s, i, end);
        return ok && finish_line(p, s, i, end);
    }
    if (*seen) {
        return parser_fail(p, p->line, 1, "duplicate package key '%s'", key);
    }
    if (!parse_string(p, s, i, end, &value)) {
        return false;
    }
    *slot = value;
    *seen = true;
    return finish_line(p, s, i, end);
}

static bool parse_targets_key(ManifestParser *p, const char *s, size_t *i,
                              size_t end, const char *key) {
    if (strcmp(key, "main") == 0) {
        char *value = NULL;
        if (p->seen_main) {
            return parser_fail(p, p->line, 1, "duplicate targets key 'main'");
        }
        if (!parse_string(p, s, i, end, &value)) {
            return false;
        }
        p->m->main_path = value;
        p->seen_main = true;
        return finish_line(p, s, i, end);
    }
    if (strcmp(key, "tests") == 0) {
        if (p->seen_tests) {
            return parser_fail(p, p->line, 1, "duplicate targets key 'tests'");
        }
        if (!parse_string_array(p, s, i, end, &p->m->test_paths,
                                &p->m->test_count)) {
            return false;
        }
        p->seen_tests = true;
        return finish_line(p, s, i, end);
    }
    {
        bool ok = skip_value(p, s, i, end);
        return ok && finish_line(p, s, i, end);
    }
}

static bool parse_manifest_line(ManifestParser *p, const char *s, size_t end) {
    size_t i = 0;
    size_t key_start;
    size_t key_end;
    char *key;
    skip_space(s, &i, end);
    if (i >= end || s[i] == '#') {
        return true;
    }
    if (s[i] == '[') {
        return parse_section(p, s, &i, end);
    }
    if (p->section == MANIFEST_SEC_NONE) {
        return parser_fail(p, p->line, i + 1,
                           "key outside [package] or [targets]");
    }
    if (!is_ident_start(s[i])) {
        return parser_fail(p, p->line, i + 1, "expected a key name");
    }
    key_start = i;
    while (i < end && is_ident_continue(s[i])) {
        i++;
    }
    key_end = i;
    skip_space(s, &i, end);
    if (i >= end || s[i] != '=') {
        return parser_fail(p, p->line, i + 1, "expected '=' after key");
    }
    i++;
    skip_space(s, &i, end);
    key = dust_strndup(s + key_start, key_end - key_start);
    if (key == NULL) {
        return parser_oom(p);
    }
    if (p->section == MANIFEST_SEC_UNKNOWN) {
        bool ok = skip_value(p, s, &i, end);
        free(key);
        return ok && finish_line(p, s, &i, end);
    }
    if (p->section == MANIFEST_SEC_PACKAGE) {
        bool ok = parse_package_key(p, s, &i, end, key);
        free(key);
        return ok;
    }
    {
        bool ok = parse_targets_key(p, s, &i, end, key);
        free(key);
        return ok;
    }
}

static bool valid_relative_path(const char *path) {
    const char *seg;
    size_t i;
    if (path == NULL || path[0] == '\0') {
        return false;
    }
    if (path[0] == '/' || path[0] == '~') {
        return false;
    }
    for (i = 0; path[i] != '\0'; i++) {
        if ((unsigned char)path[i] < 0x20U) {
            return false;
        }
    }
    seg = path;
    for (;;) {
        const char *slash = strchr(seg, '/');
        size_t n = slash != NULL ? (size_t)(slash - seg) : strlen(seg);
        if (n == 0) {
            return false; /* leading, doubled, or trailing slash */
        }
        if (n == 2 && seg[0] == '.' && seg[1] == '.') {
            return false; /* no project escape */
        }
        if (slash == NULL) {
            break;
        }
        seg = slash + 1;
    }
    return true;
}

static bool valid_profile(const char *profile) {
    return strcmp(profile, "host") == 0 || strcmp(profile, "core") == 0 ||
           strcmp(profile, "alloc") == 0;
}

void dust_manifest_init(DustManifest *manifest) {
    if (manifest != NULL) {
        memset(manifest, 0, sizeof(*manifest));
    }
}

void dust_manifest_free(DustManifest *manifest) {
    size_t i;
    if (manifest == NULL) {
        return;
    }
    free(manifest->name);
    free(manifest->version);
    free(manifest->edition);
    free(manifest->profile);
    free(manifest->main_path);
    for (i = 0; i < manifest->test_count; i++) {
        free(manifest->test_paths[i]);
    }
    free(manifest->test_paths);
    memset(manifest, 0, sizeof(*manifest));
}

bool dust_manifest_parse(const char *path, const char *bytes, size_t len,
                         DustManifest *out, DustManifestError *error) {
    ManifestParser p;
    DustManifest parsed;
    size_t offset = 0;
    size_t line = 1;
    size_t bad = 0;
    (void)path;
    if (error != NULL) {
        memset(error, 0, sizeof(*error));
        error->kind = DUST_MANIFEST_ERR_PARSE;
    }
    if (out == NULL) {
        return false;
    }
    dust_manifest_init(out);
    if (bytes == NULL && len != 0) {
        return parser_fail(&p, 0, 0, "manifest bytes are NULL");
    }
    if (len > DUST_MAX_MANIFEST_BYTES) {
        return parser_fail(&p, 0, 0, "manifest exceeds %llu bytes",
                           (unsigned long long)DUST_MAX_MANIFEST_BYTES);
    }
    if (memchr(bytes, '\0', len) != NULL) {
        return parser_fail(&p, 0, 0, "manifest contains a NUL byte");
    }
    if (!dust_utf8_validate(bytes, len, &bad)) {
        return parser_fail(&p, 0, 0,
                           "manifest is not valid UTF-8 (byte offset %zu)",
                           bad);
    }
    dust_manifest_init(&parsed);
    memset(&p, 0, sizeof(p));
    p.bytes = bytes;
    p.len = len;
    p.line = 1;
    p.m = &parsed;
    p.error = error;
    if (len >= 3 && (unsigned char)bytes[0] == 0xEFU &&
        (unsigned char)bytes[1] == 0xBBU &&
        (unsigned char)bytes[2] == 0xBFU) {
        offset = 3;
    }
    while (offset < len) {
        size_t start = offset;
        size_t end;
        p.line = line;
        while (offset < len && bytes[offset] != '\n' && bytes[offset] != '\r') {
            offset++;
        }
        end = offset;
        if (offset < len) {
            if (bytes[offset] == '\r' && offset + 1 < len &&
                bytes[offset + 1] == '\n') {
                offset += 2;
            } else {
                offset++;
            }
        }
        if (!parse_manifest_line(&p, bytes + start, end - start)) {
            dust_manifest_free(&parsed);
            return false;
        }
        line++;
    }
    p.line = line;
    if (!p.seen_package) {
        dust_manifest_free(&parsed);
        return parser_fail(&p, 1, 1, "missing [package] section");
    }
    if (!p.seen_name || parsed.name[0] == '\0') {
        dust_manifest_free(&parsed);
        return parser_fail(&p, 1, 1, "missing required package.name");
    }
    if (!dust_manifest_valid_name(parsed.name)) {
        dust_manifest_free(&parsed);
        return parser_fail(&p, 1, 1,
                           "package.name must be a Dust identifier "
                           "(1..64 chars: A-Z a-z 0-9 _)");
    }
    if (!p.seen_version || parsed.version[0] == '\0') {
        dust_manifest_free(&parsed);
        return parser_fail(&p, 1, 1, "missing required package.version");
    }
    if (!p.seen_profile) {
        parsed.profile = dust_strndup("host", 4);
        if (parsed.profile == NULL) {
            dust_manifest_free(&parsed);
            return parser_oom(&p);
        }
    }
    if (!valid_profile(parsed.profile)) {
        dust_manifest_free(&parsed);
        return parser_fail(&p, 1, 1,
                           "package.profile must be host, core, or alloc");
    }
    if (!p.seen_main || parsed.main_path[0] == '\0') {
        dust_manifest_free(&parsed);
        return parser_fail(&p, 1, 1, "missing required targets.main");
    }
    if (!valid_relative_path(parsed.main_path)) {
        dust_manifest_free(&parsed);
        return parser_fail(&p, 1, 1,
                           "targets.main must be a project-relative path "
                           "without '..'");
    }
    for (bad = 0; bad < parsed.test_count; bad++) {
        if (!valid_relative_path(parsed.test_paths[bad])) {
            dust_manifest_free(&parsed);
            return parser_fail(&p, 1, 1,
                               "targets.tests entries must be "
                               "project-relative paths without '..'");
        }
    }
    *out = parsed;
    return true;
}

bool dust_manifest_load_file(const char *path, DustManifest *out,
                             DustManifestError *error) {
    FILE *f;
    DustStrBuf sb;
    unsigned char chunk[4096];
    size_t n;
    bool ok;
    if (error != NULL) {
        memset(error, 0, sizeof(*error));
        error->kind = DUST_MANIFEST_ERR_IO;
    }
    if (path == NULL || out == NULL) {
        if (error != NULL) {
            (void)snprintf(error->message, sizeof(error->message),
                           "invalid manifest path");
        }
        return false;
    }
    f = fopen(path, "rb");
    if (f == NULL) {
        if (error != NULL) {
            (void)snprintf(error->message, sizeof(error->message),
                           "cannot read manifest '%s': %s", path,
                           strerror(errno));
        }
        return false;
    }
    dust_sb_init(&sb);
    while ((n = fread(chunk, 1, sizeof(chunk), f)) != 0) {
        if (sb.len > DUST_MAX_MANIFEST_BYTES - n) {
            (void)fclose(f);
            dust_sb_free(&sb);
            if (error != NULL) {
                (void)snprintf(error->message, sizeof(error->message),
                               "manifest exceeds %llu bytes",
                               (unsigned long long)DUST_MAX_MANIFEST_BYTES);
            }
            return false;
        }
        if (!dust_sb_append_mem(&sb, (const char *)chunk, n)) {
            (void)fclose(f);
            dust_sb_free(&sb);
            if (error != NULL) {
                (void)snprintf(error->message, sizeof(error->message),
                               "out of memory while reading manifest");
            }
            return false;
        }
    }
    if (ferror(f)) {
        (void)fclose(f);
        dust_sb_free(&sb);
        if (error != NULL) {
            (void)snprintf(error->message, sizeof(error->message),
                           "error reading manifest '%s'", path);
        }
        return false;
    }
    if (fclose(f) != 0) {
        dust_sb_free(&sb);
        if (error != NULL) {
            (void)snprintf(error->message, sizeof(error->message),
                           "error closing manifest '%s'", path);
        }
        return false;
    }
    ok = dust_manifest_parse(path, sb.data != NULL ? sb.data : "", sb.len, out,
                             error);
    dust_sb_free(&sb);
    return ok;
}

char *dust_manifest_resolve_path(const char *manifest_path,
                                 const char *relative) {
    const char *slash;
    size_t base_len;
    size_t rel_len;
    char *result;
    if (manifest_path == NULL || !valid_relative_path(relative)) {
        return NULL;
    }
    slash = strrchr(manifest_path, '/');
    base_len = slash != NULL ? (size_t)(slash - manifest_path) + 1 : 0;
    rel_len = strlen(relative);
    result = dust_alloc_array(base_len + rel_len + 1, 1);
    if (result == NULL) {
        return NULL;
    }
    if (base_len != 0) {
        memcpy(result, manifest_path, base_len);
    }
    memcpy(result + base_len, relative, rel_len + 1);
    return result;
}
