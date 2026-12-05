/* Two-launch PS5 title-directory persistence probe. No guest memory or helper.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-persistence-probe: %s\n", message);
    fflush(stderr);
    sleep(2);
}

int main(void) {
    const char *path = "/app0/.astral-persistence-probe-99993";
    const char marker[] = "ASTRAL-PERSIST-99993-v1";
    char message[200], data[sizeof marker] = {0};
    say("Astral persistence probe: main reached");

    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd >= 0) {
        // First launch: leave only this small marker for the second launch.
        ssize_t written = write(fd, marker, sizeof marker);
        int synced = fsync(fd);
        int closed = close(fd);
        snprintf(message, sizeof message,
                 "Astral persist first: wrote=%lld fsync=%d close=%d",
                 (long long)written, synced, closed);
        say(message);
        if (written != (ssize_t)sizeof marker || synced || closed) {
            unlink(path);
            say("Astral persist first: failed; removed marker");
        } else {
            say("Astral persist first: marker left for second launch");
        }
        goto exit_title;
    }
    int create_error = errno;
    if (create_error != EEXIST) {
        snprintf(message, sizeof message, "Astral persist create: errno=%d", create_error);
        say(message);
        goto exit_title;
    }

    // Second launch: only remove a marker containing the expected bytes.
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        snprintf(message, sizeof message, "Astral persist reopen: errno=%d", errno);
        say(message);
        goto exit_title;
    }
    ssize_t count = read(fd, data, sizeof data);
    close(fd);
    int matched = count == (ssize_t)sizeof marker && !memcmp(data, marker, sizeof marker);
    snprintf(message, sizeof message, "Astral persist second: read=%lld match=%d",
             (long long)count, matched);
    say(message);
    if (matched) {
        int removed = unlink(path);
        snprintf(message, sizeof message, "Astral persist cleanup: unlink=%d errno=%d",
                 removed, removed ? errno : 0);
        say(message);
    } else {
        say("Astral persist second: unexpected file left untouched");
    }

exit_title:
    say("Astral persistence probe: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
