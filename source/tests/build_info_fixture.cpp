extern "C" __declspec(naked) void getBuildInfo() {
    __asm {
        mov eax, ecx
        xor eax, edx
        add eax, dword ptr [esp + 4]
        ret 4
    }
}
