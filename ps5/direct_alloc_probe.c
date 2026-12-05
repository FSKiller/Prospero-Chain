/* Isolated PS5 64 KiB direct-memory allocation probe. No virtual mapping.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <ps5platform/kernel.h>
#include <stdint.h>
#include <stdio.h>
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
    fprintf(stderr, "astral-direct-alloc-probe: %s; notification=%#x\n", message, (unsigned)rc);
    fflush(stderr);
}

int main(void) {
    checkpoint("Astral direct probe: main reached");
    sleep(2);
    int64_t total = sceKernelGetDirectMemorySize();
    char result[200];
    snprintf(result, sizeof result, "Astral direct pool bytes: %lld", (long long)total);
    checkpoint(result);
    if (total > 0) {
        checkpoint("Astral direct probe: before 64 KiB allocation");
        sleep(2);
        int64_t physical = -1;
        int rc = sceKernelAllocateDirectMemory(0, total, 0x10000,
                                               PS5_KERNEL_DIRECT_ALIGNMENT,
                                               PS5_KERNEL_DIRECT_TYPE_CPU,
                                               &physical);
        snprintf(result, sizeof result, "Astral direct alloc: rc=%#x phys=%#llx",
                 (unsigned)rc, (unsigned long long)physical);
        checkpoint(result);
        if (rc == 0) {
            sleep(2);
            checkpoint("Astral direct probe: before release");
            int release_rc = sceKernelReleaseDirectMemory(physical, 0x10000);
            snprintf(result, sizeof result, "Astral direct release: rc=%#x", (unsigned)release_rc);
            checkpoint(result);
        }
    }
    sleep(3);
    checkpoint("Astral direct probe: requesting clean exit");
    sleep(2);
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
