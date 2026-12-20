#pragma once

#include <string>

namespace rog::spoof {

struct AppSpoofConfig {
    std::string package_name;
    std::string cpu_preset;     // "stock" or preset id (e.g. "sd8e", "d9400")
    std::string gpu_preset;     // "stock" or preset id (e.g. "adreno830", "immortalis_g925")
    bool novk = false;          // true = spoof OpenGL only, leave Vulkan untouched
    bool enabled = false;

    bool has_cpu_spoof() const { return enabled && !cpu_preset.empty() && cpu_preset != "stock"; }
    bool has_gpu_spoof() const { return enabled && !gpu_preset.empty() && gpu_preset != "stock"; }
};

struct GpuIdentity {
    const char* gl_vendor;
    const char* gl_renderer;
    const char* vk_device_name;
    unsigned int vendor_id;
};

// Loads per-app config from /data/adb/rog_manager/rog/cpu_gpu_spoof.conf.
bool load_config_for_package(const std::string& package_name, AppSpoofConfig& out);

// Maps preset IDs (matching cpu_gpu_spoof.sh and MainActivity.kt) to GPU strings.
GpuIdentity resolve_gpu_identity(const std::string& gpu_preset);

}  // namespace rog::spoof
