#ifndef DUST_MANIFEST_H
#define DUST_MANIFEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DUST_MAX_MANIFEST_BYTES (UINT64_C(64) * UINT64_C(1024))

typedef struct DustManifest {
    char *name;
    char *version;
    char *edition;      /* optional */
    char *profile;      /* host (default), core, alloc */
    char *main_path;    /* relative to the manifest directory */
    char **test_paths;  /* relative to the manifest directory */
    size_t test_count;
} DustManifest;

typedef enum DustManifestErrorKind {
    DUST_MANIFEST_ERR_NONE = 0,
    DUST_MANIFEST_ERR_PARSE,
    DUST_MANIFEST_ERR_IO
} DustManifestErrorKind;

typedef struct DustManifestError {
    DustManifestErrorKind kind;
    size_t line;   /* 1-based; 0 when not tied to a line */
    size_t column; /* 1-based; 0 when not tied to a column */
    char message[192];
} DustManifestError;

void dust_manifest_init(DustManifest *manifest);
void dust_manifest_free(DustManifest *manifest);

/* Dust identifier rules used by package names and `create`. */
bool dust_manifest_valid_name(const char *name);

/* Parses a small, dependency-free TOML subset:
 *   [package] name/version/edition/profile (strings)
 *   [targets] main (string), tests (array of strings)
 * Unknown keys are reserved and ignored. Comments and CRLF are supported.
 * Paths must be project-relative (no absolute paths, no `..` component). */
bool dust_manifest_parse(const char *path, const char *bytes, size_t len,
                         DustManifest *out, DustManifestError *error);
bool dust_manifest_load_file(const char *path, DustManifest *out,
                             DustManifestError *error);

/* Joins a manifest path with a validated relative target path. The result is
 * heap-allocated and uses no shell or environment expansion. Returns NULL on
 * allocation failure or an absolute/unsafe relative path. */
char *dust_manifest_resolve_path(const char *manifest_path,
                                 const char *relative);

#endif
