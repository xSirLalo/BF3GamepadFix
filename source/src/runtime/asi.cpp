#include "bf3/runtime/engine.hpp"
#include "bf3/runtime/hooks.hpp"
#include "bf3/runtime/log.hpp"
#include "bf3/runtime/resource_memory.hpp"
#include <MinHook.h>
#include <cstring>

namespace {
HINSTANCE self = nullptr;
using Resolve = FARPROC(WINAPI*)(HMODULE, LPCSTR);
Resolve original_resolve = nullptr;
LPVOID resolve_target = nullptr;
LONG activated = 0;
#ifdef BF3_BOOTSTRAP_TEST
LONG bootstrap_test_calls = 0;
#endif
bool hook_targets_ready(BYTE* image) noexcept {
    // The protection stub can leave target pages inaccessible before unpacking.
    // bf3_lan.exe is not packed: its targets are ready when the ASI loads.
    __try {
        const auto* build = bf3::runtime::detect_build(image);
        return build && bf3::runtime::has_expected_hook_targets(image, *build);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void activate_if_ready() noexcept {
#ifdef BF3_BOOTSTRAP_TEST
    InterlockedIncrement(&bootstrap_test_calls);
#else
    auto* image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    if (!hook_targets_ready(image)) {
        bf3::runtime::log_line("BuildInfo reached but original hook bytes still unavailable; no changes");
        return;
    }
    if (InterlockedCompareExchange(&activated, 1, 0)) return;
    if (!bf3::runtime::prepare_resource_overlays(self)) return;
    if (!bf3::runtime::initialize_runtime()) {
        bf3::runtime::remove_resource_overlays();
        bf3::runtime::log_line("Controller startup failed; memory resource hook removed");
    }
#endif
}
}

extern "C" {
FARPROC deferred_build_info = nullptr;
void __cdecl initialize_at_build_info() { activate_if_ready(); }
// Preserve getBuildInfo's unknown ABI exactly, just as the former proxy did.
// This wrapper lives inside the ASI and is returned to the engine's resolver;
// the external scaling DLL remains the real loaded BuildInfo module.
__declspec(naked) void __cdecl deferred_build_info_wrapper() {
    __asm {
        pushfd
        pushad
        call initialize_at_build_info
        popad
        popfd
        jmp dword ptr [deferred_build_info]
    }
}
}
namespace {
FARPROC WINAPI resolve_hook(HMODULE module, LPCSTR name) {
    const auto result = original_resolve(module, name);
    const auto error = GetLastError();
    if (result && reinterpret_cast<std::uintptr_t>(name) > 0xffff &&
        !std::strcmp(name, "getBuildInfo")) {
        // This is a global API detour: legacy CRT thread-attach callbacks also
        // enter it on threads whose entire reserved stack can be just 64 KiB.
        // A local 32K wchar path made even unrelated lookups overflow in 0.23.2.
        // Compare the loader's module identity instead; no path buffer or heap
        // allocation is needed for either ordinary or BuildInfo lookups.
        if (module == GetModuleHandleW(L"Engine.BuildInfo_Win32_Retail_dll.dll")) {
            const auto previous = InterlockedCompareExchangePointer(
                reinterpret_cast<PVOID*>(&deferred_build_info), reinterpret_cast<PVOID>(result), nullptr);
            if (!previous || previous == reinterpret_cast<PVOID>(result)) {
                SetLastError(error);
                return reinterpret_cast<FARPROC>(&deferred_build_info_wrapper);
            }
        }
    }
    SetLastError(error);
    return result;
}
bool defer_until_build_info() noexcept {
    const auto initialized = MH_Initialize();
    if (initialized != MH_OK && initialized != MH_ERROR_ALREADY_INITIALIZED) return false;
    const auto kernel = GetModuleHandleW(L"kernel32.dll");
    resolve_target = kernel ? reinterpret_cast<LPVOID>(GetProcAddress(kernel,"GetProcAddress")) : nullptr;
    if (!resolve_target || MH_CreateHook(resolve_target, reinterpret_cast<LPVOID>(&resolve_hook),
        reinterpret_cast<LPVOID*>(&original_resolve)) != MH_OK) return false;
    if (MH_EnableHook(resolve_target) != MH_OK) {
        MH_RemoveHook(resolve_target);
        return false;
    }
    return true;
}
}

#ifdef BF3_BOOTSTRAP_TEST
bool arm_bootstrap_for_test() { return defer_until_build_info(); }
LONG bootstrap_calls_for_test() { return bootstrap_test_calls; }
#endif

// Ultimate ASI Loader calls this after LoadLibrary returns. No hook installation
// or file access happens under DllMain's loader lock.
extern "C" void __cdecl InitializeASI() noexcept {
    static LONG started = 0;
    if (InterlockedCompareExchange(&started, 1, 0) != 0)
        return;
    if (!bf3::runtime::initialize_paths(self))
        return;
    bf3::runtime::log_line("InitializeASI entered: BF3GamepadFix 0.24.0 memory ASI trial x86");
    auto* image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    if (!bf3::runtime::is_supported_executable(image)) {
        bf3::runtime::log_line("Unsupported process/build; no changes");
        return;
    }
    if (!hook_targets_ready(image)) {
        if (defer_until_build_info())
            bf3::runtime::log_line("ASI loaded before unpacking; armed deterministic getBuildInfo startup");
        else
            bf3::runtime::log_line("Early loader startup: BuildInfo resolver hook failed; no resource changes");
        return;
    }
    activate_if_ready();
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH)
        self = module;
    return TRUE;
}
