#include "bf3/runtime/engine.hpp"
#include "bf3/runtime/prompt_hook.hpp"
#include "bf3/runtime/ui_scaling.hpp"
#include <cstdint>
#include <cstring>
#include <iterator>

namespace bf3::runtime {
namespace {
// ---- Retail 1147186 (bf3.exe / lanbf3.exe, timestamp 0x511C9356) -------------------------
constexpr BYTE retail_sha[] = {0x53, 0x56, 0x57, 0x8b, 0x7c, 0x24, 0x14, 0x8b, 0x5f,
                               0x5c, 0x8d, 0x77, 0x1c, 0xc6, 0x04, 0x33, 0x80};
constexpr BYTE retail_text[] = {0x8b, 0x4c, 0x24, 0x08, 0x83, 0xec,
                                0x14, 0x33, 0xc0, 0x56, 0x3b, 0xc8};
constexpr BYTE retail_ctor[] = {0xe9, 0xf8, 0x74, 0x00, 0x00};
// Native GFx memory-file constructor: this, name, borrowed data, byte count;
// returns this and pops three arguments (ret 0Ch).
constexpr BYTE retail_file_prefix[] = {0x56, 0x8b, 0xf1, 0x57, 0x8b, 0x7c, 0x24,
                                       0x0c, 0xc7, 0x06, 0x88, 0xaa, 0x0a, 0x02};
constexpr BYTE file_body[] = {0x8b, 0x44, 0x24, 0x10, 0x8b, 0x4c, 0x24,
                              0x14, 0x89, 0x46, 0x0c, 0x89, 0x4e, 0x10};
constexpr BYTE file_tail[] = {0x5f, 0x8b, 0xc6, 0x5e, 0xc2, 0x0c, 0x00};
constexpr BYTE retail_cas_entry[] = {0x8b, 0x54, 0x24, 0x08, 0x83, 0xec, 0x18,
                                     0x8b, 0xc2, 0x0b, 0x44, 0x24, 0x24};
// The soldier tooltip text routine (thiscall, ret 8): concept = mapping->concept(action);
// bindings = mapping->bindings(concept); binding_text(output, bindings).
constexpr BYTE retail_tooltip[] = {
    0x8b, 0x44, 0x24, 0x0c, 0x3d, 0x80, 0x00, 0x00, 0x00, 0x74, 0x24, 0x50, 0x8b, 0xce,
    0xe8, 0xcf, 0x81, 0x6b, 0x00, 0x50, 0x8b, 0xce, 0xe8, 0x27, 0x81, 0x6b, 0x00, 0x8b,
    0x74, 0x24, 0x08, 0x50, 0x56, 0xe8, 0xbc, 0xbf, 0xfd, 0xff};
// AimAssistAllowed(): mov eax,[level]; mov ecx,[eax+10]; test ecx,ecx; jz +9;
// call IsMultiplayer; test al,al; jnz return0  (herramientas-analisis\aim\notas.md)
constexpr BYTE retail_gate[] = {0xa1, 0x58, 0x0b, 0x38, 0x02, 0x8b, 0x48, 0x10, 0x85, 0xc9,
                                0x74, 0x09, 0xe8, 0x3f, 0xb5, 0x0c, 0x00, 0x84, 0xc0, 0x75, 0x22};
constexpr BYTE retail_gate_caller[] = {0xe8, 0x8f, 0xb4, 0xfe, 0xff};  // single caller
constexpr BYTE retail_is_mp[] = {0x8b, 0x41, 0x60, 0x8a, 0x40, 0x62, 0xc3};  // LevelData+0x62
constexpr BYTE aim_key[] = {'A', 'i', 'm', 'A', 's', 's', 'i', 's', 't', 0};
// Audio window-focus node (sound-graph plugin at 0x21c830, vtable slot 0x1c893e4):
//   cmp [EntitySettings+10h],1 (ExecutionMode_GameView); jz focused; call hasFocus; ...
//   lea eax,[ebx+23h]; focused ? 1.0 (0x206af48) : 0.0
// hasFocus() (0xa7430): window-active flag (WM_ACTIVATEAPP) && GetForegroundWindow() == hwnd.
constexpr BYTE retail_focus_gate[] = {
    0x83, 0x78, 0x10, 0x01, 0x74, 0x0d, 0xe8, 0x3a, 0xab, 0xe8, 0xff, 0x84, 0xc0, 0x75,
    0x04, 0x32, 0xc9, 0xeb, 0x02, 0xb1, 0x01, 0x8d, 0x43, 0x23, 0x84, 0xc9, 0x74, 0x0a,
    0xf3, 0x0f, 0x10, 0x05, 0x48, 0xaf, 0x06, 0x02, 0xeb, 0x03, 0x0f, 0x57, 0xc0};
constexpr BYTE retail_has_focus[] = {
    0x83, 0x3d, 0xe4, 0xb1, 0x2f, 0x02, 0x00, 0x74, 0x17, 0xa0, 0xe8, 0xb1, 0x2f, 0x02,
    0x84, 0xc0, 0x74, 0x2c, 0xff, 0x15, 0x58, 0xde, 0x3b, 0x02, 0x39, 0x05, 0xe4, 0xb1,
    0x2f, 0x02, 0xeb, 0x16, 0x8a, 0x0d, 0xe8, 0xb1, 0x2f, 0x02, 0x84, 0xc9, 0x74, 0x14,
    0xff, 0x15, 0x58, 0xde, 0x3b, 0x02, 0x39, 0x05, 0xe0, 0xb1, 0x2f, 0x02, 0x75, 0x06,
    0xb8, 0x01, 0x00, 0x00, 0x00, 0xc3, 0x33, 0xc0, 0xc3};

// ---- bf3_lan.exe (DICE VeniceXpack5 Final_server, timestamp 0x52396791, 2013-09-18) -----
// Located by comparing each retail routine with this build (same code, relocated operands;
// asserts are compiled in). Evidence: docs/architecture.md ("Supported builds") and the local
// scripts in herramientas-analisis\bf3lan.
constexpr BYTE lan_ctor[] = {0xe9, 0xee, 0xac, 0x00, 0x00};  // String ctor thunk -> 0xd2b0
constexpr BYTE lan_file_prefix[] = {0x56, 0x8b, 0xf1, 0x57, 0x8b, 0x7c, 0x24,
                                    0x0c, 0xc7, 0x06, 0x1c, 0x22, 0x57, 0x02};
// Same reader with an assert block: sub esp,148h; or eax,[esp+154h]; push esi; mov esi,ecx.
constexpr BYTE lan_cas_entry[] = {0x8b, 0x44, 0x24, 0x08, 0x81, 0xec, 0x48, 0x01, 0x00, 0x00,
                                  0x0b, 0x84, 0x24, 0x54, 0x01, 0x00, 0x00, 0x56, 0x8b, 0xf1};
constexpr BYTE lan_tooltip[] = {
    0x8b, 0x44, 0x24, 0x0c, 0x3d, 0x80, 0x00, 0x00, 0x00, 0x74, 0x24, 0x50, 0x8b, 0xce,
    0xe8, 0x9f, 0xe8, 0xc2, 0xff, 0x50, 0x8b, 0xce, 0xe8, 0x17, 0xe8, 0xc2, 0xff, 0x8b,
    0x74, 0x24, 0x08, 0x50, 0x56, 0xe8, 0x8c, 0x14, 0xfd, 0xff};
constexpr BYTE lan_gate[] = {0xa1, 0x08, 0x6c, 0xb2, 0x02, 0x8b, 0x48, 0x10, 0x85, 0xc9,
                             0x74, 0x09, 0xe8, 0x3f, 0x36, 0xcf, 0xff, 0x84, 0xc0, 0x75, 0x22};
constexpr BYTE lan_gate_caller[] = {0xe8, 0x96, 0x73, 0xfe, 0xff};
// fb::Level::isMultiPlayer (assert string in the image): m_data->LevelDescription.IsMultiplayer
// (LevelData+0x62), with the m_data assert of this build.
constexpr BYTE lan_is_mp[] = {
    0x56, 0x8b, 0xf1, 0x83, 0x7e, 0x64, 0x00, 0x75, 0x31, 0x68, 0x7a, 0x49, 0x43, 0x02,
    0x68, 0xf4, 0x58, 0x43, 0x02, 0x68, 0x38, 0xf1, 0xc3, 0x02, 0xe8, 0xb3, 0x9f, 0xc6,
    0xff, 0x83, 0xc4, 0x0c, 0xe8, 0x8b, 0x0b, 0xc5, 0xff, 0x84, 0xc0, 0x74, 0x09, 0xcc,
    0x8b, 0x46, 0x64, 0x8a, 0x40, 0x62, 0x5e, 0xc3, 0x8b, 0x4e, 0x64, 0x8a, 0x41, 0x62,
    0x5e, 0xc3, 0x8b, 0x56, 0x64, 0x8a, 0x42, 0x62, 0x5e, 0xc3};
// Same audio focus node (0x2c4830); this build first tests the debug variable
// "audio-debug-ignore-window-focus" (default off), so co-op does not need the patch.
constexpr BYTE lan_focus_gate[] = {
    0x83, 0x7a, 0x10, 0x01, 0x74, 0x0d, 0xe8, 0x76, 0xee, 0xe4, 0xff, 0x84, 0xc0, 0x75,
    0x04, 0x32, 0xc9, 0xeb, 0x02, 0xb1, 0x01, 0x8d, 0x45, 0x23, 0x84, 0xc9, 0x74, 0x0a,
    0xf3, 0x0f, 0x10, 0x05, 0xa0, 0x73, 0x43, 0x02, 0xeb, 0x03, 0x0f, 0x57, 0xc0};
constexpr BYTE lan_has_focus[] = {
    0x83, 0x3d, 0xdc, 0x95, 0xae, 0x02, 0x00, 0x74, 0x17, 0xa0, 0xe0, 0x95, 0xae, 0x02,
    0x84, 0xc0, 0x74, 0x2c, 0xff, 0x15, 0xc8, 0xff, 0xbc, 0x02, 0x39, 0x05, 0xdc, 0x95,
    0xae, 0x02, 0xeb, 0x16, 0x8a, 0x0d, 0xe0, 0x95, 0xae, 0x02, 0x84, 0xc9, 0x74, 0x14,
    0xff, 0x15, 0xc8, 0xff, 0xbc, 0x02, 0x39, 0x05, 0xd8, 0x95, 0xae, 0x02, 0x75, 0x06,
    0xb8, 0x01, 0x00, 0x00, 0x00, 0xc3, 0x33, 0xc0, 0xc3};

constexpr DWORD retail_file = address::memory_file_ctor;
constexpr DWORD lan_file = 0x1769e30;

const BuildProfile retail = {
    "retail 1147186",
    address::timestamp, address::image_size, address::image_size_lan, address::image_size_lan,
    {address::sha_final, retail_sha, sizeof(retail_sha)},
    {address::binding_text, retail_text, sizeof(retail_text)},
    {address::string_ctor, retail_ctor, sizeof(retail_ctor)},
    address::pad_type_first, address::pad_type_last,
    address::platform_instruction, address::win32_string, address::xenon_string,
    {{retail_file, retail_file_prefix, sizeof(retail_file_prefix)},
     {retail_file + 0x24, file_body, sizeof(file_body)},
     {retail_file + 0x4a, file_tail, sizeof(file_tail)}},
    {0xb16a0, retail_cas_entry, sizeof(retail_cas_entry)}, 0xb1763, 0x1fbd668,
    0x530594, {0x530594 - sizeof(retail_tooltip), retail_tooltip, sizeof(retail_tooltip)},
    {0xcc2560, retail_gate, sizeof(retail_gate)}, 0xcc256a,
    {{0xcd70cc, retail_gate_caller, sizeof(retail_gate_caller)},
     {0xd8dab0, retail_is_mp, sizeof(retail_is_mp)},
     {0x1cb94b4, aim_key, sizeof(aim_key)}},
    {0x21c8eb, retail_focus_gate, sizeof(retail_focus_gate)}, 0x21c8ef,
    {0xa7430, retail_has_focus, sizeof(retail_has_focus)},
    ui_scaling_patches, 14,
};

const BuildProfile coop_lan = {
    "bf3_lan.exe VeniceXpack5 Final_server (coop)",
    0x52396791, 0x028f3000, 0, 0x028f3000,
    {0x1273310, retail_sha, sizeof(retail_sha)},
    {0xb359b0, retail_text, sizeof(retail_text)},
    {0x25bd, lan_ctor, sizeof(lan_ctor)},
    0x280a194, 0x280a196,  // PadInputActionData TypeInfo (VA 0x2c0a180) + 0x14 / + 0x16
    0x96b49b, 0x2054440, 0x2054438,
    {{lan_file, lan_file_prefix, sizeof(lan_file_prefix)},
     {lan_file + 0x24, file_body, sizeof(file_body)},
     {lan_file + 0x4a, file_tail, sizeof(file_tail)}},
    {0x123220, lan_cas_entry, sizeof(lan_cas_entry)}, 0x123386, 0x27cf6e8,
    0xb64524, {0xb64524 - sizeof(lan_tooltip), lan_tooltip, sizeof(lan_tooltip)},
    {0x767020, lan_gate, sizeof(lan_gate)}, 0x76702a,
    {{0x77fc85, lan_gate_caller, sizeof(lan_gate_caller)},
     {0x45a670, lan_is_mp, sizeof(lan_is_mp)},
     {0x2154ba4, aim_key, sizeof(aim_key)}},
    {0x2c493f, lan_focus_gate, sizeof(lan_focus_gate)}, 0x2c4943,
    {0x1137c0, lan_has_focus, sizeof(lan_has_focus)},
    ui_scaling_patches_bf3lan, 14,
};

const BuildProfile* const builds[] = {&retail, &coop_lan};
const BuildProfile* selected = &retail;

bool supported_header(const BYTE* base, DWORD& timestamp, DWORD& size) noexcept {
    if (!base)
        return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 4096)
        return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386)
        return false;
    timestamp = nt->FileHeader.TimeDateStamp;
    size = nt->OptionalHeader.SizeOfImage;
    return true;
}
} // namespace

