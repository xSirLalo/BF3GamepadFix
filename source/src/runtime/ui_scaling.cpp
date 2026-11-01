#include "bf3/runtime/ui_scaling.hpp"
#include <cstring>

namespace bf3::runtime {
#include "ui_scaling_data.inc"

static bool write_ui_bytes(BYTE* address, const BYTE* data, unsigned size) {
    DWORD oldProtection;
    if (!VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &oldProtection))
        return false;
    memcpy(address, data, size);
    BOOL flushed = FlushInstructionCache(GetCurrentProcess(), address, size);
    DWORD unused;
    BOOL restored = VirtualProtect(address, size, oldProtection, &unused);
    return flushed && restored;
}
// -1: applied; >=0: rejected range; -2: OS write failure, original bytes restored.
int applyUiScalingPatches(BYTE* base, DWORD imageSize) {
    for (unsigned i = 0; i < ui_scaling_patch_count; ++i) {
        const UiScalingPatch& p = ui_scaling_patches[i];
        if (p.rva >= imageSize || p.size > imageSize - p.rva ||
            memcmp(base + p.rva, p.expected, p.size) != 0)
            return (int)i;
    }
    for (unsigned i = 0; i < ui_scaling_patch_count; ++i) {
        const UiScalingPatch& p = ui_scaling_patches[i];
        if (!write_ui_bytes(base + p.rva, p.replacement, p.size)) {
            for (unsigned j = 0; j <= i; ++j) {
                const UiScalingPatch& undo = ui_scaling_patches[j];
                write_ui_bytes(base + undo.rva, undo.expected, undo.size);
            }
            return -2;
        }
    }
    return -1;
}
UiScalingState configure_ui_scaling(BYTE* base, DWORD image_size, bool enabled) {
    if (!enabled) return UiScalingState::Disabled;
    if (!base) return UiScalingState::Rejected;
    bool all_original = true;
    bool all_patched = true;
    for (unsigned i = 0; i < ui_scaling_patch_count; ++i) {
        const auto& patch = ui_scaling_patches[i];
        if (patch.rva >= image_size || patch.size > image_size - patch.rva)
            return UiScalingState::Rejected;
        const auto* bytes = base + patch.rva;
        all_original = all_original && !std::memcmp(bytes, patch.expected, patch.size);
        all_patched = all_patched && !std::memcmp(bytes, patch.replacement, patch.size);
    }
    // A compatible external fix may already own all fourteen patches. Do not
    // rewrite them or apply a second branch/code cave over the first one.
    if (all_patched) return UiScalingState::AlreadyApplied;
    if (!all_original) return UiScalingState::Rejected;
    const auto result = applyUiScalingPatches(base, image_size);
    return result == -1 ? UiScalingState::Applied :
           result == -2 ? UiScalingState::WriteFailed : UiScalingState::Rejected;
}

} // namespace bf3::runtime
