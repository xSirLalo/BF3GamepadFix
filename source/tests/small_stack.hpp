#pragma once
#include <windows.h>
#include <stdexcept>
inline void run_on_small_stack(LPTHREAD_START_ROUTINE callback, void* context) {
    const auto thread = CreateThread(nullptr, 64 * 1024, callback, context,
                                     STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!thread) throw std::runtime_error("64 KiB stack thread creation failed");
    const auto wait = WaitForSingleObject(thread, 30000);
    DWORD result = 1;
    const bool completed = wait == WAIT_OBJECT_0 && GetExitCodeThread(thread, &result);
    CloseHandle(thread);
    if (!completed || result) throw std::runtime_error("64 KiB stack regression failed");
}
