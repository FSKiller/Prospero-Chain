/* Isolated PS5 virtual-address reservation probe. No direct memory mapping.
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
    fprintf(stderr, "astral-virtual-reserve-probe: %s; notification=%#x\n", message, (unsigned)rc);
    fflush(stderr);
}

int main(void) {
    checkpoint("Astral reserve probe: main reached");
    sleep(2);
    checkpoint("Astral reserve probe: before 1 MiB virtual reserve");
    sleep(2);

    /* Let the kernel choose a vacant address. The range has no physical pages. */
    void *address = NULL;
    int rc = sceKernelReserveVirtualRange(&address, 0x100000, 0, 0x100000);
    char result[180];
    snprintf(result, sizeof result, "Astral reserve result: rc=%#x addr=%p", (unsigned)rc, address);
    checkpoint(result);
    sleep(3);
    checkpoint("Astral reserve probe: requesting clean exit");
    sleep(2);
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1); /* Never return through CRT exit(). */
}
