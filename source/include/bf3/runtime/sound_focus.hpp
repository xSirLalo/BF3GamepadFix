#pragma once

#include <windows.h>

namespace bf3::runtime {
struct BuildProfile;
// MP fork: the audio window-focus node of the sound graph (retail RVA 0x21c830) outputs 1.0
// while hasFocus() is true and 0.0 otherwise, and the audio data turns 0.0 into silence. With
// several game windows (split-screen) only the focused one was heard. One guarded byte at the
// node (jz -> jmp, the editor GameView shortcut) makes it always report focus.
// bf3_lan.exe has the same node (0x2c4830) and the same jz; co-op already sounds in every
// window, so there the patch changes nothing audible.
enum class SoundFocusState { Disabled, Applied, AlreadyApplied, Rejected, WriteFailed };

// [Controller] SoundUnfocused=1 (default) or 0 in BF3Controller.ini.
bool read_sound_unfocused_enabled(const wchar_t* path, bool& valid) noexcept;
SoundFocusState configure_sound_unfocused(BYTE* base, DWORD image_size, bool enabled,
                                          const BuildProfile& build) noexcept;
} // namespace bf3::runtime
