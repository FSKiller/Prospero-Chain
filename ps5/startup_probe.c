/* Astral Chain PS5 startup probe. No guest memory or root helper is used.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    char prefix[45];
    char message[3075];
} Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

static void checkpoint(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    int rc = sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-startup-probe: %s; notification=%#x\n", message, (unsigned)rc);
    fflush(stderr);
}

int main(void) {
    checkpoint("Astral probe 1/2: title startup reached main");
    sleep(3);
    checkpoint("Astral probe 2/2: requesting clean exit");
    sleep(2);
    sceSystemServiceLoadExec("exit", NULL);
    /* The shell closes titles asynchronously. Returning would enter CRT exit(),
       which the PS5 references report can fault in a title. */
    for (;;) sleep(1);
}
