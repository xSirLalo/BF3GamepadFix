#pragma once

#include <windows.h>

namespace bf3::runtime {
// Retail build 1147186 (bf3.exe and BF-Portable's lanbf3.exe). These constants are the retail
// entries of the build table below and remain the defaults of every guard without a profile.
namespace address {
inline constexpr DWORD image_size = 34119680;
// BF-Portable lanbf3.exe: the same build dumped from memory without the 0x1000 DRM stub section
// (same timestamp, same code at every guarded RVA). Accepted in addition to the retail size.
inline constexpr DWORD image_size_lan = 0x02089000;
inline constexpr bool is_known_image_size(DWORD size) noexcept { return size == image_size || size == image_size_lan; }
inline constexpr DWORD timestamp = 0x511c9356;
inline constexpr DWORD sha_final = 0xebdd40;
inline constexpr DWORD binding_text = 0x50c550;
inline constexpr DWORD string_ctor = 0x21f3;
inline constexpr DWORD pad_type_first = 0x1ff604c;
inline constexpr DWORD pad_type_last = 0x1ff604e;
inline constexpr DWORD platform_instruction = 0x46540b;
inline constexpr DWORD win32_string = 0x1c70f8c;
inline constexpr DWORD xenon_string = 0x1c70f84;
inline constexpr DWORD memory_file_ctor = 0x1367f00;
} // namespace address

struct UiScalingPatch;

// Exact bytes expected at an RVA. Absolute operands are allowed: every supported build has
// a fixed image base (0x400000) and no relocations are applied.
struct ByteGuard {
    DWORD rva;
    const BYTE* bytes;
    DWORD size;
};

// Everything the runtime needs from one executable build. A build is selected only by its
// PE timestamp plus SizeOfImage; an unknown pair is never patched. A zero RVA disables
// the feature for that build (the rest of the fix still starts).
struct BuildProfile {
    const char* name;
    DWORD timestamp;
    DWORD image_size;      // SizeOfImage
    DWORD image_size_alt;  // second accepted SizeOfImage (0 = none)
    DWORD guard_size;      // bound for guard reads: smallest accepted SizeOfImage
    // SHA1 finalization (CAS identity remap)
    ByteGuard sha_final;
    // Button-text formatter, engine String constructor and the PadInputActionData type range
    ByteGuard binding_text;
    ByteGuard string_ctor;
    DWORD pad_type_first;
    DWORD pad_type_last;
    // Shared UI platform: push "win32" instruction and the platform strings (inspected only)
    DWORD platform_instruction;
    DWORD win32_string;
    DWORD xenon_string;
    // GFx memory-file constructor (optional PS3 artwork); guards[0] starts at the entry
    ByteGuard memory_file_ctor[3];
    // Native CAS reader: entry, its ReadFile call-site and the ReadFile import slot
    ByteGuard cas_read_entry;
    DWORD cas_read_call;
    DWORD cas_read_import;
    // Soldier tooltip text routine: return address of its formatter call and the code before it
    DWORD tooltip_text_return;
    ByteGuard tooltip_text_code;
    // AimAssistAllowed(): gate bytes, the jz -> jmp offset and its other guards
    ByteGuard aim_gate;
    DWORD aim_jcc;
    ByteGuard aim_guards[3];
    // Audio window-focus node: focused = (EntitySettings.ExecutionMode == GameView) ||
    // hasFocus(); output 1.0 / 0.0. The gate covers the test, the hasFocus() call and the
    // select; jz -> jmp at focus_jcc always reports focus. focus_has_focus guards the callee.
    ByteGuard focus_gate;
    DWORD focus_jcc;
    ByteGuard focus_has_focus;
    // Integrated UI scaling patches for this build (0 = feature unavailable)
    const UiScalingPatch* ui_patches;
    unsigned ui_patch_count;
};

const BuildProfile& retail_build() noexcept;
const BuildProfile& coop_lan_build() noexcept;
// All known builds (retail first).
const BuildProfile* const* known_builds(unsigned& count) noexcept;
const BuildProfile* find_build(DWORD timestamp, DWORD size_of_image) noexcept;
// PE header identity (x86, PE32, timestamp + SizeOfImage); no image base requirement.
const BuildProfile* detect_build_headers(const BYTE* base) noexcept;
// Same, and the image must be the running process mapped at 0x400000.
const BuildProfile* detect_build(const BYTE* base) noexcept;
// The build selected at startup (retail until set_active_build is called).
const BuildProfile& active_build() noexcept;
void set_active_build(const BuildProfile* build) noexcept;

bool matches(const BYTE* base, DWORD size, const ByteGuard& guard) noexcept;

bool is_supported_executable(const BYTE* base) noexcept;
// Retail guards (unchanged signatures).
bool is_win32_ui(const BYTE* base, DWORD size) noexcept;
bool has_expected_hook_targets(const BYTE* base, DWORD size) noexcept;
// Build-specific guards.
bool is_win32_ui(const BYTE* base, const BuildProfile& build) noexcept;
bool has_expected_hook_targets(const BYTE* base, const BuildProfile& build) noexcept;
bool has_expected_prompt_target(const BYTE* image, const BuildProfile& build) noexcept;
bool has_expected_cas_reader(const BYTE* image, const BuildProfile& build) noexcept;
bool has_expected_tooltip_caller(const BYTE* image, const BuildProfile& build) noexcept;
} // namespace bf3::runtime
