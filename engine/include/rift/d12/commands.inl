// SPDX-License-Identifier: MIT
// Members of gpu::Device. Pipeline keys contain immutable state objects.
HRESULT makeShader(const void* p,SIZE_T n,Shader** out){
    *out=new Shader;(*out)->init(p,n);return S_OK;
}
HRESULT CreateVertexShader(const void*p,SIZE_T n,void*,Shader** out){return makeShader(p,n,out);}
HRESULT CreatePixelShader(const void*p,SIZE_T n,void*,Shader** out){return makeShader(p,n,out);}
HRESULT CreateComputeShader(const void*p,SIZE_T n,void*,Shader** out){return makeShader(p,n,out);}
HRESULT CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* src,UINT n,const void*,SIZE_T,InputLayout** out){
    *out=new InputLayout;
    for(UINT i=0;i<n;i++){
        auto a=src[i];(*out)->elements.push_back({a.SemanticName,a.SemanticIndex,a.Format,a.InputSlot,
            a.AlignedByteOffset,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0});
    }
    return S_OK;
}
HRESULT CreateDepthStencilState(const D3D11_DEPTH_STENCIL_DESC* a,DepthStencilState** out){
    *out=new DepthStencilState;(*out)->desc=*a;return S_OK;
}
HRESULT CreateBlendState(const D3D11_BLEND_DESC*,BlendState** out){*out=new BlendState;return S_OK;}
HRESULT CreateRasterizerState(const D3D11_RASTERIZER_DESC*,RasterizerState** out){*out=new RasterizerState;return S_OK;}
HRESULT CreateSamplerState(const D3D11_SAMPLER_DESC*,SamplerState** out){*out=new SamplerState;return S_OK;}
// The four samplers, two-sided rasterizer and triangle topology are fixed.
void PSSetSamplers(UINT,UINT,SamplerState**){}
void CSSetSamplers(UINT,UINT,SamplerState**){}
void RSSetState(RasterizerState*){}
void IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY){}
void OMSetDepthStencilState(DepthStencilState* m,UINT){depthMode=m;}
void OMSetBlendState(BlendState* m,const float*,UINT){additive=m;}
void RSSetViewports(UINT,const D3D11_VIEWPORT* v){viewport={v->TopLeftX,v->TopLeftY,v->Width,v->Height,v->MinDepth,v->MaxDepth};}
void OMSetRenderTargets(UINT n,View** rt,View* z){color=n?*rt:nullptr;depth=z;}
void clear(View* v,bool isDepth,const float* rgba,float z){
    use(v->r.Get(),isDepth?D3D12_RESOURCE_STATE_DEPTH_WRITE:D3D12_RESOURCE_STATE_RENDER_TARGET);
    if(isDepth){
        d->CreateDepthStencilView(v->r->mem.Get(),&v->z,dsv.cpu());
        list->ClearDepthStencilView(dsv.cpu(),D3D12_CLEAR_FLAG_DEPTH,z,0,0,nullptr);
    }else{
        d->CreateRenderTargetView(v->r->mem.Get(),&v->rt,rtv.cpu());list->ClearRenderTargetView(rtv.cpu(),rgba,0,nullptr);
    }
}
void ClearDepthStencilView(View* v,UINT,float z,UINT){clear(v,true,nullptr,z);}
void ClearRenderTargetView(View* v,const float* value){clear(v,false,value,0);}
void IASetInputLayout(InputLayout* l){layout=l;}
void IASetVertexBuffers(UINT,UINT,Buffer*const* b,const UINT* st,const UINT* off){vb=*b;stride=*st;vbOffset=*off;}
void IASetIndexBuffer(Buffer* b,DXGI_FORMAT fmt,UINT off){ib=b;ibFormat=fmt;ibOffset=off;}
void VSSetShader(Shader* s,void*,UINT){vs=s;}
void PSSetShader(Shader* s,void*,UINT){ps=s;}
void CSSetShader(Shader* s,void*,UINT){cs=s;}
void VSSetConstantBuffers(UINT i,UINT n,Buffer** b){for(UINT j=0;j<n;j++)graphics.cb[i+j]=b[j];}
void PSSetConstantBuffers(UINT i,UINT n,Buffer** b){VSSetConstantBuffers(i,n,b);}
void CSSetConstantBuffers(UINT i,UINT n,Buffer** b){for(UINT j=0;j<n;j++)compute.cb[i+j]=b[j];}
void VSSetShaderResources(UINT i,UINT n,View** v){for(UINT j=0;j<n;j++)graphics.srv[i+j]=v[j];}
void PSSetShaderResources(UINT i,UINT n,View** v){VSSetShaderResources(i,n,v);}
void CSSetShaderResources(UINT i,UINT n,View** v){for(UINT j=0;j<n;j++)compute.srv[i+j]=v[j];}
void CSSetUnorderedAccessViews(UINT i,UINT n,View** v,const UINT*){for(UINT j=0;j<n;j++)compute.uav[i+j]=v[j];}

