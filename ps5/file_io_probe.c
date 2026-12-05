/* Isolated PS5 title-directory file I/O probe. No guest memory or helpers.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-file-probe: %s\n", message);
    fflush(stderr);
    sleep(2);
}

int main(void) {
    const char *src = "/app0/.astral-file-probe.tmp";
    const char *dst = "/app0/.astral-file-probe.done";
    const char data[] = "ASTRAL-FS-99992";
    char message[180], back[sizeof data] = {0};
    int fd = -1, parent = -1, error = 0, moved = 0;
    struct stat st;
    say("Astral file probe: main reached");
    int stat_rc = stat("/app0", &st);
    snprintf(message, sizeof message, "Astral /app0 stat: rc=%d errno=%d dir=%d",
             stat_rc, stat_rc ? errno : 0, !stat_rc && S_ISDIR(st.st_mode));
    say(message);
    if (stat_rc || !S_ISDIR(st.st_mode)) goto exit_title;

    say("Astral file probe: before exclusive create");
    fd = open(src, O_RDWR | O_CREAT | O_EXCL, 0600);
    error = fd < 0 ? errno : 0;
    snprintf(message, sizeof message, "Astral create: fd=%d errno=%d", fd, error);
    say(message);
    if (fd < 0) goto exit_title; // Never overwrite a pre-existing file.

    ssize_t wrote = write(fd, data, sizeof data);
    int flush = fsync(fd);
    ssize_t readback = pread(fd, back, sizeof back, 0);
    snprintf(message, sizeof message,
             "Astral file bytes: wrote=%lld fsync=%d read=%lld match=%d",
             (long long)wrote, flush, (long long)readback,
             readback == (ssize_t)sizeof data && !memcmp(back, data, sizeof data));
    say(message);
    close(fd);
    fd = -1;
    if (wrote != (ssize_t)sizeof data || readback != (ssize_t)sizeof data ||
        memcmp(back, data, sizeof data)) goto cleanup;

    if (!stat(dst, &st)) {
        say("Astral file probe: destination already exists; skipping rename");
        goto cleanup;
    }
    say("Astral file probe: before rename");
    int rename_rc = rename(src, dst);
    error = rename_rc ? errno : 0;
    snprintf(message, sizeof message, "Astral rename: rc=%d errno=%d", rename_rc, error);
    say(message);
    if (rename_rc) goto cleanup;
    moved = 1;
    parent = open("/app0", O_RDONLY | O_DIRECTORY);
    int dir_sync = parent < 0 ? -1 : fsync(parent);
    if (parent >= 0) close(parent);
    snprintf(message, sizeof message, "Astral dir fsync: rc=%d errno=%d",
             dir_sync, dir_sync ? errno : 0);
    say(message);

cleanup:
    if (fd >= 0) close(fd);
    int rm_src = moved ? -2 : unlink(src);
    int rm_dst = moved ? unlink(dst) : -2;
    snprintf(message, sizeof message, "Astral cleanup: tmp=%d done=%d", rm_src, rm_dst);
    say(message);
exit_title:
    say("Astral file probe: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
