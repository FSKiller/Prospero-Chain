// Isolated RADV capability query. No guest memory, surface, swapchain or draw.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct { char prefix[45]; char message[3075]; } Notice;
extern int sceKernelSendNotificationRequest(int, Notice *, size_t, int);
extern int sceSystemServiceLoadExec(const char *, const char *const *);
extern PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance, const char *);

static FILE *log_file;

static void say(const char *message) {
    Notice notice = {0};
    snprintf(notice.message, sizeof notice.message, "%s", message);
    sceKernelSendNotificationRequest(0, &notice, sizeof notice, 0);
    fprintf(stderr, "astral-gpu-caps: %s\n", message);
    fflush(stderr);
    if (log_file) { fprintf(log_file, "%s\n", message); fflush(log_file); }
    sleep(2);
}

static void done(void) {
    if (log_file) { fflush(log_file); fsync(fileno(log_file)); fclose(log_file); log_file = NULL; }
    say("Astral GPU caps: requesting clean exit");
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sleep(1);
}

int main(void) {
    log_file = fopen("/data/astral_gpu_caps4.txt", "w");
    if (!log_file) {
        mkdir("/app0/profile", 0777);
        log_file = fopen("/app0/profile/gpu_caps4.txt", "w");
    }
    if (freopen("/data/astral_gpu_radv4.txt", "w", stderr))
        setvbuf(stderr, NULL, _IONBF, 0);
    say("Astral GPU caps: main reached; before Vulkan instance");
    PFN_vkCreateInstance create = (PFN_vkCreateInstance)vk_icdGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance");
    if (!create) { say("Astral GPU caps: no vkCreateInstance"); done(); }
    VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "Astral GPU caps probe",
                             .apiVersion = VK_API_VERSION_1_3};
    const char *extensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_DISPLAY_EXTENSION_NAME};
    VkInstanceCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app,
                               .enabledExtensionCount = 2, .ppEnabledExtensionNames = extensions};
    VkInstance instance = VK_NULL_HANDLE;
    VkResult rc = create(&ci, NULL, &instance);
    char line[240];
    snprintf(line, sizeof line, "Astral GPU caps: vkCreateInstance rc=%d", (int)rc);
    say(line);
    if (rc != VK_SUCCESS || !instance) done();

    say("Astral GPU caps: before function lookup");
    PFN_vkEnumeratePhysicalDevices enumerate =
        (PFN_vkEnumeratePhysicalDevices)vk_icdGetInstanceProcAddr(instance, "vkEnumeratePhysicalDevices");
    say(enumerate ? "Astral GPU caps: enumerate function found" : "Astral GPU caps: enumerate function missing");
    PFN_vkGetPhysicalDeviceProperties2 properties =
        (PFN_vkGetPhysicalDeviceProperties2)vk_icdGetInstanceProcAddr(instance, "vkGetPhysicalDeviceProperties2");
    if (!properties) properties = (PFN_vkGetPhysicalDeviceProperties2)
        vk_icdGetInstanceProcAddr(instance, "vkGetPhysicalDeviceProperties2KHR");
    say(properties ? "Astral GPU caps: properties function found" : "Astral GPU caps: properties function missing");
    PFN_vkGetPhysicalDeviceFeatures2 features =
        (PFN_vkGetPhysicalDeviceFeatures2)vk_icdGetInstanceProcAddr(instance, "vkGetPhysicalDeviceFeatures2");
    if (!features) features = (PFN_vkGetPhysicalDeviceFeatures2)
        vk_icdGetInstanceProcAddr(instance, "vkGetPhysicalDeviceFeatures2KHR");
    say(features ? "Astral GPU caps: features function found" : "Astral GPU caps: features function missing");
    PFN_vkDestroyInstance destroy =
        (PFN_vkDestroyInstance)vk_icdGetInstanceProcAddr(instance, "vkDestroyInstance");
    say(destroy ? "Astral GPU caps: destroy function found" : "Astral GPU caps: destroy function missing");
    if (!enumerate || !properties || !features) {
        say("Astral GPU caps: missing physical-device query function");
        if (destroy) destroy(instance, NULL);
        done();
    }
    uint32_t count = 1;
    VkPhysicalDevice device = VK_NULL_HANDLE;
    say("Astral GPU caps: before direct device query");
    rc = enumerate(instance, &count, &device);
    snprintf(line, sizeof line, "Astral GPU caps: direct device rc=%d count=%u found=%d", (int)rc, count, device != VK_NULL_HANDLE);
    say(line);
    if ((rc != VK_SUCCESS && rc != VK_INCOMPLETE) || !count || !device) {
        if (destroy) destroy(instance, NULL);
        done();
    }

    VkPhysicalDeviceSubgroupProperties sg = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceVulkan13Properties p13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_PROPERTIES,
                                               .pNext = &sg};
    VkPhysicalDeviceProperties2 p2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &p13};
    say("Astral GPU caps: before properties query");
    properties(device, &p2);
    say("Astral GPU caps: properties query returned");
    VkPhysicalDeviceVulkan13Features f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceFeatures2 f2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f13};
    say("Astral GPU caps: before features query");
    features(device, &f2);
    say("Astral GPU caps: features query returned");

    snprintf(line, sizeof line, "Astral GPU caps: %s vendor=%04x api=%u.%u", p2.properties.deviceName,
             p2.properties.vendorID, VK_API_VERSION_MAJOR(p2.properties.apiVersion),
             VK_API_VERSION_MINOR(p2.properties.apiVersion));
    say(line);
    uint32_t align = (uint32_t)p2.properties.limits.minStorageBufferOffsetAlignment;
    uint32_t sbuf = align > 4 ? align : 0;
    uint32_t gather = p2.properties.vendorID == 0x10de ? 0 : p2.properties.limits.subTexelPrecisionBits;
    int pin = f13.subgroupSizeControl && p13.minSubgroupSize <= 32 && 32 <= p13.maxSubgroupSize;
    uint32_t stages[] = {VK_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_FRAGMENT_BIT, VK_SHADER_STAGE_COMPUTE_BIT};
    uint32_t told[3];
    for (int i = 0; i < 3; i++) told[i] = pin && (p13.requiredSubgroupSizeStages & stages[i]) ? 32 : sg.subgroupSize;
    snprintf(line, sizeof line, "Astral GPU caps: f64=%u align=%u subgroup=%u pin=%d gather=%u",
             f2.features.shaderFloat64, align, sg.subgroupSize, pin, gather);
    say(line);
    snprintf(line, sizeof line, "Astral GPU caps: cache --float64 %u --sbuf-align %u --subgroups %u %u %u --gather-bits %u",
             f2.features.shaderFloat64, sbuf, told[0], told[1], told[2], gather);
    say(line);
    if (destroy) destroy(instance, NULL);
    done();
}
