#include "bf3/runtime/aim_assist.hpp"
#include "bf3/runtime/config.hpp"
#include <cstring>
#include <iterator>

namespace bf3::runtime {
namespace {
// AimAssistAllowed(): mov eax,[level]; mov ecx,[eax+10]; test ecx,ecx; jz +9;
// call IsMultiplayer; test al,al; jnz return0  (analysis: herramientas-analisis\aim\notas.md)
constexpr DWORD gate = 0xcc2560;
constexpr BYTE gate_bytes[] = {0xa1, 0x58, 0x0b, 0x38, 0x02, 0x8b, 0x48, 0x10, 0x85, 0xc9,
                               0x74, 0x09, 0xe8, 0x3f, 0xb5, 0x0c, 0x00, 0x84, 0xc0, 0x75, 0x22};
constexpr DWORD jcc = gate + 10;  // 0xcc256a: 0x74 (jz) -> 0xeb (jmp)
constexpr DWORD caller = 0xcd70cc;  // single caller: call AimAssistAllowed
constexpr BYTE caller_bytes[] = {0xe8, 0x8f, 0xb4, 0xfe, 0xff};
constexpr DWORD is_mp = 0xd8dab0;  // LevelData+0x62 (LevelDescription.IsMultiplayer)
constexpr BYTE is_mp_bytes[] = {0x8b, 0x41, 0x60, 0x8a, 0x40, 0x62, 0xc3};
constexpr DWORD profile_key = 0x1cb94b4;
constexpr char profile_key_text[] = "AimAssist";  // includes the terminator

bool matches(const BYTE* base, DWORD size, DWORD rva, const void* bytes, DWORD count) noexcept {
    return rva < size && count <= size - rva && !std::memcmp(base + rva, bytes, count);
}
} // namespace

bool read_mp_aim_assist_enabled(const wchar_t* path, bool& valid) noexcept {
    valid = true;
    if (!path || !*path) return true;
    wchar_t value[16]{};
    const auto count = GetPrivateProfileStringW(L"Controller", L"AimAssistMP", L"1", value,
                                               static_cast<DWORD>(std::size(value)), path);
    if (count >= std::size(value) - 1) { valid = false; return true; }
    const auto parsed = parse_ui_scaling_fix({value, count});  // same 0/1 grammar
    valid = parsed.valid;
    return parsed.enabled;
}

AimAssistState configure_mp_aim_assist(BYTE* base, DWORD size, bool enabled) noexcept {
    if (!enabled) return AimAssistState::Disabled;
    if (!base || !matches(base, size, caller, caller_bytes, sizeof(caller_bytes)) ||
        !matches(base, size, is_mp, is_mp_bytes, sizeof(is_mp_bytes)) ||
        !matches(base, size, profile_key, profile_key_text, sizeof(profile_key_text)))
        return AimAssistState::Rejected;
    BYTE expected[sizeof(gate_bytes)];
    std::memcpy(expected, gate_bytes, sizeof(expected));
    expected[jcc - gate] = 0xeb;
    if (matches(base, size, gate, expected, sizeof(expected))) return AimAssistState::AlreadyApplied;
    if (!matches(base, size, gate, gate_bytes, sizeof(gate_bytes))) return AimAssistState::Rejected;
    DWORD protection = 0;
    if (!VirtualProtect(base + jcc, 1, PAGE_EXECUTE_READWRITE, &protection))
        return AimAssistState::WriteFailed;
    base[jcc] = 0xeb;
    const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), base + jcc, 1);
    DWORD unused = 0;
    const BOOL restored = VirtualProtect(base + jcc, 1, protection, &unused);
    if (!flushed || !restored) {
        if (VirtualProtect(base + jcc, 1, PAGE_EXECUTE_READWRITE, &protection)) {
            base[jcc] = 0x74;
            FlushInstructionCache(GetCurrentProcess(), base + jcc, 1);
            VirtualProtect(base + jcc, 1, protection, &unused);
        }
        return AimAssistState::WriteFailed;
    }
    return AimAssistState::Applied;
}
} // namespace bf3::runtime
