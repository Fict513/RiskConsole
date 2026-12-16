// World-space light cache. The first 1024 rows cover the XZ plane, the rest
// follow the indexed mesh order used by CityVS. RGB is diffuse bounce, A is AO.
struct Point {float3 position; float3 normal; uint albedo;};
RaytracingAccelerationStructure scene : register(t0);
StructuredBuffer<Point> points : register(t1);
ByteAddressBuffer triangles : register(t2);
RWByteAddressBuffer outputLight : register(u0);
cbuffer Limits : register(b0) {uint vertexCount;uint dusk;};
static const uint size=1024;
static const uint mask=RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES;
static const float3 sun=normalize(float3(-.52,1,.38));

float3 diffuse(uint rgb) {
    float3 c=float3((rgb>>16)&255,(rgb>>8)&255,rgb&255)/255.;
    return lerp(float3(.26,.275,.285),c*c,.64);
}
float sunVisibility(float3 position) {
    RayDesc ray={position,.012,sun,34.0};
    RayQuery<mask | RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
    q.TraceRayInline(scene,RAY_FLAG_NONE,255,ray);
    while (q.Proceed()) {}
    return q.CommittedStatus()==COMMITTED_NOTHING ? 1.0 : 0.0;
}

[numthreads(8,8,1)]
void TraceLighting(uint3 id : SV_DispatchThreadID) {
    uint address=id.y*size+id.x;
    bool ground=id.y<size;
    uint index=address-size*size;
    if (!ground && index>=vertexCount) return;
    float2 xz=(float2(id.xy)+.5)*(240.0/size)-120.0;
    float3 origin=float3(xz.x,0,xz.y);
    float3 normal=float3(0,1,0);
    uint baseColor=0x8b97a0;
    if (!ground) {
        Point vertex=points[index];
        origin=vertex.position;
        normal=dot(vertex.normal,vertex.normal)>.00001 ? normalize(vertex.normal) : float3(0,1,0);
        baseColor=vertex.albedo;
    }
    origin+=normal*.024;
    origin.y=max(.028,origin.y);
    float3 tangent=normalize(cross(abs(normal.y)>.8?float3(1,0,0):float3(0,1,0),normal));
    float3 bitangent=cross(normal,tangent);
    float3 energy=0;
    float ao=0;
    uint samples=ground?16:36;
    // Deterministic cosine-weighted hemisphere. No temporal noise when moving the camera.
    float angle=ground ? frac(dot(floor(xz*4),float2(.75487766,.56984029)))*6.2831853 : .72;
    [loop] for (uint k=0;k<samples;k++) {
        float sine,cosine;
        sincos(angle+k*2.39996323,sine,cosine);
        float r2=(k+.5)/samples;
        float3 direction=(cosine*tangent+sine*bitangent)*sqrt(r2)+normal*sqrt(1-r2);
        float plane=direction.y<-.0001 ? -origin.y/direction.y : 100;
        RayDesc ray={origin,.009,direction,min(plane,22.)};
        RayQuery<mask> query;
        query.TraceRayInline(scene,RAY_FLAG_NONE,255,ray);
        while (query.Proceed()) {}
        float3 n=float3(0,1,0);
        float distance=plane;
        float3 color=diffuse(baseColor)*.85;
        if (query.CommittedStatus()==COMMITTED_TRIANGLE_HIT) {
            distance=query.CommittedRayT();
            uint3 tri=triangles.Load3(query.CommittedPrimitiveIndex()*12);
            Point a=points[tri.x];
            float3 v=cross(points[tri.y].position-a.position,points[tri.z].position-a.position);
            n=v*rsqrt(max(dot(v,v),1.e-16));
            if (dot(n,direction)>0) n=-n;
            color=diffuse(a.albedo);
        } else if (plane>22.) continue;
        // At the first diffuse hit, trace towards the key light before
        // returning its reflected radiance. Ambient occlusion uses a shorter radius.
        float3 p=origin+direction*distance+n*.021;
        float direct=saturate(dot(n,sun));
        if (direct>0) direct*=sunVisibility(p);
        float3 incident=float3(.37,.465,.57)*(.65+.35*n.y)+float3(1.68,1.52,1.30)*direct;
        float3 radiance=color*incident;
        if (dusk) {
            // Farther than a window spacing, use area-averaged facade emission.
            radiance=color*(float3(.17,.245,.49)+float3(.83,.36,.17)*direct);
            radiance+=float3(.24,.123,.037)*saturate(1-abs(n.y)*1.7);
        }
        energy+=radiance*(1.-smoothstep(10.,22.,distance));
        ao+=1.-smoothstep(0.,3.6,distance);
    }
    uint4 result=uint4(saturate(float4(energy*2.,ao)/samples)*255.+.5);
    outputLight.Store(address*4,result.x|(result.y<<8)|(result.z<<16)|(result.w<<24));
}