const BuildProfile& retail_build() noexcept { return retail; }
const BuildProfile& coop_lan_build() noexcept { return coop_lan; }
const BuildProfile* const* known_builds(unsigned& count) noexcept {
    count = static_cast<unsigned>(std::size(builds));
    return builds;
}
const BuildProfile* find_build(DWORD timestamp, DWORD size_of_image) noexcept {
    for (const auto* build : builds)
        if (build->timestamp == timestamp &&
            (size_of_image == build->image_size ||
             (build->image_size_alt && size_of_image == build->image_size_alt)))
            return build;
    return nullptr;
}
const BuildProfile* detect_build_headers(const BYTE* base) noexcept {
    DWORD timestamp = 0, size = 0;
    return supported_header(base, timestamp, size) ? find_build(timestamp, size) : nullptr;
}
const BuildProfile* detect_build(const BYTE* base) noexcept {
    if (base != reinterpret_cast<const BYTE*>(0x00400000))
        return nullptr;
    return detect_build_headers(base);
}
const BuildProfile& active_build() noexcept { return *selected; }
void set_active_build(const BuildProfile* build) noexcept { selected = build ? build : &retail; }

bool matches(const BYTE* base, DWORD size, const ByteGuard& guard) noexcept {
    return base && guard.bytes && guard.rva < size && guard.size <= size - guard.rva &&
           !std::memcmp(base + guard.rva, guard.bytes, guard.size);
}

