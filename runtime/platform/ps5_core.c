// PS5 threads, clocks and synchronization for platform.h.
// Built against the PS5 payload SDK; console scheduling behavior is untested.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <errno.h>
#include <pthread.h>
#include <pthread_np.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ps5platform/kernel.h>

#include "platform.h"
#include "ps5_signal.h"

#ifdef ASTRAL_PS5_GUEST_STAGE
extern void astral_ps5_guest_trace_file(const char *message);
static void trace_thread_failure(const char *step, int rc, size_t stack) {
    char note[160];
    snprintf(note, sizeof note, "host thread %s failed: rc=%d stack_size=%llu MiB",
             step, rc, (unsigned long long)(stack >> 20));
    astral_ps5_guest_trace_file(note);
}
#endif

struct PlatThread {
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t done_cv;
    PlatThreadFn fn;
    void *arg;
    int done, detached;
};

static void thread_free(PlatThread *t) {
    pthread_cond_destroy(&t->done_cv);
    pthread_mutex_destroy(&t->lock);
    free(t);
}

static void *thread_entry(void *arg) {
    PlatThread *t = arg;
    if (!ps5_signal_thread_init()) abort();
    t->fn(t->arg);
    pthread_mutex_lock(&t->lock);
    t->done = 1;
    pthread_cond_broadcast(&t->done_cv);
    int detached = t->detached;
    pthread_mutex_unlock(&t->lock);
    if (detached) thread_free(t);
    return NULL;
}

PlatThread *plat_thread_new_ex(PlatThreadFn fn, void *arg, const char *name, size_t stack) {
    (void)name;
    if (!fn) return NULL;
    PlatThread *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    if (pthread_mutex_init(&t->lock, NULL)) { free(t); return NULL; }
    if (pthread_cond_init(&t->done_cv, NULL)) { pthread_mutex_destroy(&t->lock); free(t); return NULL; }
    t->fn = fn, t->arg = arg;
    pthread_attr_t attr;
    if (pthread_attr_init(&attr)) { thread_free(t); return NULL; }
    size_t requested_stack = stack ? stack : PLAT_STACK_DEFAULT;
    int attr_rc = pthread_attr_setstacksize(&attr, requested_stack);
    if (attr_rc) {
#ifdef ASTRAL_PS5_GUEST_STAGE
        trace_thread_failure("pthread_attr_setstacksize", attr_rc, requested_stack);
#endif
        pthread_attr_destroy(&attr);
        thread_free(t);
        return NULL;
    }
    int rc = pthread_create(&t->thread, &attr, thread_entry, t);
    pthread_attr_destroy(&attr);
    if (rc) {
#ifdef ASTRAL_PS5_GUEST_STAGE
        trace_thread_failure("pthread_create", rc, requested_stack);
#endif
        thread_free(t);
        return NULL;
    }
    return t;
}

PlatThread *plat_thread_new(PlatThreadFn fn, void *arg, const char *name) {
    return plat_thread_new_ex(fn, arg, name, 0);
}

int plat_thread_spawn(PlatThreadFn fn, void *arg, const char *name, size_t stack) {
    PlatThread *t = plat_thread_new_ex(fn, arg, name, stack);
    if (!t) return 0;
    plat_thread_detach(t);
    return 1;
}

void plat_thread_join(PlatThread *t) {
    if (!t) return;
    pthread_join(t->thread, NULL);
    thread_free(t);
}

static struct timespec realtime_after(uint64_t ns) {
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    uint64_t sec = ns / 1000000000u;
    uint64_t frac = ns % 1000000000u + (uint64_t)now.tv_nsec;
    return (struct timespec){now.tv_sec + (time_t)sec + (time_t)(frac / 1000000000u),
                             (long)(frac % 1000000000u)};
}

int plat_thread_join_ns(PlatThread *t, uint64_t ns) {
    if (!t) return 0;
    struct timespec end = realtime_after(ns);
    pthread_mutex_lock(&t->lock);
    int rc = 0;
    while (!t->done && rc == 0) rc = pthread_cond_timedwait(&t->done_cv, &t->lock, &end);
    int done = t->done;
    pthread_mutex_unlock(&t->lock);
    if (!done) return 0;
    pthread_join(t->thread, NULL);
    thread_free(t);
    return 1;
}

void plat_thread_detach(PlatThread *t) {
    if (!t) return;
    pthread_mutex_lock(&t->lock);
    pthread_detach(t->thread);
    int done = t->done;
    t->detached = 1;
    pthread_mutex_unlock(&t->lock);
    if (done) thread_free(t);
}

uint64_t plat_thread_affinity(PlatThread *t, uint64_t mask) {
    pthread_t thread = t ? t->thread : pthread_self();
    uint64_t previous = 0;
    if (scePthreadGetaffinity(thread, &previous) || scePthreadSetaffinity(thread, mask)) return 0;
    return previous;
}

uint32_t plat_cpu_count(void) { return plat_cpu_usable(); } // SDK exposes affinity, not system topology
uint32_t plat_cpu_usable(void) {
    uint64_t mask = 0;
    return !scePthreadGetaffinity(pthread_self(), &mask) && mask ? (uint32_t)__builtin_popcountll(mask) : 1;
}
uint64_t plat_thread_cpu_ns(uint32_t tid) { (void)tid; return 0; }
int plat_cpu_cores(uint64_t *all, uint64_t *first) {
    uint64_t mask = 0;
    if (scePthreadGetaffinity(pthread_self(), &mask)) return 0;
    *all = mask;
    *first = 0; // physical-core topology is not available from this SDK API
    return 0;
}
int plat_process_affinity(uint64_t mask) { (void)mask; return 0; }

