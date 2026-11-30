#include "bf3/runtime/resource_memory.hpp"
#include "bf3/hash.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
namespace bf3::runtime {
namespace fs = std::filesystem;
namespace {
struct File {
    HANDLE handle;
    explicit File(const fs::path& path) : handle(CreateFileW(path.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr)) {
        if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot read original CAS");
    }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File() { CloseHandle(handle); }
};
fs::path inside(const fs::path& game, const char* relative) {
    const fs::path part(relative);
    if (part.empty() || part.is_absolute()) throw std::runtime_error("Invalid resource path");
    // Lexical check (no symlink/junction resolution): BF-Portable's LAN copy and Nucleus instances
    // reach Data/Update through junctions to the EA install, which weakly_canonical() followed out
    // of the game folder ("Resource path escapes game directory", casa 2026-11-29). ".." is still
    // rejected because lexically_normal() folds it before the prefix comparison.
    const auto root = fs::absolute(game).lexically_normal();
    const auto path = (root / part).lexically_normal();
    auto a = root.begin(), b = path.begin();
    for (; a != root.end(); ++a, ++b)
        if (b == path.end() || _wcsicmp(a->c_str(), b->c_str()))
            throw std::runtime_error("Resource path escapes game directory");
    if (b == path.end()) throw std::runtime_error("Invalid archive path");
    return path;
}
std::wstring final_name(HANDLE file) {
    std::vector<wchar_t> path(32768);
    const auto n = GetFinalPathNameByHandleW(file, path.data(), static_cast<DWORD>(path.size()),
                                            FILE_NAME_NORMALIZED);
    if (!n || n >= path.size()) throw std::runtime_error("Cannot resolve CAS identity");
    return {path.data(), n};
}
std::uint64_t file_size(const File& file) {
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.handle, &size) || size.QuadPart < 0)
        throw std::runtime_error("Cannot query archive size");
    return static_cast<std::uint64_t>(size.QuadPart);
}
void read_at(const File& file, std::uint64_t offset, BYTE* data, std::size_t size) {
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(offset);
    DWORD read = 0;
    if (!SetFilePointerEx(file.handle, position, nullptr, FILE_BEGIN) ||
        !ReadFile(file.handle, data, static_cast<DWORD>(size), &read, nullptr) || read != size)
        throw std::runtime_error("Original resource read failed");
}
bool overlaps(const MemoryResource& a, const std::wstring& archive, std::uint64_t offset,
              std::size_t size) noexcept {
    return !_wcsicmp(a.archive.c_str(), archive.c_str()) && offset < a.offset + a.size() &&
           a.offset < offset + size;
}
}
std::vector<MemoryResource> prepare_memory_resources(
    const fs::path& game, const patch::ArchiveSpec* archives, std::size_t archive_count,
    const patch::ResourceSpec* resources, std::size_t resource_count,
    const patch::MetadataSpec* metadata, std::size_t metadata_count, const DeltaReader& delta) {
    for (std::size_t i = 0; i < metadata_count; ++i)
        if (file_sha256(inside(game, metadata[i].path)) != metadata[i].sha256)
            throw std::runtime_error("Unsupported original game metadata");
    std::vector<MemoryResource> result;
    result.reserve(resource_count);
    for (std::size_t a = 0; a < archive_count; ++a) {
        const File file(inside(game, archives[a].path));
        if (file_size(file) != archives[a].size) throw std::runtime_error("Unsupported CAS size");
        const auto name = final_name(file.handle);
        for (std::size_t i = 0; i < resource_count; ++i) {
            const auto& spec = resources[i];
            if (std::strcmp(spec.archive, archives[a].path)) continue;
            if (!spec.stored_size || spec.stored_size > 16 * 1024 * 1024 ||
                spec.offset > archives[a].size || spec.stored_size > archives[a].size - spec.offset)
                throw std::runtime_error("Invalid resource bounds");
            for (const auto& previous : result)
                if (overlaps(previous, name, spec.offset, spec.stored_size))
                    throw std::runtime_error("Overlapping resource patches");
            Bytes original(spec.stored_size);
            read_at(file, spec.offset, original.data(), original.size());
            if (sha256(original) != spec.original_sha256)
                throw std::runtime_error("Original resource changed; restore clean game archives");
            const auto changes = delta(i);
            if (changes.size() != original.size()) throw std::runtime_error("Delta size mismatch");
            auto patched = original;
            for (std::size_t j = 0; j < changes.size(); ++j) patched[j] ^= changes[j];
            if (sha256(patched) != spec.patched_sha256 || sha1(patched) != spec.patched_sha1)
                throw std::runtime_error("Embedded resource identity failed");
            MemoryResource item;
            item.archive = name;
            item.offset = spec.offset;
            item.original = share_bytes(std::move(original));
            item.patched = share_bytes(std::move(patched));
            item.name = spec.resource;
            item.resource = i;
            result.push_back(std::move(item));
        }
    }
    if (result.size() != resource_count) throw std::runtime_error("Resource archive is missing");
    return result;
}
std::vector<DlcGroupResult> prepare_dlc_resources(
    const fs::path& game, std::vector<MemoryResource>& resources,
    const patch::DlcGroupSpec* groups, std::size_t group_count,
    const patch::DlcFileSpec* files, std::size_t file_count,
    const patch::DlcCopySpec* copies, std::size_t copy_count) {
    std::vector<DlcGroupResult> report;
    const auto base_count = resources.size();
    for (std::size_t g = 0; g < group_count; ++g) {
        DlcGroupResult group;
        group.name = groups[g].name;
        std::vector<MemoryResource> added;
        try {
            std::error_code missing;
            if (!fs::exists(inside(game, groups[g].package), missing))
                throw std::runtime_error("not installed");
            // Layout first (small .toc files), then every archive's size and identity.
            std::vector<std::unique_ptr<File>> opened(file_count);
            std::vector<std::wstring> names(file_count);
            for (std::size_t f = 0; f < file_count; ++f) {
                if (files[f].group != g) continue;
                const auto path = inside(game, files[f].path);
                if (!fs::exists(path, missing))
                    throw std::runtime_error(std::string("missing ") + files[f].path);
                if (!files[f].archive) {
                    if (file_sha256(path) != files[f].sha256)
                        throw std::runtime_error(std::string("layout changed: ") + files[f].path);
                    continue;
                }
                opened[f] = std::make_unique<File>(path);
                if (file_size(*opened[f]) != files[f].size)
                    throw std::runtime_error(std::string("size changed: ") + files[f].path);
                names[f] = final_name(opened[f]->handle);
            }
            for (std::size_t c = 0; c < copy_count; ++c) {
                const auto& copy = copies[c];
                if (copy.file >= file_count || files[copy.file].group != g) continue;
                const auto& file = files[copy.file];
                const auto base = std::find_if(resources.begin(), resources.begin() +
                    static_cast<std::ptrdiff_t>(base_count),
                    [&](const MemoryResource& r) { return r.resource == copy.resource; });
                if (!file.archive || !opened[copy.file] ||
                    base == resources.begin() + static_cast<std::ptrdiff_t>(base_count))
                    throw std::runtime_error("invalid expansion copy specification");
                const auto size = base->size();
                if (!size || copy.offset > file.size || size > file.size - copy.offset)
                    throw std::runtime_error("invalid expansion copy bounds");
                for (const auto& previous : added)
                    if (overlaps(previous, names[copy.file], copy.offset, size))
                        throw std::runtime_error("overlapping expansion copies");
                Bytes bytes(size);
                read_at(*opened[copy.file], copy.offset, bytes.data(), size);
                if (bytes != *base->original)
                    throw std::runtime_error(std::string("copy differs from original: ") +
                                             file.path + " @" + std::to_string(copy.offset));
                MemoryResource item;
                item.archive = names[copy.file];
                item.offset = copy.offset;
                item.original = base->original;
                item.patched = base->patched;
                item.name = base->name;
                item.resource = base->resource;
                item.label = file.path;
                added.push_back(std::move(item));
            }
            if (added.empty()) throw std::runtime_error("no copies");
            group.active = true;
            group.copies = added.size();
        } catch (const std::exception& error) {
            group.reason = error.what();
            added.clear();
        } catch (...) {
            group.reason = "unexpected failure";
            added.clear();
        }
        for (auto& item : added) resources.push_back(std::move(item));
        report.push_back(std::move(group));
    }
    return report;
}
int overlay_memory_read(const std::vector<MemoryResource>& resources, const wchar_t* archive,
                        std::uint64_t offset, BYTE* data, std::size_t size) noexcept {
    if (!archive || (!data && size) || size > UINT64_MAX - offset) return -1;
    const auto end = offset + size;
    int overlaps = 0;
    for (const auto& item : resources) {
        if (_wcsicmp(item.archive.c_str(), archive) || item.offset >= end ||
            offset >= item.offset + item.size()) continue;
        const auto begin = (std::max)(offset, item.offset);
        const auto count = static_cast<std::size_t>((std::min)(end, item.offset + item.size()) - begin);
        const auto in_buffer = static_cast<std::size_t>(begin - offset);
        const auto in_resource = static_cast<std::size_t>(begin - item.offset);
        if (!item.patched || item.original->size() != item.patched->size() ||
            (std::memcmp(data + in_buffer, item.original->data() + in_resource, count) &&
             std::memcmp(data + in_buffer, item.patched->data() + in_resource, count))) return -1;
        ++overlaps;
    }
    for (const auto& item : resources) {
        if (_wcsicmp(item.archive.c_str(), archive) || item.offset >= end ||
            offset >= item.offset + item.size()) continue;
        const auto begin = (std::max)(offset, item.offset);
        const auto count = static_cast<std::size_t>((std::min)(end, item.offset + item.size()) - begin);
        std::memcpy(data + static_cast<std::size_t>(begin - offset),
                    item.patched->data() + static_cast<std::size_t>(begin - item.offset), count);
    }
    return overlaps;
}
}
