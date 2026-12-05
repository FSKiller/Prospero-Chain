// PS5 implementation of platform.h guest-memory operations.
// Native VM protection is 16 KiB; Horizon's state table remains 4 KiB.
// This backend has not run as a whole on hardware. Separate console probes
// measured small fixed reservations, direct mappings, CPU access and native
// protection; large ranges, concurrency and fault behavior remain untested.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <ps5platform/kernel.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "ps5_memory.h"
#include "ps5_signal.h"

#define GUEST_PAGE UINT64_C(0x1000)
#define HOST_PAGE UINT64_C(0x4000)
#define UNIT UINT64_C(0x100000)
#define MAX_SINGLE_RESERVE_REQUEST (UINT64_C(16) << 30)
#define MAX_RESERVATIONS 8
#define MAX_ANON_ALLOCS 64

enum { PAGE_RESERVED, PAGE_NONE, PAGE_READ, PAGE_RW };

typedef struct {
    uint64_t start;
    uint64_t size;
    uint8_t *page;                 // 4 KiB guest states, PAGE_*
    int64_t *physical;             // one direct-memory allocation per mapped MiB
    uint16_t *active;              // guest pages not PAGE_RESERVED in each MiB
    int watch;
    int sparse;
} Reservation;

static Reservation regions[MAX_RESERVATIONS];
static unsigned region_count;
static struct { uint64_t start, size; } anon_allocs[MAX_ANON_ALLOCS];
static unsigned anon_count;
static pthread_mutex_t mem_lock = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local unsigned mem_lock_depth;
static int (*write_fault)(uint64_t);
static int (*read_fault)(uint64_t);

static void lock(void) {
    if (mem_lock_depth++ == 0) pthread_mutex_lock(&mem_lock);
}

static void unlock(void) {
    if (--mem_lock_depth == 0) pthread_mutex_unlock(&mem_lock);
}

static Reservation *containing(uint64_t a, uint64_t n) {
    for (unsigned i = 0; i < region_count; i++) {
        Reservation *r = &regions[i];
        if (a >= r->start && n <= r->size && a - r->start <= r->size - n) return r;
    }
    return NULL;
}

static int native_prot(const Reservation *r, uint64_t page) {
    // A 16 KiB host page takes the least restrictive permission of its four
    // guest subpages. PPSA99991 measured that a 4 KiB mprotect request also
    // changes its neighboring 4 KiB subpages. Metadata stays 4 KiB exact,
    // but hardware cannot enforce mixed guest permissions here.
    uint8_t s = PAGE_RESERVED;
    for (unsigned i = 0; i < HOST_PAGE / GUEST_PAGE; i++)
        if (r->page[page + i] > s) s = r->page[page + i];
    if (s == PAGE_RW) return PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE;
    if (s == PAGE_READ) return PS5_KERNEL_PROT_CPU_READ;
    return 0;
}

static int sync_native(Reservation *r, uint64_t a, uint64_t n) {
    uint64_t first = (a - r->start) & ~(HOST_PAGE - 1);
    uint64_t end = (a - r->start + n + HOST_PAGE - 1) & ~(HOST_PAGE - 1);
    for (uint64_t off = first; off < end; off += HOST_PAGE) {
        if (r->physical[off / UNIT] < 0) continue; // not physically mapped
        int prot = native_prot(r, off / GUEST_PAGE);
        if (sceKernelMprotect((void *)(uintptr_t)(r->start + off), HOST_PAGE, prot)) return 0;
    }
    return 1;
}

