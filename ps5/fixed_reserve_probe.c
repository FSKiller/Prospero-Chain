/* Isolated PS5 fixed-address virtual reservation probe. No direct mapping.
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
    fprintf(stderr, "astral-fixed-reserve-probe: %s; notification=%#x\n", message, (unsigned)rc);
    fflush(stderr);
}

int main(void) {
    checkpoint("Astral fixed probe: main reached");
    sleep(2);
    checkpoint("Astral fixed probe: before 1 MiB at 0x100000000");
    sleep(2);

    /* Astral Chain's low guest region starts at 4 GiB. Reserve only 1 MiB. */
    void *address = (void *)(uintptr_t)UINT64_C(0x100000000);
    int rc = sceKernelReserveVirtualRange(&address, 0x100000,
                                           PS5_KERNEL_MAP_FIXED, 0);
    char result[200];
    snprintf(result, sizeof result, "Astral fixed result: rc=%#x addr=%p", (unsigned)rc, address);
    checkpoint(result);
    sleep(3);
    checkpoint("Astral fixed probe: requesting clean exit");
    sleep(2);
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
