#include "config.hpp"

#include <cstdio>
#include <cstring>
#include <sstream>

namespace rog::spoof {

namespace {
constexpr const char* kConfigPath = "/data/adb/rog_manager/rog/config/cpu_gpu_spoof.conf";
}  // namespace

bool load_config_for_package(const std::string& package_name, AppSpoofConfig& out) {
    if (package_name.empty()) return false;
    FILE* fp = std::fopen(kConfigPath, "r");
    if (!fp) return false;

    char line[512];
    bool found = false;
    while (std::fgets(line, sizeof(line), fp)) {
        size_t len = std::strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (len == 0 || line[0] == '#') continue;

        std::stringstream ss(line);
        std::string pkg, cpu, gpu, novk_s, enabled_s;
        if (!std::getline(ss, pkg, '|')) continue;
        if (pkg != package_name) continue;
        std::getline(ss, cpu, '|');
        std::getline(ss, gpu, '|');
        std::getline(ss, novk_s, '|');
        std::getline(ss, enabled_s, '|');

        out.package_name = pkg;
        out.cpu_preset = cpu.empty() ? "stock" : cpu;
        out.gpu_preset = gpu.empty() ? "stock" : gpu;
        out.novk = (novk_s == "1");
        out.enabled = (enabled_s == "1");
        found = true;
        break;
    }

    std::fclose(fp);
    return found;
}

GpuIdentity resolve_gpu_identity(const std::string& gpu_preset) {
    if (gpu_preset == "adreno840") {
        return {"Qualcomm", "Adreno (TM) 840", "Adreno (TM) 840", 0x5143};
    }
    if (gpu_preset == "adreno830") {
        return {"Qualcomm", "Adreno (TM) 830", "Adreno (TM) 830", 0x5143};
    }
    if (gpu_preset == "adreno750") {
        return {"Qualcomm", "Adreno (TM) 750", "Adreno (TM) 750", 0x5143};
    }
    if (gpu_preset == "adreno740") {
        return {"Qualcomm", "Adreno (TM) 740", "Adreno (TM) 740", 0x5143};
    }
    if (gpu_preset == "immortalis_g925") {
        return {"ARM", "Immortalis-G925", "Immortalis-G925", 0x13B5};
    }
    if (gpu_preset == "immortalis_g720") {
        return {"ARM", "Immortalis-G720", "Immortalis-G720", 0x13B5};
    }
    if (gpu_preset == "maleoon920") {
        return {"Hisilicon", "Maleoon 920", "Maleoon 920", 0x19E5};
    }
    if (gpu_preset == "xclipse940") {
        return {"Samsung", "Samsung Xclipse 940", "Samsung Xclipse 940", 0x144D};
    }
    return {nullptr, nullptr, nullptr, 0};
}

}  // namespace rog::spoof
