// Basic PS5 host-file writes. Path permissions and save durability need console tests.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "platform.h"

static int copy_path(const char *path, char out[PLAT_PATH_MAX]) {
    if (!path) return 0;
    size_t n = strlen(path);
    if (!n || n >= PLAT_PATH_MAX) return 0;
    for (size_t i = 0; i < n; i++) out[i] = path[i] == '\\' ? '/' : path[i];
    out[n] = 0;
    return 1;
}

static int write_all(int fd, const void *data, size_t n) {
    const uint8_t *p = data;
    while (n) {
        ssize_t count = write(fd, p, n);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return 0;
        p += count;
        n -= (size_t)count;
    }
    return 1;
}

static void sync_parent(const char *path) {
    char parent[PLAT_PATH_MAX];
    if (!copy_path(path, parent)) return;
    char *slash = strrchr(parent, '/');
    if (!slash) strcpy(parent, ".");
    else if (slash == parent) slash[1] = 0;
    else *slash = 0;
    int fd = open(parent, O_RDONLY | O_DIRECTORY);
    if (fd >= 0) { fsync(fd); close(fd); }
}

void plat_file_mkdir_p(const char *path) {
    char p[PLAT_PATH_MAX];
    if (!copy_path(path, p)) return;
    for (char *it = p + 1; *it; it++) {
        if (*it != '/') continue;
        *it = 0;
        mkdir(p, 0755);
        *it = '/';
    }
    mkdir(p, 0755);
}

int plat_file_write(const char *path, const void *data, size_t n) {
    char p[PLAT_PATH_MAX];
    if (!copy_path(path, p)) return 0;
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return 0;
    int ok = write_all(fd, data, n);
    return close(fd) == 0 && ok;
}

int plat_file_replace(const char *from, const char *to) {
    char src[PLAT_PATH_MAX], dst[PLAT_PATH_MAX];
    if (!copy_path(from, src) || !copy_path(to, dst) || rename(src, dst)) return 0;
    sync_parent(dst);
    return 1;
}

int plat_file_write_atomic(const char *path, const void *data, size_t n) {
    char dst[PLAT_PATH_MAX], tmp[PLAT_PATH_MAX];
    if (!copy_path(path, dst)) return 0;
    int len = snprintf(tmp, sizeof tmp, "%s.%u.%u.tmp", dst,
                       plat_process_id(), plat_thread_id());
    if (len < 0 || len >= (int)sizeof tmp) return 0;
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return 0;
    int ok = write_all(fd, data, n) && fsync(fd) == 0;
    if (close(fd)) ok = 0;
    if (ok && !rename(tmp, dst)) { sync_parent(dst); return 1; }
    unlink(tmp);
    return 0;
}

int plat_file_flush(const char *path) {
    char p[PLAT_PATH_MAX];
    if (!copy_path(path, p)) return 0;
    int fd = open(p, O_RDONLY);
    if (fd < 0) return 0;
    int ok = fsync(fd) == 0;
    close(fd);
    return ok;
}

int plat_file_sync(FILE *f) { return f && !fflush(f) && !fsync(fileno(f)); }

void plat_file_delete(const char *path) {
    char p[PLAT_PATH_MAX];
    if (copy_path(path, p)) unlink(p);
}

int plat_file_truncate(const char *path, uint64_t size) {
    char p[PLAT_PATH_MAX];
    return size <= INT64_MAX && copy_path(path, p) && !truncate(p, (off_t)size);
}

int plat_file_set_readonly(const char *path, int on) {
    char p[PLAT_PATH_MAX];
    struct stat st;
    if (!copy_path(path, p) || stat(p, &st)) return 0;
    mode_t mode = on ? st.st_mode & ~(mode_t)0222 : st.st_mode | S_IWUSR;
    return !chmod(p, mode & 07777);
}

PlatAppend *plat_append_open(const char *path) {
    char p[PLAT_PATH_MAX];
    if (!copy_path(path, p)) return NULL;
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
    return fd < 0 ? NULL : (PlatAppend *)(intptr_t)(fd + 1);
}

int plat_append_write(PlatAppend *file, const void *data, size_t n) {
    if (!file || n > INT64_MAX) return 0;
    int fd = (int)(intptr_t)file - 1;
    ssize_t count;
    do count = write(fd, data, n); while (count < 0 && errno == EINTR);
    return count == (ssize_t)n;
}
#endif
