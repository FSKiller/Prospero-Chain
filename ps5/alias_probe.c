/* Isolated PS5 direct-memory alias visibility probe. No game data. */
// SPDX-License-Identifier: GPL-3.0-or-later
#include <ps5platform/kernel.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-alias-probe: %s\n", message);
    fflush(stderr);
    sleep(2);
}

int main(void) {
    char message[180];
    int64_t physical = -1;
    void *alias = NULL;
    void *guest = (void *)(uintptr_t)UINT64_C(0x100010000);
    void *reserve = (void *)(uintptr_t)UINT64_C(0x100000000);
    int alias_mapped = 0, guest_mapped = 0;
    say("Astral alias probe: main reached");
    int rc = sceKernelReserveVirtualRange(&reserve, 0x100000, PS5_KERNEL_MAP_FIXED, 0);
    snprintf(message, sizeof message, "Astral alias reserve: rc=%#x addr=%p", (unsigned)rc, reserve);
    say(message);
    if (rc || reserve != (void *)(uintptr_t)UINT64_C(0x100000000)) goto exit_title;

    rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), 0x10000,
                                        PS5_KERNEL_DIRECT_ALIGNMENT,
                                        PS5_KERNEL_DIRECT_TYPE_CPU, &physical);
    snprintf(message, sizeof message, "Astral alias alloc: rc=%#x phys=%#llx",
             (unsigned)rc, (unsigned long long)physical);
    say(message);
    if (rc) goto exit_title;

    say("Astral alias probe: before writable alias map");
    rc = sceKernelMapDirectMemory(&alias, 0x10000,
                                  PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE,
                                  0, physical, 0);
    snprintf(message, sizeof message, "Astral alias writable map: rc=%#x addr=%p", (unsigned)rc, alias);
    say(message);
    if (!rc) alias_mapped = 1;
    if (rc || !alias) goto cleanup;

    say("Astral alias probe: before inaccessible guest map");
    rc = sceKernelMapDirectMemory(&guest, 0x10000, 0, PS5_KERNEL_MAP_FIXED, physical, 0);
    snprintf(message, sizeof message, "Astral alias guest map: rc=%#x addr=%p", (unsigned)rc, guest);
    say(message);
    if (!rc) guest_mapped = 1;
    if (rc || guest != (void *)(uintptr_t)UINT64_C(0x100010000)) goto cleanup;

    // Fill through the alias while the guest mapping is inaccessible.
    ((volatile uint32_t *)alias)[0] = UINT32_C(0xA57A1C06);
    ((volatile uint32_t *)alias)[0x3fff] = UINT32_C(0xA57A1C07);
    say("Astral alias probe: before guest read enable");
    rc = sceKernelMprotect(guest, 0x10000, PS5_KERNEL_PROT_CPU_READ);
    snprintf(message, sizeof message, "Astral alias protect: rc=%#x", (unsigned)rc);
    say(message);
    if (!rc) {
        volatile uint32_t *words = guest;
        uint32_t first = words[0], last = words[0x3fff];
        snprintf(message, sizeof message, "Astral alias visible: first=%#x last=%#x %s",
                 first, last, first == UINT32_C(0xA57A1C06) &&
                 last == UINT32_C(0xA57A1C07) ? "PASS" : "FAIL");
        say(message);
    }

cleanup:
    if (guest_mapped) {
        rc = sceKernelMunmap(guest, 0x10000);
        snprintf(message, sizeof message, "Astral alias guest unmap: rc=%#x", (unsigned)rc);
        say(message);
        if (rc) physical = -1;
    }
    if (alias_mapped) {
        rc = sceKernelMunmap(alias, 0x10000);
        snprintf(message, sizeof message, "Astral alias writable unmap: rc=%#x", (unsigned)rc);
        say(message);
        if (rc) physical = -1;
    }
    if (physical >= 0) {
        rc = sceKernelReleaseDirectMemory(physical, 0x10000);
        snprintf(message, sizeof message, "Astral alias release: rc=%#x", (unsigned)rc);
        say(message);
    }
exit_title:
    say("Astral alias probe: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
