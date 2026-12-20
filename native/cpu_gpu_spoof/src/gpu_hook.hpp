#pragma once

#include "config.hpp"

namespace rog::spoof {

// Installs OpenGL (glGetString) and optional Vulkan (vkGetPhysicalDeviceProperties)
// spoof hooks for the current app process.
//
// WARNING:
// - Resident inline GPU hooks are detectable by anti-cheat systems.
// - On ARMv8.5 / Android 16+ devices with BTI/PAC enabled, any trampoline library
//   wired into install_inline_hook() MUST preserve landing instructions (BTI c/jc)
//   and avoid leaving RWX memory mappings behind to prevent SIGILL crashes.
void install_gpu_hooks(const AppSpoofConfig& cfg);

}  // namespace rog::spoof
