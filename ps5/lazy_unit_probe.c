/* Isolated PS5 1 MiB backing-unit lazy read test using Astral's memory backend.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "platform/platform.h"

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

#define GUEST_BASE UINT64_C(0x100000000)
#define FIRST_PAGE (GUEST_BASE + UINT64_C(0x10000))
#define LAZY_PAGE (GUEST_BASE + UINT64_C(0x20000))

static volatile sig_atomic_t fault_seen;

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-lazy-unit-probe: %s\n", message);
    fflush(stderr);
    sleep(2);
}

static int fill_on_read(uint64_t address) {
    if (address < LAZY_PAGE || address >= LAZY_PAGE + 0x4000) return 0;
    if (!plat_mem_commit(LAZY_PAGE, 0x1000)) return 0;
    *(volatile uint32_t *)(uintptr_t)LAZY_PAGE = UINT32_C(0xA57A1C05);
    fault_seen = 1;
    return 1;
}

int main(void) {
    char result[180];
    say("Astral lazy-unit probe: main reached");
    int reserved = plat_mem_reserve(GUEST_BASE, 0x100000, 0);
    snprintf(result, sizeof result, "Astral lazy reserve: ok=%d", reserved);
    say(result);
    if (!reserved) goto exit_title;

    say("Astral lazy-unit probe: before first 4 KiB commit");
    int committed = plat_mem_commit(FIRST_PAGE, 0x1000);
    snprintf(result, sizeof result, "Astral lazy first commit: ok=%d", committed);
    say(result);
    if (!committed) goto exit_title;
    *(volatile uint32_t *)(uintptr_t)FIRST_PAGE = UINT32_C(0xA57A1C03);
    uint32_t first = *(volatile uint32_t *)(uintptr_t)FIRST_PAGE;
    snprintf(result, sizeof result, "Astral lazy first word: value=%#x %s", first,
             first == UINT32_C(0xA57A1C03) ? "PASS" : "FAIL");
    say(result);
    if (first != UINT32_C(0xA57A1C03)) goto exit_title;

    plat_mem_read_fault_hook(fill_on_read);
    say("Astral lazy-unit probe: before untouched-page read");
    uint32_t second = *(volatile uint32_t *)(uintptr_t)LAZY_PAGE;
    snprintf(result, sizeof result, "Astral lazy second: seen=%d value=%#x %s",
             (int)fault_seen, second,
             fault_seen && second == UINT32_C(0xA57A1C05) ? "PASS" : "FAIL");
    say(result);

exit_title:
    say("Astral lazy-unit probe: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
