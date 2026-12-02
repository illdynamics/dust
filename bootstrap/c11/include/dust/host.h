#ifndef DUST_HOST_H
#define DUST_HOST_H

#include <stdbool.h>
#include <stddef.h>

/* Narrow POSIX host boundary used by the C11 seed. No shell invocation. */
bool dust_host_mkdir_p(const char *path);
bool dust_host_write_file(const char *path, const char *data, size_t len);
bool dust_host_rename(const char *from, const char *to);
void dust_host_remove(const char *path);
/* Runs argv directly with fork/execvp. Returns false on spawn failure or a
 * nonzero child status. */
bool dust_host_spawn(char *const argv[]);

/* Runs argv directly and reports the child's exit status when the process
 * terminated normally. Returns false only on spawn/wait failure. */
bool dust_host_run(char *const argv[], int *exit_code);

/* True if the path exists (file, directory, or other). */
bool dust_host_path_exists(const char *path);

/* Iterates regular files in dir whose names end with suffix (NULL = all).
 * Calls fn(path, ctx) for each; stops early if fn returns false. count (may be
 * NULL) receives the number of entries visited. Returns false on I/O error or
 * a callback failure. */
typedef bool (*DustHostFileFn)(const char *path, void *ctx);
bool dust_host_for_each_file(const char *dir, const char *suffix,
                             DustHostFileFn fn, void *ctx, size_t *count);

#endif