static int map_unit(Reservation *r, uint64_t index) {
    if (r->physical[index] >= 0) return 1;
    int64_t physical = 0;
    int rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), UNIT,
                                            PS5_KERNEL_DIRECT_ALIGNMENT,
                                            PS5_KERNEL_DIRECT_TYPE_CPU, &physical);
    if (rc) return 0;
    // Zero physical memory through an alias before it is visible at the guest
    // address. Mapping it read/write there first creates a race with readers.
    void *alias = NULL;
    rc = sceKernelMapDirectMemory(&alias, UNIT,
                                  PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE,
                                  0, physical, 0);
    if (rc || !alias) {
        sceKernelReleaseDirectMemory(physical, UNIT);
        return 0;
    }
    memset(alias, 0, UNIT); // released physical memory need not be zero-filled
    if (sceKernelMunmap(alias, UNIT)) return 0; // retain backing if still mapped
    void *at = (void *)(uintptr_t)(r->start + index * UNIT);
    if (r->sparse) {
        // A non-fixed hint must land exactly here. A fixed reserve could
        // replace an unrelated mapping that appeared in this logical range.
        void *placed = at;
        rc = sceKernelReserveVirtualRange(&placed, UNIT, 0, UNIT);
        if (rc || placed != at) {
            if (!rc) sceKernelMunmap(placed, UNIT);
            sceKernelReleaseDirectMemory(physical, UNIT);
            return 0;
        }
    }
    rc = sceKernelMapDirectMemory(&at, UNIT, 0, PS5_KERNEL_MAP_FIXED, physical, 0);
    if (rc || at != (void *)(uintptr_t)(r->start + index * UNIT)) {
        if (!rc) sceKernelMunmap(at, UNIT);
        if (r->sparse) sceKernelMunmap((void *)(uintptr_t)(r->start + index * UNIT), UNIT);
        sceKernelReleaseDirectMemory(physical, UNIT);
        return 0;
    }
    r->physical[index] = physical;
    return 1;
}

static int reserve_region(uint64_t addr, uint64_t n, int watch, int sparse) {
    if (!n || (addr & (UNIT - 1)) || n > UINT64_MAX - (UNIT - 1)) return 0;
    // The owner's console shut down during the 64 GiB alias request, as it
    // did in the earlier disabled memory probe. Refuse oversized single calls
    // until the alias region uses a reviewed sparse reservation design.
    if (!sparse && n > MAX_SINGLE_RESERVE_REQUEST) return 0;
    n = (n + UNIT - 1) & ~(UNIT - 1);
    if (addr + n < addr) return 0;
    lock();
    if (region_count == MAX_RESERVATIONS) { unlock(); return 0; }
    for (unsigned i = 0; i < region_count; i++) {
        Reservation *r = &regions[i];
        if (addr < r->start + r->size && r->start < addr + n) { unlock(); return 0; }
    }
    if (!sparse) {
        void *at = (void *)(uintptr_t)addr;
        // A fixed reservation can replace a live host mapping. Ask for this
        // address as a hint and accept it only when the kernel grants exactly
        // the requested span.
        int rc = sceKernelReserveVirtualRange(&at, n, 0, UNIT);
        if (rc || at != (void *)(uintptr_t)addr) {
            if (!rc) sceKernelMunmap(at, n);
            unlock();
            return 0;
        }
    }
    size_t pages = (size_t)(n / GUEST_PAGE), units = (size_t)(n / UNIT);
    uint8_t *states = calloc(pages, 1);
    int64_t *physical = malloc(units * sizeof *physical);
    uint16_t *active = calloc(units, sizeof *active);
    if (!states || !physical || !active) {
        free(states), free(physical), free(active);
        if (!sparse) sceKernelMunmap((void *)(uintptr_t)addr, n);
        unlock();
        return 0;
    }
    for (size_t i = 0; i < units; i++) physical[i] = -1;
    regions[region_count++] = (Reservation){addr, n, states, physical, active, watch, sparse};
    unlock();
    return 1;
}

int plat_mem_reserve(uint64_t addr, uint64_t n, int watch) {
    return reserve_region(addr, n, watch, 0);
}

int ps5_memory_reserve_sparse(uint64_t addr, uint64_t n, int watch) {
    return reserve_region(addr, n, watch, 1);
}

void *plat_mem_alloc(size_t n) {
    if (!n || n > SIZE_MAX - (HOST_PAGE - 1)) return NULL;
    size_t rounded = (n + HOST_PAGE - 1) & ~(size_t)(HOST_PAGE - 1);
    void *p = NULL;
    if (posix_memalign(&p, HOST_PAGE, rounded)) return NULL;
    memset(p, 0, rounded);
    lock();
    if (anon_count == MAX_ANON_ALLOCS) {
        unlock();
        free(p);
        return NULL;
    }
    anon_allocs[anon_count++] = (typeof(anon_allocs[0])){(uint64_t)(uintptr_t)p, rounded};
    unlock();
    return p;
}

int plat_mem_commit(uint64_t addr, size_t n) {
    if (!n) return 1;
    if ((addr | n) & (GUEST_PAGE - 1)) return 0;
    lock();
    Reservation *r = containing(addr, n);
    if (!r) { unlock(); return 0; }
    uint64_t first = (addr - r->start) / GUEST_PAGE, count = n / GUEST_PAGE;
    for (uint64_t p = first; p < first + count; p++) {
        uint64_t unit = p / (UNIT / GUEST_PAGE);
        if (!map_unit(r, unit)) { unlock(); return 0; }
        if (r->page[p] == PAGE_RESERVED) {
            // map_unit and decommit have already zeroed this page. Keep it
            // inaccessible until all requested pages have been prepared.
            r->active[unit]++;
        }
        r->page[p] = PAGE_RW;
    }
    int ok = sync_native(r, addr, n);
    unlock();
    return ok;
}

