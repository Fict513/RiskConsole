// The plume shares the city's orthographic view and reads its opaque depth.
// Each instance is either a view-facing volume slice or a ring on the ground.
struct Puff {
    float4 sphere;
    float4 surface;  // heat, opacity, shape, seed
    float4 shape;    // aspect, roll, sorting depth, elevation bias
};
cbuffer Plume : register(b0) {
    float4 axisX,axisY,axisZ,side,up,phase;
    Puff puffs[256];
};
Texture3D<float> turbulence : register(t0);
SamplerState linearWrap : register(s0);

struct Slice {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation float4 surface : TEXCOORD1;
    nointerpolation float2 age : TEXCOORD2;
};
Slice PlumeVS(uint vertex : SV_VertexID,uint instance : SV_InstanceID) {
    Puff p=puffs[instance];
    float2 v=float2((vertex==1 || vertex==3 || vertex==4)?1:-1,
                    (vertex==2 || vertex==4 || vertex==5)?1:-1);
    float2 d=v*p.sphere.w;
    d.y*=p.shape.x;
    float sn,cs;
    sincos(p.shape.y,sn,cs);
    d=float2(cs*d.x-sn*d.y,sn*d.x+cs*d.y);
    float3 offset=p.surface.z==2 ? float3(d.x,0,d.y) : side.xyz*d.x+up.xyz*d.y;
    float4 world=float4(p.sphere.xyz+offset,1);
    Slice o;
    o.pos=float4(dot(axisX,world),dot(axisY,world),dot(axisZ,world)-p.shape.w/512,1);
    o.uv=v;
    o.surface=p.surface;
    o.age=phase.xy;
    return o;
}

// Seamless, advected 3D value noise. All scales share one small immutable tile.
float billow(float3 p) {
    return .49*turbulence.SampleLevel(linearWrap,p,0)
          +.27*turbulence.SampleLevel(linearWrap,p.yzx*2.13,0)
          +.15*turbulence.SampleLevel(linearWrap,p.zxy*4.31,0)
          +.09*turbulence.SampleLevel(linearWrap,p*9.37,0);
}

[earlydepthstencil]
float4 PlumePS(Slice i) : SV_Target {
    float2 v=i.uv;
    float q=dot(v,v);
    if (q>=1) return 0;
    float t=i.age.x,heat=i.surface.x,a=i.surface.y,type=i.surface.z,seed=i.surface.w;
    float r=sqrt(q);
    [branch] if (type==1) {
        // Luminous haze is deliberately premultiplied with a low extinction.
        float f=saturate(1-r);
        f=f*f*a;
        return float4(lerp(float3(1.18,.31,.045),float3(1.5,1.18,.62),heat)*f,.19*f);
    }
    [branch] if (type==2) {
        float noise=turbulence.SampleLevel(linearWrap,float3(v*.68,t*.16),0);
        float edge=r+.023*(noise-.5);
        float band=1-smoothstep(.002,.036,abs(edge-.88));
        float inner=smoothstep(.56,.86,edge)*(1-smoothstep(.86,.94,edge));
        float f=a*(band*.66+inner*.28)*(noise+.55);
        return float4(lerp(float3(.95,.84,.73),float3(1.65,1.07,.51),heat)*f,f*.55);
    }
    [branch] if (type==3) {
        float f=(1-q)*(1-q)*a;
        return float4(float3(1.45,.76,.21)*f,.56*f);
    }
    // Sample along a rounded shell, with faster fine eddies at its edges.
    float z=sqrt(saturate(1-q));
    float3 pos=float3(v,z*.76)*.105+float3(seed,seed*.19-t*.112,seed*.33+t*.067);
    float n=billow(pos);
    float d=r+.36*(n-.5);
    float soft=type==4?.48:.65;
    float f=(1-smoothstep(soft,.97,d))*(1-smoothstep(.88,1,r));
    float diffuse=saturate(dot(float3(v,z),float3(-.36,.74,.55))*.57+.39);
    float light=saturate(diffuse*.62+(n-.37)*1.24+.09);
    float3 smoke=lerp(float3(.105,.091,.10),float3(.79,.75,.69),light);
    if (type==4) smoke=lerp(smoke,float3(.69,.63,.54),.33);
    float fuel=saturate(heat*1.29-.39*n-.27*v.y+.13*z-.1);
    float3 hot=lerp(float3(.69,.115,.019),float3(1.38,.52,.075),smoothstep(.16,.64,fuel));
    hot=lerp(hot,float3(1.7,1.42,.87),smoothstep(.55,.92,fuel));
    float3 color=lerp(smoke,hot,smoothstep(.02,.55,fuel)*saturate(heat*4));
    color+=heat*float3(.32,.15,.04)*(1-z);
    float opacity=saturate(a*f*(.79+.46*n));
    return float4(color*opacity,opacity);
}
