/* Isolated PS5 native read-fault probe using the Astral signal adapter.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <ps5platform/kernel.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "platform/platform.h"

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

static volatile uint32_t *fault_page;
static volatile sig_atomic_t fault_seen;

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-read-fault-probe: %s\n", message);
    fflush(stderr);
    sleep(2);
}

static int fill_on_read(uint64_t address) {
    uintptr_t base = (uintptr_t)fault_page;
    if (!base || address < base || address >= base + 0x4000) return 0;
    if (sceKernelMprotect((void *)base, 0x4000,
                          PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE)) return 0;
    fault_page[0] = UINT32_C(0xA57A1C04);
    fault_seen = 1;
    return 1;
}

int main(void) {
    char result[180];
    void *reservation = (void *)(uintptr_t)UINT64_C(0x100000000);
    int64_t physical = -1;
    void *mapped = NULL;
    say("Astral read-fault probe: main reached");

    int rc = sceKernelReserveVirtualRange(&reservation, 0x100000,
                                           PS5_KERNEL_MAP_FIXED, 0);
    snprintf(result, sizeof result, "Astral fault reserve: rc=%#x addr=%p", (unsigned)rc, reservation);
    say(result);
    if (rc || reservation != (void *)(uintptr_t)UINT64_C(0x100000000)) goto exit_title;

    int64_t total = sceKernelGetDirectMemorySize();
    if (total <= 0) goto exit_title;
    rc = sceKernelAllocateDirectMemory(0, total, 0x10000,
                                       PS5_KERNEL_DIRECT_ALIGNMENT,
                                       PS5_KERNEL_DIRECT_TYPE_CPU, &physical);
    snprintf(result, sizeof result, "Astral fault alloc: rc=%#x phys=%#llx",
             (unsigned)rc, (unsigned long long)physical);
    say(result);
    if (rc) goto exit_title;

    mapped = (void *)(uintptr_t)UINT64_C(0x100010000);
    rc = sceKernelMapDirectMemory(&mapped, 0x10000,
              PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE,
              PS5_KERNEL_MAP_FIXED, physical, 0);
    snprintf(result, sizeof result, "Astral fault map: rc=%#x addr=%p", (unsigned)rc, mapped);
    say(result);
    if (rc || mapped != (void *)(uintptr_t)UINT64_C(0x100010000)) goto cleanup;

    fault_page = mapped;
    plat_mem_read_fault_hook(fill_on_read);
    rc = sceKernelMprotect(mapped, 0x4000, 0);
    snprintf(result, sizeof result, "Astral fault protect-none: rc=%#x", (unsigned)rc);
    say(result);
    if (!rc) {
        say("Astral read-fault probe: before first protected read");
        uint32_t value = fault_page[0]; // SIGSEGV should fill and retry this read.
        snprintf(result, sizeof result, "Astral read fault: seen=%d value=%#x %s",
                 (int)fault_seen, value,
                 fault_seen && value == UINT32_C(0xA57A1C04) ? "PASS" : "FAIL");
        say(result);
    }

cleanup:
    if (mapped == (void *)(uintptr_t)UINT64_C(0x100010000)) {
        int unmap = sceKernelMunmap(mapped, 0x10000);
        snprintf(result, sizeof result, "Astral fault unmap: rc=%#x", (unsigned)unmap);
        say(result);
        if (unmap) physical = -1;
    }
    if (physical >= 0) {
        int release = sceKernelReleaseDirectMemory(physical, 0x10000);
        snprintf(result, sizeof result, "Astral fault release: rc=%#x", (unsigned)release);
        say(result);
    }

exit_title:
    say("Astral read-fault probe: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
