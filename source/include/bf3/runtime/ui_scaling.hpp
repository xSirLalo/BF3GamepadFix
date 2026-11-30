#pragma once

#include <windows.h>

namespace bf3::runtime {
struct UiScalingPatch {
    DWORD rva;
    unsigned size;
    const BYTE* expected;
    const BYTE* replacement;
    const char* name;
};
// Retail 1147186 (upstream positions).
extern const UiScalingPatch ui_scaling_patches[14];
extern const unsigned ui_scaling_patch_count;
// bf3_lan.exe (VeniceXpack5 Final_server): the same 14 fixes, relocated.
extern const UiScalingPatch ui_scaling_patches_bf3lan[14];
extern const unsigned ui_scaling_patch_count_bf3lan;

// -1: applied; >=0: rejected range; -2: write failure, rollback attempted.
int applyUiScalingPatches(BYTE* base, DWORD image_size);
int applyUiScalingPatches(BYTE* base, DWORD image_size, const UiScalingPatch* patches,
                          unsigned count);
enum class UiScalingState { Disabled, Applied, AlreadyApplied, Rejected, WriteFailed };
UiScalingState configure_ui_scaling(BYTE* base, DWORD image_size, bool enabled);
UiScalingState configure_ui_scaling(BYTE* base, DWORD image_size, bool enabled,
                                    const UiScalingPatch* patches, unsigned count);
} // namespace bf3::runtime
