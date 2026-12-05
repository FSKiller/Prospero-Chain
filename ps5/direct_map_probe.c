/* Isolated PS5 fixed direct-memory mapping probe. No memory access.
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
    fprintf(stderr, "astral-direct-map-probe: %s; notification=%#x\n", message, (unsigned)rc);
    fflush(stderr);
}

int main(void) {
    char result[200];
    checkpoint("Astral map probe: main reached");
    sleep(2);
    checkpoint("Astral map probe: before fixed 1 MiB reserve");
    sleep(2);
    void *reservation = (void *)(uintptr_t)UINT64_C(0x100000000);
    int rc = sceKernelReserveVirtualRange(&reservation, 0x100000,
                                           PS5_KERNEL_MAP_FIXED, 0);
    snprintf(result, sizeof result, "Astral map reserve: rc=%#x addr=%p", (unsigned)rc, reservation);
    checkpoint(result);
    if (rc == 0 && reservation == (void *)(uintptr_t)UINT64_C(0x100000000)) {
        int64_t total = sceKernelGetDirectMemorySize();
        if (total > 0) {
            sleep(2);
            checkpoint("Astral map probe: before 64 KiB allocation");
            int64_t physical = -1;
            rc = sceKernelAllocateDirectMemory(0, total, 0x10000,
                                               PS5_KERNEL_DIRECT_ALIGNMENT,
                                               PS5_KERNEL_DIRECT_TYPE_CPU, &physical);
            snprintf(result, sizeof result, "Astral map alloc: rc=%#x phys=%#llx",
                     (unsigned)rc, (unsigned long long)physical);
            checkpoint(result);
            if (rc == 0) {
                sleep(2);
                checkpoint("Astral map probe: before fixed 64 KiB map");
                sleep(2);
                void *mapped = (void *)(uintptr_t)UINT64_C(0x100010000);
                int map_rc = sceKernelMapDirectMemory(&mapped, 0x10000,
                                  PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE,
                                  PS5_KERNEL_MAP_FIXED, physical, 0);
                snprintf(result, sizeof result, "Astral map result: rc=%#x addr=%p",
                         (unsigned)map_rc, mapped);
                checkpoint(result);
                if (map_rc == 0) {
#ifdef ASTRAL_PROBE_TOUCH
                    if (mapped == (void *)(uintptr_t)UINT64_C(0x100010000)) {
                        volatile uint32_t *words = (volatile uint32_t *)mapped;
                        sleep(2);
                        checkpoint("Astral touch probe: before first word write/read");
                        sleep(2);
                        words[0] = UINT32_C(0xA57A1C01);
                        uint32_t first = words[0];
                        snprintf(result, sizeof result, "Astral touch first: value=%#x %s",
                                 first, first == UINT32_C(0xA57A1C01) ? "PASS" : "FAIL");
                        checkpoint(result);
                        sleep(2);
                        checkpoint("Astral touch probe: before last word write/read");
                        sleep(2);
                        words[(0x10000 / sizeof *words) - 1] = UINT32_C(0xA57A1C02);
                        uint32_t last = words[(0x10000 / sizeof *words) - 1];
                        snprintf(result, sizeof result, "Astral touch last: value=%#x %s",
                                 last, last == UINT32_C(0xA57A1C02) ? "PASS" : "FAIL");
                        checkpoint(result);
                    }
#endif
#ifdef ASTRAL_PROBE_PROTECT
                    if (mapped == (void *)(uintptr_t)UINT64_C(0x100010000)) {
                        uint8_t *base = (uint8_t *)mapped;
                        sleep(2);
                        checkpoint("Astral protect probe: before 16 KiB read-only");
                        sleep(2);
                        int p16 = sceKernelMprotect(base, 0x4000, PS5_KERNEL_PROT_CPU_READ);
                        snprintf(result, sizeof result, "Astral protect16: rc=%#x", (unsigned)p16);
                        checkpoint(result);
                        if (p16 == 0) {
                            void *start = NULL, *end = NULL;
                            uint32_t q0 = 0, q16 = 0, q20 = 0, q32 = 0;
                            int e0 = sceKernelQueryMemoryProtection(base, &start, &end, &q0);
                            int e16 = sceKernelQueryMemoryProtection(base + 0x4000, &start, &end, &q16);
                            snprintf(result, sizeof result,
                                     "Astral protect16 query: e0=%#x q0=%#x e16=%#x q16=%#x",
                                     (unsigned)e0, q0, (unsigned)e16, q16);
                            checkpoint(result);
                            sleep(2);
                            checkpoint("Astral protect probe: before 4 KiB read-only");
                            sleep(2);
                            int p4 = sceKernelMprotect(base + 0x4000, 0x1000,
                                                        PS5_KERNEL_PROT_CPU_READ);
                            snprintf(result, sizeof result, "Astral protect4: rc=%#x", (unsigned)p4);
                            checkpoint(result);
                            if (p4 == 0) {
                                e16 = sceKernelQueryMemoryProtection(base + 0x4000, &start, &end, &q16);
                                int e20 = sceKernelQueryMemoryProtection(base + 0x5000, &start, &end, &q20);
                                int e32 = sceKernelQueryMemoryProtection(base + 0x8000, &start, &end, &q32);
                                snprintf(result, sizeof result,
                                         "Astral protect4 query: e=%x/%x/%x q=%x/%x/%x",
                                         (unsigned)e16, (unsigned)e20, (unsigned)e32,
                                         q16, q20, q32);
                                checkpoint(result);
                            }
                        }
                    }
#endif
                    sleep(2);
                    checkpoint("Astral map probe: before unmap");
                    int unmap_rc = sceKernelMunmap(mapped, 0x10000);
                    snprintf(result, sizeof result, "Astral map unmap: rc=%#x", (unsigned)unmap_rc);
                    checkpoint(result);
                    if (unmap_rc != 0) physical = -1; /* leave backing to process teardown */
                }
                if (physical >= 0) {
                    sleep(2);
                    checkpoint("Astral map probe: before physical release");
                    int release_rc = sceKernelReleaseDirectMemory(physical, 0x10000);
                    snprintf(result, sizeof result, "Astral map release: rc=%#x", (unsigned)release_rc);
                    checkpoint(result);
                }
            }
        } else {
            checkpoint("Astral map probe: direct pool unavailable");
        }
    }
    sleep(3);
    checkpoint("Astral map probe: requesting clean exit");
    sleep(2);
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}
