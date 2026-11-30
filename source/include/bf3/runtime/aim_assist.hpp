#pragma once

#include <windows.h>

namespace bf3::runtime {
// MP fork: BF3 PC runs the console aim assist (slowdown, LT snap) only outside
// multiplayer/coop. AimAssistAllowed() at RVA 0xcc2560 returns 0 when
// LevelDescription.IsMultiplayer is set; the profile option "AimAssist" is
// still honoured. One guarded byte (jz -> jmp at 0xcc256a) skips the MP test.
enum class AimAssistState { Disabled, Applied, AlreadyApplied, Rejected, WriteFailed };

// [Controller] AimAssistMP=1 (default) or 0 in BF3Controller.ini.
bool read_mp_aim_assist_enabled(const wchar_t* path, bool& valid) noexcept;
AimAssistState configure_mp_aim_assist(BYTE* base, DWORD image_size, bool enabled) noexcept;
} // namespace bf3::runtime
