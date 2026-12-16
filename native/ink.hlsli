// BGRA artwork is stored as six separate mipmapped array slices.
Texture2DArray<float4> printed : register(t3);
SamplerState printSampler : register(s1);
static const float3 nib=float3(.049,.061,.061);
static const float3 ivory=float3(1,.86,.58);
float valueOf(float3 color) { return dot(color,float3(.26,.63,.11)); }

// Broken diagonal pen strokes are registered in city or face space. Fade
// each frequency independently before its spacing falls below three pixels.
float strokes(float2 p,float scale) {
    float drift=.078*sin(11.*p.x+4.*p.y)+.04*sin(21.*p.y);
    float2 spacing=abs(frac(float2(p.x*.81+p.y,p.x-p.y*.77)*float2(5.,8.)+drift)-.5);
    float2 ink=(1-smoothstep(.018,.18,spacing))*smoothstep(float2(14.,24.),float2(31.,46.),scale);
    return ink.x+.58*ink.y*(1-ink.x);
}

// Two warm stock colors and a cool ink band. Preserve the hue of paint
// and masonry between bands, including on surfaces facing away from the sun.
float3 printLight(float key,float up) {
    float mid=smoothstep(.07,.27,key),sun=smoothstep(.56,.71,key);
    return float3(.46,.55,.63)+mid*float3(.39,.31,.20)+sun*float3(.32,.245,.15)+up*.082;
}
