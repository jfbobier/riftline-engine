// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
// Material IDs are shared with scene.hlsl. Colours are specified in sRGB.
enum Surface { Steel, Cement, Deck, Glass, Lamp, Flat, Paint, Rubber, Vapor, Mist, Alloy };
struct M {
    V c; float id, power;
    M(unsigned color,Surface type=Steel,float k=1):c(rgb(color)),id(float(type)),power(k){}
    M scaled(float k)const{M m=*this;m.c=m.c*k;return m;}
};
struct Vertex {V p,n,c;float mat,power,u,v;uint32_t tangent;};
struct Mesh {
    vector<Vertex> v;
    // Recording is opt-in. Dynamic geometry and one-off captures stay compact.
    struct TubeLod { UINT first,count,medium,midCount,farBase,farCount;float error; };
    bool recordLod=false;
    vector<TubeLod> tubes;
    vector<Vertex> coarse;
    Frame f;
    void tri(V a,V b,V c,V n,M m){
        // Keep the same texels on a moving object. Store the face tangent and
        // bitangent sign in four normalized bytes shared by all three corners.
        V axis=fabsf(dot(n,f.x))>.79f?f.z:f.x;
        V tx=norm(axis-n*dot(axis,n)),ty=cross(n,tx);
        V vertical=fabsf(dot(n,f.y))>.79f?f.z:f.y;
        bool flip=dot(ty,vertical)<0;
        if(flip)ty=-ty;
        auto pack=[](float x){return uint32_t(int(x*127.f))&255u;};
        uint32_t t=pack(tx.x)|(pack(tx.y)<<8)|(pack(tx.z)<<16)|(flip?0x81000000u:0x7f000000u);
        auto corner=[&](V p){V r=p-f.p;v.push_back({p,n,m.c,m.id,m.power,dot(r,tx),dot(r,ty),t});};
        corner(a);corner(b);corner(c);
    }
    void quad(V a,V b,V c,V d,V n,M m){
        tri(a,b,c,n,m);tri(c,d,a,n,m);
    }
    void box(V center,V size,M m){
        auto face=[&](V n,V a,V b){
            V p=f.pt(center)+n;
            quad(p-a-b,p+a-b,p+a+b,p-a+b,norm(n),m);
        };
        V x=f.x*(size.x*.5f),y=f.y*(size.y*.5f),z=f.z*(size.z*.5f);
        face(z,x,y);face(-z,y,x);face(x,y,z);face(-x,z,y);face(y,z,x);face(-y,x,z);
    }
    // Extruded eight-sided plates with an optional machined bevel along the rim.
    void plate(V center,V size,float cut,M m,float bevel=0){
        float x=size.x*.5f,y=size.y*.5f,z=size.z*.5f;
        cut=min(cut,min(x,y)*.99f);
        float e=min({bevel,x*.4f,y*.4f,z*.8f});
        V a[8]={{-x+cut,-y},{x-cut,-y},{x,-y+cut},{x,y-cut},
                {x-cut,y},{-x+cut,y},{-x,y-cut},{-x,-y+cut}};
        for(int i=0;i<8;i++){
            V b=a[i],c=a[(i+1)%8];
            V q=f.pt(center+b),r=f.pt(center+c),n=norm(cross(r-q,f.z));
            quad(q-f.z*(z-e),r-f.z*(z-e),r+f.z*(z-e),q+f.z*(z-e),n,m);
            for(float sign:{-1.f,1.f}){
                V k=f.z*sign,top=f.pt(center)+k*z;
                V u=top+f.dir({b.x*(1-e/x),b.y*(1-e/y)}),w=top+f.dir({c.x*(1-e/x),c.y*(1-e/y)});
                tri(top,u,w,k,m);
                if(e>0)quad(q+k*(z-e),r+k*(z-e),w,u,norm(n+k),m.scaled(1.13f));
            }
        }
    }
    void tube(V a,V b,float radius,M m,int sides=10,float endRadius=-1){
        const UINT base=UINT(v.size());
        V start=f.pt(a),end=f.pt(b);
        Frame axis=facing(start,end-start);
        auto dir=[&](int i){float t=2*pi*i/sides;return axis.x*cosf(t)+axis.y*sinf(t);};
        if(endRadius<0)endRadius=radius;
        V u=dir(0);
        for(int i=1;i<=sides;i++){
            V w=dir(i);
            V p=start+u*radius,q=start+w*radius,r=end+w*endRadius,s=end+u*endRadius;
            quad(p,q,r,s,norm(cross(q-p,s-p)),m);
            tri(start,q,p,-axis.z,m);tri(end,s,r,axis.z,m);
            u=w;
        }
        if(recordLod&&sides>=8&&sides<=32){
            Mesh alt;alt.f=f;
            int mid=max(6,sides*2/3);
            alt.tube(a,b,radius,m,mid,endRadius);
            auto offset=UINT(coarse.size()),mcount=UINT(alt.v.size());
            alt.tube(a,b,radius,m,4,endRadius);
            tubes.push_back({base,UINT(v.size()-base),offset,mcount,offset+mcount,
                UINT(alt.v.size()-mcount),max(radius,endRadius)});
            coarse.insert(coarse.end(),alt.v.begin(),alt.v.end());
        }
    }
    void beam(V a,V b,float w,float h,M m){
        Frame save=f;
        f=facing(f.pt((a+b)*.5f),f.dir(b-a));
        box({},{w,h,length(b-a)},m);f=save;
    }
    void cable(V a,V b,float sag,float w,M m,int n=14){
        V p=a;
        for(int i=1;i<=n;i++){
            float t=float(i)/n;
            V q=lerp(a,b,t)-Y*(4*t*(1-t)*sag);
            beam(p,q,w,w,m); p=q;
        }
    }
    static const char *glyph(char c){
        switch(c){
        case '0':return "103041453616050110 0541";
        case '1':return "012026 0646";
        case '2':return "0110304142050646";
        case '3':return "003041423323 3344453606";
        case '4':return "300444 3036";
        case '5':return "4000033344453606";
        case '6':return "40100105163645443303";
        case '7':return "004016";
        case '8':return "103041423313020110 1304051636454433";
        case '9':return "063645411001021343";
        case 'A':return "060110304146 0343";
        case 'B':return "06003041423303 3344453606";
        case 'C':return "401001051646";
        case 'D':return "06003041453606";
        case 'E':return "40000646 0333";
        case 'F':return "400006 0333";
        case 'G':return "4010010516464323";
        case 'H':return "0006 4046 0343";
        case 'I':return "0040 2026 0646";
        case 'J':return "004045361605";
        case 'K':return "0006 400346";
        case 'L':return "000646";
        case 'M':return "0600234046";
        case 'N':return "06004640";
        case 'O':return "103041453616050110";
        case 'P':return "06003041423303";
        case 'Q':return "103041453616050110 2446";
        case 'R':return "06003041423303 2346";
        case 'S':return "40100102133344453606";
        case 'T':return "0040 2026";
        case 'U':return "000516364540";
        case 'V':return "002640";
        case 'W':return "0006234640";
        case 'X':return "0046 4006";
        case 'Y':return "002340 2326";
        case 'Z':return "00400646";
        case '/':return "0640";
        case '+':return "2125 0343";
        case '-':return "0343";
        case '.':return "2526";
        case '>':return "004306";
        case ',':return "2516";
        case '?':return "01103041422324 2526";
        case '!':return "2024 2526";
        case 39:return "2021";
        default:return "";
        }
    }
    // Single-stroke industrial lettering, without a platform font dependency.
    void text(V base,const string& s,float height,M m,float weight=.122f,bool centered=false){
        float u=height/6, stroke=height*weight*.5f;
        if(centered)base.x-=(s.size()*6.4f-2.4f)*u*.5f;
        for(char ch:s){
            const char *a=glyph(ch);
            bool fresh=true;V last{};
            while(*a){
                if(*a==' '){fresh=true;++a;continue;}
                V pos=base+V{float(a[0]-'0'),float('6'-a[1])}*u; a+=2;
                if(!fresh && length(pos-last)>.000001f){
                    V dir=norm(pos-last),w=cross(Z,dir)*stroke,e=dir*stroke*.64f;
                    quad(f.pt(last-e-w),f.pt(pos+e-w),f.pt(pos+e+w),f.pt(last-e+w),f.z,m);
                }
                last=pos;fresh=false;
            }
            base.x+=u*6.4f;
        }
    }
};
