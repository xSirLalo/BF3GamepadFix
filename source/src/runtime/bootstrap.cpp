#include "bf3/runtime/aim_assist.hpp"
#include "bf3/runtime/config.hpp"
#include "bf3/runtime/engine.hpp"
#include "bf3/runtime/hooks.hpp"
#include "bf3/runtime/log.hpp"
#include "bf3/runtime/prompt_hook.hpp"
#include "bf3/runtime/sound_focus.hpp"
#include "bf3/runtime/ui_scaling.hpp"
#include <cstdio>

namespace bf3::runtime {
bool initialize_runtime() noexcept {
    static LONG initialized = 0;
    if (InterlockedCompareExchange(&initialized, 1, 0) != 0)
        return false;
    auto* image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    #ifdef BF3_ASI
    log_line("BF3GamepadFix 0.24.0 ASI drop-in: native Xbox actions; configurable artwork");
    #else
    log_line(
        "Controller Mod 0.22.3 C++: Win32 menus; native Xbox actions; configurable prompt artwork; "
        "runtime");
    #endif
    const auto* detected = detect_build(image);
    if (!detected) {
        log_line("Unsupported executable; runtime changes skipped");
        return false;
    }
    const auto& build = *detected;
    set_active_build(&build);
    {
        char line[160];
        _snprintf_s(line, sizeof(line), _TRUNCATE, "Executable build: %s", build.name);
        log_line(line);
    }
    const auto ui = read_ui_scaling_config(config_path());
    if (!ui.valid) log_line("Invalid UIScalingFix; default 1 selected");
    switch (configure_ui_scaling(image, build.guard_size, ui.enabled, build.ui_patches,
                                 build.ui_patch_count)) {
    case UiScalingState::Disabled:
        log_line("UIScalingFix=0: integrated UI scaling disabled");
        break;
    case UiScalingState::Applied:
        log_line("UIScalingFix=1: all 14 guarded UI scaling patches applied by ASI");
        break;
    case UiScalingState::AlreadyApplied:
        log_line("UIScalingFix=1: compatible UI scaling already active; no duplicate writes");
        break;
    case UiScalingState::Rejected:
        log_line("UI scaling guard mismatch; UI left unchanged; controller initialization continues");
        break;
    case UiScalingState::WriteFailed:
        log_line("UI scaling write failed; rollback attempted; controller hooks skipped");
        return false;
    }
    {
        bool valid = true;
        const bool aim = read_mp_aim_assist_enabled(config_path(), valid);
        if (!valid) log_line("Invalid AimAssistMP; default 1 selected");
        switch (configure_mp_aim_assist(image, build.guard_size, aim, build)) {
        case AimAssistState::Disabled:
            log_line("AimAssistMP=0: console aim assist stays single-player only");
            break;
        case AimAssistState::Applied:
            log_line("AimAssistMP=1: console aim assist (slowdown/snap) enabled in multiplayer and coop");
            break;
        case AimAssistState::AlreadyApplied:
            log_line("AimAssistMP=1: multiplayer aim assist gate already open");
            break;
        case AimAssistState::Rejected:
            log_line("Aim assist guard mismatch; multiplayer aim assist unchanged");
            break;
        case AimAssistState::WriteFailed:
            log_line("Aim assist write failed; original byte restored");
            break;
        }
    }
    {
        bool valid = true;
        const bool sound = read_sound_unfocused_enabled(config_path(), valid);
        if (!valid) log_line("Invalid SoundUnfocused; default 1 selected");
        switch (configure_sound_unfocused(image, build.guard_size, sound, build)) {
        case SoundFocusState::Disabled:
            log_line("SoundUnfocused=0: audio is silenced while the window is not focused");
            break;
        case SoundFocusState::Applied:
            log_line("SoundUnfocused=1: audio keeps playing in unfocused windows");
            break;
        case SoundFocusState::AlreadyApplied:
            log_line("SoundUnfocused=1: audio focus gate already open");
            break;
        case SoundFocusState::Rejected:
            log_line("Audio focus guard mismatch; unfocused windows stay silent");
            break;
        case SoundFocusState::WriteFailed:
            log_line("Audio focus write failed; original byte restored");
            break;
        }
    }
    if (install_hooks(image, build)) {
        log_line("Xbox prompts active: shared UI Platform remains win32; six local xenon widgets "
                 "(incl. KitBar, InputListener); TabBar LB/RB gate on PC; native PadInputActionData IDs");
        const auto config = read_prompt_config(config_path());
        if (!config.valid)
            log_line("Invalid PromptStyle; safe default Xbox360 selected");
        if (config.style == PromptStyle::PS3) {
            if (install_ps3_prompt_hook(image, build))
                log_line("PromptStyle=PS3: optional memory overlay active; Xbox input unchanged");
        } else {
            log_line("PromptStyle=Xbox360: original Xbox path; no presentation hook installed");
        }
        return true;
    }
    return false;
}
} // namespace bf3::runtime
