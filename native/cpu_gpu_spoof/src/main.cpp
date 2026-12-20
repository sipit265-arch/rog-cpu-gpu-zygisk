#include <android/log.h>

#include <cstring>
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

struct SocIdentity {
    const char* manufacturer;
    const char* model;
    const char* hardware;
};

SocIdentity resolve_soc(const std::string& preset) {
    if (preset == "sd8e_g5")      return {"Qualcomm", "SM8850", "qcom"};
    if (preset == "sd8e")         return {"Qualcomm", "SM8750-AB", "qcom"};
    if (preset == "sd8g3")        return {"Qualcomm", "SM8650", "qcom"};
    if (preset == "sd8g2")        return {"Qualcomm", "SM8550", "qcom"};
    if (preset == "d9400p")       return {"Mediatek", "MT6991+", "mt6991"};
    if (preset == "d9400")        return {"Mediatek", "MT6991", "mt6991"};
    if (preset == "d9300")        return {"Mediatek", "MT6989", "mt6989"};
    if (preset == "d8350")        return {"Mediatek", "MT6897", "mt6897"};
    if (preset == "kirin9030pro") return {"HiSilicon", "Kirin 9030 Pro", "kirin9030"};
    if (preset == "kirin9020")    return {"HiSilicon", "Kirin 9020", "kirin9020"};
    if (preset == "kirin9000s")   return {"HiSilicon", "Kirin 9000S", "kirin9000s"};
    if (preset == "kirin9000")    return {"HiSilicon", "Kirin 9000", "kirin9000"};
    if (preset == "xring_o1")     return {"Xiaomi", "Xring O1", "xring_o1"};
    if (preset == "xring_o3")     return {"Xiaomi", "Xring O3", "xring_o3"};
    if (preset == "ex2400")       return {"Samsung", "Exynos 2400", "s5e9945"};
    if (preset == "a18pro")       return {"Apple", "A18 Pro", "t8140"};
    return {nullptr, nullptr, nullptr};
}

void set_build_field(JNIEnv* env, jclass cls, const char* name, const char* value) {
    if (!env || !cls || !name || !value) return;
    jfieldID fid = env->GetStaticFieldID(cls, name, "Ljava/lang/String;");
    if (!fid || env->ExceptionCheck()) {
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
    if (env->ExceptionCheck()) env->ExceptionClear();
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

        if (!active_cfg_.has_gpu_spoof() && !active_cfg_.has_cpu_spoof()) {
            api_->setOption(zygisk::Option::DLCLOSE_MODULE_LIBRARY);
        }
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs*) override {
        if (!has_active_) return;

        if (active_cfg_.has_cpu_spoof() && env_) {
            SocIdentity soc = resolve_soc(active_cfg_.cpu_preset);
            if (soc.model) {
                jclass build_cls = env_->FindClass("android/os/Build");
                if (build_cls && !env_->ExceptionCheck()) {
                    set_build_field(env_, build_cls, "SOC_MANUFACTURER", soc.manufacturer);
                    set_build_field(env_, build_cls, "SOC_MODEL", soc.model);
                    set_build_field(env_, build_cls, "HARDWARE", soc.hardware);
                    env_->DeleteLocalRef(build_cls);
                    __android_log_print(
                        ANDROID_LOG_INFO, kTag,
                        "Applied Build.SOC spoof for %s: %s %s",
                        active_cfg_.package_name.c_str(), soc.manufacturer, soc.model
                    );
                } else {
                    env_->ExceptionClear();
                }
            }
        }

        if (active_cfg_.has_gpu_spoof()) {
            __android_log_print(
                ANDROID_LOG_INFO, kTag,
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
    __android_log_print(ANDROID_LOG_INFO, kTag, "Built without zygisk.hpp header.");
}
#endif
