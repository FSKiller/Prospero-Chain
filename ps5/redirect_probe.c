/* Isolated PS5 thread instruction-redirection probe. No game data. */
// SPDX-License-Identifier: GPL-3.0-or-later
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "platform/platform.h"

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

volatile int redirect_seen;
uint64_t redirect_back;
extern void redirect_stub(void);
// An interrupted instruction has no call frame. Leave registers, flags, SIMD,
// and the 128-byte System V red zone untouched, then resume its original RIP.
__asm__(".text\n"
        ".globl redirect_stub\n"
        ".type redirect_stub, @function\n"
        "redirect_stub:\n"
        "    movl $1, redirect_seen(%rip)\n"
        "    jmp *redirect_back(%rip)\n"
        ".size redirect_stub, .-redirect_stub\n");

static PlatIntr *worker_intr;
static int worker_stop, worker_exited;
static uint64_t worker_ticks;

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-redirect-probe: %s\n", message);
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
    say("Astral redirect probe: main reached");
    pthread_t worker;
    int rc = pthread_create(&worker, NULL, worker_main, NULL);
    snprintf(result, sizeof result, "Astral redirect worker: create=%d", rc);
    say(result);
    if (rc) goto exit_title;

    PlatIntr *handle = NULL;
    for (int i = 0; i < 1000 && !handle; i++) {
        handle = __atomic_load_n(&worker_intr, __ATOMIC_ACQUIRE);
        if (!handle) usleep(1000);
    }
    if (handle) {
        uint64_t rip = 0, rsp = 0;
        int stopped = 0;
        say("Astral redirect probe: before stop");
        for (int i = 0; i < 10 && !stopped; i++) {
            stopped = plat_intr_stop(handle, &rip, &rsp);
            if (!stopped) usleep(1000);
        }
        // Never block, notify, or allocate while the worker is stopped.
        redirect_back = rip;
        int resumed = stopped ? plat_intr_resume(handle, (uint64_t)(uintptr_t)redirect_stub) : 0;
        for (int i = 0; i < 2000 && resumed && !__atomic_load_n(&redirect_seen, __ATOMIC_ACQUIRE); i++)
            usleep(1000);
        int seen = __atomic_load_n(&redirect_seen, __ATOMIC_ACQUIRE);
        snprintf(result, sizeof result,
                 "Astral redirect: stop=%d resume=%d stub=%d rip=%#llx rsp=%#llx %s",
                 stopped, resumed, seen, (unsigned long long)rip,
                 (unsigned long long)rsp, stopped && resumed && seen ? "PASS" : "FAIL");
        say(result);
    } else {
        say("Astral redirect: no worker handle FAIL");
    }
    __atomic_store_n(&worker_stop, 1, __ATOMIC_RELEASE);
    for (int i = 0; i < 2000 && !__atomic_load_n(&worker_exited, __ATOMIC_ACQUIRE); i++)
        usleep(1000);
    int exited = __atomic_load_n(&worker_exited, __ATOMIC_ACQUIRE);
    snprintf(result, sizeof result, "Astral redirect worker exit: done=%d ticks=%llu",
             exited, (unsigned long long)__atomic_load_n(&worker_ticks, __ATOMIC_RELAXED));
    say(result);
    if (exited) pthread_join(worker, NULL);

exit_title:
    say("Astral redirect probe: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
