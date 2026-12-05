// PS5 process identity, calendar time, exit and cryptographic randomness.
// Title startup and shutdown behavior still requires integration testing.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <dlfcn.h>
#include <ps5platform/libc.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "platform.h"

extern int sceSystemServiceLoadExec(const char *path, const char *const *argv);

static uint64_t process_start_ns;

void *plat_lib_open(const char *name) {
    return name ? dlopen(name, RTLD_NOW | RTLD_LOCAL) : NULL;
}
void *plat_lib_sym(void *lib, const char *name) {
    return lib && name ? dlsym(lib, name) : NULL;
}

__attribute__((constructor)) static void mark_process_start(void) {
    process_start_ns = plat_now_ns();
}

void plat_exit_skip_unload(void) {}

_Noreturn void plat_exit(int code) {
    fprintf(stderr, "PS5 title exit requested: %d\n", code);
    fflush(stderr);
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1); // Returning would enter the title's problematic CRT exit path.
}

int plat_setenv(const char *name, const char *value) {
    return (value ? setenv(name, value, 1) : unsetenv(name)) == 0;
}

size_t plat_getenv(const char *name, char *out, size_t cap) {
    const char *value = name ? getenv(name) : NULL;
    size_t n = value ? strlen(value) : 0;
    if (!n || n >= cap || !out) return 0;
    memcpy(out, value, n + 1);
    return n;
}

// The payload SDK used here has no system-language query. An empty tag asks
// the runtime to use its normal default until a PS5 language adapter exists.
const char *plat_ui_language(void) { return ""; }
const char *plat_user_locale(void) { return ""; }

int plat_os_version(char *out, size_t cap) {
    return out && cap && snprintf(out, cap, "PlayStation 5") < (int)cap;
}

int plat_is_wine(void) { return 0; }

uint32_t plat_process_id(void) { return (uint32_t)getpid(); }

uint64_t plat_process_cpu_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t)) return 0;
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

uint64_t plat_process_uptime_ns(void) {
    uint64_t now = plat_now_ns();
    return process_start_ns && now >= process_start_ns ? now - process_start_ns : 0;
}

uint64_t plat_unix_time_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_REALTIME, &t)) return 0;
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

void plat_local_time(struct tm *out) {
    time_t now = time(NULL);
    if (!ps5_localtime_r(&now, out)) *out = (struct tm){0};
}

#define PLAT_TIME_MAX INT64_C(32535215999)

int plat_localtime(int64_t unix_s, struct tm *out) {
    if (unix_s < 0 || unix_s > PLAT_TIME_MAX) return 0;
    time_t t = (time_t)unix_s;
    return ps5_localtime_r(&t, out) != NULL;
}

int plat_gmtime(int64_t unix_s, struct tm *out) {
    if (unix_s < 0 || unix_s > PLAT_TIME_MAX) return 0;
    time_t t = (time_t)unix_s;
    return ps5_gmtime_r(&t, out) != NULL;
}

long plat_tz_west(void) {
    // tm_gmtoff includes daylight saving; seek a standard-time date.
    time_t now = time(NULL);
    struct tm local;
    if (!ps5_localtime_r(&now, &local)) return 0;
    int year = local.tm_year;
    for (int month = 0; month <= 6; month += 6) {
        struct tm date = {.tm_year = year, .tm_mon = month, .tm_mday = 15, .tm_hour = 12, .tm_isdst = -1};
        time_t stamp = mktime(&date);
        if (stamp != (time_t)-1 && ps5_localtime_r(&stamp, &local) && local.tm_isdst == 0)
            return -local.tm_gmtoff;
    }
    return -local.tm_gmtoff;
}

int plat_random(void *out, size_t n) {
    if (!n) return 1;
    if (!out) return 0;
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return 0;
    unsigned char *p = out;
    while (n) {
        ssize_t got = read(fd, p, n);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) { close(fd); return 0; }
        p += got;
        n -= (size_t)got;
    }
    close(fd);
    return 1;
}

_Noreturn void plat_reexec(void) {
    fprintf(stderr, "PS5 title cannot reexec itself; close and relaunch from the home screen\n");
    plat_exit(1);
}

int plat_run_self(const char *env_name, const char *env_value, char *out, size_t cap, uint32_t timeout_ms) {
    (void)env_name; (void)env_value; (void)timeout_ms;
    if (cap) out[0] = 0;
    return -1; // Titles cannot spawn another copy; this is used by desktop probes.
}

int plat_restart(void) {
    // The title loader must be invoked from the shell; report failure to the
    // settings menu so it can keep the current session alive.
    return 0;
}

int plat_restart_wait(uint32_t timeout_ms) {
    (void)timeout_ms;
    return 0;
}

int plat_spawn(const char *const *argv, const char *cwd) {
    (void)argv;
    (void)cwd;
    return 0; // No child process is available for the desktop cheat rebuild UI.
}

// Native titles cannot launch the Windows NativeAOT shader translator. These
// functions fail explicitly when an offline shader variant is missing.
PlatChild *plat_child_start(const char *exe, const char *arg, uint32_t *err) {
    (void)exe;
    (void)arg;
    if (err) *err = ENOSYS;
    return NULL;
}

void plat_child_stop(PlatChild *child) { (void)child; }

int plat_child_write(PlatChild *child, const void *data, size_t n) {
    (void)child;
    (void)data;
    (void)n;
    return 0;
}

long plat_child_read(PlatChild *child, void *buf, size_t cap) {
    (void)child;
    (void)buf;
    (void)cap;
    return -1;
}
#endif
