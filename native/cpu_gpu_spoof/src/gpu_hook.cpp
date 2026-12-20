#include "gpu_hook.hpp"

#include <android/log.h>
#include <dlfcn.h>

#include <cstdint>
#include <cstring>

namespace rog::spoof {

namespace {

constexpr const char* kTag = "RogCpuGpuSpoof";

// Minimal OpenGL ES constants used by glGetString.
constexpr unsigned int kGL_VENDOR = 0x1F00;
constexpr unsigned int kGL_RENDERER = 0x1F01;

// Partial VkPhysicalDeviceProperties layout (only the fields up to deviceName).
struct VkPhysicalDevicePropertiesPartial {
    uint32_t apiVersion;
    uint32_t driverVersion;
    uint32_t vendorID;
    uint32_t deviceID;
    uint32_t deviceType;
    char deviceName[256];
};

using GlGetStringFn = const unsigned char* (*)(unsigned int name);
using VkGetPropsFn = void (*)(void* physicalDevice, void* pProperties);

GpuIdentity g_active_gpu{nullptr, nullptr, nullptr, 0};
GlGetStringFn g_orig_glGetString = nullptr;
VkGetPropsFn g_orig_vkGetPhysicalDeviceProperties = nullptr;

// Replacement for glGetString(GL_VENDOR / GL_RENDERER).
const unsigned char* hook_glGetString(unsigned int name) {
    if (name == kGL_VENDOR && g_active_gpu.gl_vendor != nullptr) {
        return reinterpret_cast<const unsigned char*>(g_active_gpu.gl_vendor);
    }
    if (name == kGL_RENDERER && g_active_gpu.gl_renderer != nullptr) {
        return reinterpret_cast<const unsigned char*>(g_active_gpu.gl_renderer);
    }
    return g_orig_glGetString ? g_orig_glGetString(name) : nullptr;
}

// Replacement for vkGetPhysicalDeviceProperties (skipped when novk=true).
void hook_vkGetPhysicalDeviceProperties(void* physicalDevice, void* pProperties) {
    if (g_orig_vkGetPhysicalDeviceProperties) {
        g_orig_vkGetPhysicalDeviceProperties(physicalDevice, pProperties);
    }
    if (pProperties && g_active_gpu.vk_device_name) {
        auto* props = static_cast<VkPhysicalDevicePropertiesPartial*>(pProperties);
        if (g_active_gpu.vendor_id != 0) props->vendorID = g_active_gpu.vendor_id;
        std::strncpy(props->deviceName, g_active_gpu.vk_device_name, sizeof(props->deviceName) - 1);
        props->deviceName[sizeof(props->deviceName) - 1] = '\0';
    }
}

// Wire your preferred BTI-safe inline hook engine (e.g., ShadowHook or Dobby built
// with Android NDK) here. This skeleton intentionally does not bundle a binary hook
// engine or third-party unlicensed code.
bool install_inline_hook(void* target, void* replacement, void** orig_out, const char* symbol_name) {
    if (!target || !replacement || !orig_out) return false;
#if defined(ROG_WITH_SHADOWHOOK)
    // Example integration:
    // void* stub = shadowhook_hook_func_addr(target, replacement, orig_out);
    // return stub != nullptr;
    (void)symbol_name;
    return false;
#elif defined(ROG_WITH_DOBBY)
    // Example integration:
    // return DobbyHook(target, replacement, orig_out) == 0;
    (void)symbol_name;
    return false;
#else
    __android_log_print(
        ANDROID_LOG_INFO,
        kTag,
        "GPU hook skeleton ready for %s (compile with -DROG_WITH_SHADOWHOOK=1 or -DROG_WITH_DOBBY=1)",
        symbol_name
    );
    return false;
#endif
}

}  // namespace

void install_gpu_hooks(const AppSpoofConfig& cfg) {
    if (!cfg.has_gpu_spoof()) return;

    GpuIdentity id = resolve_gpu_identity(cfg.gpu_preset);
    if (!id.gl_renderer) {
        __android_log_print(ANDROID_LOG_WARN, kTag, "Unknown GPU preset: %s", cfg.gpu_preset.c_str());
        return;
    }
    g_active_gpu = id;

    // 1) OpenGL ES hook (libGLESv2.so / libGLESv3.so)
    void* gles = ::dlopen("libGLESv2.so", RTLD_NOW | RTLD_LOCAL);
    if (gles) {
        void* sym = ::dlsym(gles, "glGetString");
        if (sym) {
            install_inline_hook(
                sym,
                reinterpret_cast<void*>(&hook_glGetString),
                reinterpret_cast<void**>(&g_orig_glGetString),
                "glGetString"
            );
        }
    }

    // 2) Vulkan hook (libvulkan.so) — skipped cleanly when novk=1
    if (cfg.novk) {
        __android_log_print(ANDROID_LOG_INFO, kTag, "novk=1 set: skipping Vulkan hook for %s", cfg.package_name.c_str());
        return;
    }
    void* vk = ::dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (vk) {
        void* sym = ::dlsym(vk, "vkGetPhysicalDeviceProperties");
        if (sym) {
            install_inline_hook(
                sym,
                reinterpret_cast<void*>(&hook_vkGetPhysicalDeviceProperties),
                reinterpret_cast<void**>(&g_orig_vkGetPhysicalDeviceProperties),
                "vkGetPhysicalDeviceProperties"
            );
        }
    }
}

}  // namespace rog::spoof