int ps5_memory_commit_copy(uint64_t addr, const void *source, size_t size) {
    if (!source || !size || (addr & (GUEST_PAGE - 1)) ||
        size > HOST_PAGE - (addr & (HOST_PAGE - 1))) return 0;
    size_t committed = (size + GUEST_PAGE - 1) & ~(size_t)(GUEST_PAGE - 1);
    lock();
    Reservation *r = containing(addr, committed);
    if (!r) { unlock(); return 0; }
    uint64_t first = (addr - r->start) / GUEST_PAGE;
    uint64_t count = committed / GUEST_PAGE;
    for (uint64_t p = first; p < first + count; p++)
        if (r->page[p] != PAGE_RESERVED) { unlock(); return 0; }
    uint64_t unit = (addr - r->start) / UNIT;
    if (!map_unit(r, unit)) { unlock(); return 0; }
    void *alias = NULL;
    int rc = sceKernelMapDirectMemory(&alias, UNIT,
                                      PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE,
                                      0, r->physical[unit], 0);
    if (rc || !alias) { unlock(); return 0; }
    memcpy((uint8_t *)alias + (addr - r->start) % UNIT, source, size);
    if (sceKernelMunmap(alias, UNIT)) { unlock(); return 0; }
    for (uint64_t p = first; p < first + count; p++) r->page[p] = PAGE_RW;
    r->active[unit] += (uint16_t)count;
    if (!sync_native(r, addr, committed)) {
        for (uint64_t p = first; p < first + count; p++) r->page[p] = PAGE_RESERVED;
        r->active[unit] -= (uint16_t)count;
        unlock();
        return 0;
    }
    unlock();
    return 1;
}

int plat_mem_decommit(uint64_t addr, uint64_t n) {
    if (!n) return 1;
    if ((addr | n) & (GUEST_PAGE - 1)) return 0;
    lock();
    Reservation *r = containing(addr, n);
    if (!r) { unlock(); return 0; }
    uint64_t first = (addr - r->start) / GUEST_PAGE, count = n / GUEST_PAGE;
    for (uint64_t p = first; p < first + count; p++) {
        if (r->page[p] == PAGE_RESERVED) continue;
        uint64_t unit = p / (UNIT / GUEST_PAGE);
        uint64_t host = (p * GUEST_PAGE) & ~(HOST_PAGE - 1);
        if (sceKernelMprotect((void *)(uintptr_t)(r->start + host), HOST_PAGE,
                               PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE)) { unlock(); return 0; }
        memset((void *)(uintptr_t)(r->start + p * GUEST_PAGE), 0, GUEST_PAGE);
        r->page[p] = PAGE_RESERVED;
        r->active[unit]--;
    }
    if (!sync_native(r, addr, n)) { unlock(); return 0; }
    // Keep zeroed, fully released MiB units mapped until process exit. This
    // avoids tearing down a mapping that a concurrent guest thread may read.
    unlock();
    return 1;
}

int plat_mem_protect(uint64_t addr, uint64_t n, int prot) {
    if (!n) return 1;
    if ((addr | n) & (GUEST_PAGE - 1) || prot < PLAT_PROT_NONE || prot > PLAT_PROT_RW) return 0;
    lock();
    Reservation *r = containing(addr, n);
    if (!r) {
        for (unsigned i = 0; i < anon_count; i++) {
            uint64_t start = anon_allocs[i].start, size = anon_allocs[i].size;
            if (addr >= start && n <= size && addr - start <= size - n &&
                !(addr & (HOST_PAGE - 1)) && !(n & (HOST_PAGE - 1))) {
                int native = prot == PLAT_PROT_RW ? PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE
                           : prot == PLAT_PROT_READ ? PS5_KERNEL_PROT_CPU_READ : 0;
                int ok = !sceKernelMprotect((void *)(uintptr_t)addr, n, native);
                unlock();
                return ok;
            }
        }
        unlock();
        return 0;
    }
    uint64_t first = (addr - r->start) / GUEST_PAGE, count = n / GUEST_PAGE;
    for (uint64_t p = first; p < first + count; p++)
        if (r->page[p] == PAGE_RESERVED) { unlock(); return 0; }
    for (uint64_t p = first; p < first + count; p++) r->page[p] = (uint8_t)(prot + PAGE_NONE);
    int ok = sync_native(r, addr, n);
    unlock();
    return ok;
}

