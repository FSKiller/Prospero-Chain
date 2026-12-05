// PS5 thread interruption for guest scheduler preemption.
// Adapted from the runtime's Linux signal handshake. Isolated PS5 console
// probes passed stop/resume and one instruction redirection; game scheduling
// and interactions with guest fibers are untested.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <ucontext.h>

#include "platform.h"
#include "ps5_signal.h"

enum { INTR_IDLE, INTR_REQ, INTR_STOPPED, INTR_GO };
#define INTR_SIGNAL SIGUSR2
#define INTR_WAIT_NS UINT64_C(2000000)

struct PlatIntr {
    pthread_t thread;
    int32_t state;
    uint64_t rip, rsp, to;
};

static _Thread_local PlatIntr *intr_me;
static pthread_once_t install_once = PTHREAD_ONCE_INIT;
static int install_ok;

static void intr_handler(int sig, siginfo_t *info, void *context) {
    (void)sig;
    (void)info;
    PlatIntr *t = intr_me;
    if (!t) return;
    ucontext_t *uc = context;
    t->rip = (uint64_t)uc->uc_mcontext.mc_rip;
    t->rsp = (uint64_t)uc->uc_mcontext.mc_rsp;
    int32_t requested = INTR_REQ;
    if (!__atomic_compare_exchange_n(&t->state, &requested, INTR_STOPPED, 0,
                                     __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return;
    while (__atomic_load_n(&t->state, __ATOMIC_ACQUIRE) != INTR_GO) plat_pause();
    if (t->to) uc->uc_mcontext.mc_rip = t->to;
    __atomic_store_n(&t->state, INTR_IDLE, __ATOMIC_RELEASE);
}

static void install_handler(void) {
    struct sigaction sa = {0};
    sa.sa_sigaction = intr_handler;
    sa.sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    install_ok = sigaction(INTR_SIGNAL, &sa, NULL) == 0;
}

PlatIntr *plat_intr_self(void) {
    if (!ps5_signal_thread_init() || pthread_once(&install_once, install_handler) || !install_ok)
        return NULL;
    PlatIntr *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->thread = pthread_self();
    intr_me = t;
    return t;
}

void plat_intr_free(PlatIntr *t) {
    if (!t) return;
    if (intr_me == t) intr_me = NULL;
    free(t);
}

int plat_intr_stop(PlatIntr *t, uint64_t *rip, uint64_t *rsp) {
    if (!t || !rip || !rsp) return 0;
    int32_t idle = INTR_IDLE;
    if (!__atomic_compare_exchange_n(&t->state, &idle, INTR_REQ, 0,
                                     __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 0;
    if (pthread_kill(t->thread, INTR_SIGNAL)) {
        __atomic_store_n(&t->state, INTR_IDLE, __ATOMIC_RELEASE);
        return 0;
    }
    uint64_t end = plat_now_ns() + INTR_WAIT_NS;
    while (__atomic_load_n(&t->state, __ATOMIC_ACQUIRE) != INTR_STOPPED) {
        if (plat_now_ns() < end) { plat_pause(); continue; }
        int32_t requested = INTR_REQ;
        if (__atomic_compare_exchange_n(&t->state, &requested, INTR_IDLE, 0,
                                        __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 0;
    }
    *rip = t->rip;
    *rsp = t->rsp;
    return 1;
}

int plat_intr_resume(PlatIntr *t, uint64_t to) {
    if (!t) return 0;
    t->to = to;
    __atomic_store_n(&t->state, INTR_GO, __ATOMIC_RELEASE);
    return 1;
}
#endif
