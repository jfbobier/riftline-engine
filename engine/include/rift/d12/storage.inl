// SPDX-License-Identifier: MIT
// Members of gpu::Device. Three fence-owned arenas keep renamed constants,
// dynamic geometry and descriptors alive until all consuming lists retire.
ComPtr<ID3D12Resource> allocate(const D3D12_RESOURCE_DESC& desc,D3D12_HEAP_TYPE type,State state){
    ComPtr<ID3D12Resource> r;
    D3D12_HEAP_PROPERTIES props{};props.Type=type;props.CreationNodeMask=props.VisibleNodeMask=1;
    HR(d->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,state,nullptr,IID_PPV_ARGS(&r)));return r;
}
ComPtr<ID3D12Resource> buffer(UINT64 size,D3D12_HEAP_TYPE type,State state,D3D12_RESOURCE_FLAGS flags=D3D12_RESOURCE_FLAG_NONE){
    D3D12_RESOURCE_DESC a{};a.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;a.Width=size;
    a.Height=a.SampleDesc.Count=1;a.DepthOrArraySize=a.MipLevels=1;a.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    a.Flags=flags;return allocate(a,type,state);
}
BYTE* stream(UINT n,UINT align,ComPtr<ID3D12Resource>& mem,UINT& at){
    auto& pages=slot().pages;
    for(auto& p:pages){
        at=((p.offset+align-1)/align)*align;
        if(at+n<=p.length){mem=p.mem;p.offset=at+n;return p.bytes+at;}
    }
    auto& page=pages.emplace_back();page.length=max(2u<<20,n);
    page.mem=buffer(page.length,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
    D3D12_RANGE zero{};HR(page.mem->Map(0,&zero,reinterpret_cast<void**>(&page.bytes)));
    at=0;mem=page.mem;page.offset=n;return page.bytes;
}
void replace(Buffer* r,const void* data){
    UINT n=r->buffer.ByteWidth,align=r->buffer.StructureByteStride;
    auto p=stream(n,align?align:256,r->mem,r->offset);r->upload=true;
    if(data)memcpy(p,data,n);
}
HRESULT CreateBuffer(const D3D11_BUFFER_DESC* b,const D3D11_SUBRESOURCE_DATA* initial,Buffer** result){
    auto& r=*(*result=new Buffer);r.buffer=*b;
    if(b->Usage==D3D11_USAGE_DYNAMIC||(b->BindFlags&D3D11_BIND_CONSTANT_BUFFER)){
        if(initial)replace(&r,initial->pSysMem);
        return S_OK;
    }
    bool ua=b->BindFlags&D3D11_BIND_UNORDERED_ACCESS;
    r.state=initial?D3D12_RESOURCE_STATE_COPY_DEST:D3D12_RESOURCE_STATE_COMMON;
    r.mem=buffer(b->ByteWidth,D3D12_HEAP_TYPE_DEFAULT,r.state,ua?D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS:D3D12_RESOURCE_FLAG_NONE);
    if(initial){
        ComPtr<ID3D12Resource> up;UINT at;
        memcpy(stream(b->ByteWidth,16,up,at),initial->pSysMem,b->ByteWidth);
        list->CopyBufferRegion(r.mem.Get(),0,up.Get(),at,b->ByteWidth);
        use(&r,D3D12_RESOURCE_STATE_GENERIC_READ);
    }
    return S_OK;
}
void texture(Resource& r,UINT depthSize,UINT flags,const D3D11_SUBRESOURCE_DATA* initial){
    auto& i=r.info;
    if(!i.MipLevels)i.MipLevels=std::bit_width(max(i.Width,i.Height));
    D3D12_RESOURCE_DESC a{};a.Dimension=r.volume?D3D12_RESOURCE_DIMENSION_TEXTURE3D:D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    a.Width=i.Width;a.Height=i.Height;a.DepthOrArraySize=UINT16(depthSize);a.MipLevels=UINT16(i.MipLevels);
    a.Format=i.Format;a.SampleDesc.Count=1;
    if(flags&D3D11_BIND_RENDER_TARGET)a.Flags|=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if(flags&D3D11_BIND_DEPTH_STENCIL)a.Flags|=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    if(flags&D3D11_BIND_UNORDERED_ACCESS)a.Flags|=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    r.mem=allocate(a,D3D12_HEAP_TYPE_DEFAULT,r.state);
    if(initial)UpdateSubresource(&r,0,nullptr,initial->pSysMem,initial->SysMemPitch,initial->SysMemSlicePitch);
}
HRESULT CreateTexture2D(const D3D11_TEXTURE2D_DESC* t,const D3D11_SUBRESOURCE_DATA* src,Texture2D** result){
    auto& r=*(*result=new Resource);r.info=*t;
    if(t->Usage!=D3D11_USAGE_STAGING)texture(r,t->ArraySize,t->BindFlags,src);
    return S_OK;
}
HRESULT CreateTexture3D(const D3D11_TEXTURE3D_DESC* t,const D3D11_SUBRESOURCE_DATA* src,Texture3D** result){
    auto& r=*(*result=new Resource);r.info.Width=t->Width;r.info.Height=t->Height;
    r.info.MipLevels=t->MipLevels;r.info.Format=t->Format;r.volume=true;
    texture(r,t->Depth,t->BindFlags,src);return S_OK;
}
void external(ID3D12Resource* src,State state,Texture2D** result){
    auto& r=*(*result=new Resource);r.mem=src;r.state=state;
    auto a=src->GetDesc();r.info.Format=a.Format;r.info.Width=UINT(a.Width);r.info.Height=a.Height;
    r.info.ArraySize=r.info.MipLevels=r.info.SampleDesc.Count=1;
}
void UpdateSubresource(Resource* r,UINT sub,const void*,const void* data,UINT pitch,UINT slice){
    if(r->buffer.ByteWidth){replace(r,data);return;}
    auto desc=r->mem->GetDesc();UINT64 total,bytes;UINT rows,at;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    d->GetCopyableFootprints(&desc,sub,1,0,&fp,&rows,&bytes,&total);
    ComPtr<ID3D12Resource> up;
    auto p=stream(UINT(total),512,up,at);fp.Offset=at;
    for(UINT z=0;z<fp.Footprint.Depth;z++)for(UINT y=0;y<rows;y++){
        auto src=static_cast<const BYTE*>(data)+z*slice+ptrdiff_t(y)*INT(pitch);
        memcpy(p+(z*rows+y)*fp.Footprint.RowPitch,src,size_t(bytes));
    }
    use(r,D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION src{up.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};src.PlacedFootprint=fp;
    D3D12_TEXTURE_COPY_LOCATION dst{r->mem.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};dst.SubresourceIndex=sub;
    list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
}
void CopySubresourceRegion(Resource* to,UINT i,UINT x,UINT y,UINT z,Resource* from,UINT j,const void*){
    use(from,D3D12_RESOURCE_STATE_COPY_SOURCE);use(to,D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION src{from->mem.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};src.SubresourceIndex=j;
    D3D12_TEXTURE_COPY_LOCATION dst{to->mem.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};dst.SubresourceIndex=i;
    list->CopyTextureRegion(&dst,x,y,z,&src,nullptr);
}
void CopyResource(Resource* dst,Resource* src){
    // Captures are the only synchronous readbacks.
    auto desc=src->mem->GetDesc();D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 n;
    d->GetCopyableFootprints(&desc,0,1,0,&fp,nullptr,nullptr,&n);
    dst->mem=buffer(n,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);dst->pitch=fp.Footprint.RowPitch;
    State old=src->state;use(src,D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION in{src->mem.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
    D3D12_TEXTURE_COPY_LOCATION out{dst->mem.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};out.PlacedFootprint=fp;
    list->CopyTextureRegion(&out,0,0,0,&in,nullptr);use(src,old);drain();
}
HRESULT Map(Resource* r,UINT,D3D11_MAP op,UINT,D3D11_MAPPED_SUBRESOURCE* out){
    if(op==D3D11_MAP_READ){out->RowPitch=r->pitch;return r->mem->Map(0,nullptr,&out->pData);}
    UINT step=r->buffer.StructureByteStride;
    out->pData=stream(r->buffer.ByteWidth,step?step:256,r->mem,r->offset);r->upload=true;return S_OK;
}
void Unmap(Resource* r,UINT){if(!r->upload)r->mem->Unmap(0,nullptr);}
HRESULT CreateShaderResourceView(Resource* r,const D3D11_SHADER_RESOURCE_VIEW_DESC* desc,View** out){
    auto& v=*(*out=new View);v.r=r;auto& s=v.srv;
    s.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    s.Format=desc?desc->Format:r->info.Format;
    if(r->buffer.ByteWidth){
        s.ViewDimension=D3D12_SRV_DIMENSION_BUFFER;
        s.Buffer.StructureByteStride=r->buffer.StructureByteStride;
        s.Buffer.NumElements=r->buffer.ByteWidth/s.Buffer.StructureByteStride;
    }else if(r->volume){
        s.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE3D;s.Texture3D.MipLevels=r->info.MipLevels;
    }else if(desc&&desc->ViewDimension==D3D11_SRV_DIMENSION_TEXTURECUBEARRAY){
        s.ViewDimension=D3D12_SRV_DIMENSION_TEXTURECUBEARRAY;
        s.TextureCubeArray={0,r->info.MipLevels,desc->TextureCubeArray.First2DArrayFace,desc->TextureCubeArray.NumCubes,0};
    }else if(desc&&desc->ViewDimension==D3D11_SRV_DIMENSION_TEXTURECUBE){
        s.ViewDimension=D3D12_SRV_DIMENSION_TEXTURECUBE;s.TextureCube.MipLevels=r->info.MipLevels;
    }else if(r->info.ArraySize>1||(desc&&desc->ViewDimension==D3D11_SRV_DIMENSION_TEXTURE2DARRAY)){
        s.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
        s.Texture2DArray={0,r->info.MipLevels,desc?desc->Texture2DArray.FirstArraySlice:0,desc?desc->Texture2DArray.ArraySize:r->info.ArraySize,0,0};
    }else{
        s.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;s.Texture2D.MipLevels=r->info.MipLevels;
    }
    return S_OK;
}
HRESULT CreateUnorderedAccessView(Resource* r,const D3D11_UNORDERED_ACCESS_VIEW_DESC* desc,View** out){
    auto& v=*(*out=new View);v.r=r;auto& u=v.uav;u.Format=desc?desc->Format:DXGI_FORMAT_UNKNOWN;
    if(r->buffer.ByteWidth){
        u.ViewDimension=D3D12_UAV_DIMENSION_BUFFER;
        if(desc){u.Buffer.NumElements=desc->Buffer.NumElements;u.Buffer.Flags=D3D12_BUFFER_UAV_FLAG_RAW;}
        else{u.Buffer.StructureByteStride=r->buffer.StructureByteStride;u.Buffer.NumElements=r->buffer.ByteWidth/u.Buffer.StructureByteStride;}
    }else{
        auto a=desc->Texture2DArray;u.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
        u.Texture2DArray={a.MipSlice,a.FirstArraySlice,a.ArraySize,0};
    }
    return S_OK;
}
HRESULT CreateRenderTargetView(Resource* r,const D3D11_RENDER_TARGET_VIEW_DESC* desc,View** out){
    auto& v=*(*out=new View);v.r=r;auto& rt=v.rt;
    rt.Format=desc?desc->Format:r->info.Format;
    if(r->info.ArraySize>1){
        rt.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
        rt.Texture2DArray={0,desc?desc->Texture2DArray.FirstArraySlice:0,desc?desc->Texture2DArray.ArraySize:r->info.ArraySize,0};
    }else rt.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2D;
    return S_OK;
}
HRESULT CreateDepthStencilView(Resource* r,const D3D11_DEPTH_STENCIL_VIEW_DESC* desc,View** out){
    auto& v=*(*out=new View);v.r=r;v.z.Format=desc?desc->Format:r->info.Format;
    if(desc&&desc->ViewDimension==D3D11_DSV_DIMENSION_TEXTURE2DARRAY){
        auto a=desc->Texture2DArray;v.z.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
        v.z.Texture2DArray={a.MipSlice,a.FirstArraySlice,a.ArraySize};
    }else v.z.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2D;
    return S_OK;
}
