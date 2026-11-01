#include <windows.h>
#include <MinHook.h>
#include <iostream>
#include <stdexcept>
#include "small_stack.hpp"
bool arm_bootstrap_for_test();
LONG bootstrap_calls_for_test();
struct ResolveTask { HMODULE fixture; FARPROC wrapped; unsigned expected; };
DWORD WINAPI small_stack_resolve(void* context) {
    const auto& task = *static_cast<ResolveTask*>(context);
    const auto kernel = GetModuleHandleW(L"kernel32.dll");
    for (unsigned i=0; i<1000; ++i)
        if (!GetProcAddress(kernel,"GetLastError")) return 1;
    const auto wrapped = GetProcAddress(task.fixture,"getBuildInfo");
    using Call = unsigned(__fastcall*)(unsigned,unsigned,unsigned);
    return wrapped == task.wrapped &&
        reinterpret_cast<Call>(wrapped)(0x11223344,0x55667788,7) == task.expected ? 0 : 2;
}
int wmain(int argc, wchar_t** argv) {
    if(argc!=2) return 2;
    try {
        const auto module=LoadLibraryW(argv[1]);
        if(!module) throw std::runtime_error("Fixture load failed");
        const auto original=GetProcAddress(module,"getBuildInfo");
        if(!original || !arm_bootstrap_for_test()) throw std::runtime_error("Resolver hook failed");
        const auto wrapped=GetProcAddress(module,"getBuildInfo");
        if(wrapped==original || !wrapped) throw std::runtime_error("BuildInfo was not wrapped");
        using Call = unsigned(__fastcall*)(unsigned,unsigned,unsigned);
        const auto expected=reinterpret_cast<Call>(original)(0x11223344,0x55667788,7);
        const auto actual=reinterpret_cast<Call>(wrapped)(0x11223344,0x55667788,7);
        if(actual!=expected || bootstrap_calls_for_test()!=1)
            throw std::runtime_error("Deferred ABI or initialization failed");
        if(GetProcAddress(module,"getBuildInfo")!=wrapped)
            throw std::runtime_error("Repeated resolver differs");
        const auto kernel=GetModuleHandleW(L"kernel32.dll");
        const auto unrelated=GetProcAddress(kernel,"GetLastError");
        if(!unrelated || GetProcAddress(module,"absent-export"))
            throw std::runtime_error("Unrelated resolution changed");
        ResolveTask task{module,wrapped,expected};
        run_on_small_stack(small_stack_resolve,&task);
        if (bootstrap_calls_for_test()!=2)
            throw std::runtime_error("Small-stack BuildInfo call was not forwarded");
        MH_Uninitialize();
        if(GetProcAddress(module,"getBuildInfo")!=original)
            throw std::runtime_error("Resolver rollback failed");
        FreeLibrary(module);
        std::cout<<"Deferred getBuildInfo: routing/ABI, rollback and 1001 resolver calls on a 64 KiB stack passed.\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n'; return 1;}
}
