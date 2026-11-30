#include "bf3/runtime/hooks.hpp"
#include "bf3/runtime/engine.hpp"
#include "bf3/runtime/hash_rules.hpp"
#include "bf3/runtime/input_frames.hpp"
#include "bf3/runtime/log.hpp"
#ifdef BF3_ASI
#include "bf3/runtime/resource_memory.hpp"
#endif
#include <MinHook.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <intrin.h>

namespace bf3::runtime {
namespace {
BYTE* game_base = nullptr;
using ShaFinal = int(__cdecl*)(unsigned char*, void*);
using BindingText = void*(__cdecl*)(void*, const InputBindingVector*);
using StringCtor = void(__thiscall*)(void*, const char*, const char*);
ShaFinal real_sha_final = nullptr;
BindingText real_binding_text = nullptr;

int __cdecl sha_final_hook(unsigned char* output, void* context) {
    const auto result = real_sha_final(output, context);
    if (result == 1 && output)
        apply_hash_rule(output);
    return result;
}

const char* guarded_frame(const InputBindingVector* bindings) noexcept {
    __try {
        return choose_native_pad_frame(
            bindings, *reinterpret_cast<WORD*>(game_base + address::pad_type_first),
            *reinterpret_cast<WORD*>(game_base + address::pad_type_last));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Diagnostic (MP fork): log each distinct binding vector shape once (max 64 lines),
// with the pad frame chosen or "fallback" when the original formatter is used.
DWORD logged_shapes[64]{};
LONG logged_count = 0;
// MP fork: the soldier tooltip text routine (thiscall, ret 8) does
//   concept = mapping->concept(action); bindings = mapping->bindings(concept);
//   binding_text(output, bindings)   // returns to RVA 0x530594
// For the console gadget rows (UIWeaponTooltipLogic_Console header lines) the PC
// runtime map returns an empty vector, although Input/VeniceSoldierInputMapping
// routes EntryInputAction 26 -> concept 39 and 29 -> concept 42, which the native
// Xbox Actions array binds to D-pad left (IDB 2) and D-pad right (IDB 3). Only the
// prompt artwork is chosen here; gadget switching itself is untouched.
constexpr DWORD tooltip_text_return = 0x530594;
constexpr BYTE tooltip_text_code[] = {
    0x8b, 0x44, 0x24, 0x0c, 0x3d, 0x80, 0x00, 0x00, 0x00, 0x74, 0x24, 0x50, 0x8b, 0xce,
    0xe8, 0xcf, 0x81, 0x6b, 0x00, 0x50, 0x8b, 0xce, 0xe8, 0x27, 0x81, 0x6b, 0x00, 0x8b,
    0x74, 0x24, 0x08, 0x50, 0x56, 0xe8, 0xbc, 0xbf, 0xfd, 0xff};
bool tooltip_caller_known = false;

const char* console_gadget_frame(DWORD action) noexcept {
    // Header rows of UIWeaponTooltipLogic(_Console): gadget slot 1 items (medkit, ammo,
    // MAV, SOFLAM, UGS, launchers, underslung) use 27 on PC / 26 on console; slot 2
    // items (defibrillator, repair, C4, claymore, mines, EOD, mortar, beacon) use
    // 20 on PC / 29 on console. The soldier tooltip splitter runs in the server realm,
    // so a PC server keeps the PC logic and its PC actions reach this client.
    switch (action) {
    case 26: // Console gadget 1: EntryInputAction -> concept 39, Xbox pad button 2.
    case 27: // PC gadget 1 (key 3): same slot, D-pad left on the Xbox layout.
        return "IDB_Lleft";
    case 29: // Console gadget 2: EntryInputAction -> concept 42, Xbox pad button 3.
    case 20: // PC gadget 2 (key 4): same slot, D-pad right on the Xbox layout.
        return "IDB_Lright";
    default:
        return nullptr;
    }
}

// The routine's second argument (the EntryInputAction) sits 4 slots above our
// `bindings` parameter: push eax/push esi for this call, its saved esi, its return
// address and its first argument.
DWORD tooltip_action(const InputBindingVector* const* bindings_slot) noexcept {
    __try {
        return reinterpret_cast<const DWORD*>(bindings_slot)[4];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0xffffffff;
    }
}

void log_binding(const InputBindingVector* bindings, const char* frame, DWORD action) noexcept {
    char shape[200];
    std::size_t count = 0;
    __try {
        count = describe_bindings(bindings, shape, sizeof(shape));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    DWORD hash = 2166136261u;
    for (const char* p = shape; *p; ++p)
        hash = (hash ^ static_cast<unsigned char>(*p)) * 16777619u;
    for (const char* p = frame ? frame : "-"; *p; ++p)
        hash = (hash ^ static_cast<unsigned char>(*p)) * 16777619u;
    hash = (hash ^ action) * 16777619u;
    const auto seen = (std::min)(logged_count, 64L);
    for (LONG i = 0; i < seen; ++i)
        if (logged_shapes[i] == hash)
            return;
    const auto slot = InterlockedIncrement(&logged_count) - 1;
    if (slot >= 64)
        return;
    logged_shapes[slot] = hash;
    char line[300];
    char tooltip[32] = "";
    if (action != 0xffffffff)
        _snprintf_s(tooltip, sizeof(tooltip), _TRUNCATE, " (tooltip action %lu)", action);
    _snprintf_s(line, sizeof(line), _TRUNCATE, "Button text: %s <- %u bindings:%s%s",
                frame ? frame : "fallback (no pad frame)", static_cast<unsigned>(count), shape,
                tooltip);
    log_line(line);
}

void* __cdecl binding_text_hook(void* output, const InputBindingVector* bindings) {
    const auto* frame = guarded_frame(bindings);
    DWORD action = 0xffffffff;
    if (tooltip_caller_known &&
        static_cast<BYTE*>(_ReturnAddress()) == game_base + tooltip_text_return) {
        action = tooltip_action(&bindings);
        if (!frame)
            frame = console_gadget_frame(action);
    }
    log_binding(bindings, frame, action);
    if (!frame || !output)
        return real_binding_text(output, bindings);
    // Use the same engine String constructor as 0x0090C669. The active action
    // map supplies the GFx frame; no keyboard-label or localization heuristics.
    std::memset(output, 0, 16);
    reinterpret_cast<StringCtor>(game_base + address::string_ctor)(output, frame,
                                                                   frame + std::strlen(frame));
    return output;
}
} // namespace

bool install_hooks(BYTE* image) noexcept {
    if (!has_expected_hook_targets(image, address::image_size)) {
        log_line("Xbox code/data guard failed; hooks skipped");
        return false;
    }
    game_base = image;
    tooltip_caller_known =
        !std::memcmp(image + tooltip_text_return - sizeof(tooltip_text_code), tooltip_text_code,
                     sizeof(tooltip_text_code));
    log_line(tooltip_caller_known ? "Tooltip text call-site guard matched (console D-pad gadget glyphs)"
                                  : "Tooltip text call-site guard mismatch; D-pad gadget glyph fallback off");
    const auto initialized = MH_Initialize();
    if (initialized != MH_OK && initialized != MH_ERROR_ALREADY_INITIALIZED) {
        log_line("MinHook initialization failed");
        return false;
    }
    auto* sha = image + address::sha_final;
    auto* text = image + address::binding_text;
    if (MH_CreateHook(sha, reinterpret_cast<LPVOID>(&sha_final_hook),
                      reinterpret_cast<LPVOID*>(&real_sha_final)) != MH_OK ||
        MH_CreateHook(text, reinterpret_cast<LPVOID>(&binding_text_hook),
                      reinterpret_cast<LPVOID*>(&real_binding_text)) != MH_OK) {
        MH_RemoveHook(sha);
        MH_RemoveHook(text);
        MH_Uninitialize();
        log_line("Hook creation failed; hooks skipped");
        return false;
    }
    if (MH_QueueEnableHook(sha) != MH_OK || MH_QueueEnableHook(text) != MH_OK ||
        MH_ApplyQueued() != MH_OK) {
        MH_DisableHook(sha);
        MH_DisableHook(text);
        MH_RemoveHook(sha);
        MH_RemoveHook(text);
        MH_Uninitialize();
        log_line("Hook enable failed; hooks skipped");
        return false;
    }
#ifdef BF3_ASI
    if (!install_resource_read_hook(image)) {
        MH_DisableHook(sha);
        MH_DisableHook(text);
        MH_RemoveHook(sha);
        MH_RemoveHook(text);
        MH_Uninitialize();
        log_line("Resource hook failed; controller hooks rolled back");
        return false;
    }
#endif
    return true;
}
} // namespace bf3::runtime
