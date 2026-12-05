// PS5 title and temporary path queries. No host /proc or dladdr dependency.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <ps5platform/libc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#include "platform.h"

extern const unsigned char __ehdr_start[] __attribute__((weak));

int plat_exe_path(char *out, size_t cap) {
    if (!out || !cap) return 0;
    struct stat st;
    if (!stat("/app0/eboot.bin", &st) && S_ISREG(st.st_mode))
        return snprintf(out, cap, "/app0/eboot.bin") < (int)cap;
    char cwd[PLAT_PATH_MAX];
    if (!ps5_getcwd(cwd, sizeof cwd)) return 0;
    return snprintf(out, cap, "%s/eboot.bin", cwd) < (int)cap;
}

uintptr_t plat_exe_base(void) {
    return (uintptr_t)__ehdr_start;
}

int plat_module_of(uintptr_t addr, char *name, size_t cap, uintptr_t *base) {
    (void)addr;
    if (base) *base = plat_exe_base();
    if (name && cap) name[0] = 0;
    return 0; // The SDK has no dladdr implementation in its link libraries.
}

int plat_temp_dir(char *out, size_t cap) {
    const char *path = getenv("TMPDIR");
    struct stat st;
    if (!path || !*path || stat(path, &st) || !S_ISDIR(st.st_mode)) return 0;
    return out && cap && snprintf(out, cap, "%s", path) < (int)cap;
}

int plat_stderr_path(char *out, size_t cap) {
    if (out && cap) out[0] = 0;
    return 0; // The title has no /proc/self/fd path to inspect.
}

int plat_font_path(const char *lang, char *out, size_t cap) {
    (void)lang;
    if (out && cap) out[0] = 0;
    return 0; // No title-readable CJK system font path is known; menu uses its bundled font.
}

int plat_open_folder(const char *path) {
    (void)path;
    return 0; // The PS5 shell has no desktop file-manager action for a title.
}
#endif
