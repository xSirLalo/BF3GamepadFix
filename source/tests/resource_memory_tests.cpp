#include "read_stub.hpp"
#include "small_stack.hpp"
#include "bf3/hash.hpp"
#include <array>
#include <iterator>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace bf3;
using namespace bf3::runtime;
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
struct ReadTask { ReadStub::Read invoke; HANDLE file; const BYTE* expected; DWORD size; };
DWORD WINAPI small_stack_read(void* context) {
    const auto& task = *static_cast<ReadTask*>(context);
    BYTE bytes[64]{};
    OVERLAPPED operation{};
    if (task.size > sizeof(bytes)) return 1;
    return task.invoke(task.file,bytes,task.size,nullptr,&operation) &&
        !std::memcmp(bytes,task.expected,task.size) ? 0 : 2;
}
void write_file(const std::filesystem::path& path, const Bytes& bytes) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}
// Optional expansion groups: one complete group is added with shared buffers; a missing
// package, a changed layout file, a changed copy or a changed size skip only their group.
void dlc_group_tests() {
    namespace fs = std::filesystem;
    const auto game = fs::temp_directory_path() / ("bf3-dlc-test-" + std::to_string(GetCurrentProcessId()));
    fs::remove_all(game);
    const Bytes original{'E','B','X',1,2,3,4,5}, delta{0,0,0,0,7,0,0,0};
    Bytes patched = original;
    for (std::size_t i = 0; i < patched.size(); ++i) patched[i] ^= delta[i];
    Bytes cas(32, 0xcc); std::copy(original.begin(), original.end(), cas.begin() + 4);
    write_file(game / "Data/base.cas", cas);
    Bytes sb(64, 0xdd);
    std::copy(original.begin(), original.end(), sb.begin() + 8);
    std::copy(original.begin(), original.end(), sb.begin() + 40);
    write_file(game / "Update/XpackA/package.mft", {'A'});
    write_file(game / "Update/XpackA/level.toc", {'t','o','c'});
    write_file(game / "Update/XpackA/level.sb", sb);
    write_file(game / "Update/XpackC/package.mft", {'C'});
    write_file(game / "Update/XpackC/level.toc", {'n','e','w'});
    write_file(game / "Update/XpackC/level.sb", sb);
    Bytes changed = sb; changed[41] ^= 1;
    write_file(game / "Update/XpackD/package.mft", {'D'});
    write_file(game / "Update/XpackD/level.sb", changed);
    write_file(game / "Update/XpackE/package.mft", {'E'});
    write_file(game / "Update/XpackE/level.sb", sb);
    const auto original_hash = sha256(original), patched_hash = sha256(patched),
               catalog = sha1(original), patched_sha1 = sha1(patched), cas_hash = sha256(cas),
               toc_hash = sha256(Bytes{'t','o','c'}), sb_hash = sha256(sb);
    const patch::ResourceSpec spec{"test-0", "test/resource", "Data/base.cas", 4, original.size(),
        "0.original", "0.patched", original_hash.c_str(), patched_hash.c_str(), catalog.c_str(),
        patched_sha1.c_str(), nullptr, 0, 0};
    const patch::ArchiveSpec archive{"Data/base.cas", cas.size(), cas_hash.c_str(), cas_hash.c_str()};
    auto resources = prepare_memory_resources(game, &archive, 1, &spec, 1, nullptr, 0,
                                              [&](std::size_t) { return delta; });
    check(resources.size() == 1 && *resources[0].patched == patched, "base preparation failed");
    const patch::DlcGroupSpec groups[] = {{"xpackA", "Update/XpackA/package.mft"},
        {"xpackB", "Update/XpackB/package.mft"}, {"xpackC", "Update/XpackC/package.mft"},
        {"xpackD", "Update/XpackD/package.mft"}, {"xpackE", "Update/XpackE/package.mft"}};
    const patch::DlcFileSpec files[] = {
        {0, "Update/XpackA/level.toc", 3, toc_hash.c_str(), false},
        {0, "Update/XpackA/level.sb", sb.size(), sb_hash.c_str(), true},
        {1, "Update/XpackB/level.sb", sb.size(), sb_hash.c_str(), true},
        {2, "Update/XpackC/level.toc", 3, toc_hash.c_str(), false},
        {2, "Update/XpackC/level.sb", sb.size(), sb_hash.c_str(), true},
        {3, "Update/XpackD/level.sb", sb.size(), sb_hash.c_str(), true},
        {4, "Update/XpackE/level.sb", sb.size() + 1, sb_hash.c_str(), true}};
    const patch::DlcCopySpec copies[] = {{1, 8, 0}, {1, 40, 0}, {2, 8, 0}, {4, 8, 0}, {5, 8, 0},
                                         {5, 40, 0}, {6, 8, 0}};
    const auto report = prepare_dlc_resources(game, resources, groups, 5, files, std::size(files),
                                              copies, std::size(copies));
    check(report.size() == 5 && report[0].active && report[0].copies == 2, "complete group rejected");
    check(!report[1].active && report[1].reason == "not installed", "missing package not reported");
    check(!report[2].active && report[2].reason.find("layout") != std::string::npos, "changed toc accepted");
    check(!report[3].active && report[3].reason.find("differs") != std::string::npos, "changed copy accepted");
    check(!report[4].active && report[4].reason.find("size") != std::string::npos, "changed size accepted");
    check(resources.size() == 3 && resources[1].patched == resources[0].patched &&
          resources[2].original == resources[0].original && resources[1].label != nullptr,
          "copies must share the base buffers");
    auto bytes = sb;
    check(overlay_memory_read(resources, resources[1].archive.c_str(), 0, bytes.data(), bytes.size()) == 2 &&
          std::equal(patched.begin(), patched.end(), bytes.begin() + 8) &&
          std::equal(patched.begin(), patched.end(), bytes.begin() + 40) && bytes[0] == 0xdd,
          "expansion copies not overlaid");
    fs::remove_all(game);
}
int main() {
    try {
        dlc_group_tests();
        std::vector<MemoryResource> resources(2);
        resources[0].archive = L"test.cas"; resources[0].offset = 2;
        resources[0].original = share_bytes({2,3,4,5}); resources[0].patched = share_bytes({12,13,14,15});
        resources[0].name = "first";
        resources[1].archive = L"test.cas"; resources[1].offset = 8;
        resources[1].original = share_bytes({8,9}); resources[1].patched = share_bytes({18,19});
        resources[1].name = "second";
        Bytes source{0,1,2,3,4,5,6,7,8,9,10};
        auto bytes = source;
        check(overlay_memory_read(resources, L"TEST.CAS", 0, bytes.data(), bytes.size()) == 2,
              "whole read failed");
        check(bytes == Bytes({0,1,12,13,14,15,6,7,18,19,10}), "unrelated bytes changed");
        check(overlay_memory_read(resources, L"test.cas", 0, bytes.data(), bytes.size()) == 2,
              "idempotent read failed");
        for (std::size_t begin=0; begin<source.size(); ++begin)
            for (std::size_t size=1; size<=source.size()-begin; ++size) {
                Bytes partial(source.begin()+begin, source.begin()+begin+size);
                check(overlay_memory_read(resources,L"test.cas",begin,partial.data(),size)>=0,
                      "fragment rejected");
                check(std::equal(partial.begin(),partial.end(),bytes.begin()+begin), "fragment differs");
            }
        auto wrong=source;
        wrong[9]^=1;
        auto before=wrong;
        check(overlay_memory_read(resources,L"test.cas",0,wrong.data(),wrong.size())==-1 &&
              wrong==before,"failed read partially modified");
        wrong=source;
        check(overlay_memory_read(resources,L"other.cas",0,wrong.data(),wrong.size())==0 &&
              wrong==source,"another archive modified");
        check(overlay_memory_read(resources,L"test.cas",UINT64_MAX-1,wrong.data(),4)==-1,
              "overflow accepted");
        const auto dir=std::filesystem::temp_directory_path()/
            ("bf3-memory-test-"+std::to_string(GetCurrentProcessId()));
        std::filesystem::create_directory(dir);
        const auto path=dir/L"archive.cas";
        {std::ofstream file(path,std::ios::binary); file.write(reinterpret_cast<const char*>(source.data()),source.size());}
        HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        check(file!=INVALID_HANDLE_VALUE,"file open failed");
        std::array<wchar_t,32768> name{};
        check(GetFinalPathNameByHandleW(file,name.data(),static_cast<DWORD>(name.size()),0)>0,"identity failed");
        for(auto& resource:resources) resource.archive=name.data();
        ReadStub stub;
        stub.image[cas_read_entry]^=1;
        check(!install_resource_read_hook_for_test(stub.image,resources),"wrong build guard accepted");
        stub.image[cas_read_entry]^=1;
        check(install_resource_read_hook_for_test(stub.image,resources),"hook install failed");
        OVERLAPPED operation{};
        wrong=source;
        SetLastError(123);
        check(stub.invoke(file,wrong.data(),static_cast<DWORD>(wrong.size()),nullptr,&operation),"native read failed");
        check(wrong==bytes,"native completed read was not patched");
        ReadTask task{stub.invoke,file,bytes.data(),static_cast<DWORD>(bytes.size())};
        run_on_small_stack(small_stack_read,&task);
        // MP fork: same import, different caller reading the same patched CAS range
        // (BF3 re-reads it from another call-site on a map change) is patched too.
        operation={}; wrong=source;
        const auto import=*reinterpret_cast<ReadStub::Read*>(stub.image+cas_read_import);
        check(import(file,wrong.data(),static_cast<DWORD>(wrong.size()),nullptr,&operation) && wrong==bytes,
              "other call-site read of the patched range was not patched");
        // Plan B: a plain synchronous stream read (no OVERLAPPED) starts at the file pointer.
        {
            LARGE_INTEGER to{}; to.QuadPart=0;
            check(SetFilePointerEx(file,to,nullptr,FILE_BEGIN)!=FALSE,"seek failed");
            wrong=source; DWORD got=0;
            check(stub.invoke(file,wrong.data(),static_cast<DWORD>(wrong.size()),&got,nullptr) &&
                  got==wrong.size() && wrong==bytes,"stream read was not patched");
            to.QuadPart=3;
            check(SetFilePointerEx(file,to,nullptr,FILE_BEGIN)!=FALSE,"seek failed");
            Bytes middle(6); got=0;
            check(stub.invoke(file,middle.data(),6,&got,nullptr) && got==6 &&
                  std::equal(middle.begin(),middle.end(),bytes.begin()+3),"partial stream read differs");
            LARGE_INTEGER zero{}, now{};
            check(SetFilePointerEx(file,zero,&now,FILE_CURRENT) && now.QuadPart==9,
                  "stream read moved the file pointer unexpectedly");
        }
        HANDLE async=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                 FILE_FLAG_OVERLAPPED,nullptr);
        check(async!=INVALID_HANDLE_VALUE,"async file open failed");
        operation={}; wrong=source;
        const auto result=stub.invoke(async,wrong.data(),static_cast<DWORD>(wrong.size()),nullptr,&operation);
        check(result || GetLastError()==ERROR_IO_PENDING,"async forwarding failed");
        DWORD completed=0;
        check(GetOverlappedResult(async,&operation,&completed,TRUE) && wrong==source,"async buffer modified");
        CloseHandle(async);
        remove_resource_overlays();
        operation={}; wrong=source;
        check(stub.invoke(file,wrong.data(),static_cast<DWORD>(wrong.size()),nullptr,&operation) && wrong==source,
              "rollback failed");
        CloseHandle(file);
        std::filesystem::remove(path); std::filesystem::remove(dir);
        std::cout<<"Optional expansion groups, fragments/identity, native ABI/IAT, completion, stream reads, "
                   "async exclusion, rollback and native reads on a 64 KiB stack passed.\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n'; return 1;}
}
