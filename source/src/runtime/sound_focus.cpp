#include "bf3/runtime/sound_focus.hpp"
#include "bf3/runtime/config.hpp"
#include "bf3/runtime/engine.hpp"
#include <cstring>
#include <iterator>

namespace bf3::runtime {
bool read_sound_unfocused_enabled(const wchar_t* path, bool& valid) noexcept {
    valid = true;
    if (!path || !*path) return true;
    wchar_t value[16]{};
    const auto count = GetPrivateProfileStringW(L"Controller", L"SoundUnfocused", L"1", value,
                                               static_cast<DWORD>(std::size(value)), path);
    if (count >= std::size(value) - 1) { valid = false; return true; }
    const auto parsed = parse_ui_scaling_fix({value, count});  // same 0/1 grammar
    valid = parsed.valid;
    return parsed.enabled;
}

// Gate (build table): cmp [EntitySettings+10h],1; jz focused; call hasFocus; test al,al;
// jnz focused; xor cl,cl; jmp; focused: mov cl,1; lea eax,[ebx+23h]; ... ? 1.0 : 0.0.
// Guards: the whole gate (its rel32 reaches hasFocus) and the hasFocus() routine itself.
SoundFocusState configure_sound_unfocused(BYTE* base, DWORD size, bool enabled,
                                          const BuildProfile& build) noexcept {
    if (!enabled) return SoundFocusState::Disabled;
    const auto& gate = build.focus_gate;
    if (!base || !gate.rva || !gate.bytes || build.focus_jcc < gate.rva ||
        build.focus_jcc - gate.rva >= gate.size || gate.bytes[build.focus_jcc - gate.rva] != 0x74 ||
        !matches(base, size, build.focus_has_focus))
        return SoundFocusState::Rejected;
    BYTE expected[64];
    if (gate.size > sizeof(expected)) return SoundFocusState::Rejected;
    std::memcpy(expected, gate.bytes, gate.size);
    expected[build.focus_jcc - gate.rva] = 0xeb;
    if (matches(base, size, {gate.rva, expected, gate.size})) return SoundFocusState::AlreadyApplied;
    if (!matches(base, size, gate)) return SoundFocusState::Rejected;
    const DWORD jcc = build.focus_jcc;
    DWORD protection = 0;
    if (!VirtualProtect(base + jcc, 1, PAGE_EXECUTE_READWRITE, &protection))
        return SoundFocusState::WriteFailed;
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
        return SoundFocusState::WriteFailed;
    }
    return SoundFocusState::Applied;
}
} // namespace bf3::runtime
