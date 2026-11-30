#pragma once
#include <windows.h>

namespace bf3::runtime {
struct BuildProfile;
// Called only for an explicit PS3 config, after the existing Xbox hooks succeed.
// Without a profile: active_build().
bool install_ps3_prompt_hook(BYTE* image) noexcept;
bool install_ps3_prompt_hook(BYTE* image, const BuildProfile& build) noexcept;
// Retail guard (unchanged); the build-specific overload lives in engine.hpp.
bool has_expected_prompt_target(const BYTE* image, DWORD size) noexcept;
} // namespace bf3::runtime
