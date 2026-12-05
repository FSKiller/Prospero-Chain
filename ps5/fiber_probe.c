/* Isolated PS5 fiber context-switch probe. No guest memory or game assets.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "platform/platform.h"

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

static PlatFiber *main_fiber;
static volatile int stage;

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-fiber-probe: %s\n", message);
    fflush(stderr);
    sleep(2);
}

static void fiber_body(void *arg) {
    volatile int *seen = arg;
    stage = 1;
    *seen = 1;
    plat_fiber_switch(main_fiber);
    stage = 2;
    *seen = 2;
    plat_fiber_switch(main_fiber);
    for (;;) sleep(1); // A fiber callback must never return.
}

int main(void) {
    char result[150];
    volatile int seen = 0;
    say("Astral fiber probe: main reached");
    main_fiber = plat_fiber_self();
    snprintf(result, sizeof result, "Astral fiber self: ptr=%p", (void *)main_fiber);
    say(result);
    if (!main_fiber) goto exit_title;
    PlatFiber *child = plat_fiber_new(0x100000, fiber_body, (void *)&seen);
    snprintf(result, sizeof result, "Astral fiber new 1 MiB: ptr=%p", (void *)child);
    say(result);
    if (!child) goto cleanup;

    say("Astral fiber probe: before first switch");
    plat_fiber_switch(child);
    snprintf(result, sizeof result, "Astral fiber first: stage=%d seen=%d %s",
             stage, seen, stage == 1 && seen == 1 ? "PASS" : "FAIL");
    say(result);
    if (stage == 1 && seen == 1) {
        say("Astral fiber probe: before second switch");
        plat_fiber_switch(child);
        snprintf(result, sizeof result, "Astral fiber second: stage=%d seen=%d %s",
                 stage, seen, stage == 2 && seen == 2 ? "PASS" : "FAIL");
        say(result);
    }
    plat_fiber_free(child);
    say("Astral fiber probe: child freed");
cleanup:
    plat_fiber_unself();
exit_title:
    say("Astral fiber probe: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
