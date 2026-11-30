#pragma once

#include <windows.h>

namespace bf3::runtime {
struct BuildProfile;
// MP fork: BF3 PC runs the console aim assist (slowdown, LT snap) only outside
// multiplayer/coop. AimAssistAllowed() (retail RVA 0xcc2560, bf3_lan.exe 0x767020) returns 0
// when LevelDescription.IsMultiplayer is set; the profile option "AimAssist" is still
// honoured. One guarded byte (jz -> jmp) skips the MP test.
enum class AimAssistState { Disabled, Applied, AlreadyApplied, Rejected, WriteFailed };

// [Controller] AimAssistMP=1 (default) or 0 in BF3Controller.ini.
bool read_mp_aim_assist_enabled(const wchar_t* path, bool& valid) noexcept;
// Retail build.
AimAssistState configure_mp_aim_assist(BYTE* base, DWORD image_size, bool enabled) noexcept;
AimAssistState configure_mp_aim_assist(BYTE* base, DWORD image_size, bool enabled,
                                       const BuildProfile& build) noexcept;
} // namespace bf3::runtime
