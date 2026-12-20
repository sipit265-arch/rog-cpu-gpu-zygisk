#include <android/log.h>
#include <sys/sysmacros.h>
#include <sys/types.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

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

struct MappedLib {
    dev_t dev;
    ino_t inode;
};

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
    __android_log_print(ANDROID_LOG_INFO, kTag, "Applied Build.SOC spoof for %s: %s",
                        cfg.package_name.c_str(), cid.soc_model);
}

std::vector<MappedLib> collect_loaded_libs() {
    std::vector<MappedLib> out;
    std::unordered_set<unsigned long long> seen;
    FILE* fp = std::fopen("/proc/self/maps", "r");
    if (!fp) return out;

    char line[1024];
    while (std::fgets(line, sizeof(line), fp)) {
        // Parse: start-end perms offset dev_major:dev_minor inode pathname
        char perms[8] = {};
        unsigned int maj = 0, min = 0;
        unsigned long long inode = 0;
        char path[512] = {};
        int matched = std::sscanf(line, "%*lx-%*lx %7s %*lx %x:%x %llu %511[^\n]",
                                  perms, &maj, &min, &inode, path);
        if (matched < 5 || inode == 0) continue;
        // Skip our own Zygisk module and non-ELF mappings.
        if (std::strstr(path, "rog_cpu_gpu_spoof") != nullptr) continue;
        if (std::strstr(path, ".so") == nullptr) continue;
        if (seen.insert(inode).second) {
            out.push_back({makedev(maj, min), static_cast<ino_t>(inode)});
        }
    }
    std::fclose(fp);
    return out;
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

        auto libs = collect_loaded_libs();
        size_t reg_count = 0;
        for (const auto& lib : libs) {
            if (active_cfg_.has_cpu_spoof()) {
                api_->pltHookRegister(lib.dev, lib.inode, "__system_property_get",
                                      rog::spoof::get_hook_sys_prop_get(),
                                      rog::spoof::get_orig_sys_prop_get_slot());
                ++reg_count;
            }
            if (active_cfg_.has_gpu_spoof()) {
                api_->pltHookRegister(lib.dev, lib.inode, "glGetString",
                                      rog::spoof::get_hook_glGetString(),
                                      rog::spoof::get_orig_glGetString_slot());
                api_->pltHookRegister(lib.dev, lib.inode, "eglGetProcAddress",
                                      rog::spoof::get_hook_eglGetProcAddress(),
                                      rog::spoof::get_orig_eglGetProcAddress_slot());
                reg_count += 2;
                if (!active_cfg_.novk) {
                    api_->pltHookRegister(lib.dev, lib.inode, "vkGetPhysicalDeviceProperties",
                                          rog::spoof::get_hook_vkGetPhysicalDeviceProperties(),
                                          rog::spoof::get_orig_vkGetPhysicalDeviceProperties_slot());
                    ++reg_count;
                }
            }
        }
        if (reg_count > 0) {
            bool ok = api_->pltHookCommit();
            __android_log_print(ANDROID_LOG_INFO, kTag,
                                "Zygisk PLT hooks commit=%d (libs=%zu, regs=%zu) for %s",
                                ok ? 1 : 0, libs.size(), reg_count, active_cfg_.package_name.c_str());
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
