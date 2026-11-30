// Build table: selection by PE timestamp + SizeOfImage, per-build guards, the bf3_lan.exe
// resource hook ABI, and (optional arguments) every guard against the real executables:
//   bf3-build-table-tests [--lan <bf3_lan.exe>] [--retail <lanbf3.exe memory dump>]
// The executables are only read and mapped as data; nothing is executed or written to disk.
#include "read_stub.hpp"
#include "bf3/runtime/aim_assist.hpp"
#include "bf3/runtime/engine.hpp"
#include "bf3/runtime/prompt_hook.hpp"
#include "bf3/runtime/sound_focus.hpp"
#include "bf3/runtime/ui_scaling.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <iostream>
#include <string>
#include <vector>

namespace rt = bf3::runtime;
namespace {
void expect(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}
struct VirtualImage {
    BYTE* data = nullptr;
    DWORD size = 0;
    explicit VirtualImage(DWORD bytes) : size(bytes) {
        data = static_cast<BYTE*>(VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        expect(data != nullptr, "VirtualAlloc failed");
    }
    VirtualImage(const VirtualImage&) = delete;
    VirtualImage& operator=(const VirtualImage&) = delete;
    ~VirtualImage() { if (data) VirtualFree(data, 0, MEM_RELEASE); }
};
void put(BYTE* image, const rt::ByteGuard& guard) {
    std::memcpy(image + guard.rva, guard.bytes, guard.size);
}
DWORD rel_target(const BYTE* image, DWORD rva) {  // E8/E9 rel32 at rva
    return rva + 5 + *reinterpret_cast<const LONG*>(image + rva + 1);
}
void check_table(const rt::BuildProfile& b) {
    const std::string n = b.name;
    expect(rt::find_build(b.timestamp, b.image_size) == &b, n + ": not selected by its identity");
    if (b.image_size_alt)
        expect(rt::find_build(b.timestamp, b.image_size_alt) == &b, n + ": alternate size rejected");
    expect(!rt::find_build(b.timestamp, b.image_size + 0x1000), n + ": unknown size accepted");
    expect(!rt::find_build(b.timestamp + 1, b.image_size), n + ": unknown timestamp accepted");
    expect(b.guard_size <= b.image_size && b.guard_size, n + ": guard bound");
    std::vector<rt::ByteGuard> guards{b.sha_final, b.binding_text, b.string_ctor,
        b.memory_file_ctor[0], b.memory_file_ctor[1], b.memory_file_ctor[2], b.cas_read_entry,
        b.tooltip_text_code, b.aim_gate, b.aim_guards[0], b.aim_guards[1], b.aim_guards[2],
        b.focus_gate, b.focus_has_focus};
    for (const auto& g : guards)
        expect(g.bytes && g.size && g.rva && g.rva + g.size <= b.guard_size, n + ": guard bounds");
    expect(b.tooltip_text_code.rva + b.tooltip_text_code.size == b.tooltip_text_return,
           n + ": tooltip guard must end at the return address");
    expect(b.aim_jcc > b.aim_gate.rva && b.aim_jcc < b.aim_gate.rva + b.aim_gate.size &&
               b.aim_gate.bytes[b.aim_jcc - b.aim_gate.rva] == 0x74, n + ": aim jcc");
    expect(b.focus_jcc > b.focus_gate.rva && b.focus_jcc < b.focus_gate.rva + b.focus_gate.size &&
               b.focus_gate.bytes[b.focus_jcc - b.focus_gate.rva] == 0x74, n + ": focus jcc");
    LONG focus_rel = 0;  // call hasFocus at gate+6 (E8 rel32)
    std::memcpy(&focus_rel, b.focus_gate.bytes + 7, sizeof(focus_rel));
    expect(b.focus_gate.bytes[6] == 0xe8 &&
               b.focus_gate.rva + 11 + static_cast<DWORD>(focus_rel) == b.focus_has_focus.rva,
           n + ": focus gate does not call hasFocus");
    expect(b.ui_patches && b.ui_patch_count == 14, n + ": 14 UI patches");
    for (unsigned i = 0; i < b.ui_patch_count; ++i) {
        const auto& p = b.ui_patches[i];
        expect(p.rva + p.size <= b.guard_size && std::memcmp(p.expected, p.replacement, p.size),
               n + ": UI patch " + p.name);
        for (unsigned j = i + 1; j < b.ui_patch_count; ++j) {
            const auto& q = b.ui_patches[j];
            expect(p.rva + p.size <= q.rva || q.rva + q.size <= p.rva, n + ": UI patches overlap");
        }
    }
}
// Synthetic image holding exactly this build's guarded bytes.
void synthetic(const rt::BuildProfile& b, const rt::BuildProfile& other) {
    const std::string n = b.name;
    VirtualImage image(b.image_size);
    BYTE* p = image.data;
    expect(!rt::has_expected_hook_targets(p, b) && !rt::has_expected_prompt_target(p, b),
           n + ": empty image accepted");
    for (const auto& g : {b.sha_final, b.binding_text, b.string_ctor, b.memory_file_ctor[0],
                          b.memory_file_ctor[1], b.memory_file_ctor[2], b.tooltip_text_code,
                          b.aim_gate, b.aim_guards[0], b.aim_guards[1], b.aim_guards[2],
                          b.focus_gate, b.focus_has_focus})
        put(p, g);
    p[b.platform_instruction] = 0x68;
    const DWORD win32 = 0x400000 + b.win32_string;
    std::memcpy(p + b.platform_instruction + 1, &win32, 4);
    std::memcpy(p + b.win32_string, "win32", 6);
    std::memcpy(p + b.xenon_string, "xenon", 6);
    expect(rt::is_win32_ui(p, b) && rt::has_expected_hook_targets(p, b), n + ": hook guards");
    expect(rt::has_expected_prompt_target(p, b), n + ": PS3 memory-file guard");
    expect(rt::has_expected_tooltip_caller(p, b), n + ": tooltip guard");
    expect(!rt::has_expected_hook_targets(p, other), n + ": accepted by the other build");
    p[b.binding_text.rva + 3] ^= 1;
    expect(!rt::has_expected_hook_targets(p, b), n + ": changed formatter accepted");
    p[b.binding_text.rva + 3] ^= 1;
    p[b.memory_file_ctor[2].rva + 4] ^= 1;
    expect(!rt::has_expected_prompt_target(p, b), n + ": changed calling convention accepted");
    p[b.memory_file_ctor[2].rva + 4] ^= 1;
    expect(rt::configure_mp_aim_assist(p, b.guard_size, false, b) == rt::AimAssistState::Disabled &&
               p[b.aim_jcc] == 0x74, n + ": AimAssistMP=0 wrote");
    expect(rt::configure_mp_aim_assist(p, b.guard_size, true, b) == rt::AimAssistState::Applied &&
               p[b.aim_jcc] == 0xeb, n + ": aim gate");
    expect(rt::configure_mp_aim_assist(p, b.guard_size, true, b) == rt::AimAssistState::AlreadyApplied,
           n + ": aim gate applied twice");
    expect(rt::configure_sound_unfocused(p, b.guard_size, false, b) == rt::SoundFocusState::Disabled &&
               p[b.focus_jcc] == 0x74, n + ": SoundUnfocused=0 wrote");
    p[b.focus_has_focus.rva + 2] ^= 1;
    expect(rt::configure_sound_unfocused(p, b.guard_size, true, b) == rt::SoundFocusState::Rejected &&
               p[b.focus_jcc] == 0x74, n + ": changed hasFocus accepted");
    p[b.focus_has_focus.rva + 2] ^= 1;
    expect(rt::configure_sound_unfocused(p, b.guard_size, true, other) == rt::SoundFocusState::Rejected,
           n + ": other build's focus gate accepted");
    expect(rt::configure_sound_unfocused(p, b.guard_size, true, b) == rt::SoundFocusState::Applied &&
               p[b.focus_jcc] == 0xeb, n + ": focus gate");
    expect(rt::configure_sound_unfocused(p, b.guard_size, true, b) == rt::SoundFocusState::AlreadyApplied,
           n + ": focus gate applied twice");
    for (unsigned i = 0; i < b.ui_patch_count; ++i)
        std::memcpy(p + b.ui_patches[i].rva, b.ui_patches[i].expected, b.ui_patches[i].size);
    expect(rt::configure_ui_scaling(p, b.guard_size, true, other.ui_patches, other.ui_patch_count) ==
               rt::UiScalingState::Rejected, n + ": other build's UI table accepted");
    expect(rt::configure_ui_scaling(p, b.guard_size, true, b.ui_patches, b.ui_patch_count) ==
               rt::UiScalingState::Applied, n + ": UI scaling");
    for (unsigned i = 0; i < b.ui_patch_count; ++i)
        expect(!std::memcmp(p + b.ui_patches[i].rva, b.ui_patches[i].replacement, b.ui_patches[i].size),
               n + ": UI payload");
    expect(rt::configure_ui_scaling(p, b.guard_size, true, b.ui_patches, b.ui_patch_count) ==
               rt::UiScalingState::AlreadyApplied, n + ": UI applied twice");
}
// The bf3_lan.exe CAS reader ABI through the IAT hook (positioned and stream reads).
void lan_read_hook() {
    const auto& lan = rt::coop_lan_build();
    const auto dir = std::filesystem::temp_directory_path() /
                     ("bf3-lan-read-" + std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directory(dir);
    const auto path = dir / L"archive.cas";
    bf3::Bytes source{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(source.data()), static_cast<std::streamsize>(source.size()));
    }
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    expect(file != INVALID_HANDLE_VALUE, "file open failed");
    std::vector<wchar_t> name(32768);
    expect(GetFinalPathNameByHandleW(file, name.data(), static_cast<DWORD>(name.size()), 0) > 0, "identity");
    std::vector<rt::MemoryResource> resources(1);
    resources[0].archive = name.data();
    resources[0].offset = 3;
    resources[0].original = rt::share_bytes({3, 4, 5});
    resources[0].patched = rt::share_bytes({13, 14, 15});
    resources[0].name = "lan";
    {
        ReadStub stub(lan);
        expect(!rt::install_resource_read_hook_for_test(stub.image, resources, rt::retail_build()),
               "retail CAS guard accepted the bf3_lan.exe reader");
        expect(rt::install_resource_read_hook_for_test(stub.image, resources, lan), "lan hook install");
        OVERLAPPED operation{};
        auto bytes = source;
        expect(stub.invoke(file, bytes.data(), static_cast<DWORD>(bytes.size()), nullptr, &operation) &&
                   bytes == bf3::Bytes({0, 1, 2, 13, 14, 15, 6, 7, 8, 9, 10}), "lan positioned read");
        LARGE_INTEGER to{};
        to.QuadPart = 2;
        DWORD got = 0;
        bf3::Bytes part(4);
        expect(SetFilePointerEx(file, to, nullptr, FILE_BEGIN) &&
                   stub.invoke(file, part.data(), 4, &got, nullptr) && got == 4 &&
                   part == bf3::Bytes({2, 13, 14, 15}), "lan stream read");
        rt::remove_resource_overlays();
        bytes = source;
        operation = {};
        expect(stub.invoke(file, bytes.data(), static_cast<DWORD>(bytes.size()), nullptr, &operation) &&
                   bytes == source, "lan rollback");
    }
    CloseHandle(file);
    std::filesystem::remove(path);
    std::filesystem::remove(dir);
}
// ---- Real executables (read-only) --------------------------------------------------------
struct Mapped {
    VirtualImage image;
    explicit Mapped(DWORD size) : image(size) {}
};
std::unique_ptr<Mapped> map_pe(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    expect(bool(in), "cannot open " + path.string());
    std::vector<char> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    expect(raw.size() > 0x1000, "file too small");
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(raw.data());
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(raw.data() + dos->e_lfanew);
    expect(nt->Signature == IMAGE_NT_SIGNATURE && nt->OptionalHeader.ImageBase == 0x400000,
           "not an x86 image at 0x400000");
    auto mapped = std::make_unique<Mapped>(nt->OptionalHeader.SizeOfImage);
    std::memcpy(mapped->image.data, raw.data(), nt->OptionalHeader.SizeOfHeaders);
    const auto* section = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        DWORD n = section->SizeOfRawData;
        if (section->Misc.VirtualSize && section->Misc.VirtualSize < n) n = section->Misc.VirtualSize;
        expect(section->PointerToRawData + static_cast<std::size_t>(n) <= raw.size() &&
                   section->VirtualAddress + n <= mapped->image.size, "section bounds");
        std::memcpy(mapped->image.data + section->VirtualAddress, raw.data() + section->PointerToRawData, n);
    }
    return mapped;
}
DWORD import_slot(const BYTE* image, const char* dll, const char* function) {
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(
        image + reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
    const auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    for (auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(image + dir); d->Name; ++d) {
        if (_stricmp(reinterpret_cast<const char*>(image + d->Name), dll)) continue;
        const DWORD names = d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk;
        for (DWORD i = 0;; ++i) {
            const DWORD entry = *reinterpret_cast<const DWORD*>(image + names + 4 * i);
            if (!entry) break;
            if (!(entry & 0x80000000) &&
                !std::strcmp(reinterpret_cast<const char*>(image + entry + 2), function))
                return d->FirstThunk + 4 * i;
        }
    }
    return 0;
}
void real_file(const std::filesystem::path& path, const rt::BuildProfile& b) {
    const std::string n = b.name;
    auto mapped = map_pe(path);
    BYTE* p = mapped->image.data;
    const DWORD size = mapped->image.size;
    expect(rt::detect_build_headers(p) == &b, n + ": build not selected from the file headers");
    expect(rt::is_win32_ui(p, b), n + ": platform instruction / win32 string");
    expect(rt::has_expected_hook_targets(p, b), n + ": SHA1 / formatter / String ctor / xenon guards");
    expect(rt::has_expected_prompt_target(p, b), n + ": GFx memory-file constructor guard");
    expect(rt::has_expected_tooltip_caller(p, b), n + ": tooltip call-site guard");
    // Cross references the guards alone do not prove.
    expect(rel_target(p, b.tooltip_text_return - 5) == b.binding_text.rva,
           n + ": tooltip call does not reach the formatter");
    expect(p[b.string_ctor.rva] == 0xe9, n + ": String ctor thunk");
    const DWORD first = 0x400000 + b.pad_type_first, last = 0x400000 + b.pad_type_last;
    expect(!std::memcmp(p + b.binding_text.rva + 0x4d, "\x0f\xb7\x0d", 3) &&
               !std::memcmp(p + b.binding_text.rva + 0x50, &first, 4) &&
               !std::memcmp(p + b.binding_text.rva + 0x58, "\x0f\xb7\x15", 3) &&
               !std::memcmp(p + b.binding_text.rva + 0x5b, &last, 4),
           n + ": pad type interval is not the formatter's");
    expect(import_slot(p, "KERNEL32.dll", "ReadFile") == b.cas_read_import, n + ": ReadFile import slot");
    BYTE call[6] = {0xff, 0x15};
    const DWORD slot = 0x400000 + b.cas_read_import;
    std::memcpy(call + 2, &slot, 4);
    expect(rt::matches(p, size, b.cas_read_entry) && !std::memcmp(p + b.cas_read_call, call, 6),
           n + ": CAS reader entry / ReadFile call-site");
    expect(rel_target(p, b.aim_guards[0].rva) == b.aim_gate.rva, n + ": aim gate caller");
    expect(rel_target(p, b.aim_gate.rva + 12) == b.aim_guards[1].rva, n + ": IsMultiplayer call");
    expect(rt::configure_mp_aim_assist(p, size, true, b) == rt::AimAssistState::Applied &&
               p[b.aim_jcc] == 0xeb, n + ": aim gate on the real image");
    expect(rel_target(p, b.focus_gate.rva + 6) == b.focus_has_focus.rva, n + ": hasFocus call");
    expect(rt::configure_sound_unfocused(p, size, true, b) == rt::SoundFocusState::Applied &&
               p[b.focus_jcc] == 0xeb, n + ": audio focus gate on the real image");
    expect(rt::configure_ui_scaling(p, size, true, b.ui_patches, b.ui_patch_count) ==
               rt::UiScalingState::Applied, n + ": 14 UI scaling guards on the real image");
    // Code caves: each branch reaches its cave and the nametag cave jumps back after its site.
    if (&b == &rt::coop_lan_build()) {
        const auto& u = b.ui_patches;
        expect(rel_target(p, u[12].rva) == u[0].rva && rel_target(p, u[13].rva) == u[1].rva &&
                   rel_target(p, u[0].rva + 30) == u[12].rva + 6, n + ": UI cave branches");
    }
    std::cout << "  " << n << ": all guards match " << path.string() << '\n';
}
} // namespace

int main(int argc, char** argv) {
    try {
        unsigned count = 0;
        const auto* const* builds = rt::known_builds(count);
        expect(count == 2 && builds[0] == &rt::retail_build() && builds[1] == &rt::coop_lan_build(),
               "build list");
        expect(rt::retail_build().ui_patches == rt::ui_scaling_patches &&
                   rt::coop_lan_build().ui_patches == rt::ui_scaling_patches_bf3lan, "UI tables");
        expect(&rt::active_build() == &rt::retail_build(), "retail must be the default build");
        expect(!rt::detect_build(nullptr) && !rt::detect_build_headers(nullptr), "null image");
        check_table(rt::retail_build());
        check_table(rt::coop_lan_build());
        synthetic(rt::retail_build(), rt::coop_lan_build());
        synthetic(rt::coop_lan_build(), rt::retail_build());
        lan_read_hook();
        for (int i = 1; i + 1 < argc; i += 2) {
            const std::string option = argv[i];
            if (option == "--lan") real_file(argv[i + 1], rt::coop_lan_build());
            else if (option == "--retail") real_file(argv[i + 1], rt::retail_build());
            else throw std::runtime_error("unknown option " + option);
        }
        std::cout << "Build table (retail 1147186 + bf3_lan.exe), synthetic guards, lan CAS read hook"
                  << (argc > 1 ? " and real executable guards" : "") << " passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
