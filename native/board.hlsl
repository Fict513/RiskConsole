// The two map images are additive. District fills and contour strokes use
// premultiplied source-over blending in the same sample buffer.
cbuffer Board : register(b0) {
    float4 clipTransform;
    float4 crossTransform;
    float4 textureTransform;
    float4 colors[256];
    uint4 lighting;
    float4 atlas;
};

struct Vertex {
    float2 location : POSITION;
    uint layer : LAYER;
    uint image : IMAGE;
    float2 normal : EXTRUSION;
};

struct Surface {
    float4 position : SV_Position;
#ifdef MAP_WORLD
    centroid float2 uv : TEXCOORD0;
#else
    sample float2 uv : TEXCOORD0;
#endif
    nointerpolation float4 color : COLOR0;
    nointerpolation uint image : TEXCOORD1;
    float2 world : TEXCOORD2;
    nointerpolation uint layer : LAYER;
    float2 offset : TEXCOORD3;
};

Surface BoardVS(Vertex v) {
    Surface output;
    float2 p = v.location + v.normal * crossTransform.z;
    output.position = float4(p * clipTransform.xy + p.yx * crossTransform.xy + clipTransform.zw, 0, 1);
    output.uv = v.location * textureTransform.xy + textureTransform.zw;
    output.color = colors[v.layer];
    output.image = v.image;
    output.world=v.location;
    output.layer=v.layer;
    output.offset=v.normal;
    return output;
}

Texture2D backdrop : register(t0);
Texture2D streets : register(t1);
Texture2D indirect : register(t2);
SamplerState mapSampler : register(s0);

#ifdef MAP_WORLD
#include "ink.hlsli"
#include "direct.hlsli"
// Fixed to the paving, so stains turn with a borough and stay put on replay.
float aggregate(float2 p) {
    float2 cell=floor(p);
    // Independent lattice values prevent the grass from forming a regular
    // checker pattern at the shallow street camera angle.
    uint2 q=asuint((int2)cell);
    uint4 bits=q.x*0x85ebca6bu+q.y*0xc2b2ae35u+uint4(0,0x85ebca6bu,0xc2b2ae35u,0x489e78a0u);
    bits=(bits^(bits>>16))*0x7feb352du;
    float4 values=(bits^(bits>>15))*(1./4294967296.);
    float2 f=frac(p);
    f=f*f*(3-2*f);
    return lerp(lerp(values.x,values.y,f.x),lerp(values.z,values.w,f.x),f.y);
}
#include "paving.hlsli"
#endif

float4 BoardPS(Surface input) : SV_Target {
    if (input.image == 0) {
        float4 c=input.color;
#ifdef MAP_WORLD
        if (input.layer>=lighting.y && input.layer<lighting.z) {
            float2 p=input.world;
            float wash=aggregate(p*.48);
            float grain=aggregate(p*1.57);
            float scale=1/max(length(ddx(p)),.0001);
            float2 stone=float2(dot(p,float2(.93,.37)),dot(p,float2(-.37,.93)));
            float3 cobble=printed.SampleLevel(printSampler,float3(stone*.216+.067*wash,5),
                                              log2(512./(4.6*scale))-.33).rgb;
            float3 earth=lerp(cobble,float3(.39,.39,.20),.49*smoothstep(.63,.86,wash));
            float tone=valueOf(earth);
            float3 stain=lerp(c.rgb*(.36+.88*tone),earth,.22+.17*smoothstep(8.,25.,scale));
            c.rgb=stain*(.79+.19*wash+.17*grain);
            c.rgb=lerp(c.rgb,nib,.26*strokes(p,scale)*(1-wash));
            c.rgb=streetSurface(c.rgb,p,scale,cobble,wash,grain,input.position.xy);
        } else if (input.layer>=lighting.w && input.layer<lighting.w+lighting.z-lighting.y) {
            // Hairline ochre alongside a heavier dry ink border. Sampling
            // the interpolated extrusion keeps both on the surveyed edge.
            float fleck=aggregate(input.world*4.2);
            float outer=smoothstep(.46,.93,length(input.offset)+.29*(fleck-.5));
            c.rgb=lerp(nib*.72,ivory,outer*(.29+.45*fleck));
            if (lighting.x&16u) c.rgb*=float3(.66,.63,.73);
        } else if (input.layer>=lighting.w+lighting.z-lighting.y) {
            // Port Meridian has vector bridges and piers in place of the
            // street layer. Flecks of ochre break up their solid spans.
            float scuff=aggregate(input.world*5.6);
            c.rgb*=.71+.34*scuff;
            if (lighting.x&16u) c.rgb*=float3(.55,.62,.81);
        }
#endif
        if ((lighting.x&16u)!=0 && input.layer>=lighting.y && input.layer<lighting.z)
            c.rgb=c.rgb*float3(.46,.49,.66)+float3(.016,.021,.055);
        if ((lighting.x&3u)!=0 && input.layer>=lighting.y && input.layer<lighting.z) {
            float2 uv=(input.world+120.)*atlas.xy;
            // Leave the last ground row clear of the vertex records below it.
            float4 light=indirect.SampleLevel(mapSampler,clamp(uv,atlas.zw,atlas.xy*240.-atlas.zw),0);
            if (lighting.x&1u) c.rgb+=light.rgb*(.12+.27*c.rgb);
            if (lighting.x&2u) c.rgb*=1-.36*light.a;
        }
#ifdef MAP_WORLD
        if (input.layer>=lighting.y && input.layer<lighting.z)
            c.rgb=illuminate(c.rgb,float3(input.world.x,0,input.world.y),float3(0,1,0),input.position.xy,.54);
#endif
        return c;
    }

    // In 3D use standard MSAA with one texture evaluation per covered pixel.
    // The flat map retains per-sample texture filtering on street details.
    float2 dx = ddx(input.uv) * exp2(-0.65);
    float2 dy = ddy(input.uv) * exp2(-0.65);
    float3 rgb;
    [branch] if (input.image == 1) {
        rgb = backdrop.SampleGrad(mapSampler, input.uv, dx, dy).rgb;
#ifdef MAP_WORLD
        // The survey outside the playable footprint is etched in sea glass.
        rgb=dot(rgb,float3(.20,.60,.20))*float3(.55,.88,.76);
#endif
    } else {
        rgb=streets.SampleGrad(mapSampler, input.uv, dx, dy).rgb;
#ifdef MAP_WORLD
        // Keep a faint trace of the old city survey beneath the new lanes.
        rgb*=float3(.104,.093,.071);
#endif
    }
    if ((lighting.x&16u)!=0) rgb*=input.image==1?float3(.4,.59,.85):float3(1.21,.79,.39);
    return float4(rgb * input.color.a, 0);
}
