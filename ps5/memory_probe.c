/* DISABLED: this probe caused a full PS5 system crash on the owner's console.
 * Keep only for offline diagnosis. Do not rebuild or deploy this source.
 */
#include <ps5platform/kernel.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    char prefix[45];
    char message[3075];
} Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);

static void say(const char *message) {
    Notice n = {0};
    snprintf(n.message, sizeof n.message, "%s", message);
    sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
    fprintf(stderr, "%s\n", message);
}

static int reserve(uint64_t base, size_t size) {
    void *p = (void *)(uintptr_t)base;
    int rc = sceKernelReserveVirtualRange(&p, size, PS5_KERNEL_MAP_FIXED, 0);
    return rc == 0 && p == (void *)(uintptr_t)base;
}

int main(void) {
    const uint64_t low = UINT64_C(0x100000000);
    const uint64_t alias = UINT64_C(0x400000000);
    const uint64_t mods = UINT64_C(0x7000000000);
    int a = reserve(mods, UINT64_C(0x273d50000));
    int b = reserve(low, UINT64_C(6) << 30);
    int c = reserve(alias, UINT64_C(64) << 30);
    int alloc = -1, app_alloc = -1, map = -1, p4 = -1, p16 = -1;
    uint32_t q0 = 0, q4 = 0, q8 = 0;
    int64_t phys = 0;
    if (b) {
        alloc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(),
                                               PS5_KERNEL_DIRECT_ALIGNMENT,
                                               PS5_KERNEL_DIRECT_ALIGNMENT,
                                               PS5_KERNEL_DIRECT_TYPE_CPU, &phys);
        if (alloc != 0)
            app_alloc = sceKernelAllocateDirectMemoryForApp(0, sceKernelGetDirectMemorySize(),
                                                             PS5_KERNEL_DIRECT_ALIGNMENT,
                                                             PS5_KERNEL_DIRECT_ALIGNMENT,
                                                             PS5_KERNEL_DIRECT_TYPE_CPU, &phys);
        if (alloc == 0 || app_alloc == 0) {
            void *p = (void *)(uintptr_t)(low + UINT64_C(0x10000));
            map = sceKernelMapDirectMemory(&p, PS5_KERNEL_DIRECT_ALIGNMENT,
                                           PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE,
                                           PS5_KERNEL_MAP_FIXED, phys, 0);
            if (map == 0) {
                p4 = sceKernelMprotect((char *)p + 4096, 4096, PS5_KERNEL_PROT_CPU_READ);
                p16 = sceKernelMprotect((char *)p + 16384, 16384, PS5_KERNEL_PROT_CPU_READ);
                void *start = 0, *end = 0;
                sceKernelQueryMemoryProtection(p, &start, &end, &q0);
                sceKernelQueryMemoryProtection((char *)p + 4096, &start, &end, &q4);
                sceKernelQueryMemoryProtection((char *)p + 8192, &start, &end, &q8);
            }
        }
    }
    char result[300];
    snprintf(result, sizeof result,
             "Astral PS5 memory probe: module=%d low6G=%d alias64G=%d alloc=%x app=%x map=%x protect4K=%x protect16K=%x q0=%x q4=%x q8=%x",
             a, b, c, (unsigned)alloc, (unsigned)app_alloc, (unsigned)map, (unsigned)p4, (unsigned)p16,
             q0, q4, q8);
    say(result);
    return 0;
}