bool has_expected_prompt_target(const BYTE* image, DWORD size) noexcept {
    return image && address::is_known_image_size(size) &&
           has_expected_prompt_target(image, retail);
}

bool has_expected_prompt_target(const BYTE* image, const BuildProfile& build) noexcept {
    for (const auto& guard : build.memory_file_ctor)
        if (!matches(image, build.guard_size, guard))
            return false;
    return build.memory_file_ctor[0].rva != 0;
}

bool is_supported_executable(const BYTE* base) noexcept { return detect_build(base) != nullptr; }

bool is_win32_ui(const BYTE* base, DWORD size) noexcept {
    constexpr BYTE instruction[] = {0x68, 0x8c, 0x0f, 0x07, 0x02};
    return base && size >= address::win32_string + 6 &&
           !std::memcmp(base + address::platform_instruction, instruction, sizeof(instruction)) &&
           !std::memcmp(base + address::win32_string, "win32", 6);
}

bool is_win32_ui(const BYTE* base, const BuildProfile& build) noexcept {
    BYTE instruction[5] = {0x68};
    const DWORD va = 0x00400000 + build.win32_string;
    std::memcpy(instruction + 1, &va, sizeof(va));
    return matches(base, build.guard_size, {build.platform_instruction, instruction, 5}) &&
           matches(base, build.guard_size,
                   {build.win32_string, reinterpret_cast<const BYTE*>("win32"), 6});
}

