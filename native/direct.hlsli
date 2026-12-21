cbuffer DirectLight : register(b1) {
    float4 groundX,groundZ; // inverse board transform at world y = 0
    float4 toEye;           // direction and rain amount
    float2 pixelSize; uint rayCount, directFlags;
    float2 traceStep; float unitsPerTexel; uint flashCount;
    float4 sources[8];      // world-space points and power
};
// A compact support radius lets the ray pass skip pixels outside the blast
// and avoids flickering when the short-lived point lights disappear.
float sourcePower(float4 src,float dist2) {
    float inv=src.w<0?.00115:.014;
    float r=dist2*inv;
    float fade=saturate(1-r);
    return abs(src.w)*fade*fade/(1+2.4*r);
}
#ifndef SUN_COMPUTE
Texture2D<float4> directMap : register(t5);
SamplerState lightFilter : register(s2);
float4 surfaceLight(float2 pos,float y) {
    // Keep a foreground silhouette from leaking darkness onto a different
    // receiver at a depth break. Hardware filtering integrates the soft edge.
    float4 m=directMap.SampleLevel(lightFilter,pos*pixelSize,0);
    float confidence=1-smoothstep(.11+unitsPerTexel,.48+3*unitsPerTexel,abs(m.y-y));
    m.rb*=confidence;
    return m;
}
float3 illuminate(float3 base,float3 p,float3 n,float2 pixel,float strength) {
    float4 light=0;
    [branch] if ((directFlags&512u)!=0) {
        light=surfaceLight(pixel,p.y);
        float shadow=light.r*strength;
        float3 tint=(directFlags&16u)?float3(.89,.79,.60):float3(1.,.94,.84);
        base*=1-shadow*tint;
    }
    [branch] if (flashCount>0) {
        float direct=0;
        [loop] for(uint j=0;j<flashCount;j++) {
            float3 v=sources[j].xyz-p;
            float d=dot(v,v)+.002;
            float facing=saturate(dot(n,v)*rsqrt(d));
            direct+=sourcePower(sources[j],d)*(.23+.77*facing);
        }
        // B stores signed illumination after the visibility and bounce rays.
        float warm=max(0.,direct*(1+min(light.b,0.))+max(light.b,0.));
        base+=float3(1.,.467,.13)*warm*(.45+.54*base);
    }
    return base;
}
#endif
