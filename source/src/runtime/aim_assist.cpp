#include "bf3/runtime/aim_assist.hpp"
#include "bf3/runtime/config.hpp"
#include "bf3/runtime/engine.hpp"
#include <cstring>
#include <iterator>

namespace bf3::runtime {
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
    return configure_mp_aim_assist(base, size, enabled, retail_build());
}

// AimAssistAllowed(): mov eax,[level]; mov ecx,[eax+10]; test ecx,ecx; jz +9;
// call IsMultiplayer; test al,al; jnz return0. Guards (build table): the gate, its single
// caller, IsMultiplayer (LevelData+0x62) and the profile key "AimAssist".
AimAssistState configure_mp_aim_assist(BYTE* base, DWORD size, bool enabled,
                                       const BuildProfile& build) noexcept {
    if (!enabled) return AimAssistState::Disabled;
    const auto& gate = build.aim_gate;
    if (!base || !gate.rva || !gate.bytes || build.aim_jcc < gate.rva ||
        build.aim_jcc - gate.rva >= gate.size || gate.bytes[build.aim_jcc - gate.rva] != 0x74)
        return AimAssistState::Rejected;
    for (const auto& guard : build.aim_guards)
        if (!matches(base, size, guard)) return AimAssistState::Rejected;
    BYTE expected[64];
    if (gate.size > sizeof(expected)) return AimAssistState::Rejected;
    std::memcpy(expected, gate.bytes, gate.size);
    expected[build.aim_jcc - gate.rva] = 0xeb;
    if (matches(base, size, {gate.rva, expected, gate.size})) return AimAssistState::AlreadyApplied;
    if (!matches(base, size, gate)) return AimAssistState::Rejected;
    const DWORD jcc = build.aim_jcc;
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
