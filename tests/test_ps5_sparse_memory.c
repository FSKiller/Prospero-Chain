// Host-side collision test for the PS5 sparse guest alias backend.
// Compile with the PS5 SDK reference host kernel mock, never run on console.
// SPDX-License-Identifier: GPL-3.0-or-later
#define _GNU_SOURCE 1
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

#include "platform/platform.h"
#include "platform/ps5_memory.h"
#include "host_kernel.h"

int ps5_signal_install(void) { return 1; }

static int check(int ok, const char *what) {
    if (ok) return 1;
    fprintf(stderr, "FAIL: %s\n", what);
    return 0;
}

int main(void) {
    const uint64_t base = UINT64_C(0x5000000000);
    const uint64_t alias_size = UINT64_C(64) << 30;
    const uint64_t unit = UINT64_C(0x100000);
    const uint64_t occupied_fixed = base + alias_size + unit;
    void *fixed = mmap((void *)(uintptr_t)occupied_fixed, unit,
                       PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (!check(fixed == (void *)(uintptr_t)occupied_fixed, "fixed collision setup")) return 1;
    *(volatile uint32_t *)fixed = UINT32_C(0xa57a1c08);
    if (!check(!plat_mem_reserve(occupied_fixed, unit, 0), "fixed reserve refuses occupied address")) return 1;
    if (!check(*(volatile uint32_t *)fixed == UINT32_C(0xa57a1c08),
               "failed fixed reserve preserved host mapping")) return 1;
    if (!check(!munmap(fixed, unit), "remove fixed collision")) return 1;
    if (!check(!plat_mem_reserve(base, alias_size, 1), "64 GiB single reservation must be blocked")) return 1;
    if (!check(ps5_memory_reserve_sparse(base, alias_size, 1), "logical alias registration")) return 1;

    void *occupied = mmap((void *)(uintptr_t)(base + unit), unit,
                          PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (!check(occupied == (void *)(uintptr_t)(base + unit), "host collision setup")) return 1;
    *(volatile uint32_t *)occupied = UINT32_C(0xa57a1c09);
    long long allocations_before = host_direct_allocations();
    if (!check(!plat_mem_commit(base + unit, 0x1000), "commit refuses occupied address")) return 1;
    if (!check(host_direct_allocations() == allocations_before,
               "failed commit released its direct allocation")) return 1;
    if (!check(*(volatile uint32_t *)occupied == UINT32_C(0xa57a1c09),
               "failed commit preserved host mapping")) return 1;
    if (!check(!munmap(occupied, unit), "remove host collision")) return 1;

    if (!check(plat_mem_commit(base + unit, 0x1000), "commit after collision clears")) return 1;
    *(volatile uint32_t *)(uintptr_t)(base + unit) = UINT32_C(0xa57a1c0a);
    if (!check(*(volatile uint32_t *)(uintptr_t)(base + unit) == UINT32_C(0xa57a1c0a),
               "committed alias readback")) return 1;
    if (!check(plat_mem_decommit(base + unit, 0x1000), "decommit alias page")) return 1;
    puts("PASS: sparse alias avoids a host mapping and commits on demand");
    return 0;
}
