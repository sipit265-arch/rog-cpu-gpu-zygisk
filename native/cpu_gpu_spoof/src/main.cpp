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

void set_build_string_field(JNIEnv* env, jclass cls, const char* field_name, const char* value) {
    if (!env || !cls || !field_name || !value) return;
    jfieldID fid = env->GetStaticFieldID(cls, field_name, "Ljava/lang/String;");
    if (!fid) {
        env->ExceptionClear();
        return;
    }
    jstring jval = env->NewStringUTF(value);
    if (!jval) {
        env->ExceptionClear();
        return;
    }
    env->SetStaticObjectField(cls, fid, jval);
    env->DeleteLocalRef(jval);
}

void apply_build_soc_overrides(JNIEnv* env, const rog::spoof::AppSpoofConfig& cfg) {
    if (!env || !cfg.has_cpu_spoof()) return;
    rog::spoof::CpuIdentity cid = rog::spoof::resolve_cpu_identity(cfg.cpu_preset);
    if (!cid.soc_model) return;

    jclass build_cls = env->FindClass("android/os/Build");
    if (!build_cls) {
        env->ExceptionClear();
        return;
    }

    set_build_string_field(env, build_cls, "SOC_MODEL", cid.soc_model);
    set_build_string_field(env, build_cls, "SOC_MANUFACTURER", cid.soc_manufacturer);
    set_build_string_field(env, build_cls, "HARDWARE", cid.hardware);
    set_build_string_field(env, build_cls, "BOARD", cid.board);
    env->DeleteLocalRef(build_cls);

    __android_log_print(
        ANDROID_LOG_INFO,
        kTag,
        "Applied Build.SOC spoof for %s: %s (board=%s, hw=%s)",
        cfg.package_name.c_str(),
        cid.soc_model,
        cid.board ? cid.board : "",
        cid.hardware ? cid.hardware : ""
    );
}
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

        // Unload cleanly only when neither CPU nor GPU spoof is enabled for this app.
        if (!active_cfg_.has_cpu_spoof() && !active_cfg_.has_gpu_spoof()) {
            api_->setOption(zygisk::Option::DLCLOSE_MODULE_LIBRARY);
        }
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs*) override {
        if (!has_active_) return;

        if (active_cfg_.has_cpu_spoof()) {
            apply_build_soc_overrides(env_, active_cfg_);
            rog::spoof::install_prop_hooks(active_cfg_);
        }

        if (active_cfg_.has_gpu_spoof()) {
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
    }

private:
    zygisk::Api* api_ = nullptr;
    JNIEnv* env_ = nullptr;
    rog::spoof::AppSpoofConfig active_cfg_{};
    bool has_active_ = false;
};

REGISTER_ZYGISK_MODULE(RogCpuGpuSpoofModule)

#else
extern "C" void rog_cpu_gpu_spoof_stub_init() {
    __android_log_print(ANDROID_LOG_INFO, kTag, "Built without zygisk.hpp header; place zygisk.hpp in third_party/ to build module.");
}
#endif
