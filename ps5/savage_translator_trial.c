// Compatibility experiment only: feed Astral Chain Maxwell code to Savage
// Wind's native translator. This is not wired into the game renderer.
// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "../../savagewind-ps5-reference/runtime/nvn/maxwell/shader.h"

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: trial vs|ps|cs code.bin out.glsl\n");
        return 2;
    }
    int stage = !strcmp(argv[1], "vs") ? STAGE_VERTEX :
                !strcmp(argv[1], "ps") ? STAGE_FRAGMENT :
                !strcmp(argv[1], "cs") ? STAGE_COMPUTE : -1;
    if (stage < 0) return 2;
    FILE *f = fopen(argv[2], "rb");
    if (!f) return 2;
    if (fseek(f, 0, SEEK_END)) return fclose(f), 2;
    long size = ftell(f);
    if (size < 0 || size > 8 * 1024 * 1024) return fclose(f), 2;
    rewind(f);
    uint8_t *code = calloc((size_t)size + 128, 1);
    if (!code || fread(code, 1, (size_t)size, f) != (size_t)size) return fclose(f), free(code), 2;
    fclose(f);
    ShaderKey key = {0};
    key.glsl = 1;
    ShaderInfo *info = maxwell_translate(code, (size_t)size, stage, &key);
    if (!info || !info->msl) {
        fprintf(stderr, "%s\n", info ? info->error : "translator returned NULL");
        maxwell_free(info);
        free(code);
        return 1;
    }
    f = fopen(argv[3], "wb");
    if (!f) return maxwell_free(info), free(code), 2;
    size_t length = strlen(info->msl);
    int ok = fwrite(info->msl, 1, length, f) == length && !fclose(f);
    if (!ok) fprintf(stderr, "could not write GLSL\n");
    maxwell_free(info);
    free(code);
    return ok ? 0 : 2;
}
