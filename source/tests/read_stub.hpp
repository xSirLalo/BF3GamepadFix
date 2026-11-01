#pragma once
#include "bf3/runtime/resource_memory.hpp"
#include "bf3/runtime/engine.hpp"
#include <cstring>
#include <stdexcept>
struct ReadStub {
    using Read = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
    BYTE* image = nullptr;
    Read invoke = nullptr;
    ReadStub() {
        using namespace bf3::runtime;
        image = static_cast<BYTE*>(VirtualAlloc(nullptr, address::image_size,
            MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!image) throw std::runtime_error("Test image allocation failed");
        constexpr BYTE entry[] = {0x8b,0x54,0x24,0x08,0x83,0xec,0x18,0x8b,0xc2,0x0b,0x44,0x24,0x24};
        std::memcpy(image + cas_read_entry, entry, sizeof(entry));
        // Duplicate five stdcall arguments, preserving the original call-site
        // return address and the native six-byte indirect call through the IAT.
        constexpr BYTE push[] = {0xff,0x74,0x24,0x14};
        auto* start = image + cas_read_call - 5 * sizeof(push);
        for (int i = 0; i < 5; ++i) std::memcpy(start + i * sizeof(push), push, sizeof(push));
        BYTE call[] = {0xff,0x15,0,0,0,0,0xc2,0x14,0x00};
        const auto slot = reinterpret_cast<std::uintptr_t>(image + cas_read_import);
        std::memcpy(call + 2, &slot, sizeof(slot));
        std::memcpy(image + cas_read_call, call, sizeof(call));
        *reinterpret_cast<Read*>(image + cas_read_import) = &ReadFile;
        invoke = reinterpret_cast<Read>(start);
        FlushInstructionCache(GetCurrentProcess(), image, address::image_size);
    }
    ReadStub(const ReadStub&) = delete;
    ~ReadStub() {
        bf3::runtime::remove_resource_overlays();
        VirtualFree(image, 0, MEM_RELEASE);
    }
};
