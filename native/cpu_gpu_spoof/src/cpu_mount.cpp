#include "cpu_mount.hpp"

#include <android/log.h>
#include <sys/mount.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace rog::spoof {

namespace {
constexpr const char* kTag = "RogCpuGpuSpoof";
constexpr const char* kTemplateDir = "/data/adb/rog_manager/rog/cpuinfo_templates";
}  // namespace

bool mount_cpuinfo_override(const std::string& cpu_preset) {
    if (cpu_preset.empty() || cpu_preset == "stock") return false;
    std::string tpl = std::string(kTemplateDir) + "/" + cpu_preset + ".cpuinfo";
    if (::access(tpl.c_str(), R_OK) != 0) {
        __android_log_print(ANDROID_LOG_WARN, kTag, "cpuinfo template missing: %s", tpl.c_str());
        return false;
    }

    // Bind mount inside the isolated app mount namespace (called in preAppSpecialize).
    // SELinux context should already be set on the template by cpu_gpu_spoof.sh.
    if (::mount(tpl.c_str(), "/proc/cpuinfo", nullptr, MS_BIND, nullptr) != 0) {
        __android_log_print(ANDROID_LOG_ERROR, kTag, "bind mount /proc/cpuinfo failed: %s", std::strerror(errno));
        return false;
    }
    __android_log_print(ANDROID_LOG_INFO, kTag, "CPU spoof mounted for preset=%s", cpu_preset.c_str());
    return true;
}

}  // namespace rog::spoof
