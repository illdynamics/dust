#include <dust/host.h>
#include <dust/util.h>

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static bool path_is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

bool dust_host_mkdir_p(const char *path) {
    char *copy;
    size_t len;
    size_t i;
    if (path == NULL || path[0] == '\0') {
        return true;
    }
    if (path_is_dir(path)) {
        return true;
    }
    len = strlen(path);
    copy = dust_strndup(path, len);
    if (copy == NULL) {
        return false;
    }
    for (i = 1; i < len; i++) {
        if (copy[i] == '/') {
            copy[i] = '\0';
            if (copy[0] != '\0' && !path_is_dir(copy)) {
                if (mkdir(copy, 0777) != 0 && errno != EEXIST) {
                    free(copy);
                    return false;
                }
            }
            copy[i] = '/';
        }
    }
    if (!path_is_dir(copy) && mkdir(copy, 0777) != 0 && errno != EEXIST) {
        free(copy);
        return false;
    }
    free(copy);
    return true;
}

bool dust_host_write_file(const char *path, const char *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return false;
    }
    if (len != 0 && fwrite(data, 1, len, f) != len) {
        (void)fclose(f);
        return false;
    }
    return fclose(f) == 0;
}

bool dust_host_rename(const char *from, const char *to) {
    return rename(from, to) == 0;
}

void dust_host_remove(const char *path) {
    if (path != NULL) {
        (void)unlink(path);
    }
}

bool dust_host_run(char *const argv[], int *exit_code) {
    pid_t pid;
    int status;
    if (argv == NULL || argv[0] == NULL) {
        return false;
    }
    pid = fork();
    if (pid < 0) {
        return false;
    }
    if (pid == 0) {
        execvp(argv[0], argv);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return false;
        }
    }
    if (!WIFEXITED(status)) {
        if (exit_code != NULL) {
            *exit_code = 128;
        }
        return false;
    }
    if (exit_code != NULL) {
        *exit_code = WEXITSTATUS(status);
    }
    return true;
}

bool dust_host_spawn(char *const argv[]) {
    int code = 0;
    return dust_host_run(argv, &code) && code == 0;
}

bool dust_host_path_exists(const char *path) {
    struct stat st;
    return path != NULL && stat(path, &st) == 0;
}

bool dust_host_for_each_file(const char *dir, const char *suffix,
                             DustHostFileFn fn, void *ctx, size_t *count) {
    DIR *d;
    struct dirent *ent;
    size_t seen = 0;
    size_t suffix_len = suffix != NULL ? strlen(suffix) : 0;
    bool ok = true;
    if (dir == NULL || fn == NULL) {
        return false;
    }
    d = opendir(dir);
    if (d == NULL) {
        return false;
    }
    while ((ent = readdir(d)) != NULL) {
        char *path;
        size_t dir_len = strlen(dir);
        size_t name_len;
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        name_len = strlen(ent->d_name);
        if (suffix != NULL &&
            (name_len < suffix_len ||
             strcmp(ent->d_name + name_len - suffix_len, suffix) != 0)) {
            continue;
        }
        path = (char *)malloc(dir_len + name_len + 2);
        if (path == NULL) {
            ok = false;
            break;
        }
        memcpy(path, dir, dir_len);
        if (dir_len != 0 && dir[dir_len - 1] != '/') {
            path[dir_len] = '/';
            dir_len++;
        }
        memcpy(path + dir_len, ent->d_name, name_len + 1);
        seen++;
        if (!fn(path, ctx)) {
            ok = false;
            free(path);
            break;
        }
        free(path);
    }
    (void)closedir(d);
    if (count != NULL) {
        *count = seen;
    }
    return ok;
}
