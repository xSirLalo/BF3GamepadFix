#include "bf3/runtime/resource_memory.hpp"
#include "bf3/runtime/engine.hpp"
#include "bf3/runtime/log.hpp"
#include <winternl.h>
#include <intrin.h>
#include <array>
#include <cstring>
#include <exception>
namespace bf3::runtime {
namespace {
using Read = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
using Query = LONG(NTAPI*)(HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, FILE_INFORMATION_CLASS);
Read original_read = nullptr;
Query query_file = nullptr;
PVOID* import_slot = nullptr;
BYTE* expected_return = nullptr;
std::vector<MemoryResource> patches;
LONG unsupported_reported = 0;
LONG mismatch_reported = 0;
struct HandlePath {
    // Native resource readers can also run on small-stack worker threads.
    // Keep this large, transient buffer on the process heap, never their stack.
    static constexpr DWORD capacity = 32768;
    wchar_t* data = static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), 0,
                                                   capacity * sizeof(wchar_t)));
    ~HandlePath() { if (data) HeapFree(GetProcessHeap(), 0, data); }
};
bool candidate(std::uint64_t offset, DWORD size) noexcept {
    for (const auto& item : patches)
        if (item.offset < offset + size && offset < item.offset + item.original.size()) return true;
    return false;
}
bool synchronous(HANDLE file) noexcept {
    // FileModeInformation (16): synchronous alert/non-alert mode bits. Never
    // modify an asynchronous buffer which another completion consumer may use.
    IO_STATUS_BLOCK status{};
    ULONG mode = 0;
    return query_file && query_file(file, &status, &mode, sizeof(mode),
        static_cast<FILE_INFORMATION_CLASS>(16)) >= 0 && (mode & 0x30) != 0;
}
void patch_completed_read(HANDLE file, LPOVERLAPPED operation, BYTE* data, DWORD size) noexcept {
    const HandlePath path;
    if (!path.data) return;
    const auto length = GetFinalPathNameByHandleW(file, path.data,
        HandlePath::capacity, FILE_NAME_NORMALIZED);
    if (!length || length >= HandlePath::capacity) return;
    bool known = false;
    for (const auto& item : patches)
        if (!_wcsicmp(item.archive.c_str(), path.data)) { known = true; break; }
    if (!known) return;
    const auto offset = static_cast<std::uint64_t>(operation->Offset) |
                        (static_cast<std::uint64_t>(operation->OffsetHigh) << 32);
    const auto changed = overlay_memory_read(patches, path.data, offset, data, size);
    if (changed < 0) {
        if (!InterlockedExchange(&mismatch_reported, 1))
            log_line("CAS read buffer identity mismatch; that read was left untouched");
        return;
    }
    if (changed)
        for (auto& item : patches)
            if (!_wcsicmp(item.archive.c_str(), path.data) && item.offset < offset + size &&
                offset < item.offset + item.original.size() &&
                !InterlockedExchange(&item.reported, 1)) {
                log_line("Memory resource used:");
                log_line(item.name ? item.name : "test resource");
            }
}
BOOL WINAPI read_hook(HANDLE file, LPVOID data, DWORD requested, LPDWORD received,
                      LPOVERLAPPED operation) {
    // The game's private import is shared. Only the guarded CAS call-site
    // participates; all other callers are passed through unchanged.
    const bool targeted = _ReturnAddress() == expected_return && operation &&
        operation->OffsetHigh == 0 && candidate(operation->Offset, requested);
    const auto entry_error = GetLastError();
    const bool safe = targeted && synchronous(file);
    SetLastError(entry_error);
    const auto result = original_read(file, data, requested, received, operation);
    const auto read_error = GetLastError();
    if (safe && result) {
        DWORD completed = 0;
        if (GetOverlappedResult(file, operation, &completed, FALSE) && completed <= requested)
            patch_completed_read(file, operation, static_cast<BYTE*>(data), completed);
    } else if (targeted && !safe && !InterlockedExchange(&unsupported_reported, 1)) {
        log_line("Unexpected asynchronous CAS handle; its buffer was not modified");
    }
    SetLastError(read_error);
    return result;
}
bool exchange_import(PVOID expected, PVOID desired) noexcept {
    DWORD protection = 0;
    if (!import_slot || !VirtualProtect(import_slot, sizeof(PVOID), PAGE_READWRITE, &protection))
        return false;
    const bool exchanged = InterlockedCompareExchangePointer(import_slot, desired, expected) == expected;
    DWORD ignored = 0;
    VirtualProtect(import_slot, sizeof(PVOID), protection, &ignored);
    return exchanged;
}
Bytes embedded_delta(HINSTANCE module, std::size_t index) {
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(1000 + index), MAKEINTRESOURCEW(10));
    const auto size = resource ? SizeofResource(module, resource) : 0;
    const auto handle = resource ? LoadResource(module, resource) : nullptr;
    const auto* bytes = handle ? static_cast<const std::uint8_t*>(LockResource(handle)) : nullptr;
    if (!bytes || !size) throw std::runtime_error("Embedded patch missing");
    return Bytes(bytes, bytes + size);
}
}
bool install_resource_read_hook(BYTE* image) noexcept {
    constexpr BYTE entry[] = {0x8b,0x54,0x24,0x08,0x83,0xec,0x18,0x8b,0xc2,0x0b,0x44,0x24,0x24};
    BYTE call[] = {0xff,0x15,0,0,0,0};
    const auto import_address = reinterpret_cast<std::uintptr_t>(image) + cas_read_import;
    std::memcpy(call + 2, &import_address, sizeof(import_address));
    if (!image || patches.empty() || import_slot ||
        std::memcmp(image + cas_read_entry, entry, sizeof(entry)) ||
        std::memcmp(image + cas_read_call, call, sizeof(call))) {
        log_line("Native CAS read guard failed; resource hook skipped");
        return false;
    }
    auto* slot = reinterpret_cast<PVOID*>(image + cas_read_import);
    MEMORY_BASIC_INFORMATION memory{};
    const auto proc = *slot;
    if (!proc || !VirtualQuery(proc, &memory, sizeof(memory)) || memory.State != MEM_COMMIT ||
        !(memory.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                           PAGE_EXECUTE_WRITECOPY))) return false;
    const auto ntdll = GetModuleHandleW(L"ntdll.dll");
    query_file = ntdll ? reinterpret_cast<Query>(GetProcAddress(ntdll, "NtQueryInformationFile")) : nullptr;
    if (!query_file) return false;
    original_read = reinterpret_cast<Read>(proc);
    expected_return = image + cas_read_call + sizeof(call);
    import_slot = slot;
    if (!exchange_import(proc, reinterpret_cast<PVOID>(&read_hook))) {
        import_slot = nullptr;
        log_line("CAS import changed concurrently; hook skipped");
        return false;
    }
    log_line("CAS memory overlay active: guarded BF3 import; synchronous completed reads only; no cache");
    return true;
}
bool prepare_resource_overlays(HINSTANCE module) noexcept {
    try {
        std::array<wchar_t, MAX_PATH> filename{};
        const auto length = GetModuleFileNameW(module, filename.data(), static_cast<DWORD>(filename.size()));
        if (!length || length >= filename.size()) throw std::runtime_error("Cannot locate ASI");
        patches = prepare_memory_resources(std::filesystem::path(filename.data()).parent_path(),
            patch::release_archives(), patch::release_archive_count(),
            patch::release_resources(), patch::release_resource_count(),
            patch::release_metadata(), patch::release_metadata_count(),
            [module](std::size_t i) { return embedded_delta(module, i); });
        log_line("38 resource patches verified and prepared in memory; original CAS opened read-only");
        return true;
    } catch (const std::exception& error) { log_line(error.what()); }
      catch (...) { log_line("Memory resource preparation failed"); }
    patches.clear();
    return false;
}
void remove_resource_overlays() noexcept {
    if (import_slot && exchange_import(reinterpret_cast<PVOID>(&read_hook),
                                      reinterpret_cast<PVOID>(original_read))) import_slot = nullptr;
    // Buffers remain alive if a thread is still returning from a hook during
    // rollback. Process detach/unload is not supported.
}
bool install_resource_read_hook_for_test(BYTE* image,
                                        std::vector<MemoryResource> resources) noexcept {
    patches = std::move(resources);
    return install_resource_read_hook(image);
}
}
