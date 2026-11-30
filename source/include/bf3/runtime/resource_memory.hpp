#pragma once
#include <windows.h>
#include "bf3/bytes.hpp"
#include "bf3/patch/release.hpp"
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace bf3::runtime {
using SharedBytes = std::shared_ptr<const Bytes>;
inline SharedBytes share_bytes(Bytes bytes) { return std::make_shared<const Bytes>(std::move(bytes)); }
struct MemoryResource {
    std::wstring archive;      // Final (normalized) path of the opened archive.
    std::uint64_t offset = 0;
    SharedBytes original;      // Shared between a base resource and its expansion copies.
    SharedBytes patched;
    const char* name = nullptr;
    LONG reported = 0;
    std::size_t resource = 0;      // Index of the ResourceSpec whose bytes/delta it uses.
    const char* label = nullptr;   // Expansion .sb path (game-relative); null for base CAS.
    std::size_t size() const noexcept { return original ? original->size() : 0; }
};
using DeltaReader = std::function<Bytes(std::size_t)>;
std::vector<MemoryResource> prepare_memory_resources(
    const std::filesystem::path& game, const patch::ArchiveSpec* archives,
    std::size_t archive_count, const patch::ResourceSpec* resources,
    std::size_t resource_count, const patch::MetadataSpec* metadata,
    std::size_t metadata_count, const DeltaReader& delta);
struct DlcGroupResult {
    const char* name = nullptr;
    bool active = false;
    std::size_t copies = 0;
    std::string reason; // Why the group was skipped ("not installed", mismatch, ...).
};
// Appends the copies of every complete, unmodified expansion group to `resources` (which must
// hold the prepared base resources). Never throws for a group problem: that group is skipped.
std::vector<DlcGroupResult> prepare_dlc_resources(
    const std::filesystem::path& game, std::vector<MemoryResource>& resources,
    const patch::DlcGroupSpec* groups, std::size_t group_count,
    const patch::DlcFileSpec* files, std::size_t file_count,
    const patch::DlcCopySpec* copies, std::size_t copy_count);
// Preflight all intersecting fragments before changing the caller's buffer.
// Returns -1 on mismatch, otherwise the number of resource overlaps.
int overlay_memory_read(const std::vector<MemoryResource>& resources,
                        const wchar_t* archive, std::uint64_t offset,
                        BYTE* data, std::size_t size) noexcept;
struct BuildProfile;
bool prepare_resource_overlays(HINSTANCE module) noexcept;
// Without a profile: active_build() (retail until the runtime selects another build).
bool install_resource_read_hook(BYTE* image) noexcept;
bool install_resource_read_hook(BYTE* image, const BuildProfile& build) noexcept;
void remove_resource_overlays() noexcept;
bool install_resource_read_hook_for_test(BYTE* image,
                                        std::vector<MemoryResource> resources) noexcept;
bool install_resource_read_hook_for_test(BYTE* image, std::vector<MemoryResource> resources,
                                        const BuildProfile& build) noexcept;
// Retail 1147186 reader (BuildProfile::cas_read_* of retail_build()).
inline constexpr DWORD cas_read_entry = 0xb16a0;
inline constexpr DWORD cas_read_call = 0xb1763;
inline constexpr DWORD cas_read_import = 0x1fbd668;
}
