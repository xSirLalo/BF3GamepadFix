#pragma once
#include "bf3/runtime/resource_memory.hpp"
#include "bf3/runtime/engine.hpp"
#include <cstring>
#include <stdexcept>
struct ReadStub {
    using Read = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
    BYTE* image = nullptr;
    Read invoke = nullptr;
    DWORD size = 0;
    explicit ReadStub(const bf3::runtime::BuildProfile& build = bf3::runtime::retail_build()) {
        size = build.image_size;
        image = static_cast<BYTE*>(VirtualAlloc(nullptr, size,
            MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!image) throw std::runtime_error("Test image allocation failed");
        // Entry bytes of the build's native CAS reader.
        std::memcpy(image + build.cas_read_entry.rva, build.cas_read_entry.bytes,
                    build.cas_read_entry.size);
        // Duplicate five stdcall arguments, preserving the original call-site
        // return address and the native six-byte indirect call through the IAT.
        constexpr BYTE push[] = {0xff,0x74,0x24,0x14};
        auto* start = image + build.cas_read_call - 5 * sizeof(push);
        for (int i = 0; i < 5; ++i) std::memcpy(start + i * sizeof(push), push, sizeof(push));
        BYTE call[] = {0xff,0x15,0,0,0,0,0xc2,0x14,0x00};
        const auto slot = reinterpret_cast<std::uintptr_t>(image + build.cas_read_import);
        std::memcpy(call + 2, &slot, sizeof(slot));
        std::memcpy(image + build.cas_read_call, call, sizeof(call));
        *reinterpret_cast<Read*>(image + build.cas_read_import) = &ReadFile;
        invoke = reinterpret_cast<Read>(start);
        FlushInstructionCache(GetCurrentProcess(), image, size);
    }
    ReadStub(const ReadStub&) = delete;
    ~ReadStub() {
        bf3::runtime::remove_resource_overlays();
        VirtualFree(image, 0, MEM_RELEASE);
    }
};
