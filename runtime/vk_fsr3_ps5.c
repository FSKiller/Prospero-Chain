// The desktop FSR3 path needs generated FidelityFX shader assets that are not
// in the PS5 link. Report it unavailable so the existing scaler fallback runs.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include "vk_fsr3.h"

int vk_fsr3_available(void) { return 0; }
int vk_fsr3_failed(void) { return 1; }
int vk_fsr3_evaluate(VkCommandBuffer cb, const Fsr3Eval *e) {
    (void)cb;
    (void)e;
    return 0;
}
void vk_fsr3_release(void) {}
void vk_fsr3_shutdown(void) {}
#endif