int plat_mem_state(uint64_t addr, uint64_t limit, uint64_t *end) {
    if (limit <= addr) { *end = addr; return PLAT_MEM_FREE; }
    lock();
    Reservation *r = containing(addr, 1);
    if (!r) {
        uint64_t stop = limit;
        for (unsigned i = 0; i < region_count; i++)
            if (regions[i].start > addr && regions[i].start < stop) stop = regions[i].start;
        *end = stop;
        unlock();
        return PLAT_MEM_FREE;
    }
    uint64_t p = (addr - r->start) / GUEST_PAGE;
    uint8_t s = r->page[p];
    uint64_t stop = limit < r->start + r->size ? limit : r->start + r->size;
    while (p < r->size / GUEST_PAGE && r->start + p * GUEST_PAGE < stop && r->page[p] == s) p++;
    uint64_t run_end = r->start + p * GUEST_PAGE;
    *end = run_end < stop ? run_end : stop;
    unlock();
    return s == PAGE_RESERVED ? PLAT_MEM_RESERVED : s - PAGE_NONE;
}

uint64_t plat_mem_written(uint64_t addr, uint64_t n, uint64_t *pages, uint64_t max, int reset) {
    (void)addr; (void)n; (void)pages; (void)max; (void)reset;
    return UINT64_MAX; // PS5 unified memory does not expose 4 KiB write watch
}
void plat_mem_will_write(uint64_t addr, uint64_t n) { (void)addr; (void)n; }

void *plat_mem_stage(uint64_t n) {
    if (!n || n > SIZE_MAX || (n & (GUEST_PAGE - 1))) return NULL;
    void *p = NULL;
    return posix_memalign(&p, GUEST_PAGE, (size_t)n) ? NULL : p;
}

int plat_mem_replace(uint64_t addr, void *stage, uint64_t n) {
    if (!stage || !n || n > SIZE_MAX || !plat_mem_protect(addr, n, PLAT_PROT_RW)) return 0;
    memcpy((void *)(uintptr_t)addr, stage, (size_t)n);
    free(stage);
    return 1;
}

void plat_mem_fault_hook(int (*fn)(uint64_t)) {
    write_fault = fn;
    if (!ps5_signal_install()) abort();
}
void plat_mem_read_fault_hook(int (*fn)(uint64_t)) {
    read_fault = fn;
    if (!ps5_signal_install()) abort();
}
int ps5_memory_fault(uint64_t address, int write) {
    int (*hook)(uint64_t) = write ? write_fault : read_fault;
    return hook ? hook(address) : 0;
}

int plat_mem_readable(uint64_t addr, uint64_t n) {
    if (!n) return 1;
    if (addr + n < addr) return 0;
    lock();
    Reservation *r = containing(addr, n);
    if (!r) { unlock(); return 0; }
    uint64_t first = (addr - r->start) / GUEST_PAGE;
    uint64_t last = (addr + n - 1 - r->start) / GUEST_PAGE;
    for (uint64_t p = first; p <= last; p++)
        if (r->page[p] < PAGE_READ) { unlock(); return 0; }
    unlock();
    return 1;
}

int plat_mem_read(uint64_t addr, void *out, size_t n) {
    if (!n) return 1;
    // Keep mapping changes out between the state check and the copy.
    lock();
    int readable = 1;
    if (addr + n < addr) readable = 0;
    Reservation *r = readable ? containing(addr, n) : NULL;
    if (!r) readable = 0;
    if (readable) {
        uint64_t first = (addr - r->start) / GUEST_PAGE;
        uint64_t last = (addr + n - 1 - r->start) / GUEST_PAGE;
        for (uint64_t p = first; p <= last; p++)
            if (r->page[p] < PAGE_READ) { readable = 0; break; }
    }
    if (readable) memcpy(out, (const void *)(uintptr_t)addr, n);
    unlock();
    return readable;
}

void *plat_aligned_alloc(size_t size, size_t align) {
    void *p = NULL;
    return align && !(align & (align - 1)) && !posix_memalign(&p, align, size) ? p : NULL;
}
void plat_aligned_free(void *p) { free(p); }
#endif
