#define SUN_COMPUTE
#include "direct.hlsli"
RaytracingAccelerationStructure city : register(t0);
RWTexture2D<float4> sunlight : register(u0);
static const uint opaque=RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES;
static const float3 sun=normalize(float3(-.52,1,.38));
bool blocked(float3 p,float3 dir,float reach) {
    RayDesc ray={p,.009,dir,reach};
    RayQuery<opaque|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
    q.TraceRayInline(city,RAY_FLAG_NONE,255,ray);
    while (q.Proceed()) {}
    return q.CommittedStatus()==COMMITTED_TRIANGLE_HIT;
}
float penumbra(float3 p) {
    // Fixed disk quadrature in world space avoids temporal grain on statues,
    // rooflines and units at rest. Blockers nearer the ground have harder edges.
    static const float2 disk[8]={float2(-.51,.27),float2(.41,-.38),float2(.45,.62),float2(-.54,-.64),
                               float2(-.12,.93),float2(.95,.03),float2(-.92,-.08),float2(.14,-.88)};
    float3 u=normalize(float3(1,.52,0));
    float3 v=cross(sun,u);
    float count=0;
    [loop] for(uint i=0;i<rayCount;i++) {
        float3 d=sun+.072*(u*disk[i].x+v*disk[i].y);
        count+=blocked(p,d,68.)?1.:0.;
    }
    float coverage=count/max(1u,rayCount);
    // Smooth the penumbra without paying for additional occlusion rays.
    return lerp(coverage,smoothstep(0.,1.,coverage),.48);
}
// Trace towards each burning center, then gather light returned by nearby
// geometry. Only the small volume around active explosions uses extra rays.
float reflectedFlash(float3 p,float4 src,float3 dir,float reach) {
    RayDesc bounce={p,.033,dir,reach};
    RayQuery<opaque> ray;
    ray.TraceRayInline(city,RAY_FLAG_NONE,255,bounce);
    while (ray.Proceed()) {}
    if (ray.CommittedStatus()!=COMMITTED_TRIANGLE_HIT) return 0;
    float t=ray.CommittedRayT();
    float3 wall=p+dir*(t-.024);
    float3 toSource=src.xyz-wall;
    float d2=dot(toSource,toSource)+.001;
    float gain=sourcePower(src,d2)*(1.-t/reach);
    if (gain<.002 || blocked(wall,toSource*rsqrt(d2),max(.015,sqrt(d2)-.09))) return 0;
    return gain*.12;
}
float flashRays(float3 p) {
    float energy=0,shadow=0,indirect=0;
    [loop] for (uint j=0;j<flashCount;j++) {
        float4 src=sources[j];
        float3 v=src.xyz-p;
        float d2=dot(v,v)+.001;
        float strength=sourcePower(src,d2);
        if (strength<.002) continue;
        energy+=strength;
        if (blocked(p,v*rsqrt(d2),max(.015,sqrt(d2)-.14))) shadow+=strength;
        float3 axis=normalize(float3(v.z+.01,.001,-v.x));
        float reach=src.w<0?10.:4.8;
        indirect+=reflectedFlash(p,src,normalize(axis+float3(0,.35,0)),reach);
        indirect+=reflectedFlash(p,src,normalize(-axis+float3(0,.35,0)),reach);
    }
    return indirect-.86*shadow/max(.05,energy);
}
[numthreads(8,8,1)]
void TraceSun(uint3 id : SV_DispatchThreadID) {
    // Preserve the full-grid ray origins when skipping the opaque header.
    id.y+=uint(groundZ.w);
    float2 uv=(float2(id.xy)+.5)*traceStep;
    if (any(uv>=1)) return;
    float3 uvw=float3(uv,1);
    float3 ground=float3(dot(uvw,groundX.xyz),.0,dot(uvw,groundZ.xyz));
    if (any(abs(ground.xz)>150)) {sunlight[id.xy]=0;return;}
    // Shoot along the orthographic camera ray to recover the foremost surface,
    // including moving soldiers, vehicle hulls, roofs and animated craft.
    float3 eye=toEye.xyz;
    float dist=65./max(eye.y,.10);
    RayDesc view={ground+eye*dist,0.,-eye,dist};
    RayQuery<opaque> hit;
    hit.TraceRayInline(city,RAY_FLAG_NONE,255,view);
    while (hit.Proceed()) {}
    bool surface=hit.CommittedStatus()==COMMITTED_TRIANGLE_HIT;
    float3 p=ground;
    if (surface) p+=eye*(dist-hit.CommittedRayT());
    float3 start=p+eye*.020;
    float dark=rayCount?penumbra(start):0;
    float hot=(directFlags&256u) && flashCount?flashRays(start):0.;
    // The reflected eye ray tests the actual surface visible in the puddle.
    // Its travel distance controls the contrast of the reflected paint layer.
    float spec=0;
    if ((directFlags & (4u|128u)) && p.y<.09) {
        float3 reflected=float3(-eye.x,eye.y,-eye.z);
        RayDesc glossy={ground+float3(0,.012,0),.01,reflected,58.};
        RayQuery<opaque> q;
        q.TraceRayInline(city,RAY_FLAG_NONE,255,glossy);
        while (q.Proceed()) {}
        if (q.CommittedStatus()==COMMITTED_TRIANGLE_HIT)
            spec=rcp(1.+.084*q.CommittedRayT());
    }
    sunlight[id.xy]=float4(dark,p.y,hot,spec);
}
