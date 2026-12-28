// SPDX-License-Identifier: MIT
// Horizon integration in metric view space. Reconstruct a discontinuity-aware
// normal with the closest adjacent depth, then integrate two horizons per slice.
// No frame jitter or history. The asymmetric projection belongs to this eye.
Texture2D<float2> horizonBuffer:register(t26);
float3 shortSide(float3 p,float2 uv,float2 stepUV){
    float3 a=posAt(uv+stepUV)-p,b=p-posAt(uv-stepUV);
    return abs(a.z)<abs(b.z)?a:b;
}
float horizonTerm(float theta,float normalAngle){
    return .25*(cos(normalAngle)+2*theta*sin(normalAngle)-cos(2*theta-normalAngle));
}
float2 HorizonPS(Screen s):SV_Target{
    float2 uv=s.uv;
    float3 p=posAt(uv);
    if(p.z>38||p.z<.055)return float2(1,p.z);
    float3 a=shortSide(p,uv,float2(dx,0)),b=shortSide(p,uv,float2(0,dy));
    float3 crossNormal=cross(a,b);
    float3 n=crossNormal*rsqrt(max(1.e-20,dot(crossNormal,crossNormal)));
    float3 v=-normalize(p);
    if(dot(n,v)<.03)return float2(1,p.z);
    float radius=min(.66,.36*p.z);
    float sum=0;
    int sectors=highQuality?4:2;
    int steps=highQuality?4:3;
    [loop]for(int j=0;j<sectors;j++){
        float phi=(j+.125)*3.14159265/sectors;
        float2 dir=float2(cos(phi),sin(phi));
        float3 side=normalize(cross(v,float3(dir,0)));
        float3 tangent=cross(side,v);
        float3 nn=n-side*dot(n,side);
        float weight=length(nn);
        float beta=atan2(dot(nn,tangent),max(.00001,dot(nn,v)));
        float2 angles=float2(beta+1.5707963,1.5707963-beta);
        float2 distUV=dir*float2(1,-1)*radius/(p.z*(frustum.yw-frustum.xz));
        [unroll]for(int k=0;k<2;k++){
            float signDir=k==0?1:-1;
            float horizon=cos(angles[k]);
            [loop]for(int i=1;i<=steps;i++){
                float t=float(i)/steps;
                float2 at=uv+distUV*(signDir*t*t);
                if(any(at<0)||any(at>1))continue;
                float3 d=posAt(at)-p;
                float sq=dot(d,d);
                if(sq<1.e-8)continue;
                float c=dot(d,v)*rsqrt(sq)-.035;
                horizon=max(horizon,lerp(c,horizon,smoothstep(.23,1,sq/(radius*radius))));
            }
            angles[k]=acos(clamp(horizon,-1,1));
        }
        sum+=weight*(horizonTerm(angles.x,beta)+horizonTerm(-angles.y,beta));
    }
    float visibility=saturate(sum/sectors);
    return float2(lerp(.4+.6*visibility,1,smoothstep(24,38,p.z)),p.z);
}
float ambientVisibility(float2 uv){
    float z=viewZ(uv),total=0,weight=0;
    [unroll]for(uint k=0;k<4;k++){
        float2 tap=uv+(float2(k&1,k>>1)-.5)*float2(dx,dy)*2;
        float2 info=horizonBuffer.SampleLevel(nearestPoint,tap,0);
        float w=exp2(-abs(info.y-z)/(.009+.018*z));
        total+=w*info.x;weight+=w;
    }
    return (total+.01)/(weight+.01);
}
