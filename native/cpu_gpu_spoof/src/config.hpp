#pragma once

#include <string>

namespace rog::spoof {

struct AppSpoofConfig {
    std::string package_name;
    std::string cpu_preset;     // "stock" or preset id (e.g. "sd8e_g5", "a18pro")
    std::string gpu_preset;     // "stock" or preset id (e.g. "adreno840", "immortalis_g925")
    bool novk = false;          // true = spoof OpenGL only, leave Vulkan untouched
    bool enabled = false;

    bool has_cpu_spoof() const { return enabled && !cpu_preset.empty() && cpu_preset != "stock"; }
    bool has_gpu_spoof() const { return enabled && !gpu_preset.empty() && gpu_preset != "stock"; }
};

struct CpuIdentity {
    const char* soc_model;
    const char* soc_manufacturer;
    const char* hardware;
    const char* board;
    const char* platform;
    const char* chipname;
};

struct GpuIdentity {
    const char* gl_vendor;
    const char* gl_renderer;
    const char* vk_device_name;
    unsigned int vendor_id;
};

// Loads per-app config from /data/adb/rog_manager/rog/config/cpu_gpu_spoof.conf.
bool load_config_for_package(const std::string& package_name, AppSpoofConfig& out);

// Maps CPU preset IDs (matching cpu_gpu_spoof.sh) to SoC/Build/property identities.
CpuIdentity resolve_cpu_identity(const std::string& cpu_preset);

// Maps GPU preset IDs (matching cpu_gpu_spoof.sh and MainActivity.kt) to GPU strings.
GpuIdentity resolve_gpu_identity(const std::string& gpu_preset);

}  // namespace rog::spoof
