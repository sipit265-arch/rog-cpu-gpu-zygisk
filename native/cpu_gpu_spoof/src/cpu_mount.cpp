#include "cpu_mount.hpp"

#include <android/log.h>
#include <sys/mount.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace rog::spoof {

namespace {
constexpr const char* kTag = "RogCpuGpuSpoof";
constexpr const char* kPrimaryTemplateDir = "/data/adb/rog_manager/rog/config/cpuinfo_templates";
constexpr const char* kFallbackTemplateDir = "/data/adb/rog_manager/rog/cpuinfo_templates";
}  // namespace

bool mount_cpuinfo_override(const std::string& cpu_preset) {
    if (cpu_preset.empty() || cpu_preset == "stock") return false;

    std::string tpl = std::string(kPrimaryTemplateDir) + "/" + cpu_preset + ".cpuinfo";
    if (::access(tpl.c_str(), R_OK) != 0) {
        int primary_err = errno;
        std::string fallback = std::string(kFallbackTemplateDir) + "/" + cpu_preset + ".cpuinfo";
        if (::access(fallback.c_str(), R_OK) != 0) {
            __android_log_print(
                ANDROID_LOG_WARN,
                kTag,
                "cpuinfo template unreadable: %s (%s) and %s (%s)",
                tpl.c_str(),
                std::strerror(primary_err),
                fallback.c_str(),
                std::strerror(errno)
            );
            return false;
        }
        tpl = fallback;
    }

    // Bind mount inside the isolated app mount namespace (called in preAppSpecialize).
    if (::mount(tpl.c_str(), "/proc/cpuinfo", nullptr, MS_BIND, nullptr) != 0) {
        __android_log_print(
            ANDROID_LOG_ERROR,
            kTag,
            "bind mount %s -> /proc/cpuinfo failed: %s",
            tpl.c_str(),
            std::strerror(errno)
        );
        return false;
    }
    __android_log_print(ANDROID_LOG_INFO, kTag, "CPU spoof mounted for preset=%s (%s)", cpu_preset.c_str(), tpl.c_str());
    return true;
}

}  // namespace rog::spoof
