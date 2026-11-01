#include <windows.h>
#include <iostream>
int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    auto module = LoadLibraryW(argv[1]);
    if (!module) return 3;
    const auto initialize = reinterpret_cast<void(__cdecl*)()>(GetProcAddress(module, "InitializeASI"));
    if (!initialize || GetProcAddress(module, "getBuildInfo")) return 4;
    initialize();
    initialize();
    FreeLibrary(module);
    std::cout << "ASI loads without original BuildInfo, exports InitializeASI, and safely rejects other processes.\n";
    return 0;
}
