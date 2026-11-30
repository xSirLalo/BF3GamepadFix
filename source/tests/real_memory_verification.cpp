#include "read_stub.hpp"
#include "bf3/hash.hpp"
#include <array>
#include <algorithm>
#include <iostream>
#include <set>
namespace fs=std::filesystem;
using namespace bf3;
using namespace bf3::runtime;
// Usage: bf3-real-memory-verification GAME ASI [--allow-missing-dlc] [--bf3lan]
// --bf3lan drives the reads through the bf3_lan.exe (coop build) CAS reader ABI instead of retail.
// Verifies every embedded base resource and every expansion copy through the native read-hook
// ABI (positioned OVERLAPPED reads, partial reads, and plain stream reads), then hashes every
// original archive: the CAS files and each expansion .sb that holds copies.
int wmain(int argc,wchar_t** argv) {
    if(argc<3 || argc>5) return 2;
    bool allow_missing=false, lan=false;
    for(int i=3;i<argc;++i) {
        const std::wstring option(argv[i]);
        if(option==L"--allow-missing-dlc") allow_missing=true;
        else if(option==L"--bf3lan") lan=true;
        else return 2;
    }
    const auto& build=lan?coop_lan_build():retail_build();
    try {
        const auto module=LoadLibraryExW(argv[2],nullptr,LOAD_LIBRARY_AS_DATAFILE);
        if(!module) throw std::runtime_error("Cannot load embedded patches");
        const auto delta=[module](std::size_t index) {
            const auto resource=FindResourceW(module,MAKEINTRESOURCEW(1000+index),MAKEINTRESOURCEW(10));
            const auto size=resource?SizeofResource(module,resource):0;
            const auto loaded=resource?LoadResource(module,resource):nullptr;
            const auto* bytes=loaded?static_cast<const std::uint8_t*>(LockResource(loaded)):nullptr;
            if(!size||!bytes) throw std::runtime_error("Patch absent");
            return Bytes(bytes,bytes+size);
        };
        auto resources=prepare_memory_resources(argv[1],patch::release_archives(),patch::release_archive_count(),
            patch::release_resources(),patch::release_resource_count(),patch::release_metadata(),
            patch::release_metadata_count(),delta);
        const auto base_count=resources.size();
        const auto groups=prepare_dlc_resources(argv[1],resources,patch::release_dlc_groups(),
            patch::release_dlc_group_count(),patch::release_dlc_files(),patch::release_dlc_file_count(),
            patch::release_dlc_copies(),patch::release_dlc_copy_count());
        std::set<std::size_t> active;
        for(std::size_t g=0;g<groups.size();++g) {
            std::cout<<"  "<<groups[g].name<<": "<<(groups[g].active?"active, ":"SKIPPED: ")
                     <<(groups[g].active?std::to_string(groups[g].copies)+" copies":groups[g].reason)<<'\n';
            if(groups[g].active) active.insert(g);
            else if(!allow_missing) throw std::runtime_error("Expansion group not verified");
        }
        ReadStub stub(build);
        if(!install_resource_read_hook_for_test(stub.image,resources,build)) throw std::runtime_error("IAT hook failed");
        std::size_t count=0, stream=0;
        for(const auto& resource:resources) {
            HANDLE file=CreateFileW(resource.archive.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
            if(file==INVALID_HANDLE_VALUE) throw std::runtime_error("Archive open failed");
            const auto& patched=*resource.patched;
            Bytes actual(resource.size());
            OVERLAPPED operation{}; operation.Offset=static_cast<DWORD>(resource.offset);
            operation.OffsetHigh=static_cast<DWORD>(resource.offset>>32);
            if(!stub.invoke(file,actual.data(),static_cast<DWORD>(actual.size()),nullptr,&operation) ||
                actual!=patched) throw std::runtime_error("Full native resource read differs");
            // A read that straddles the copy on both sides (as a whole-bundle read would).
            if(resource.offset>=16) {
                Bytes wide(actual.size()+32);
                operation={}; operation.Offset=static_cast<DWORD>(resource.offset-16);
                operation.OffsetHigh=static_cast<DWORD>((resource.offset-16)>>32);
                if(!stub.invoke(file,wide.data(),static_cast<DWORD>(wide.size()),nullptr,&operation) ||
                    !std::equal(patched.begin(),patched.end(),wide.begin()+16))
                    throw std::runtime_error("Straddling native read differs");
            }
            for(const auto size:{1u,7u,4096u}) {
                std::vector<std::size_t> positions{0,1,actual.size()/2,actual.size()-1};
                if(size==4096) {
                    positions.clear();
                    for(std::size_t pos=0;pos<actual.size();pos+=size) positions.push_back(pos);
                }
                for(const auto pos:positions) {
                    const auto n=(std::min)(static_cast<std::size_t>(size),actual.size()-pos);
                    Bytes partial(n);
                    operation={}; operation.Offset=static_cast<DWORD>(resource.offset+pos);
                    operation.OffsetHigh=static_cast<DWORD>((resource.offset+pos)>>32);
                    if(!stub.invoke(file,partial.data(),static_cast<DWORD>(n),nullptr,&operation) ||
                        !std::equal(partial.begin(),partial.end(),patched.begin()+pos))
                        throw std::runtime_error("Partial native read differs");
                }
            }
            // Plan B: plain stream read from the current file pointer (no OVERLAPPED).
            LARGE_INTEGER to{}; to.QuadPart=static_cast<LONGLONG>(resource.offset);
            DWORD got=0; Bytes streamed(actual.size());
            if(!SetFilePointerEx(file,to,nullptr,FILE_BEGIN) ||
                !stub.invoke(file,streamed.data(),static_cast<DWORD>(streamed.size()),&got,nullptr) ||
                got!=streamed.size() || streamed!=patched) throw std::runtime_error("Stream read differs");
            ++stream;
            CloseHandle(file);
            ++count;
        }
        remove_resource_overlays();
        std::uint64_t bytes=0; for(const auto& r:resources) bytes+=r.size();
        for(std::size_t i=0;i<patch::release_archive_count();++i) {
            const auto& archive=patch::release_archives()[i];
            if(file_sha256(fs::path(argv[1])/archive.path)!=archive.original_sha256)
                throw std::runtime_error("Original archive changed");
        }
        std::size_t sb_files=0, toc_files=0;
        for(std::size_t i=0;i<patch::release_dlc_file_count();++i) {
            const auto& file=patch::release_dlc_files()[i];
            if(!active.count(file.group)) continue;
            const auto path=fs::path(argv[1])/file.path;
            if(fs::file_size(path)!=file.size || file_sha256(path)!=file.sha256)
                throw std::runtime_error(std::string("Expansion file changed: ")+file.path);
            ++(file.archive?sb_files:toc_files);
        }
        FreeLibrary(module);
        std::cout<<count<<" real resources verified via the "<<build.name<<" native read hook ("<<base_count<<" base + "
                 <<(count-base_count)<<" expansion copies; "<<stream<<" stream reads); payload "<<bytes
                 <<" bytes; "<<patch::release_archive_count()<<" original CAS, "<<sb_files
                 <<" expansion .sb and "<<toc_files<<" .toc SHA256 intact; no cache files.\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n'; return 1;}
}
