// SPDX-License-Identifier: MIT
#pragma once
#include "focus_gpu.hpp"
namespace {
XrResult XRAPI_PTR fakeMask(XrSession,XrViewConfigurationType,uint32_t eye,XrVisibilityMaskTypeKHR kind,XrVisibilityMaskKHR* m){
    if(kind!=XR_VISIBILITY_MASK_TYPE_HIDDEN_TRIANGLE_MESH_KHR)return XR_ERROR_VALIDATION_FAILURE;
    m->indexCountOutput=m->vertexCountOutput=3;
    if(m->vertices&&m->indices){
        m->vertices[0]={-1,-1};m->vertices[1]={-.8f,-1};m->vertices[2]={-1,-.8f};
        m->indices[0]=0;m->indices[1]=1;m->indices[2]=eye?3:2;
    }
    return XR_SUCCESS;
}
int checkFocus(){
    using namespace rift;
    HiddenArea area;
    if(area.fetch(nullptr,{},0)||!area.fetch(fakeMask,{},0)||area.indices.size()!=3)return 51;
    if(area.fetch(fakeMask,{},1)||!area.indices.empty()||area.version!=3)return 52;
    uint8_t a[16],n[64];memset(a,35,16);memset(n,128,64);
    for(int i=0;i<16;i++){n[4*i]=255;n[4*i+2]=i%4<2?70:186;}
    int base=0,last=0;
    materialMips(2,a,8,n,16,[&](UINT mip,UINT,const uint8_t* data){
        (mip?last:base)=data[1];
    });
    if(base!=35||last<=base)return 53;
    Impacts impacts;
    for(int i=0;i<70;i++)impacts.add({1,1,-2},Z,.1f,X);
    if(impacts.marks.size()!=64)return 54;
    LightGrid grid;
    grid.clear();grid.project(impacts);
    for(int i=1;i<=12;i++)grid.add({{1,1,-2},.8f,X*float(i)});
    auto& bin=grid.cells[4+8*(1+5*25)];
    if(bin.lights[0]!=12||bin.lights[7]!=5||bin.marks[0]!=64||grid.cells.front().lights[0])return 55;
    impacts.advance(18);grid.clear();
    if(!impacts.marks.empty()||bin.lights[0]||bin.marks[0])return 56;
    Frame arm[3]{};
    if(reach(arm,{},X,X*2,X+Y,Y)>.0001f||length(arm[2].pt(X*2)-X-Y)>.0001f)return 57;
    if(fabsf(length(arm[0].pt(X))-1)>.0001f||length(arm[0].pt(X)-arm[1].pt(X))>.0001f)return 58;
    Frame head=lookAt({},Y,X+Y,1,.45f);
    if(length(head.pt(Y)-Y)>.001f||fabsf(head.z.x-sinf(.45f))>.001f)return 59;
    for(int i=0;i<6;i++){
        auto p=ProbeBank::camera({},i);
        if(length(cross(p.x,p.y)+p.z)>.001f)return 60;
    }
    using F=Irradiance;
    int centre=25+F::W*(10+F::H*100);
    vector<F::Sample> src(F::N);
    src[centre].rgb={2,2,2};src[centre+1].density=.85f;
    vector<V> albedo(F::N);albedo[centre+1]=X;
    auto v=F::integrate(std::move(src),albedo);
    if(v.lamps.size()!=1||v.voxels[centre+2].rgb.x<=v.voxels[centre+2].rgb.y)return 61;
    std::cout<<"PASS material filter, probe axes, XR mask, arm reach, decals, clusters, diffuse return\n";
    return 0;
}
}
