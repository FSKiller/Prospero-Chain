// PS5 VK_KHR_display window adapter. Surface selection follows the console's
// physical display and mode; no desktop window manager is involved.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "gfx_wsys.h"
#include "cfg.h"
#include "host.h"
#include "ui/menu.h"
#include "vk.h"

static int opened;
static VkExtent2D output = {1920, 1080};

int gfx_window_vk_extensions(const char **out, int max) {
    if (max < 2) return 0;
    out[0] = VK_KHR_SURFACE_EXTENSION_NAME;
    out[1] = VK_KHR_DISPLAY_EXTENSION_NAME;
    return 2;
}

int gfx_window_vk_presentable(VkInstance inst, VkPhysicalDevice pd, uint32_t family) {
    (void)inst;
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &count, NULL);
    if (family >= count) return 0;
    VkQueueFamilyProperties *q = calloc(count, sizeof *q);
    if (!q) return 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &count, q);
    int usable = (q[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
    free(q);
    uint32_t displays = 0;
    if (vkGetPhysicalDeviceDisplayPropertiesKHR(pd, &displays, NULL) != VK_SUCCESS) return 0;
    return usable && displays > 0;
}

int wsys_open(void) {
    opened = 1;
    gfx_window_set_refresh(60.0);
    gfx_window_focus_changed(1);
    return 1;
}

VkSurfaceKHR wsys_surface(VkInstance inst) {
    VkCtx *ctx = vk_ctx();
    if (!opened || !ctx || !ctx->phys) return VK_NULL_HANDLE;
    VkPhysicalDevice pd = ctx->phys;
    uint32_t count = 0;
    if (vkGetPhysicalDeviceDisplayPropertiesKHR(pd, &count, NULL) != VK_SUCCESS || !count) return VK_NULL_HANDLE;
    VkDisplayPropertiesKHR *displays = calloc(count, sizeof *displays);
    if (!displays) return VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (vkGetPhysicalDeviceDisplayPropertiesKHR(pd, &count, displays) != VK_SUCCESS) goto done;

    for (uint32_t d = 0; d < count && !surface; d++) {
        uint32_t modes_n = 0;
        if (vkGetDisplayModePropertiesKHR(pd, displays[d].display, &modes_n, NULL) != VK_SUCCESS || !modes_n) continue;
        VkDisplayModePropertiesKHR *modes = calloc(modes_n, sizeof *modes);
        if (!modes) continue;
        if (vkGetDisplayModePropertiesKHR(pd, displays[d].display, &modes_n, modes) != VK_SUCCESS) {
            free(modes);
            continue;
        }
        // The PS5 Vulkan WSI advertises fixed modes, not the display's current
        // HDMI resolution. Let the player select the surface size in the ini.
        int requested_w = 1920, requested_h = 1080;
        const char *configured = cfg_get("AC_WINDOW_SIZE");
        if (!configured || sscanf(configured, "%dx%d", &requested_w, &requested_h) != 2) {
            requested_w = 1920;
            requested_h = 1080;
        }
        uint32_t chosen = 0;
        for (uint32_t i = 0; i < modes_n; i++)
            if (modes[i].parameters.visibleRegion.width == 1920 &&
                modes[i].parameters.visibleRegion.height == 1080) { chosen = i; break; }
        for (uint32_t i = 0; i < modes_n; i++)
            if (modes[i].parameters.visibleRegion.width == (uint32_t)requested_w &&
                modes[i].parameters.visibleRegion.height == (uint32_t)requested_h) { chosen = i; break; }
        rt_log("ps5: display surface %ux%u (configured %dx%d)",
               modes[chosen].parameters.visibleRegion.width, modes[chosen].parameters.visibleRegion.height,
               requested_w, requested_h);

        uint32_t planes_n = 0;
        if (vkGetPhysicalDeviceDisplayPlanePropertiesKHR(pd, &planes_n, NULL) == VK_SUCCESS && planes_n) {
            VkDisplayPlanePropertiesKHR *planes = calloc(planes_n, sizeof *planes);
            if (planes && vkGetPhysicalDeviceDisplayPlanePropertiesKHR(pd, &planes_n, planes) == VK_SUCCESS) {
                for (uint32_t i = 0; i < planes_n && !surface; i++) {
                    if (planes[i].currentDisplay != VK_NULL_HANDLE && planes[i].currentDisplay != displays[d].display)
                        continue;
                    VkDisplaySurfaceCreateInfoKHR ci = {
                        .sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR,
                        .displayMode = modes[chosen].displayMode,
                        .planeIndex = i,
                        .planeStackIndex = planes[i].currentStackIndex,
                        .transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
                        .globalAlpha = 1.0f,
                        .alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR,
                        .imageExtent = modes[chosen].parameters.visibleRegion,
                    };
                    if (vkCreateDisplayPlaneSurfaceKHR(inst, &ci, NULL, &surface) == VK_SUCCESS)
                        output = ci.imageExtent;
                }
            }
            free(planes);
        }
        free(modes);
    }
done:
    free(displays);
    if (!surface) rt_log("ps5: could not create a VK_KHR_display surface");
    return surface;
}

void wsys_client_size(int *w, int *h) { *w = (int)output.width; *h = (int)output.height; }
int wsys_minimized(void) { return 0; }
void wsys_resize(int w, int h) { (void)w; (void)h; }
void wsys_probe_focus(int in) { (void)in; }
void wsys_probe_escape(void) {}
int wsys_probe_click(int where) { (void)where; return 0; }
int gfx_window_monitor_size(int *w, int *h) { wsys_client_size(w, h); return 1; }
int gfx_display_height(void) { return (int)output.height; }
unsigned gfx_window_dpi(void) { return 96; }
void gfx_window_apply_settings(void) {}
void gfx_window_request_close(void) { gfx_window_closed(); }
#endif