bool has_expected_hook_targets(const BYTE* base, DWORD size) noexcept {
    return is_win32_ui(base, size) && address::is_known_image_size(size) &&
           has_expected_hook_targets(base, retail);
}

bool has_expected_hook_targets(const BYTE* base, const BuildProfile& build) noexcept {
    return is_win32_ui(base, build) && matches(base, build.guard_size, build.sha_final) &&
           matches(base, build.guard_size, build.binding_text) &&
           matches(base, build.guard_size, build.string_ctor) &&
           matches(base, build.guard_size,
                   {build.xenon_string, reinterpret_cast<const BYTE*>("xenon"), 6});
}

bool has_expected_cas_reader(const BYTE* image, const BuildProfile& build) noexcept {
    BYTE call[] = {0xff, 0x15, 0, 0, 0, 0};
    const auto import_address = reinterpret_cast<std::uintptr_t>(image) + build.cas_read_import;
    std::memcpy(call + 2, &import_address, sizeof(DWORD));
    return image && matches(image, build.guard_size, build.cas_read_entry) &&
           matches(image, build.guard_size, {build.cas_read_call, call, sizeof(call)}) &&
           build.cas_read_import + sizeof(DWORD) <= build.guard_size;
}

bool has_expected_tooltip_caller(const BYTE* image, const BuildProfile& build) noexcept {
    return build.tooltip_text_return &&
           build.tooltip_text_code.rva + build.tooltip_text_code.size == build.tooltip_text_return &&
           matches(image, build.guard_size, build.tooltip_text_code);
}
} // namespace bf3::runtime
