#include "bf3/runtime/resource_memory.hpp"
#include "bf3/runtime/engine.hpp"
#include "bf3/runtime/log.hpp"
#include <winternl.h>
#include <intrin.h>
#include <algorithm>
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
// Overlap index: ranges sorted by offset and the running maximum of their ends, so the
// per-ReadFile prefilter is O(log n) for the base CAS resources plus expansion copies.
std::vector<std::uint64_t> range_start;
std::vector<std::uint64_t> range_end_max;
// Distinct archives; expansion (.sb) archives log their first patched-range read once.
struct Archive {
    std::wstring name;
    const char* label = nullptr;
    LONG logged = 0;
};
std::vector<Archive> archives;
LONG unsupported_reported = 0;
LONG mismatch_reported = 0;
struct HandlePath {
    // Native resource readers can also run on small-stack worker threads.
    // Keep this large, transient buffer on the process heap, never their stack.
    // Allocated only for reads that overlap a patched range (see archive_of).
    static constexpr DWORD capacity = 32768;
    wchar_t* data = nullptr;
    bool allocate() noexcept {
        if (!data)
            data = static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), 0, capacity * sizeof(wchar_t)));
        return data != nullptr;
    }
    HandlePath() = default;
    HandlePath(const HandlePath&) = delete;
    HandlePath& operator=(const HandlePath&) = delete;
    ~HandlePath() { if (data) HeapFree(GetProcessHeap(), 0, data); }
};
void set_patches(std::vector<MemoryResource> resources) {
    std::sort(resources.begin(), resources.end(),
              [](const MemoryResource& a, const MemoryResource& b) { return a.offset < b.offset; });
    std::vector<std::uint64_t> starts, ends;
    std::uint64_t running = 0;
    std::vector<Archive> names;
    for (const auto& item : resources) {
        starts.push_back(item.offset);
        running = (std::max)(running, item.offset + item.size());
        ends.push_back(running);
        auto known = std::find_if(names.begin(), names.end(),
            [&](const Archive& a) { return !_wcsicmp(a.name.c_str(), item.archive.c_str()); });
        if (known == names.end()) names.push_back({item.archive, item.label, 0});
    }
    patches = std::move(resources);
    range_start = std::move(starts);
    range_end_max = std::move(ends);
    archives = std::move(names);
}
bool candidate(std::uint64_t offset, DWORD size) noexcept {
    if (!size || range_start.empty() || offset > UINT64_MAX - size) return false;
    // Last range starting before the read ends; any earlier range reaching past `offset` overlaps.
    const auto it = std::lower_bound(range_start.begin(), range_start.end(), offset + size);
    if (it == range_start.begin()) return false;
    return range_end_max[static_cast<std::size_t>(it - range_start.begin()) - 1] > offset;
}
bool synchronous(HANDLE file) noexcept {
    // FileModeInformation (16): synchronous alert/non-alert mode bits. Never
    // modify an asynchronous buffer which another completion consumer may use.
    IO_STATUS_BLOCK status{};
    ULONG mode = 0;
    return query_file && query_file(file, &status, &mode, sizeof(mode),
        static_cast<FILE_INFORMATION_CLASS>(16)) >= 0 && (mode & 0x30) != 0;
}
// Returns the archive index of the handle, or -1. `path` receives the final name.
int archive_of(HANDLE file, HandlePath& path) noexcept {
    if (!path.allocate()) return -1;
    const auto length = GetFinalPathNameByHandleW(file, path.data, HandlePath::capacity,
                                                  FILE_NAME_NORMALIZED);
    if (!length || length >= HandlePath::capacity) return -1;
    for (std::size_t i = 0; i < archives.size(); ++i)
        if (!_wcsicmp(archives[i].name.c_str(), path.data)) return static_cast<int>(i);
    return -1;
}
void patch_completed_read(const wchar_t* archive, std::uint64_t offset, BYTE* data, DWORD size) noexcept {
    const auto changed = overlay_memory_read(patches, archive, offset, data, size);
    if (changed < 0) {
        if (!InterlockedExchange(&mismatch_reported, 1))
            log_line("CAS read buffer identity mismatch; that read was left untouched");
        return;
    }
    if (changed)
        for (auto& item : patches)
            if (!_wcsicmp(item.archive.c_str(), archive) && item.offset < offset + size &&
                offset < item.offset + item.size()) {
                // MP fork: log every use (up to 50 per resource), not only the first,
                // so map changes show whether the resource was read and patched again.
                const auto count = InterlockedIncrement(&item.reported);
                if (count <= 50) {
                    char line[400];
                    _snprintf_s(line, sizeof(line), _TRUNCATE, "Memory resource used (#%ld): %s%s%s",
                        count, item.name ? item.name : "test resource", item.label ? " in " : "",
                        item.label ? item.label : "");
                    log_line(line);
                }
            }
}
// MP fork: on a map change BF3 may read a patched range through another
// call-site of the same import. Those reads are patched too when the handle is
// synchronous (the buffer is still checked byte for byte against the original),
// and each new call-site is logged once.
std::array<void*, 16> other_callers{};
LONG other_caller_count = 0;
BYTE* image_base = nullptr;
std::uintptr_t rva(void* caller) noexcept {
    return static_cast<std::uintptr_t>(static_cast<BYTE*>(caller) - image_base);
}
void note_other_caller(void* caller, bool sync, std::uint64_t offset, DWORD size) noexcept {
    for (LONG i = 0; i < other_caller_count && i < 16; ++i)
        if (other_callers[i] == caller) return;
    const auto slot = InterlockedIncrement(&other_caller_count) - 1;
    if (slot >= 16) return;
    other_callers[slot] = caller;
    char line[200];
    _snprintf_s(line, sizeof(line), _TRUNCATE,
        "Patched CAS range read from another call-site: image+0x%IX sync=%d offset=%llu size=%lu",
        rva(caller), sync ? 1 : 0, offset, size);
    log_line(line);
}
void note_expansion_read(Archive& archive, void* caller, bool sync, bool overlapped,
                         std::uint64_t offset, DWORD size) noexcept {
    if (!archive.label || InterlockedExchange(&archive.logged, 1)) return;
    char line[512];
    _snprintf_s(line, sizeof(line), _TRUNCATE,
        "Expansion archive first patched-range read: %s caller=image+0x%IX sync=%d overlapped=%d "
        "offset=%llu size=%lu", archive.label, rva(caller), sync ? 1 : 0, overlapped ? 1 : 0,
        offset, size);
    log_line(line);
}
BOOL WINAPI read_hook(HANDLE file, LPVOID data, DWORD requested, LPDWORD received,
                      LPOVERLAPPED operation) {
    void* const caller = _ReturnAddress();
    const auto entry_error = GetLastError();
    // Positioned reads carry their offset in OVERLAPPED. Plain synchronous stream reads
    // (lpOverlapped == NULL) start at the handle's current file pointer, which is queried
    // without moving it.
    std::uint64_t offset = 0;
    bool positioned = false;
    if (operation) {
        offset = static_cast<std::uint64_t>(operation->Offset) |
                 (static_cast<std::uint64_t>(operation->OffsetHigh) << 32);
        positioned = true;
    } else if (received && requested && !range_start.empty()) {
        LARGE_INTEGER zero{}, position{};
        if (SetFilePointerEx(file, zero, &position, FILE_CURRENT) && position.QuadPart >= 0) {
            offset = static_cast<std::uint64_t>(position.QuadPart);
            positioned = true;
        }
    }
    const bool hit = positioned && candidate(offset, requested);
    HandlePath path;
    const int archive = hit ? archive_of(file, path) : -1;
    const bool known = archive >= 0;
    const bool safe = known && synchronous(file);
    if (known && caller != expected_return) note_other_caller(caller, safe, offset, requested);
    if (known) note_expansion_read(archives[static_cast<std::size_t>(archive)], caller, safe,
                                   operation != nullptr, offset, requested);
    SetLastError(entry_error);
    const auto result = original_read(file, data, requested, received, operation);
    const auto read_error = GetLastError();
    if (safe && result) {
        DWORD completed = 0;
        const bool done = operation ? GetOverlappedResult(file, operation, &completed, FALSE) != FALSE
                                    : (completed = *received, true);
        if (done && completed <= requested)
            patch_completed_read(path.data, offset, static_cast<BYTE*>(data), completed);
    } else if (known && !safe && !InterlockedExchange(&unsupported_reported, 1)) {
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
    return install_resource_read_hook(image, active_build());
}
bool install_resource_read_hook(BYTE* image, const BuildProfile& build) noexcept {
    // Entry bytes of the native CAS reader and its `call [ReadFile import]` (build table).
    if (!image || patches.empty() || import_slot || !has_expected_cas_reader(image, build)) {
        log_line("Native CAS read guard failed; resource hook skipped");
        return false;
    }
    constexpr DWORD call_size = 6;  // ff 15 <import>
    auto* slot = reinterpret_cast<PVOID*>(image + build.cas_read_import);
    MEMORY_BASIC_INFORMATION memory{};
    const auto proc = *slot;
    if (!proc || !VirtualQuery(proc, &memory, sizeof(memory)) || memory.State != MEM_COMMIT ||
        !(memory.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                           PAGE_EXECUTE_WRITECOPY))) return false;
    const auto ntdll = GetModuleHandleW(L"ntdll.dll");
    query_file = ntdll ? reinterpret_cast<Query>(GetProcAddress(ntdll, "NtQueryInformationFile")) : nullptr;
    if (!query_file) return false;
    original_read = reinterpret_cast<Read>(proc);
    expected_return = image + build.cas_read_call + call_size;
    image_base = image;
    import_slot = slot;
    if (!exchange_import(proc, reinterpret_cast<PVOID>(&read_hook))) {
        import_slot = nullptr;
        log_line("CAS import changed concurrently; hook skipped");
        return false;
    }
    log_line("CAS memory overlay active (MP fork): BF3 import, any call-site; positioned (OVERLAPPED) "
             "and stream reads on synchronous handles; no cache");
    return true;
}
bool prepare_resource_overlays(HINSTANCE module) noexcept {
    try {
        std::array<wchar_t, MAX_PATH> filename{};
        const auto length = GetModuleFileNameW(module, filename.data(), static_cast<DWORD>(filename.size()));
        if (!length || length >= filename.size()) throw std::runtime_error("Cannot locate ASI");
        const auto game = std::filesystem::path(filename.data()).parent_path();
        auto resources = prepare_memory_resources(game,
            patch::release_archives(), patch::release_archive_count(),
            patch::release_resources(), patch::release_resource_count(),
            patch::release_metadata(), patch::release_metadata_count(),
            [module](std::size_t i) { return embedded_delta(module, i); });
        char line[400];
        _snprintf_s(line, sizeof(line), _TRUNCATE,
            "%zu resource patches verified and prepared in memory; original CAS opened read-only",
            resources.size());
        log_line(line);
        const auto groups = prepare_dlc_resources(game, resources,
            patch::release_dlc_groups(), patch::release_dlc_group_count(),
            patch::release_dlc_files(), patch::release_dlc_file_count(),
            patch::release_dlc_copies(), patch::release_dlc_copy_count());
        for (const auto& group : groups) {
            if (group.active)
                _snprintf_s(line, sizeof(line), _TRUNCATE,
                    "Expansion %s: %zu copies in its level superbundles verified; same deltas",
                    group.name, group.copies);
            else
                _snprintf_s(line, sizeof(line), _TRUNCATE, "Expansion %s skipped: %s", group.name,
                    group.reason.c_str());
            log_line(line);
        }
        set_patches(std::move(resources));
        return true;
    } catch (const std::exception& error) { log_line(error.what()); }
      catch (...) { log_line("Memory resource preparation failed"); }
    set_patches({});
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
    return install_resource_read_hook_for_test(image, std::move(resources), retail_build());
}
bool install_resource_read_hook_for_test(BYTE* image, std::vector<MemoryResource> resources,
                                        const BuildProfile& build) noexcept {
    try {
        set_patches(std::move(resources));
    } catch (...) {
        return false;
    }
    return install_resource_read_hook(image, build);
}
}
