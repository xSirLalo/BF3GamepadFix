#pragma once

#include <windows.h>

namespace bf3::runtime {
struct BuildProfile;
// Uses active_build().
bool install_hooks(BYTE* image) noexcept;
bool install_hooks(BYTE* image, const BuildProfile& build) noexcept;
bool initialize_runtime() noexcept;
} // namespace bf3::runtime
