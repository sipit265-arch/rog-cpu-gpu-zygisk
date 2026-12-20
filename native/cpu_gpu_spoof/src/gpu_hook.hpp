#pragma once

#include "config.hpp"

namespace rog::spoof {

// Installs per-app __system_property_get hooks (ro.soc.*, ro.board.platform, ro.hardware, etc.).
void install_prop_hooks(const AppSpoofConfig& cfg);

// Installs OpenGL ES (glGetString / eglGetProcAddress) and Vulkan (vkGetPhysicalDeviceProperties)
// inline hooks for the current app process. Respects cfg.novk.
void install_gpu_hooks(const AppSpoofConfig& cfg);

}  // namespace rog::spoof
