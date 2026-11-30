#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>

namespace bf3::patch {
inline constexpr char release_version[] = "0.22.2-PC-menu-Xbox-prompts";

struct ScalarEdit {
    std::size_t offset;
    std::int32_t before;
    std::int32_t after;
    const char* field;
    const char* owner_guid;
};

// Offsets and identities are pinned to build 1147186, not guessed at run time.
struct ResourceSpec {
    const char* kind;
    const char* resource;
    const char* archive;
    std::uint64_t offset;
    std::size_t stored_size;
    const char* original_file;
    const char* patched_file;
    const char* original_sha256;
    const char* patched_sha256;
    const char* catalog_sha1;
    const char* patched_sha1;
    const ScalarEdit* edits;
    std::size_t edit_count;
    std::size_t decoded_size; // Nonzero for a compressed PC ActionScriptLibrary.
};

struct ArchiveSpec {
    const char* path;
    std::uint64_t size;
    const char* original_sha256;
    const char* patched_sha256;
};

struct MetadataSpec {
    const char* path;
    const char* sha256;
};

// Optional expansion-pack groups (xpack1..xpack5). Expansion level superbundles (.sb) carry
// their own uncompressed copies of some base EBX resources; each copy reuses the ResourceSpec
// (embedded XOR delta, SHA1 rule) of the identical base original. A group whose package is
// absent or whose files differ is skipped as a whole; the base resources stay active.
struct DlcGroupSpec {
    const char* name;
    const char* package; // Update/XpackN/package.mft: absent means "not installed".
};

struct DlcFileSpec {
    std::size_t group;
    const char* path;
    std::uint64_t size;
    const char* sha256; // Full-file SHA256: checked at run time for .toc, offline for .sb.
    bool archive;       // true: .sb holding copies (size checked); false: layout .toc.
};

struct DlcCopySpec {
    std::size_t file;     // Index into release_dlc_files(); must be an archive entry.
    std::uint64_t offset; // Absolute offset of the raw EBX payload in that file.
    std::size_t resource; // Index into release_resources(); same stored size and bytes.
};

const ResourceSpec* release_resources() noexcept;
std::size_t release_resource_count() noexcept;
const ArchiveSpec* release_archives() noexcept;
std::size_t release_archive_count() noexcept;
const MetadataSpec* release_metadata() noexcept;
std::size_t release_metadata_count() noexcept;
const DlcGroupSpec* release_dlc_groups() noexcept;
std::size_t release_dlc_group_count() noexcept;
const DlcFileSpec* release_dlc_files() noexcept;
std::size_t release_dlc_file_count() noexcept;
const DlcCopySpec* release_dlc_copies() noexcept;
std::size_t release_dlc_copy_count() noexcept;
} // namespace bf3::patch
