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
    if (!fid) { env->ExceptionClear(); return; }
    jstring jval = env->NewStringUTF(value);
    if (!jval) { env->ExceptionClear(); return; }
    env->SetStaticObjectField(cls, fid, jval);
    env->DeleteLocalRef(jval);
}

void apply_build_soc_overrides(JNIEnv* env, const rog::spoof::AppSpoofConfig& cfg) {
    if (!env || !cfg.has_cpu_spoof()) return;
    auto cid = rog::spoof::resolve_cpu_identity(cfg.cpu_preset);
    if (!cid.soc_model) return;
    jclass cls = env->FindClass("android/os/Build");
    if (!cls) { env->ExceptionClear(); return; }
    set_build_string_field(env, cls, "SOC_MODEL", cid.soc_model);
    set_build_string_field(env, cls, "SOC_MANUFACTURER", cid.soc_manufacturer);
    set_build_string_field(env, cls, "HARDWARE", cid.hardware);
    set_build_string_field(env, cls, "BOARD", cid.board);
    env->DeleteLocalRef(cls);
    __android_log_print(ANDROID_LOG_INFO, kTag, "Applied Build.SOC spoof for %s: %s", cfg.package_name.c_str(), cid.soc_model);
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
        auto colon = pkg.find(':');
        if (colon != std::string::npos) pkg.resize(colon);

        rog::spoof::AppSpoofConfig cfg;
        if (!rog::spoof::load_config_for_package(pkg, cfg) || !cfg.enabled) {
            api_->setOption(zygisk::Option::DLCLOSE_MODULE_LIBRARY);
            return;
        }
        active_cfg_ = cfg;
        has_active_ = true;

        if (active_cfg_.has_cpu_spoof()) {
            rog::spoof::mount_cpuinfo_override(active_cfg_.cpu_preset);
        }
        if (!active_cfg_.has_cpu_spoof() && !active_cfg_.has_gpu_spoof()) {
            api_->setOption(zygisk::Option::DLCLOSE_MODULE_LIBRARY);
        }
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs*) override {
        if (!has_active_) return;
        rog::spoof::set_active_spoof_config(active_cfg_);

        if (active_cfg_.has_cpu_spoof()) {
            apply_build_soc_overrides(env_, active_cfg_);
        }

        bool need_commit = false;
        if (active_cfg_.has_cpu_spoof()) {
            api_->pltHookRegister(".*\\.so$", "__system_property_get",
                                  rog::spoof::get_hook_sys_prop_get(),
                                  rog::spoof::get_orig_sys_prop_get_slot());
            need_commit = true;
        }
        if (active_cfg_.has_gpu_spoof()) {
            api_->pltHookRegister(".*\\.so$", "glGetString",
                                  rog::spoof::get_hook_glGetString(),
                                  rog::spoof::get_orig_glGetString_slot());
            api_->pltHookRegister(".*\\.so$", "eglGetProcAddress",
                                  rog::spoof::get_hook_eglGetProcAddress(),
                                  rog::spoof::get_orig_eglGetProcAddress_slot());
            if (!active_cfg_.novk) {
                api_->pltHookRegister(".*\\.so$", "vkGetPhysicalDeviceProperties",
                                      rog::spoof::get_hook_vkGetPhysicalDeviceProperties(),
                                      rog::spoof::get_orig_vkGetPhysicalDeviceProperties_slot());
            }
            need_commit = true;
        }
        if (need_commit) {
            bool ok = api_->pltHookCommit();
            __android_log_print(ANDROID_LOG_INFO, kTag, "Zygisk PLT hooks commit=%d for %s", ok ? 1 : 0, active_cfg_.package_name.c_str());
        }
    }

private:
    zygisk::Api* api_ = nullptr;
    JNIEnv* env_ = nullptr;
    rog::spoof::AppSpoofConfig active_cfg_{};
    bool has_active_ = false;
};

REGISTER_ZYGISK_MODULE(RogCpuGpuSpoofModule)
#endif
