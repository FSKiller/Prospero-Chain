// POSIX stream operation used by RADV's optional diagnostic paths.
// The payload SDK supplies the implementation and its required fclose/fflush
// wrappers; the link driver enables those wrappers for this title.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <stdio.h>
#include <ps5platform/libc.h>

FILE *open_memstream(char **buffer, size_t *size) {
    return ps5_open_memstream(buffer, size);
}
#endif
