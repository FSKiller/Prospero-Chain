/* Isolated PS5 thread-interruption handshake probe. No game code or guest memory.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "platform/platform.h"

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

static PlatIntr *worker_intr;
static int worker_stop, worker_exited;
static uint64_t worker_ticks;

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-intr-probe: %s\n", message);
    fflush(stderr);
    sleep(2);
}

static void *worker_main(void *arg) {
    (void)arg;
    PlatIntr *handle = plat_intr_self();
    __atomic_store_n(&worker_intr, handle, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&worker_stop, __ATOMIC_ACQUIRE)) {
        __atomic_add_fetch(&worker_ticks, 1, __ATOMIC_RELAXED);
        plat_pause();
    }
    plat_intr_free(handle);
    __atomic_store_n(&worker_exited, 1, __ATOMIC_RELEASE);
    return NULL;
}

int main(void) {
    char result[200];
    say("Astral interrupt probe: main reached");
    pthread_t worker;
    int rc = pthread_create(&worker, NULL, worker_main, NULL);
    snprintf(result, sizeof result, "Astral interrupt worker: create=%d", rc);
    say(result);
    if (rc) goto exit_title;

    PlatIntr *handle = NULL;
    for (int i = 0; i < 1000 && !handle; i++) {
        handle = __atomic_load_n(&worker_intr, __ATOMIC_ACQUIRE);
        if (!handle) usleep(1000);
    }
    snprintf(result, sizeof result, "Astral interrupt handle: ptr=%p", (void *)handle);
    say(result);
    if (handle) {
        uint64_t rip = 0, rsp = 0;
        int stopped = 0;
        say("Astral interrupt probe: before stop handshake");
        for (int i = 0; i < 10 && !stopped; i++) {
            stopped = plat_intr_stop(handle, &rip, &rsp);
            if (!stopped) usleep(1000);
        }
        // Do not call notification or sleep while the worker is stopped.
        int resumed = stopped ? plat_intr_resume(handle, 0) : 0;
        snprintf(result, sizeof result,
                 "Astral interrupt result: stop=%d resume=%d rip=%#llx rsp=%#llx",
                 stopped, resumed, (unsigned long long)rip, (unsigned long long)rsp);
        say(result);
    }
    __atomic_store_n(&worker_stop, 1, __ATOMIC_RELEASE);
    for (int i = 0; i < 2000 && !__atomic_load_n(&worker_exited, __ATOMIC_ACQUIRE); i++)
        usleep(1000);
    int exited = __atomic_load_n(&worker_exited, __ATOMIC_ACQUIRE);
    snprintf(result, sizeof result, "Astral interrupt worker exit: done=%d ticks=%llu",
             exited, (unsigned long long)__atomic_load_n(&worker_ticks, __ATOMIC_RELAXED));
    say(result);
    if (exited) pthread_join(worker, NULL);

exit_title:
    say("Astral interrupt probe: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
