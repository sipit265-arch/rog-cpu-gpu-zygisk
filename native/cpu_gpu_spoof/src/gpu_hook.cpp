#include "gpu_hook.hpp"

#include <android/log.h>
#include <dlfcn.h>

#include <cstdint>
#include <cstring>

#if defined(ROG_WITH_DOBBY)
#include "dobby.h"
#endif

namespace rog::spoof {

namespace {

constexpr const char* kTag = "RogCpuGpuSpoof";

// OpenGL ES constants used by glGetString.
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
using EglGetProcAddrFn = void* (*)(const char* procname);
using VkGetPropsFn = void (*)(void* physicalDevice, void* pProperties);
using SysPropGetFn = int (*)(const char* name, char* value);

CpuIdentity g_active_cpu{nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
GpuIdentity g_active_gpu{nullptr, nullptr, nullptr, 0};

GlGetStringFn g_orig_glGetString = nullptr;
EglGetProcAddrFn g_orig_eglGetProcAddress = nullptr;
VkGetPropsFn g_orig_vkGetPhysicalDeviceProperties = nullptr;
SysPropGetFn g_orig_sys_prop_get = nullptr;

bool g_gl_hooked = false;
bool g_egl_hooked = false;
bool g_vk_hooked = false;
bool g_prop_hooked = false;

const unsigned char* hook_glGetString(unsigned int name) {
    if (name == kGL_VENDOR && g_active_gpu.gl_vendor != nullptr) {
        return reinterpret_cast<const unsigned char*>(g_active_gpu.gl_vendor);
    }
    if (name == kGL_RENDERER && g_active_gpu.gl_renderer != nullptr) {
        return reinterpret_cast<const unsigned char*>(g_active_gpu.gl_renderer);
    }
    return g_orig_glGetString ? g_orig_glGetString(name) : nullptr;
}

void* hook_eglGetProcAddress(const char* procname) {
    if (procname && std::strcmp(procname, "glGetString") == 0 && g_active_gpu.gl_renderer != nullptr) {
        return reinterpret_cast<void*>(&hook_glGetString);
    }
    return g_orig_eglGetProcAddress ? g_orig_eglGetProcAddress(procname) : nullptr;
}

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

int write_prop(char* value, const char* replacement) {
    if (!value || !replacement) return 0;
    size_t len = std::strlen(replacement);
    if (len >= 92) len = 91;  // PROP_VALUE_MAX is 92 on Android
    std::memcpy(value, replacement, len);
    value[len] = '\0';
    return static_cast<int>(len);
}

int hook_sys_prop_get(const char* name, char* value) {
    if (name && value && g_active_cpu.soc_model) {
        if (std::strcmp(name, "ro.soc.model") == 0) {
            return write_prop(value, g_active_cpu.soc_model);
        }
        if (std::strcmp(name, "ro.soc.manufacturer") == 0 && g_active_cpu.soc_manufacturer) {
            return write_prop(value, g_active_cpu.soc_manufacturer);
        }
        if (std::strcmp(name, "ro.board.platform") == 0 && g_active_cpu.platform) {
            return write_prop(value, g_active_cpu.platform);
        }
        if (std::strcmp(name, "ro.hardware") == 0 && g_active_cpu.hardware) {
            return write_prop(value, g_active_cpu.hardware);
        }
        if (std::strcmp(name, "ro.hardware.chipname") == 0 && g_active_cpu.chipname) {
            return write_prop(value, g_active_cpu.chipname);
        }
        if (std::strcmp(name, "ro.product.board") == 0 && g_active_cpu.board) {
            return write_prop(value, g_active_cpu.board);
        }
    }
    return g_orig_sys_prop_get ? g_orig_sys_prop_get(name, value) : 0;
}

bool install_inline_hook(void* target, void* replacement, void** orig_out, const char* symbol_name) {
    if (!target || !replacement || !orig_out) return false;
#if defined(ROG_WITH_DOBBY)
    int rc = DobbyHook(target, reinterpret_cast<dobby_dummy_func_t>(replacement),
                       reinterpret_cast<dobby_dummy_func_t*>(orig_out));
    if (rc == 0) {
        __android_log_print(ANDROID_LOG_INFO, kTag, "Dobby hook installed for %s", symbol_name);
        return true;
    }
    __android_log_print(ANDROID_LOG_ERROR, kTag, "Dobby hook FAILED for %s (rc=%d)", symbol_name, rc);
    return false;
#else
    __android_log_print(
        ANDROID_LOG_INFO,
        kTag,
        "Hook skeleton ready for %s (compile with -DROG_WITH_DOBBY=ON)",
        symbol_name
    );
    return false;
#endif
}

}  // namespace

void install_prop_hooks(const AppSpoofConfig& cfg) {
    if (!cfg.has_cpu_spoof() || g_prop_hooked) return;
    CpuIdentity cid = resolve_cpu_identity(cfg.cpu_preset);
    if (!cid.soc_model) return;
    g_active_cpu = cid;

    void* libc = ::dlopen("libc.so", RTLD_NOW | RTLD_NOLOAD);
    if (!libc) libc = ::dlopen("libc.so", RTLD_NOW | RTLD_LOCAL);
    if (!libc) return;

    void* sym = ::dlsym(libc, "__system_property_get");
    if (sym) {
        g_prop_hooked = install_inline_hook(
            sym,
            reinterpret_cast<void*>(&hook_sys_prop_get),
            reinterpret_cast<void**>(&g_orig_sys_prop_get),
            "__system_property_get"
        );
    }
}

void install_gpu_hooks(const AppSpoofConfig& cfg) {
    if (!cfg.has_gpu_spoof()) return;

    GpuIdentity id = resolve_gpu_identity(cfg.gpu_preset);
    if (!id.gl_renderer) {
        __android_log_print(ANDROID_LOG_WARN, kTag, "Unknown GPU preset: %s", cfg.gpu_preset.c_str());
        return;
    }
    g_active_gpu = id;

    // 1) OpenGL ES hook (libGLESv2.so)
    if (!g_gl_hooked) {
        void* gles = ::dlopen("libGLESv2.so", RTLD_NOW | RTLD_LOCAL);
        if (gles) {
            void* sym = ::dlsym(gles, "glGetString");
            if (sym) {
                g_gl_hooked = install_inline_hook(
                    sym,
                    reinterpret_cast<void*>(&hook_glGetString),
                    reinterpret_cast<void**>(&g_orig_glGetString),
                    "glGetString"
                );
            }
        }
    }

    // 2) eglGetProcAddress hook (libEGL.so) so dynamically resolved glGetString is also spoofed
    if (!g_egl_hooked) {
        void* egl = ::dlopen("libEGL.so", RTLD_NOW | RTLD_LOCAL);
        if (egl) {
            void* sym = ::dlsym(egl, "eglGetProcAddress");
            if (sym) {
                g_egl_hooked = install_inline_hook(
                    sym,
                    reinterpret_cast<void*>(&hook_eglGetProcAddress),
                    reinterpret_cast<void**>(&g_orig_eglGetProcAddress),
                    "eglGetProcAddress"
                );
            }
        }
    }

    // 3) Vulkan hook (libvulkan.so) — skipped cleanly when novk=1
    if (cfg.novk) {
        __android_log_print(ANDROID_LOG_INFO, kTag, "novk=1 set: skipping Vulkan hook for %s", cfg.package_name.c_str());
        return;
    }
    if (!g_vk_hooked) {
        void* vk = ::dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        if (vk) {
            void* sym = ::dlsym(vk, "vkGetPhysicalDeviceProperties");
            if (sym) {
                g_vk_hooked = install_inline_hook(
                    sym,
                    reinterpret_cast<void*>(&hook_vkGetPhysicalDeviceProperties),
                    reinterpret_cast<void**>(&g_orig_vkGetPhysicalDeviceProperties),
                    "vkGetPhysicalDeviceProperties"
                );
            }
        }
    }
}

}  // namespace rog::spoof
