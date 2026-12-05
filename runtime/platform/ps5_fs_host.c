// PS5 host filesystem operations for the guest's save-data bridge.
// Requires a writable title path; directory durability needs console testing.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <ps5platform/libc.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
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

static int fs_err(int error) {
    switch (error) {
    case ENOENT: case ENOTDIR: return PLAT_FS_NOT_FOUND;
    case EEXIST: return PLAT_FS_EXISTS;
    case ENOTEMPTY: return PLAT_FS_NOT_EMPTY;
    case EBUSY: case ETXTBSY: return PLAT_FS_BUSY;
    default: return PLAT_FS_ERROR;
    }
}

static int kind_of(mode_t mode) {
    return S_ISLNK(mode) ? PLAT_FS_LINK : S_ISDIR(mode) ? PLAT_FS_DIR : PLAT_FS_FILE;
}

// Some PS5 libc mounts accept stat but reject lstat, or return incomplete
// type bits through lstat. Keep link detection when it works; use stat for
// ordinary entries, as the read-only PS5 file adapter already does.
static int entry_stat(const char *path, struct stat *st) {
    if (!lstat(path, st)) {
        if (S_ISLNK(st->st_mode)) return 0;
        struct stat plain;
        if (!stat(path, &plain)) *st = plain;
        return 0;
    }
    return stat(path, st);
}

int plat_fs_kind(const char *path) {
    char p[PLAT_PATH_MAX];
    struct stat st;
    return path_copy(path, p) && !entry_stat(p, &st) ? kind_of(st.st_mode) : PLAT_FS_MISSING;
}

int plat_fs_mkdir(const char *path) {
    char p[PLAT_PATH_MAX];
    return path_copy(path, p) ? (mkdir(p, 0755) ? fs_err(errno) : PLAT_FS_OK) : PLAT_FS_ERROR;
}

int plat_fs_rmdir(const char *path) {
    char p[PLAT_PATH_MAX];
    if (!path_copy(path, p)) return PLAT_FS_ERROR;
    struct stat st;
    if (!entry_stat(p, &st) && S_ISLNK(st.st_mode))
        return unlink(p) ? fs_err(errno) : PLAT_FS_OK;
    return rmdir(p) ? fs_err(errno) : PLAT_FS_OK;
}

int plat_fs_unlink(const char *path) {
    char p[PLAT_PATH_MAX];
    return path_copy(path, p) ? (unlink(p) ? fs_err(errno) : PLAT_FS_OK) : PLAT_FS_ERROR;
}

void plat_fs_sync_dir(const char *path) {
    char p[PLAT_PATH_MAX];
    if (!path_copy(path, p)) return;
    int fd = open(p, O_RDONLY | O_DIRECTORY);
    if (fd >= 0) { fsync(fd); close(fd); }
}

static void sync_parent(const char *path) {
    char p[PLAT_PATH_MAX];
    if (!path_copy(path, p)) return;
    char *slash = strrchr(p, '/');
    if (!slash) strcpy(p, ".");
    else if (slash == p) slash[1] = 0;
    else *slash = 0;
    plat_fs_sync_dir(p);
}

int plat_fs_rename(const char *from, const char *to, int durable) {
    char src[PLAT_PATH_MAX], dst[PLAT_PATH_MAX];
    if (!path_copy(from, src) || !path_copy(to, dst)) return PLAT_FS_ERROR;
    // The SDK has no rename-no-replace primitive. This check may race a
    // second writer; the title must serialize save mutations until tested.
    struct stat st;
    if (!entry_stat(dst, &st)) return PLAT_FS_EXISTS;
    if (errno != ENOENT) return fs_err(errno);
    if (rename(src, dst)) return fs_err(errno);
    if (durable) { sync_parent(src); sync_parent(dst); }
    return PLAT_FS_OK;
}

int plat_fs_link(const char *existing, const char *path) {
    // This PS5 libc's link import resolves to a null PLT target. The save
    // transaction code copies the file when hard linking is unavailable.
    (void)existing;
    (void)path;
    return PLAT_FS_ERROR;
}

int plat_fs_links(const char *path) {
    char p[PLAT_PATH_MAX];
    struct stat st;
    return path_copy(path, p) && !stat(p, &st) ? (int)st.st_nlink : 0;
}

void plat_fs_busy_reason(const char *dir, char *out, size_t cap) {
    (void)dir;
    if (cap) out[0] = 0;
}

int plat_fs_list(const char *dir,
                 int (*cb)(const char *, int, uint64_t, void *), void *ctx) {
    char base[PLAT_PATH_MAX];
    if (!cb || !path_copy(dir, base)) return PLAT_FS_ERROR;
    DIR *d = ps5_opendir(base);
    if (!d) return fs_err(errno);
    size_t length = strlen(base);
    for (struct dirent *e; (e = ps5_readdir(d));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char child[PLAT_PATH_MAX];
        int used = snprintf(child, sizeof child, "%s%s%s", base,
                            length && base[length - 1] == '/' ? "" : "/", e->d_name);
        if (used < 0 || used >= (int)sizeof child) continue;
        struct stat st;
        if (entry_stat(child, &st)) continue;
        int kind = kind_of(st.st_mode);
        if (!cb(e->d_name, kind, kind == PLAT_FS_FILE ? (uint64_t)st.st_size : 0, ctx)) break;
    }
    ps5_closedir(d);
    return PLAT_FS_OK;
}

static int fd_of(PlatFile *file) { return (int)(intptr_t)file - 1; }

PlatFile *plat_fs_open(const char *path, int write, int *err) {
    char p[PLAT_PATH_MAX];
    if (!path_copy(path, p)) { if (err) *err = PLAT_FS_ERROR; return NULL; }
    int fd = open(p, write ? O_RDWR : O_RDONLY);
    if (fd >= 0) {
        struct stat st;
        if (fstat(fd, &st) || !S_ISREG(st.st_mode)) {
            close(fd);
            fd = -1;
            errno = ENOENT;
        }
    }
    if (fd < 0 && err) *err = fs_err(errno);
    return fd < 0 ? NULL : (PlatFile *)(intptr_t)(fd + 1);
}

PlatFile *plat_fs_create(const char *path, int *err) {
    char p[PLAT_PATH_MAX];
    if (!path_copy(path, p)) { if (err) *err = PLAT_FS_ERROR; return NULL; }
    int fd = open(p, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0 && err) *err = fs_err(errno);
    return fd < 0 ? NULL : (PlatFile *)(intptr_t)(fd + 1);
}

int64_t plat_file_pwrite(PlatFile *file, const void *buf, uint32_t n, uint64_t off) {
    if (!file || off > INT64_MAX) return -1;
    ssize_t count;
    do count = pwrite(fd_of(file), buf, n, (off_t)off);
    while (count < 0 && errno == EINTR);
    return count;
}

int plat_file_set_size(PlatFile *file, uint64_t size) {
    if (!file || size > INT64_MAX) return PLAT_FS_ERROR;
    return ftruncate(fd_of(file), (off_t)size) ? fs_err(errno) : PLAT_FS_OK;
}

int plat_file_fsync(PlatFile *file) { return file && !fsync(fd_of(file)); }
#endif
