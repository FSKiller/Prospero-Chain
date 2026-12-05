// PS5 x86-64 fibers for guest threads. Based on the runtime's Linux switch.
// Console stack mapping and cross-thread migration remain untested.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <ps5platform/kernel.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>

#include "platform.h"

#define FIBER_GUARD ((size_t)0x4000)

struct PlatFiber {
    void *sp;
    void *stack; // NULL for the thread's original context
    size_t size;
};

void plat_fiber_swap(void **save, void *load);
void plat_fiber_entry(void);
__asm__(".text\n"
        ".globl plat_fiber_swap\n"
        ".type plat_fiber_swap, @function\n"
        ".p2align 4\n"
        "plat_fiber_swap:\n"
        "    pushq %rbp\n"
        "    pushq %rbx\n"
        "    pushq %r12\n"
        "    pushq %r13\n"
        "    pushq %r14\n"
        "    pushq %r15\n"
        "    subq $16, %rsp\n"
        "    stmxcsr 8(%rsp)\n"
        "    fnstcw (%rsp)\n"
        "    movq %rsp, (%rdi)\n"
        "    movq %rsi, %rsp\n"
        "    fldcw (%rsp)\n"
        "    ldmxcsr 8(%rsp)\n"
        "    addq $16, %rsp\n"
        "    popq %r15\n"
        "    popq %r14\n"
        "    popq %r13\n"
        "    popq %r12\n"
        "    popq %rbx\n"
        "    popq %rbp\n"
        "    ret\n"
        ".size plat_fiber_swap, .-plat_fiber_swap\n"
        ".globl plat_fiber_entry\n"
        ".type plat_fiber_entry, @function\n"
        ".p2align 4\n"
        "plat_fiber_entry:\n"
        "    movq %r13, %rdi\n"
        "    callq *%r12\n"
        "    ud2\n"
        ".size plat_fiber_entry, .-plat_fiber_entry\n");

static _Thread_local PlatFiber *fiber_cur;
static _Thread_local PlatFiber fiber_own;

PlatFiber *plat_fiber_self(void) {
    fiber_own = (PlatFiber){0};
    fiber_cur = &fiber_own;
    return &fiber_own;
}

void plat_fiber_unself(void) { fiber_cur = NULL; }

PlatFiber *plat_fiber_new(size_t stack, void (*fn)(void *), void *arg) {
    if (!fn || stack < FIBER_GUARD * 2 || stack > SIZE_MAX - (FIBER_GUARD - 1)) return NULL;
    stack = (stack + FIBER_GUARD - 1) & ~(FIBER_GUARD - 1);
    PlatFiber *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    void *mapping = mmap(NULL, stack, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANON | MAP_STACK, -1, 0);
    if (mapping == MAP_FAILED)
        mapping = mmap(NULL, stack, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANON, -1, 0);
    if (mapping == MAP_FAILED || sceKernelMprotect(mapping, FIBER_GUARD, 0)) {
        if (mapping != MAP_FAILED) munmap(mapping, stack);
        free(f);
        return NULL;
    }
    f->stack = mapping;
    f->size = stack;
    uint64_t *top = (uint64_t *)(((uintptr_t)mapping + stack) & ~(uintptr_t)15);
    uint64_t *sp = top - 9;
    sp[0] = 0x037f; // x87 control word
    sp[1] = 0x1f80; // MXCSR
    sp[2] = sp[3] = 0; // r15, r14
    sp[4] = (uint64_t)(uintptr_t)arg; // r13
    sp[5] = (uint64_t)(uintptr_t)fn; // r12
    sp[6] = sp[7] = 0; // rbx, rbp
    sp[8] = (uint64_t)(uintptr_t)plat_fiber_entry;
    f->sp = sp;
    return f;
}

void plat_fiber_switch(PlatFiber *to) {
    PlatFiber *from = fiber_cur;
    if (!from || !to || from == to) abort();
    fiber_cur = to;
    plat_fiber_swap(&from->sp, to->sp);
}

void plat_fiber_free(PlatFiber *f) {
    if (!f) return;
    if (f->stack) munmap(f->stack, f->size);
    free(f);
}
#endif
