// SPDX-License-Identifier: MIT
#pragma once
#include "shader_cache.hpp"
#include "gpu.hpp"
#ifdef RIFT_NATIVE12
#include "dlss.hpp"
#endif
#include <d3d12.h>
#include <d3d11on12.h>
#include <dxgi1_4.h>
namespace rift {
struct Graphics {
    ShaderCache shaders;
    ComPtr<ID3D12Device> native;
    ComPtr<ID3D12CommandQueue> queue;
#ifndef RIFT_NATIVE12
    ComPtr<ID3D11On12Device> bridge;
#endif
    ComPtr<gpu::Device> device;
    ComPtr<gpu::DeviceContext> ctx;
    ComPtr<IDXGIFactory1> factory;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<IDXGISwapChain3> flip;
    ComPtr<gpu::Texture2D> back[2];
    ComPtr<gpu::RenderTargetView> output[2];
#ifdef RIFT_NATIVE12
    std::unique_ptr<DLSS> dlss;
#endif
    UINT current=0;
    void initDevice(const LUID* luid,bool software=false,bool dx12=false){
        HR(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter1> adapter;
        if(luid){
            for(UINT i=0;factory->EnumAdapters1(i,adapter.ReleaseAndGetAddressOf())==S_OK;i++){
                DXGI_ADAPTER_DESC1 d{};adapter->GetDesc1(&d);
                if(!memcmp(&d.AdapterLuid,luid,sizeof(LUID)))break;
                adapter.Reset();
            }
            if(!adapter)throw std::runtime_error("OpenXR graphics adapter was not found.");
        }
#ifndef RIFT_NATIVE12
        D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};
        auto driver=adapter?D3D_DRIVER_TYPE_UNKNOWN:software?D3D_DRIVER_TYPE_WARP:D3D_DRIVER_TYPE_HARDWARE;
#else
        if(!dx12)throw std::runtime_error("Native renderer requires D3D12");
#endif
        if(dx12){
            if(software){
                ComPtr<IDXGIFactory4> f;HR(factory.As(&f));HR(f->EnumWarpAdapter(IID_PPV_ARGS(&adapter)));
            }
            HR(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&native)));
            D3D12_COMMAND_QUEUE_DESC desc{};desc.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
            HR(native->CreateCommandQueue(&desc,IID_PPV_ARGS(&queue)));
#ifdef RIFT_NATIVE12
            device.Attach(new gpu::Device);ctx=device;device->queryLevel(native.Get());
        }
#else
            IUnknown* commands[]={queue.Get()};
            HR(D3D11On12CreateDevice(native.Get(),D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                 levels,2,commands,1,0,&device,&ctx,nullptr));
            HR(device.As(&bridge));
            trace<<"D3D12 direct queue, D3D11On12 raster passes"<<std::endl;
        }else HR(D3D11CreateDevice(adapter.Get(),driver,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels,2,D3D11_SDK_VERSION,&device,nullptr,&ctx));
#endif
        ComPtr<IDXGIAdapter> a;
        if(native){ComPtr<IDXGIFactory4> f;HR(factory.As(&f));HR(f->EnumAdapterByLuid(native->GetAdapterLuid(),IID_PPV_ARGS(&a)));}
#ifndef RIFT_NATIVE12
        else{ComPtr<IDXGIDevice> dx;HR(device.As(&dx));HR(dx->GetAdapter(&a));}
#endif
        DXGI_ADAPTER_DESC d{}; a->GetDesc(&d);
        shaders.start(a.Get(),UINT(device->GetFeatureLevel()),dx12);
#ifdef RIFT_NATIVE12
        device->init(native.Get(),queue.Get(),shaders);
