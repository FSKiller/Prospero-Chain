// PS5 title flexible-memory budget for runtime diagnostics.
// Direct-memory and GPU allocations are separate and are not included here.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <ps5platform/kernel.h>
#include <stdint.h>
#include <stdlib.h>

#include "platform.h"

// The payload SDK exposes flexible-memory totals, but not the host-wide CPU,
// GPU-engine or temperature counters expected by the desktop overlay.
struct PlatLoad { int unused; };
PlatLoad *plat_load_open(const uint8_t *gpu_luid, int pci_bus, int integrated) {
    (void)gpu_luid; (void)pci_bus; (void)integrated;
    return calloc(1, sizeof(PlatLoad));
}
void plat_load_close(PlatLoad *l) { free(l); }
void plat_cpu_load(PlatLoad *l, float *total_pct, float *proc_pct, float *temp_c) {
    (void)l;
    if (total_pct) *total_pct = -1;
    if (proc_pct) *proc_pct = -1;
    if (temp_c) *temp_c = -1;
}
void plat_gpu_load(PlatLoad *l, float *load_pct, float *vram_used_mb) {
    (void)l;
    if (load_pct) *load_pct = -1;
    if (vram_used_mb) *vram_used_mb = -1;
}

static void flexible_bytes(uint64_t *used, uint64_t *total) {
    size_t configured = 0, available = 0;
    int a = sceKernelConfiguredFlexibleMemorySize(&configured);
    int b = sceKernelAvailableFlexibleMemorySize(&available);
    if (a || b || available > configured) { *used = *total = UINT64_MAX; return; }
    *total = configured;
    *used = configured - available;
}

void plat_mem_info(float *used_mb, float *total_mb, float *proc_mb) {
    uint64_t used, total;
    flexible_bytes(&used, &total);
    if (used_mb) *used_mb = used == UINT64_MAX ? -1 : (float)((double)used / 1048576.0);
    if (total_mb) *total_mb = total == UINT64_MAX ? -1 : (float)((double)total / 1048576.0);
    if (proc_mb) *proc_mb = -1; // Flexible pool usage is not process residency.
}

void plat_commit_info(double *proc_mb, double *used_mb, double *limit_mb) {
    uint64_t used, total;
    flexible_bytes(&used, &total);
    if (proc_mb) *proc_mb = -1;
    if (used_mb) *used_mb = used == UINT64_MAX ? -1 : (double)used / 1048576.0;
    if (limit_mb) *limit_mb = total == UINT64_MAX ? -1 : (double)total / 1048576.0;
}

void plat_process_memory(uint64_t *resident, uint64_t *private_bytes) {
    // The payload SDK does not provide current process residency counters.
    if (resident) *resident = 0;
    if (private_bytes) *private_bytes = 0;
}
#endif
