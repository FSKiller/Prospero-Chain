// PS5 fault dispatch for lazy guest pages and runtime crash reporting.
// Signal delivery with the full Astral runtime remains untested on console.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <ucontext.h>
#include <unistd.h>

#include "platform.h"
#include "ps5_memory.h"
#include "ps5_signal.h"

static pthread_once_t install_once = PTHREAD_ONCE_INIT;
static int install_ok;
static _Thread_local void *signal_stack;
static void (*crash_fn)(const PlatCrash *);

int ps5_signal_thread_init(void) {
    if (signal_stack) return 1;
    void *stack = malloc(64 * 1024);
    if (!stack) return 0;
    stack_t ss = {.ss_sp = stack, .ss_size = 64 * 1024};
    if (sigaltstack(&ss, NULL)) { free(stack); return 0; }
    signal_stack = stack; // Keep alive until thread exit; no handler may use freed stack.
    return 1;
}

static void fault_handler(int sig, siginfo_t *si, void *context) {
    ucontext_t *uc = context;
    uint64_t address = (uint64_t)(uintptr_t)si->si_addr;
    int write = !!(uc->uc_mcontext.mc_err & 2);
    if ((sig == SIGSEGV || sig == SIGBUS) && ps5_memory_fault(address, write)) return;

    void (*fn)(const PlatCrash *) = crash_fn;
    if (fn) {
        uintptr_t rip = (uintptr_t)uc->uc_mcontext.mc_rip;
        PlatCrash crash = {
            .what = sig == SIGSEGV ? "access violation" : sig == SIGBUS ? "bus error" :
                    sig == SIGILL ? "illegal instruction" : "arithmetic exception",
            .code = (uint32_t)sig,
            .rip = rip,
            .offset = 0, // No executable image base is known here.
            .access = (sig == SIGSEGV || sig == SIGBUS) ?
                      ((uc->uc_mcontext.mc_err & 16) ? 8 : write) : -1,
            .addr = address,
            .host_sp = uc->uc_mcontext.mc_rsp,
            .host_bp = uc->uc_mcontext.mc_rbp,
            .host_rax = uc->uc_mcontext.mc_rax,
            .host_rbx = uc->uc_mcontext.mc_rbx,
            .host_rcx = uc->uc_mcontext.mc_rcx,
            .host_rdx = uc->uc_mcontext.mc_rdx,
            .host_rdi = uc->uc_mcontext.mc_rdi,
            .host_rsi = uc->uc_mcontext.mc_rsi,
            .host_r8 = uc->uc_mcontext.mc_r8,
            .host_r9 = uc->uc_mcontext.mc_r9,
            .host_r10 = uc->uc_mcontext.mc_r10,
            .host_r11 = uc->uc_mcontext.mc_r11,
        };
        // Preserve the interrupted stack for offline symbolization, including
        // faults that occur inside the GPU driver.
        if (crash.host_sp)
            for (int i = 0; i < 12; i++)
                crash.stack_words[i] = ((const uintptr_t *)crash.host_sp)[i];
        fn(&crash);
    }
    // If the reporter returns, restore the OS action instead of fault-looping.
    signal(sig, SIG_DFL);
    raise(sig);
    _exit(128 + sig);
}

static void install_handlers(void) {
    struct sigaction sa = {0};
    sa.sa_sigaction = fault_handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    install_ok = !sigaction(SIGSEGV, &sa, NULL) && !sigaction(SIGBUS, &sa, NULL) &&
                 !sigaction(SIGILL, &sa, NULL) && !sigaction(SIGFPE, &sa, NULL);
}

int ps5_signal_install(void) {
    if (!ps5_signal_thread_init()) return 0;
    if (pthread_once(&install_once, install_handlers)) return 0;
    return install_ok;
}

void plat_crash_hook(void (*fn)(const PlatCrash *)) {
    crash_fn = fn;
    if (!ps5_signal_install()) abort();
}
#endif