ID3D12PipelineState* pipeline(Shader* vertex,Shader* pixel,InputLayout* input,DepthStencilState* mode,
                             bool blend,DXGI_FORMAT rt,DXGI_FORMAT z){
    auto& result=pipes[{vertex,pixel,input,mode,blend,rt,z}];if(result)return result.Get();
    D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
    p.pRootSignature=signature.Get();p.VS=vertex->bytes();if(pixel)p.PS=pixel->bytes();
    if(input)p.InputLayout={input->elements.data(),UINT(input->elements.size())};
    p.SampleMask=UINT_MAX;p.SampleDesc.Count=1;p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;p.RasterizerState.DepthClipEnable=TRUE;
    if(rt!=DXGI_FORMAT_UNKNOWN){p.NumRenderTargets=1;p.RTVFormats[0]=rt;}
    auto& a=p.BlendState.RenderTarget[0];a.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
    a.BlendEnable=blend;a.SrcBlend=a.SrcBlendAlpha=D3D12_BLEND_ONE;
    a.DestBlend=a.DestBlendAlpha=blend?D3D12_BLEND_ONE:D3D12_BLEND_ZERO;
    a.BlendOp=a.BlendOpAlpha=D3D12_BLEND_OP_ADD;a.LogicOp=D3D12_LOGIC_OP_NOOP;
    p.DSVFormat=z;p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS_EQUAL;
    if(mode&&z!=DXGI_FORMAT_UNKNOWN){
        p.DepthStencilState.DepthEnable=mode->desc.DepthEnable;
        p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK(mode->desc.DepthWriteMask);
    }
    HR(d->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&result)));return result.Get();
}
std::pair<Heap*,UINT> table(ID3D12GraphicsCommandList* cmd){
    auto& s=slot();constexpr UINT cap=65520;
    if(s.used+35>cap){s.used=0;++s.heap;}
    if(s.heap==s.tables.size())s.tables.emplace_back().init(d.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,cap,true);
    auto& h=s.tables[s.heap];UINT base=s.used;s.used+=35;
    cmd->SetDescriptorHeaps(1,h.mem.GetAddressOf());
    d->CopyDescriptorsSimple(35,h.cpu(base),blank.cpu(),D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    return {&h,base};
}
void bind(ID3D12GraphicsCommandList* cmd,Bindings& b,bool dispatch,UINT reads,UINT writes,UINT constants){
    auto [h,base]=table(cmd);
    for(UINT mask=reads;mask;mask&=mask-1){
        UINT i=std::countr_zero(mask);auto view=b.srv[i].Get();
        if(!view||!view->r->mem)continue;
        Resource* r=view->r.Get();
        if(cmd==asyncList.Get())retain(r);
        else use(r,readState,cmd);
        auto s=view->srv;
        if(r->buffer.StructureByteStride)s.Buffer.FirstElement=r->offset/r->buffer.StructureByteStride;
        d->CreateShaderResourceView(r->mem.Get(),&s,h->cpu(base+i));
    }
    for(UINT i=0;i<3;i++)if(writes&(1u<<i)){
        auto view=b.uav[i].Get();auto r=view->r.Get();
        use(r,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,cmd);
        d->CreateUnorderedAccessView(r->mem.Get(),nullptr,&view->uav,h->cpu(base+32+i));
    }
    for(UINT i=0;i<4;i++)if((constants&(1u<<i))&&b.cb[i]&&b.cb[i]->mem){
        auto addr=b.cb[i]->address();
        if(dispatch)cmd->SetComputeRootConstantBufferView(i,addr);
        else cmd->SetGraphicsRootConstantBufferView(i,addr);
    }
    if(dispatch)cmd->SetComputeRootDescriptorTable(4,h->gpu(base));
    else cmd->SetGraphicsRootDescriptorTable(4,h->gpu(base));
}
void Dispatch(UINT x,UINT y,UINT z){
    // Weather is the independent compute job. A changed shelter map is produced
    // on this frame's direct queue, so its first simulation stays on that queue.
    auto& s=slot();
    bool async=allowAsync&&!s.asyncUsed&&compute.srv[24]&&(cs->used&(1u<<24))&&
        compute.srv[24]->r->state==readState;
    auto cmd=async?asyncList.Get():list.Get();
    if(async){
        HR(cmd->Reset(s.asyncAllocator.Get(),nullptr));
        s.asyncUsed=true;++asyncCount;
        // Output buffers decay to COMMON at ExecuteCommandLists boundaries.
        compute.uav[0]->r->state=D3D12_RESOURCE_STATE_COMMON;
    }
    auto& state=kernels[cs.Get()];
    if(!state){
        D3D12_COMPUTE_PIPELINE_STATE_DESC p{};p.pRootSignature=signature.Get();p.CS=cs->bytes();
        HR(d->CreateComputePipelineState(&p,IID_PPV_ARGS(&state)));
    }
    cmd->SetComputeRootSignature(signature.Get());cmd->SetPipelineState(state.Get());
    bind(cmd,compute,true,cs->used,cs->writes,cs->cb);cmd->Dispatch(x,y,z);
    if(async){
        HR(cmd->Close());HR(asyncQueue->Wait(done.Get(),prior));
        ID3D12CommandList* lists[]={cmd};asyncQueue->ExecuteCommandLists(1,lists);
        HR(asyncQueue->Signal(asyncDone.Get(),++asyncTicket));asyncPending=true;
        compute.uav[0]->r->state=D3D12_RESOURCE_STATE_COMMON;
    }
}
void viewportAt(D3D12_VIEWPORT v){
    D3D12_RECT rect{0,0,LONG(v.Width),LONG(v.Height)};
    list->RSSetViewports(1,&v);list->RSSetScissorRects(1,&rect);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
void draw(bool indexed){
    if(asyncPending&&(vs->used&(1u<<25)))syncCompute();
    auto rt=color?color->rt.Format:DXGI_FORMAT_UNKNOWN;
    auto z=depth?depth->z.Format:DXGI_FORMAT_UNKNOWN;
    list->SetGraphicsRootSignature(signature.Get());
    list->SetPipelineState(pipeline(vs.Get(),ps.Get(),layout.Get(),depthMode.Get(),additive!=nullptr,rt,z));
    if(color){use(color->r.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET);d->CreateRenderTargetView(color->r->mem.Get(),&color->rt,rtv.cpu());}
    if(depth){use(depth->r.Get(),D3D12_RESOURCE_STATE_DEPTH_WRITE);d->CreateDepthStencilView(depth->r->mem.Get(),&depth->z,dsv.cpu());}
    auto a=rtv.cpu(),b=dsv.cpu();
    list->OMSetRenderTargets(color?1:0,color?&a:nullptr,FALSE,depth?&b:nullptr);
    viewportAt(viewport);
    if(layout&&vb){
        use(vb.Get(),D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
        D3D12_VERTEX_BUFFER_VIEW v{vb->address()+vbOffset,vb->buffer.ByteWidth-vbOffset,stride};
        list->IASetVertexBuffers(0,1,&v);
    }
    if(indexed){
        use(ib.Get(),D3D12_RESOURCE_STATE_INDEX_BUFFER);
        D3D12_INDEX_BUFFER_VIEW i{ib->address()+ibOffset,ib->buffer.ByteWidth-ibOffset,ibFormat};
        list->IASetIndexBuffer(&i);
    }
    bind(list.Get(),graphics,false,vs->used|(ps?ps->used:0),0,vs->cb|(ps?ps->cb:0));
}
void DrawInstanced(UINT n,UINT instances,UINT start,UINT base){
    draw(false);list->DrawInstanced(n,instances,start,base);
}
void DrawIndexedInstanced(UINT n,UINT instances,UINT start,INT base,UINT id){
    draw(true);list->DrawIndexedInstanced(n,instances,start,base,id);
}
void DrawIndexed(UINT n,UINT start,INT base){DrawIndexedInstanced(n,1,start,base,0);}
void DrawIndexedInstancedIndirect(Buffer* args,UINT offset){
    draw(true);use(args,D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
    list->ExecuteIndirect(indirect.Get(),1,args->mem.Get(),offset,nullptr,0);
}

void GenerateMips(View* view){
    auto r=view->r.Get();auto tex=r->mem.Get();auto fmt=r->info.Format;
    use(r,readState);
    auto state=pipeline(mipVS.Get(),mipPS.Get(),nullptr,nullptr,false,fmt,DXGI_FORMAT_UNKNOWN);
    list->SetGraphicsRootSignature(signature.Get());list->SetPipelineState(state);
    UINT baseSlice=0,end=r->info.ArraySize;
    if(view->srv.ViewDimension==D3D12_SRV_DIMENSION_TEXTURECUBEARRAY){
        baseSlice=view->srv.TextureCubeArray.First2DArrayFace;end=baseSlice+6*view->srv.TextureCubeArray.NumCubes;
    }
    for(UINT i=baseSlice;i<end;i++)for(UINT mip=1;mip<r->info.MipLevels;mip++){
        UINT sub=i*r->info.MipLevels+mip;
        auto b=transition(tex,readState,D3D12_RESOURCE_STATE_RENDER_TARGET,sub);
        list->ResourceBarrier(1,&b);
        D3D12_RENDER_TARGET_VIEW_DESC target{};target.Format=fmt;
        target.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2DARRAY;target.Texture2DArray={mip,i,1,0};
        auto rt=rtv.cpu();d->CreateRenderTargetView(tex,&target,rt);
        list->OMSetRenderTargets(1,&rt,FALSE,nullptr);
        D3D12_SHADER_RESOURCE_VIEW_DESC source{};source.Format=fmt;
        source.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
        source.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        source.Texture2DArray={mip-1,1,i,1,0,0};
        auto [h,base]=table(list.Get());
        d->CreateShaderResourceView(tex,&source,h->cpu(base));
        list->SetGraphicsRootDescriptorTable(4,h->gpu(base));
        viewportAt({0,0,float(max(1u,r->info.Width>>mip)),float(max(1u,r->info.Height>>mip)),0,1});
        list->DrawInstanced(3,1,0,0);
        std::swap(b.Transition.StateBefore,b.Transition.StateAfter);list->ResourceBarrier(1,&b);
    }
}
void peripheral(bool enable,UINT width,UINT height){
    if(!tile||!allowVRS)return;
    if(!enable){
        rateList->RSSetShadingRateImage(nullptr);
        rateList->RSSetShadingRate(D3D12_SHADING_RATE_1X1,nullptr);
        return;
    }
    UINT w=(width+tile-1)/tile,h=(height+tile-1)/tile;
    if(w!=mapW||h!=mapH){
        mapW=w;mapH=h;
        vector<BYTE> pixels(w*h);
        for(UINT y=0;y<h;y++)for(UINT x=0;x<w;x++)
            pixels[y*w+x]=rift::peripheralRate((x+.5f)*2/w-1,(y+.5f)*2/h-1);
        D3D11_TEXTURE2D_DESC t{};t.Width=w;t.Height=h;t.Format=DXGI_FORMAT_R8_UINT;
        t.ArraySize=t.MipLevels=t.SampleDesc.Count=1;
        D3D11_SUBRESOURCE_DATA data{pixels.data(),w,0};
        HR(CreateTexture2D(&t,&data,rates.ReleaseAndGetAddressOf()));
        trace<<"VRS image "<<w<<" x "<<h<<std::endl;
    }
    use(rates.Get(),D3D12_RESOURCE_STATE_SHADING_RATE_SOURCE);
    D3D12_SHADING_RATE_COMBINER combine[]={D3D12_SHADING_RATE_COMBINER_PASSTHROUGH,D3D12_SHADING_RATE_COMBINER_OVERRIDE};
    rateList->RSSetShadingRate(D3D12_SHADING_RATE_1X1,combine);
    rateList->RSSetShadingRateImage(rates->mem.Get());
}