void plat_thread_priority(int prio) { (void)prio; }
void plat_thread_set_priority(PlatThread *t, int prio) { (void)t; (void)prio; }
int plat_thread_priority_get(void) { return PLAT_PRIO_NORMAL; }
void plat_yield(void) { sched_yield(); }
void plat_cpu_boost(int mode, uint64_t spin_ns, char *out, size_t cap) {
    (void)mode; (void)spin_ns;
    if (cap) snprintf(out, cap, "PS5 scheduler: no CPU boost request");
}
int plat_cpu_boost_note(char *out, size_t cap) { (void)out; (void)cap; return 0; }
uint32_t plat_cpu_mhz(void) { return 0; }

uint64_t plat_now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return 0;
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
uint64_t plat_counter(void) { return plat_now_ns(); }
uint64_t plat_counter_hz(void) { return 1000000000u; }
void plat_timer_1ms(void) {}
int plat_power_full(void) { return -1; }
void plat_wait_ns(uint64_t ns) {
    struct timespec t = {(time_t)(ns / 1000000000u), (long)(ns % 1000000000u)};
    while (nanosleep(&t, &t) && errno == EINTR) {}
}
void plat_sleep_ns(uint64_t ns) {
    uint64_t end = plat_now_ns() + ns;
    if (ns > 100000) plat_wait_ns(ns - 100000);
    while (plat_now_ns() < end) plat_pause();
}
void plat_sleep_ms(uint32_t ms) { plat_wait_ns((uint64_t)ms * 1000000u); }

typedef struct { pthread_rwlock_t lock; } NativeMutex;
typedef struct { pthread_mutex_t lock; pthread_cond_t cv; uint64_t sequence; } NativeCond;

static NativeMutex *native_mutex(PlatMutex *m) {
    NativeMutex *p = __atomic_load_n((NativeMutex **)&m->p, __ATOMIC_ACQUIRE);
    if (p) return p;
    p = malloc(sizeof *p);
    if (!p) abort();
    if (pthread_rwlock_init(&p->lock, NULL)) abort();
    NativeMutex *expected = NULL;
    if (!__atomic_compare_exchange_n((NativeMutex **)&m->p, &expected, p, 0,
                                      __ATOMIC_RELEASE, __ATOMIC_ACQUIRE)) {
        pthread_rwlock_destroy(&p->lock);
        free(p);
        return expected;
    }
    return p;
}

static NativeCond *native_cond(PlatCond *c) {
    NativeCond *p = __atomic_load_n((NativeCond **)&c->p, __ATOMIC_ACQUIRE);
    if (p) return p;
    p = calloc(1, sizeof *p);
    if (!p) abort();
    pthread_mutex_init(&p->lock, NULL);
    pthread_cond_init(&p->cv, NULL);
    NativeCond *expected = NULL;
    if (!__atomic_compare_exchange_n((NativeCond **)&c->p, &expected, p, 0,
                                      __ATOMIC_RELEASE, __ATOMIC_ACQUIRE)) {
        pthread_cond_destroy(&p->cv);
        pthread_mutex_destroy(&p->lock);
        free(p);
        return expected;
    }
    return p;
}

void plat_mutex_init(PlatMutex *m) { m->p = NULL; }
void plat_mutex_lock(PlatMutex *m) { pthread_rwlock_wrlock(&native_mutex(m)->lock); }
int plat_mutex_trylock(PlatMutex *m) { return pthread_rwlock_trywrlock(&native_mutex(m)->lock) == 0; }
void plat_mutex_unlock(PlatMutex *m) { pthread_rwlock_unlock(&native_mutex(m)->lock); }
void plat_mutex_lock_shared(PlatMutex *m) { pthread_rwlock_rdlock(&native_mutex(m)->lock); }
int plat_mutex_trylock_shared(PlatMutex *m) { return pthread_rwlock_tryrdlock(&native_mutex(m)->lock) == 0; }
void plat_mutex_unlock_shared(PlatMutex *m) { pthread_rwlock_unlock(&native_mutex(m)->lock); }

void plat_cond_init(PlatCond *c) { c->p = NULL; }
void plat_cond_wait(PlatCond *c, PlatMutex *m) {
    NativeCond *n = native_cond(c);
    pthread_mutex_lock(&n->lock);
    uint64_t sequence = n->sequence;
    plat_mutex_unlock(m);
    while (n->sequence == sequence) pthread_cond_wait(&n->cv, &n->lock);
    pthread_mutex_unlock(&n->lock);
    plat_mutex_lock(m);
}
int plat_cond_wait_ns(PlatCond *c, PlatMutex *m, uint64_t ns) {
    NativeCond *n = native_cond(c);
    struct timespec end = realtime_after(ns);
    pthread_mutex_lock(&n->lock);
    uint64_t sequence = n->sequence;
    plat_mutex_unlock(m);
    int rc = 0;
    while (n->sequence == sequence && rc == 0) rc = pthread_cond_timedwait(&n->cv, &n->lock, &end);
    int changed = n->sequence != sequence;
    pthread_mutex_unlock(&n->lock);
    plat_mutex_lock(m);
    return changed;
}
void plat_cond_signal(PlatCond *c) {
    NativeCond *n = native_cond(c);
    pthread_mutex_lock(&n->lock);
    n->sequence++;
    pthread_cond_signal(&n->cv);
    pthread_mutex_unlock(&n->lock);
}
void plat_cond_broadcast(PlatCond *c) {
    NativeCond *n = native_cond(c);
    pthread_mutex_lock(&n->lock);
    n->sequence++;
    pthread_cond_broadcast(&n->cv);
    pthread_mutex_unlock(&n->lock);
}

uint32_t plat_thread_id(void) { return (uint32_t)pthread_getthreadid_np(); }
#endif
