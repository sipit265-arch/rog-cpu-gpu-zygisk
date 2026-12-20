#include <android/log.h>

#include <string>

#include "config.hpp"
#include "cpu_mount.hpp"
#include "gpu_hook.hpp"

#if __has_include("zygisk.hpp")
#include "zygisk.hpp"
#define HAS_ZYGISK_HEADER 1
#else
#define HAS_ZYGISK_HEADER 0
#endif

namespace {
constexpr const char* kTag = "RogCpuGpuSpoof";
}  // namespace

#if HAS_ZYGISK_HEADER

class RogCpuGpuSpoofModule : public zygisk::ModuleBase {
public:
    void onLoad(zygisk::Api* api, JNIEnv* env) override {
        api_ = api;
        env_ = env;
    }

    void preAppSpecialize(zygisk::AppSpecializeArgs* args) override {
        if (!args || !args->nice_name) return;

        const char* raw_pkg = env_->GetStringUTFChars(args->nice_name, nullptr);
        if (!raw_pkg) return;
        std::string pkg(raw_pkg);
        env_->ReleaseStringUTFChars(args->nice_name, raw_pkg);

        // Strip process suffix (e.g., "com.example.app:remote" -> "com.example.app").
        auto colon = pkg.find(':');
        if (colon != std::string::npos) pkg.resize(colon);

        rog::spoof::AppSpoofConfig cfg;
        if (!rog::spoof::load_config_for_package(pkg, cfg) || !cfg.enabled) {
            api_->setOption(zygisk::Option::DLCLOSE_MODULE_LIBRARY);
            return;
        }

        active_cfg_ = cfg;
        has_active_ = true;

        // Apply per-app /proc/cpuinfo bind mount inside isolated app mount namespace.
        if (active_cfg_.has_cpu_spoof()) {
            rog::spoof::mount_cpuinfo_override(active_cfg_.cpu_preset);
        }

        // If no GPU spoof is configured, unload cleanly so zero hooks stay resident.
        if (!active_cfg_.has_gpu_spoof()) {
            api_->setOption(zygisk::Option::DLCLOSE_MODULE_LIBRARY);
        }
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs*) override {
        if (!has_active_ || !active_cfg_.has_gpu_spoof()) return;
        __android_log_print(
            ANDROID_LOG_INFO,
            kTag,
            "Activating GPU spoof for %s (preset=%s, novk=%d)",
            active_cfg_.package_name.c_str(),
            active_cfg_.gpu_preset.c_str(),
            active_cfg_.novk ? 1 : 0
        );
        rog::spoof::install_gpu_hooks(active_cfg_);
    }

private:
    zygisk::Api* api_ = nullptr;
    JNIEnv* env_ = nullptr;
    rog::spoof::AppSpoofConfig active_cfg_{};
    bool has_active_ = false;
};

REGISTER_ZYGISK_MODULE(RogCpuGpuSpoofModule)

#else
// Allows syntax checks without placing zygisk.hpp into third_party/.
extern "C" void rog_cpu_gpu_spoof_stub_init() {
    __android_log_print(ANDROID_LOG_INFO, kTag, "Built without zygisk.hpp header; place zygisk.hpp in third_party/ to build module.");
}
#endif
