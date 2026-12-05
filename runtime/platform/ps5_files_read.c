// Read-only PS5 file operations used by game assets and configuration.
// Writable save data and directory mutation belong to a separate adapter.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <ps5platform/libc.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "platform.h"

static int path_copy(const char *path, char out[PLAT_PATH_MAX]) {
    if (!path) return 0;
    size_t n = strlen(path);
    if (!n || n >= PLAT_PATH_MAX) return 0;
    for (size_t i = 0; i < n; i++) out[i] = path[i] == '\\' ? '/' : path[i];
    out[n] = 0;
    return 1;
}

int plat_file_exists(const char *path) {
    char p[PLAT_PATH_MAX];
    struct stat st;
    return path_copy(path, p) && !stat(p, &st) && S_ISREG(st.st_mode);
}

int plat_dir_exists(const char *path) {
    char p[PLAT_PATH_MAX];
    struct stat st;
    return path_copy(path, p) && !stat(p, &st) && S_ISDIR(st.st_mode);
}

int plat_full_path(const char *path, char *out, size_t cap) {
    char p[PLAT_PATH_MAX], cwd[PLAT_PATH_MAX];
    if (!cap || !path_copy(path, p)) return 0;
    if (p[0] == '/') return snprintf(out, cap, "%s", p) < (int)cap;
    if (!ps5_getcwd(cwd, sizeof cwd)) return 0;
    return snprintf(out, cap, "%s/%s", cwd, p) < (int)cap;
}

uint8_t *plat_file_read(const char *path, uint64_t *size) {
    char p[PLAT_PATH_MAX];
    if (!size || !path_copy(path, p)) return NULL;
    int fd = open(p, O_RDONLY);
    if (fd < 0) return NULL;
    struct stat st;
    uint8_t *data = NULL;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size < (1ll << 30)) {
        size_t length = (size_t)st.st_size;
        data = malloc(length + 1);
        size_t done = 0;
        while (data && done < length) {
            ssize_t got = read(fd, data + done, length - done);
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) break;
            done += (size_t)got;
        }
        if (data && done == length) data[length] = 0, *size = length;
        else free(data), data = NULL;
    }
    close(fd);
    return data;
}

int64_t plat_file_size(const char *path) {
    char p[PLAT_PATH_MAX];
    struct stat st;
    return path_copy(path, p) && !stat(p, &st) && S_ISREG(st.st_mode) ? (int64_t)st.st_size : -1;
}

int plat_file_list(const char *dir, const char *ext, int (*cb)(const char *, void *), void *ctx) {
    char p[PLAT_PATH_MAX];
    if (!ext || !cb || !path_copy(dir, p)) return 0;
    DIR *d = ps5_opendir(p); // the console's normal opendir refuses title directory enumeration
    if (!d) return 0;
    size_t suffix = strlen(ext);
    for (struct dirent *e; (e = ps5_readdir(d));) {
        size_t n = strlen(e->d_name);
        if (e->d_name[0] == '.' || n < suffix || strcmp(e->d_name + n - suffix, ext)) continue;
        if (!cb(e->d_name, ctx)) break;
    }
    ps5_closedir(d);
    return 1;
}

// As in the Linux adapter, descriptor zero is represented by the non-NULL
// pointer value one. Callers cannot dereference PlatFile.
static int fd_of(PlatFile *f) { return (int)(intptr_t)f - 1; }

PlatFile *plat_file_open(const char *path) {
    char p[PLAT_PATH_MAX];
    if (!path_copy(path, p)) return NULL;
    int fd = open(p, O_RDONLY);
    return fd < 0 ? NULL : (PlatFile *)(intptr_t)(fd + 1);
}

void plat_file_close(PlatFile *f) { if (f) close(fd_of(f)); }

int64_t plat_file_pread(PlatFile *f, void *buf, uint32_t n, uint64_t off) {
    if (!f || off > INT64_MAX) return -1;
    ssize_t got;
    do got = pread(fd_of(f), buf, n, (off_t)off); while (got < 0 && errno == EINTR);
    return got >= 0 ? got : errno == EFAULT ? -2 : -1;
}

int plat_file_id(PlatFile *f, PlatFileId *out) {
    if (!f || !out) return 0;
    struct stat st;
    if (fstat(fd_of(f), &st)) return 0;
    *out = (PlatFileId){(uint64_t)st.st_dev, (uint64_t)st.st_ino, (uint64_t)st.st_size,
                        (uint64_t)st.st_mtim.tv_sec * UINT64_C(1000000000) + (uint64_t)st.st_mtim.tv_nsec,
                        (uint64_t)st.st_ctim.tv_sec * UINT64_C(1000000000) + (uint64_t)st.st_ctim.tv_nsec};
    return 1;
}

const void *plat_file_map(PlatFile *f) {
    if (!f) return NULL;
    struct stat st;
    if (fstat(fd_of(f), &st) || st.st_size <= 0 || (uint64_t)st.st_size > SIZE_MAX) return NULL;
    void *p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_SHARED, fd_of(f), 0);
    return p == MAP_FAILED ? NULL : p;
}
#endif
