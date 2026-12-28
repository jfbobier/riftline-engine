// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
#include <bcrypt.h>
#include <map>
#pragma comment(lib,"bcrypt.lib")

namespace rift {
// Per-device, startup-only DXBC cache. The runtime still owns native GPU code.
// Each variant has one slot, so driver/source changes replace old entries.
struct ShaderCache {
    using Digest=std::array<unsigned char,32>;
    struct Header {
        uint32_t magic=0x31434652,bytes=0;
        Digest request{},payload{};
    };
    static_assert(sizeof(Header)==72);
    static constexpr UINT options=D3DCOMPILE_OPTIMIZATION_LEVEL3|D3DCOMPILE_ENABLE_STRICTNESS;
    static constexpr UINT maxBytes=16*1024*1024;
    fs::path folder;
    string platform,backend;
    std::map<std::pair<fs::path,bool>,Digest> expanded;
    UINT hits=0,compiled=0,saved=0;
    double milliseconds=0;
    static bool hash(const void* src,size_t size,Digest& out){
        return size<=UINT32_MAX&&BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
            (PUCHAR)src,ULONG(size),out.data(),ULONG(out.size()))>=0;
    }
    static fs::path setting(const wchar_t* name){
        wchar_t path[32768];
        DWORD n=GetEnvironmentVariableW(name,path,_countof(path));
        return n&&n<_countof(path)?fs::path(path):fs::path{};
    }
    void start(IDXGIAdapter* adapter,UINT level,bool dx12){
        *this=ShaderCache{};
        DXGI_ADAPTER_DESC desc{};
        LARGE_INTEGER driver{};
        // DXGI reports the display package version via the IDXGIDevice IID.
        if(FAILED(adapter->GetDesc(&desc))||
           FAILED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice),&driver))||!driver.QuadPart){
            trace<<"Shader cache bypassed, unknown driver version\n";return;
        }
        auto dir=setting(L"RIFTLINE_SHADER_CACHE");
        if(dir.empty()){
            auto local=setting(L"LOCALAPPDATA");
            if(local.empty())return;
            dir=local/L"Riftline"/L"Shaders";
        }
        wchar_t path[32768];WIN32_FILE_ATTRIBUTE_DATA dll{};
        auto compiler=GetModuleHandleW(L"d3dcompiler_47.dll");
        if(!compiler||!GetModuleFileNameW(compiler,path,_countof(path))||
           !GetFileAttributesExW(path,GetFileExInfoStandard,&dll))return;
        std::ostringstream identity;
        identity<<desc.VendorId<<'/'<<desc.DeviceId<<'/'<<desc.SubSysId<<'/'<<desc.Revision<<'/'
                <<driver.QuadPart<<'/'<<level<<'/'<<dll.ftLastWriteTime.dwHighDateTime
                <<'/'<<dll.ftLastWriteTime.dwLowDateTime<<'/'<<dll.nFileSizeLow;
        configure(dir,identity.str(),dx12);
        trace<<"Shader cache driver "<<HIWORD(driver.HighPart)<<'.'<<LOWORD(driver.HighPart)<<'.'
             <<HIWORD(driver.LowPart)<<'.'<<LOWORD(driver.LowPart)<<" "<<backend<<std::endl;
    }
    void configure(const fs::path& dir,const string& identity,bool dx12){
#ifdef RIFT_NATIVE12
        backend=dx12?"12":"11";
#else
        backend=dx12?"11on12":"11";
#endif
        platform=identity+"/"+backend;
        expanded.clear();hits=compiled=saved=0;milliseconds=0;
        std::error_code ec;
        fs::create_directories(dir,ec);
        folder=ec?fs::path{}:dir;
    }
    // Preprocess once per translation unit and macro set, using the compiler's
    // own recursive include resolution. Failed preprocessing bypasses the cache.
    bool fingerprint(const fs::path& file,const D3D_SHADER_MACRO* macros,bool paired,Digest& result){
        auto key=std::make_pair(file,paired);
        if(auto it=expanded.find(key);it!=expanded.end()){result=it->second;return true;}
        std::ifstream f(file,std::ios::binary|std::ios::ate);
        if(!f||f.tellg()<=0||f.tellg()>maxBytes)return false;
        string text(size_t(f.tellg()),'\0');
        f.seekg(0);if(!f.read(text.data(),text.size()))return false;
        ComPtr<ID3DBlob> output;
        auto name=file.u8string();
        auto hr=D3DPreprocess(text.data(),text.size(),reinterpret_cast<const char*>(name.c_str()),
                              macros,D3D_COMPILE_STANDARD_FILE_INCLUDE,&output,nullptr);
        if(FAILED(hr)||!hash(output->GetBufferPointer(),output->GetBufferSize(),result))return false;
        expanded.emplace(key,result);return true;
    }
    static ComPtr<ID3DBlob> load(const fs::path& path,const Digest& request){
        std::ifstream f(path,std::ios::binary);
        Header h{};
        if(!f.read((char*)&h,sizeof h)||h.magic!=Header{}.magic||h.request!=request||
           h.bytes<32||h.bytes>maxBytes)return {};
        ComPtr<ID3DBlob> code;Digest actual;
        if(FAILED(D3DCreateBlob(h.bytes,&code)))return {};
        auto p=(char*)code->GetBufferPointer();
        if(!f.read(p,h.bytes)||f.peek()!=EOF||memcmp(p,"DXBC",4)||
           !hash(p,h.bytes,actual)||actual!=h.payload)return {};
        return code;
    }
    static bool store(const fs::path& path,const Digest& request,ID3DBlob* code){
        Header h;h.request=request;
        if(code->GetBufferSize()>maxBytes)return false;
        h.bytes=UINT(code->GetBufferSize());
        if(!hash(code->GetBufferPointer(),h.bytes,h.payload))return false;
        auto tmp=path;tmp+="."+std::to_string(GetCurrentProcessId())+"."+std::to_string(GetCurrentThreadId())+".tmp";
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        if(!out)return false;
        out.write((const char*)&h,sizeof h);out.write((const char*)code->GetBufferPointer(),h.bytes);out.close();
        if(out&&MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))return true;
        DeleteFileW(tmp.c_str());return false;
    }
    ComPtr<ID3DBlob> compile(const fs::path& file,const char* entry,const char* stage,bool paired=false){
        auto before=std::chrono::steady_clock::now();
        D3D_SHADER_MACRO flags[]={{"RIFT_PAIR",paired?"1":"0"},{nullptr,nullptr}};
        ComPtr<ID3DBlob> code,errors;
        Digest source{},request{};
        fs::path path;
        if(!folder.empty()&&fingerprint(file,flags,paired,source)){
            string slot=string(entry)+"-"+stage+"-"+backend+(paired?"-pair":"-single");
            string input=platform+"/"+slot+"/"+std::to_string(options)+"/";
            input.append((const char*)source.data(),source.size());
            if(hash(input.data(),input.size(),request)){
                path=folder/file.filename();path+="."+slot+".dxbc";
                code=load(path,request);
            }
        }
        if(code)++hits;
        else{
            auto hr=D3DCompileFromFile(file.c_str(),flags,D3D_COMPILE_STANDARD_FILE_INCLUDE,
                                        entry,stage,options,0,&code,&errors);
            if(errors)trace<<static_cast<char*>(errors->GetBufferPointer())<<std::endl;
            check(hr,entry);++compiled;
            if(!path.empty()&&store(path,request,code.Get()))++saved;
        }
        milliseconds+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-before).count();
        return code;
    }
    void report()const{
        trace<<"Shader cache "<<hits<<" hits, "<<compiled<<" compiled, "<<saved<<" saved in "
             <<milliseconds<<" ms"<<std::endl;
    }
};
}