#endif
        trace<<"Adapter: "<<fs::path(d.Description).string()<<std::endl;
    }
    void wrap(ID3D12Resource* source,D3D12_RESOURCE_STATES state,gpu::Texture2D** result){
#ifdef RIFT_NATIVE12
        device->external(source,state,result);
    }
    void acquire(gpu::Resource* tex){ctx->use(tex,D3D12_RESOURCE_STATE_RENDER_TARGET);}
    void release(gpu::Resource* tex){
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->use(tex,flip&&tex==back[current].Get()?D3D12_RESOURCE_STATE_PRESENT:D3D12_RESOURCE_STATE_RENDER_TARGET);
        ctx->submit();
    }
#else
        D3D11_RESOURCE_FLAGS flags{};flags.BindFlags=D3D11_BIND_RENDER_TARGET;
        HR(bridge->CreateWrappedResource(source,&flags,state,state,__uuidof(gpu::Texture2D),reinterpret_cast<void**>(result)));
        gpu::Resource* first=*result;
        bridge->ReleaseWrappedResources(&first,1);
    }
    void acquire(gpu::Resource* tex){bridge->AcquireWrappedResources(&tex,1);}
    void release(gpu::Resource* tex){
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        bridge->ReleaseWrappedResources(&tex,1);ctx->Flush();
    }
#endif
    void initOutput(DXGI_SWAP_CHAIN_DESC& d){
        IUnknown* owner=queue.Get();
#ifndef RIFT_NATIVE12
        if(!owner)owner=device.Get();
#endif
        HR(factory->CreateSwapChain(owner,&d,&swap));
        if(native){
            HR(swap.As(&flip));
            for(UINT i=0;i<2;i++){
                ComPtr<ID3D12Resource> buffer;HR(swap->GetBuffer(i,IID_PPV_ARGS(&buffer)));
                wrap(buffer.Get(),D3D12_RESOURCE_STATE_PRESENT,&back[i]);
                HR(device->CreateRenderTargetView(back[i].Get(),nullptr,&output[i]));
            }
        }
    }
    gpu::RenderTargetView* target(gpu::RenderTargetView* fallback){
        if(!flip)return fallback;
        current=flip->GetCurrentBackBufferIndex();acquire(back[current].Get());return output[current].Get();
    }
    HRESULT present(UINT sync,UINT flags=0){
        if(flip)release(back[current].Get());
#ifdef RIFT_NATIVE12
        if(dlss)return dlss->output(swap.Get())->Present(sync,flags);
#endif
        return swap->Present(sync,flags);
    }
    void capture(gpu::Texture2D*source,const fs::path &file){
        D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
        d.BindFlags=d.MiscFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<gpu::Texture2D> copy;HR(device->CreateTexture2D(&d,nullptr,&copy));
        ctx->CopyResource(copy.Get(),source);
        D3D11_MAPPED_SUBRESOURCE data{}; HR(ctx->Map(copy.Get(),0,D3D11_MAP_READ,0,&data));
        BITMAPINFOHEADER info{};info.biSize=sizeof(info);info.biWidth=d.Width;info.biHeight=-LONG(d.Height);
        info.biPlanes=1;info.biBitCount=32;info.biSizeImage=d.Width*d.Height*4;
        BITMAPFILEHEADER bmp{};bmp.bfType=0x4d42;bmp.bfOffBits=sizeof(bmp)+sizeof(info);bmp.bfSize=bmp.bfOffBits+info.biSizeImage;
        std::ofstream stream(file,std::ios::binary);
        stream.write((char*)&bmp,sizeof bmp);stream.write((char*)&info,sizeof info);
        vector<uint8_t> line(d.Width*4);
        for(UINT row=0;row<d.Height;row++){
            memcpy(line.data(),(uint8_t*)data.pData+row*data.RowPitch,line.size());
            if(d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM && d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB && d.Format!=DXGI_FORMAT_B8G8R8A8_TYPELESS)
                for(UINT x=0;x<d.Width;x++)std::swap(line[x*4],line[x*4+2]);
            stream.write((char*)line.data(),line.size());
        }
        ctx->Unmap(copy.Get(),0);
        if(!stream)throw std::runtime_error("Could not save capture.");
    }
};
}
