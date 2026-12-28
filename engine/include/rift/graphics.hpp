// SPDX-License-Identifier: MIT
#pragma once
#include "shader_cache.hpp"
#include <d3d12.h>
#include <d3d11on12.h>
#include <dxgi1_4.h>
namespace rift {
struct Graphics {
    ShaderCache shaders;
    ComPtr<ID3D12Device> native;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D11On12Device> bridge;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGIFactory1> factory;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<IDXGISwapChain3> flip;
    ComPtr<ID3D11Texture2D> back[2];
    ComPtr<ID3D11RenderTargetView> output[2];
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
        D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};
        auto driver=adapter?D3D_DRIVER_TYPE_UNKNOWN:software?D3D_DRIVER_TYPE_WARP:D3D_DRIVER_TYPE_HARDWARE;
        if(dx12){
            if(software){
                ComPtr<IDXGIFactory4> f;HR(factory.As(&f));HR(f->EnumWarpAdapter(IID_PPV_ARGS(&adapter)));
            }
            HR(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&native)));
            D3D12_COMMAND_QUEUE_DESC desc{};desc.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
            HR(native->CreateCommandQueue(&desc,IID_PPV_ARGS(&queue)));
            IUnknown* commands[]={queue.Get()};
            HR(D3D11On12CreateDevice(native.Get(),D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                 levels,2,commands,1,0,&device,&ctx,nullptr));
            HR(device.As(&bridge));
            trace<<"D3D12 direct queue, D3D11On12 raster passes"<<std::endl;
        }else HR(D3D11CreateDevice(adapter.Get(),driver,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels,2,D3D11_SDK_VERSION,&device,nullptr,&ctx));
        ComPtr<IDXGIAdapter> a;
        if(native){ComPtr<IDXGIFactory4> f;HR(factory.As(&f));HR(f->EnumAdapterByLuid(native->GetAdapterLuid(),IID_PPV_ARGS(&a)));}
        else{ComPtr<IDXGIDevice> dx;HR(device.As(&dx));HR(dx->GetAdapter(&a));}
        DXGI_ADAPTER_DESC d{}; a->GetDesc(&d);
        shaders.start(a.Get(),UINT(device->GetFeatureLevel()),dx12);
        trace<<"Adapter: "<<fs::path(d.Description).string()<<std::endl;
    }
    void wrap(ID3D12Resource* source,D3D12_RESOURCE_STATES state,ID3D11Texture2D** result){
        D3D11_RESOURCE_FLAGS flags{};flags.BindFlags=D3D11_BIND_RENDER_TARGET;
        HR(bridge->CreateWrappedResource(source,&flags,state,state,__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(result)));
        ID3D11Resource* first=*result;
        bridge->ReleaseWrappedResources(&first,1);
    }
    void acquire(ID3D11Resource* tex){bridge->AcquireWrappedResources(&tex,1);}
    void release(ID3D11Resource* tex){
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        bridge->ReleaseWrappedResources(&tex,1);ctx->Flush();
    }
    void initOutput(DXGI_SWAP_CHAIN_DESC& d){
        IUnknown* owner=queue?static_cast<IUnknown*>(queue.Get()):static_cast<IUnknown*>(device.Get());
        HR(factory->CreateSwapChain(owner,&d,&swap));
        if(bridge){
            HR(swap.As(&flip));
            for(UINT i=0;i<2;i++){
                ComPtr<ID3D12Resource> buffer;HR(swap->GetBuffer(i,IID_PPV_ARGS(&buffer)));
                wrap(buffer.Get(),D3D12_RESOURCE_STATE_PRESENT,&back[i]);
                HR(device->CreateRenderTargetView(back[i].Get(),nullptr,&output[i]));
            }
        }
    }
    ID3D11RenderTargetView* target(ID3D11RenderTargetView* fallback){
        if(!flip)return fallback;
        current=flip->GetCurrentBackBufferIndex();acquire(back[current].Get());return output[current].Get();
    }
    HRESULT present(UINT sync,UINT flags=0){
        if(flip)release(back[current].Get());
        return swap->Present(sync,flags);
    }
    void capture(ID3D11Texture2D*source,const fs::path &file){
        D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
        d.BindFlags=d.MiscFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> copy;HR(device->CreateTexture2D(&d,nullptr,&copy));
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
