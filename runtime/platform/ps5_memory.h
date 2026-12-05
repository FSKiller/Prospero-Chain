// PS5 guest-memory fault hook for the PS5 platform signal adapter.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
#include <stdint.h>

// Returns 1 if the registered guest hook handled a fault and execution may
// retry. This does not create a mapping for an uncommitted guest page.
int ps5_memory_fault(uint64_t address, int write);

// Fill one 16 KiB native page through a writable direct-memory alias, then
// expose its guest pages. The caller owns source and serializes same-page
// faults. Bytes outside [address, address + size) stay zero.
int ps5_memory_commit_copy(uint64_t address, const void *source, size_t size);

// Register a logical guest region without one huge kernel reservation. Each
// 1 MiB unit is reserved at its fixed address when first committed.
int ps5_memory_reserve_sparse(uint64_t address, uint64_t size, int watch);
