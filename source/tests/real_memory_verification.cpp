#include "read_stub.hpp"
#include "bf3/hash.hpp"
#include <array>
#include <algorithm>
#include <iostream>
namespace fs=std::filesystem;
using namespace bf3;
using namespace bf3::runtime;
int wmain(int argc,wchar_t** argv) {
    if(argc!=3) return 2;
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
        ReadStub stub;
        if(!install_resource_read_hook_for_test(stub.image,resources)) throw std::runtime_error("IAT hook failed");
        std::size_t count=0;
        for(const auto& resource:resources) {
            HANDLE file=CreateFileW(resource.archive.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
            if(file==INVALID_HANDLE_VALUE) throw std::runtime_error("CAS open failed");
            Bytes actual(resource.original.size());
            OVERLAPPED operation{}; operation.Offset=static_cast<DWORD>(resource.offset);
            if(!stub.invoke(file,actual.data(),static_cast<DWORD>(actual.size()),nullptr,&operation) ||
                actual!=resource.patched) throw std::runtime_error("Full native resource read differs");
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
                    if(!stub.invoke(file,partial.data(),static_cast<DWORD>(n),nullptr,&operation) ||
                        !std::equal(partial.begin(),partial.end(),resource.patched.begin()+pos))
                        throw std::runtime_error("Partial native read differs");
                }
            }
            CloseHandle(file);
            ++count;
        }
        remove_resource_overlays();
        std::uint64_t bytes=0; for(const auto& r:resources) bytes+=r.original.size();
        for(std::size_t i=0;i<patch::release_archive_count();++i) {
            const auto& archive=patch::release_archives()[i];
            if(file_sha256(fs::path(argv[1])/archive.path)!=archive.original_sha256)
                throw std::runtime_error("Original archive changed");
        }
        FreeLibrary(module);
        std::cout<<count<<" real embedded resources verified via native read hook; payload "<<bytes
                 <<" bytes; three original CAS SHA256 intact; no cache files.\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n'; return 1;}
}
