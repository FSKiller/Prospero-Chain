/* Isolated PS5 copy-before-expose test using the production memory backend. */
// SPDX-License-Identifier: GPL-3.0-or-later
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "platform/platform.h"
#include "platform/ps5_memory.h"

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

#define GUEST_BASE UINT64_C(0x100000000)
#define FIRST_PAGE (GUEST_BASE + UINT64_C(0x10000))
#define LAZY_PAGE (GUEST_BASE + UINT64_C(0x20000))
static const uint32_t first_image[0x4000 / 4] = {
    [0] = UINT32_C(0xA57A1C08), [0x0fff] = UINT32_C(0xA57A1C09)
};
static const uint32_t second_image[0x4000 / 4] = {
    [0] = UINT32_C(0xA57A1C0A), [0x0fff] = UINT32_C(0xA57A1C0B)
};
static volatile sig_atomic_t fault_seen;

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-stage-probe: %s\n", message);
    fflush(stderr);
    sleep(2);
}

static int fill_on_read(uint64_t address) {
    if (address < LAZY_PAGE || address >= LAZY_PAGE + 0x4000) return 0;
    if (!ps5_memory_commit_copy(LAZY_PAGE, second_image, sizeof second_image)) return 0;
    fault_seen = 1;
    return 1;
}

int main(void) {
    char result[180];
    say("Astral stage probe: main reached");
    int reserved = plat_mem_reserve(GUEST_BASE, 0x100000, 0);
    snprintf(result, sizeof result, "Astral stage reserve: ok=%d", reserved);
    say(result);
    if (!reserved) goto exit_title;

    say("Astral stage probe: before 16 KiB copy-before-expose");
    int committed = ps5_memory_commit_copy(FIRST_PAGE, first_image, sizeof first_image);
    snprintf(result, sizeof result, "Astral stage first commit: ok=%d", committed);
    say(result);
    if (!committed) goto exit_title;
    volatile uint32_t *first = (volatile uint32_t *)(uintptr_t)FIRST_PAGE;
    uint32_t f0 = first[0], f1 = first[0x0fff];
    snprintf(result, sizeof result, "Astral stage first: %x/%x %s", f0, f1,
             f0 == UINT32_C(0xA57A1C08) && f1 == UINT32_C(0xA57A1C09) ? "PASS" : "FAIL");
    say(result);
    if (f0 != UINT32_C(0xA57A1C08) || f1 != UINT32_C(0xA57A1C09)) goto exit_title;

    plat_mem_read_fault_hook(fill_on_read);
    say("Astral stage probe: before untouched-page read");
    volatile uint32_t *second = (volatile uint32_t *)(uintptr_t)LAZY_PAGE;
    uint32_t s0 = second[0], s1 = second[0x0fff];
    snprintf(result, sizeof result, "Astral stage second: fault=%d %x/%x %s",
             (int)fault_seen, s0, s1,
             fault_seen && s0 == UINT32_C(0xA57A1C0A) &&
             s1 == UINT32_C(0xA57A1C0B) ? "PASS" : "FAIL");
    say(result);

exit_title:
    say("Astral stage probe: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
