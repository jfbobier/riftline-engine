// SPDX-License-Identifier: MIT
#include "kinetics.hpp"
#include <RVOSimulator.h>
#include <Vector2.h>
#include <Recast.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>
namespace kinetics {
struct MeshRoute final:Routes {
    dtNavMesh nav;
    // Detour query scratch is per worker. The polygon mesh stays immutable.
    int polys=0;
    int polygons()const override{return polys;}
    vector<V> path(V start,V finish)const override{
        if(!polys)return {};
        dtNavMeshQuery query;
        if(dtStatusFailed(query.init(&nav,2048)))return {};
        dtQueryFilter filter;
        float extents[3]={.71f,.86f,.71f},a[3],b[3];dtPolyRef from=0,to=0;
        float src[]={start.x,start.y,start.z},dst[]={finish.x,finish.y,finish.z};
        if(dtStatusFailed(query.findNearestPoly(src,extents,&filter,&from,a))||!from||
           dtStatusFailed(query.findNearestPoly(dst,extents,&filter,&to,b))||!to)return {};
        dtPolyRef route[256];int n=0;
        if(dtStatusFailed(query.findPath(from,to,a,b,&filter,route,&n,256))||n<=0||route[n-1]!=to)return {};
        float waypoints[768];int steps=0;
        if(dtStatusFailed(query.findStraightPath(a,b,route,n,waypoints,nullptr,nullptr,&steps,256)))return {};
        vector<V> result;
        for(int i=0;i<steps;i++)result.push_back({waypoints[i*3],waypoints[i*3+1],waypoints[i*3+2]});
        return result;
    }
    void build(const vector<Solid>& shapes,float lengthZ){
        rcContext ctx(false);
        constexpr float cell=.125f,dy=.0625f;
        constexpr int height=29,climb=6,radius=3;
        float low[]={-9.25f,-.55f,-lengthZ-8},high[]={9.25f,12,10};
        int w,d;rcCalcGridSize(low,high,cell,&w,&d);
        rcHeightfield hf;
        if(!rcCreateHeightfield(&ctx,hf,w,d,low,high,cell,dy))return;
        // Rasterize filled structural boxes. Empty air beneath the bridge
        // remains walkable, and thin overhead slabs stay separate spans.
        for(auto &s:shapes){
            V l=s.center-s.size*.5f,r=s.center+s.size*.5f;
            int x0=max(0,int(floorf((l.x-low[0])/cell))),x1=min(w,int(ceilf((r.x-low[0])/cell)));
            int z0=max(0,int(floorf((l.z-low[2])/cell))),z1=min(d,int(ceilf((r.z-low[2])/cell)));
            int y0=max(0,int(floorf((l.y-low[1])/dy))),y1=max(y0+1,int(ceilf((r.y-low[1])/dy)));
            for(int z=z0;z<z1;z++)for(int x=x0;x<x1;x++)
                if(!rcAddSpan(&ctx,hf,x,z,(unsigned short)y0,(unsigned short)y1,
                             s.floor?RC_WALKABLE_AREA:RC_NULL_AREA,0))return;
        }
        rcFilterLedgeSpans(&ctx,height,climb,hf);
        rcFilterWalkableLowHeightSpans(&ctx,height,hf);
        rcCompactHeightfield ch;
        rcContourSet contours;rcPolyMesh mesh;rcPolyMeshDetail detail;
        if(!rcBuildCompactHeightfield(&ctx,height,climb,hf,ch)||!rcErodeWalkableArea(&ctx,radius,ch)||
           !rcBuildDistanceField(&ctx,ch)||!rcBuildRegions(&ctx,ch,0,16,100)||
           !rcBuildContours(&ctx,ch,1.1f,40,contours)||!rcBuildPolyMesh(&ctx,contours,6,mesh)||
           !mesh.npolys||!rcBuildPolyMeshDetail(&ctx,mesh,ch,.75f,.09f,detail))return;
        for(int i=0;i<mesh.npolys;i++){mesh.flags[i]=1;mesh.areas[i]=0;}
        dtNavMeshCreateParams c{};
        c.verts=mesh.verts;c.vertCount=mesh.nverts;c.polys=mesh.polys;c.polyCount=mesh.npolys;
        c.polyAreas=mesh.areas;c.polyFlags=mesh.flags;c.nvp=mesh.nvp;
        c.detailMeshes=detail.meshes;c.detailVerts=detail.verts;c.detailVertsCount=detail.nverts;
        c.detailTris=detail.tris;c.detailTriCount=detail.ntris;
        c.walkableHeight=height*dy;c.walkableRadius=radius*cell;c.walkableClimb=climb*dy;
        rcVcopy(c.bmin,mesh.bmin);rcVcopy(c.bmax,mesh.bmax);c.cs=cell;c.ch=dy;c.buildBvTree=true;
        unsigned char* bytes=nullptr;int amount=0;
        if(!dtCreateNavMeshData(&c,&bytes,&amount))return;
        if(dtStatusFailed(nav.init(bytes,amount,DT_TILE_FREE_DATA))){dtFree(bytes);return;}
        polys=mesh.npolys;
    }
};
std::shared_ptr<Routes> buildRoutes(const vector<Solid>& shapes,float lengthZ){
    auto m=std::make_shared<MeshRoute>();m->build(shapes,lengthZ);return m;
}
// ORCA updates for close groups on a common deck. Steering proposals
// are separated from integration and cannot teleport navigation agents.
void avoid(vector<Walker>& group){
    if(group.size()<2)return;
    RVO::RVOSimulator sim(.08f,3.5f,8,.74f,.52f,.385f,3.5f);
    for(auto& w:group){
        size_t i=sim.addAgent({w.p.x,w.p.z});
        sim.setAgentVelocity(i,{w.velocity.x,w.velocity.z});
        sim.setAgentPrefVelocity(i,{w.preferred.x,w.preferred.z});
    }
    sim.doStep();
    for(size_t i=0;i<group.size();i++){
        auto v=sim.getAgentVelocity(i);group[i].result={v.x(),0,v.y()};
    }
}
}
