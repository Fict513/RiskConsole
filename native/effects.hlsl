#include "direct.hlsli"
cbuffer Effects : register(b0) {
    float4 screen;         // reciprocal pixel size, pixels per city unit, sine of view tilt
    float4 inversePlane;   // screen to world rotation+scale
    float4 offset;         // world translation and DPI ratio
    float4 weather;        // elapsed seconds, precipitation strength
};
Texture2D<float4> source : register(t0);
SamplerState linearClamp : register(s0);

float4 ScreenVS(uint id : SV_VertexID) : SV_Position {
    return float4(id==2?3.:-1.,id==1?-3.:1.,0,1);
}

float noise2(float2 cell) {
    float3 p=frac(cell.xyx*float3(.1031,.1030,.0973));
    p+=dot(p,p.yzx+33.33);
    return frac((p.x+p.y)*p.z);
}
float swell(float2 p) {
    float2 a=floor(p),f=frac(p);
    f=f*f*(3-2*f);
    return lerp(lerp(noise2(a),noise2(a+float2(1,0)),f.x),
                lerp(noise2(a+float2(0,1)),noise2(a+1),f.x),f.y);
}
float chart(float2 world) {
    // Register survey lines to the water plane, with constant pixel weight.
    float2 unitsPerPixel=float2(length(float2(inversePlane.x,inversePlane.z)),
                                length(float2(inversePlane.y,inversePlane.w)));
    float2 d=abs(frac(world/12.5+.5)-.5)*12.5/(unitsPerPixel*offset.z);
    float rule=1-smoothstep(.0,.95,min(d.x,d.y));
    float crosshair=1-smoothstep(2.7,4.3,max(d.x,d.y));
    return rule*(.047+.135*crosshair);
}
float4 WaterPS(float4 position : SV_Position) : SV_Target {
    // Only the uncovered water receives the mirrored scene. District polygons
    // and bridge details are drawn over this pass at the original MSAA rate.
    float2 world=position.x*inversePlane.xy+position.y*inversePlane.zw+offset.xy;
    float time=weather.x;
    float2 wind=float2(world.x+.25*world.y,world.y-.25*world.x);
    float current=swell(wind*float2(.14,.39)+float2(.085,-.16)*time);
    float wave=swell(wind*float2(.46,1.6)+float2(-.16,.68)*time+current);
    float detail=smoothstep(4.,13.,screen.z);
    float chop=swell(wind*float2(1.8,3.1)+float2(.3,-.85)*time+wave);
    float ripple=sin(wind.y*3.9+current*4.+wave*3.-1.52*time)*.51
                 +(wave-.5)*.72+((chop-.5)*.52+sin(world.y*9.3-world.x*2.1+time*2.1)*.17)*detail;
    float rings=0;
    if (weather.y>0) {
        float2 grid=float2(world.x*.81+world.y*.32,world.y*.81-world.x*.32);
        float seed=noise2(floor(grid));
        float cycle=time*(.89+.64*seed)+seed*9.;
        float t=frac(cycle);
        float pick=noise2(floor(grid)+floor(cycle)*.73);
        float2 center=.5+.43*(float2(pick,frac(pick*27.))-.5);
        float d=length(frac(grid)-center);
        rings=(1-smoothstep(.006,.065,abs(d-.26*t)))*(1-t)*weather.y*smoothstep(4.,16.,screen.z)
            *smoothstep(0.,.12,t)*smoothstep(.17,.74,frac(pick*71.));
        ripple+=rings*.81;
    }
    float2 frame=position.xy*screen.xy;
    float2 uv=frame+float2(ripple*.35,ripple)*min(screen.z*.135,4.)*screen.xy;
    // The same three taps widen across a rough wave front. Let the
    // sharpest reflection survive near the crest even in heavy rain.
    float rough=saturate(.29+.32*abs(ripple)+weather.y*.34+.12*(1-detail));
    float2 dv=float2(.14+.33*wave,.79+1.06*rough)*screen.xy*offset.z;
    float4 reflection=source.SampleLevel(linearClamp,uv,0)*.52;
    reflection+=source.SampleLevel(linearClamp,uv+dv,0)*.24;
    reflection+=source.SampleLevel(linearClamp,uv-dv,0)*.24;
    float fresnel=smoothstep(.04,.87,screen.w);
    float facet=saturate(fresnel+.12*ripple-.18*rings);
    float strength=reflection.a*(.24+.42*facet+.13*offset.w)*(1-.18*rough);
    if (directFlags&512u) strength*=.48+.83*directMap.SampleLevel(lightFilter,uv,0).a;
    // Use the mirrored windows themselves for fragmented amber trails.
    float lamps=smoothstep(.18,.65,reflection.r-reflection.b)*offset.w;
    float3 reflected=reflection.rgb*float3(.76,.89,.98)+float3(.02,.046,.062);
    reflected+=float3(.54,.24,.07)*lamps*(.5+wave);
    strength=saturate(strength+.16*lamps);
    // A hazy horizon and broken highlights, warmer in the late light.
    float sky=(1-frame.y)*fresnel;
    float sheen=.36*current+.20*wave+.12*ripple+.56*sky;
    // Interlocking bands of teal wash, interrupted by broken pen strokes
    // on the crests. The water moves underneath the fixed chart grid.
    float bands=.38*smoothstep(.14,.22,sheen)+.39*smoothstep(.35,.42,sheen)
                +.23*smoothstep(.61,.69,sheen);
    float3 seawater=float3(.036,.094,.112)+float3(.136,.29,.27)*lerp(sheen,bands,.57);
    float cut=1-smoothstep(.01,.13,abs(ripple+.32));
    seawater*=1-.28*cut*smoothstep(.31,.76,chop)*detail;
    seawater*=lerp(float3(1,1,1),float3(.48,.59,.77),offset.w);
    float path=frame.x-.36-.28*dot(normalize(inversePlane.xy),float2(-.52,.38));
    float sun=exp2(-62*path*path)*sky*(1-.85*weather.y);
    float3 gold=lerp(float3(1,.92,.71),float3(1,.47,.13),offset.w);
    float close=smoothstep(13.,60.,screen.z/offset.z);
    float3 glints=gold*sun*(.05+(.42-.26*close)*pow(saturate(.15+ripple),5.)*smoothstep(.18,.81,chop));
    float crest=smoothstep(.44,.61,ripple)*smoothstep(.43,.78,chop);
    float dry=swell(wind*float2(1.7,8.5)+float2(-.3,.68)*time);
    crest*=lerp(1.,.16+.84*smoothstep(.32,.72,dry),close);
    glints+=lerp(float3(.35,.49,.42),gold,sun)*crest*(.12+.25*detail);
    glints+=float3(.065,.137,.16)*rings;
    glints+=float3(.67,.90,.71)*chart(world);
    float opacity=.76*(1-strength);
    return float4(seawater*opacity+reflected*strength+glints,opacity+strength);
}

float3 sampleAt(float2 uv) {return source.SampleLevel(linearClamp,uv,0).rgb;}
float3 glow(float3 c) {
    float light=dot(c,float3(.2126,.7152,.0722));
    return c*smoothstep(.55,.93,light);
}
float drizzle(float2 p,float rate,float density) {
    p.x+=.23*p.y;
    float lane=floor(p.x/13.);
    float random=noise2(float2(lane,rate));
    p.y+=random*173.-weather.x*rate*(.83+.34*random);
    float2 grid=p/float2(13.,43.);
    float h=noise2(floor(grid));
    float2 q=frac(grid)-float2(.12+.76*frac(77.*h),.5);
    float streak=1-smoothstep(.0,.077,abs(q.x));
    streak*=1-smoothstep(.02,.23,abs(q.y));
    return streak*step(h,density)*(.5+frac(29.*h));
}
float4 FinishPS(float4 position : SV_Position) : SV_Target {
    float2 uv=position.xy*screen.xy;
    float3 base=sampleAt(uv);
    float2 dx=float2(screen.x,0),dy=float2(0,screen.y);
    float3 n=sampleAt(uv-dy),s=sampleAt(uv+dy),e=sampleAt(uv+dx),w=sampleAt(uv-dx);
    float3 local=(n+s+e+w)*.25;
    float3 bloom=glow(local)*.28;
    [unroll] for (int i=0;i<8;i++) {
        float a=2.399963*i;
        float2 taps=float2(cos(a),sin(a))*(2.2+i*.79)*offset.z*screen.xy;
        bloom+=glow(sampleAt(uv+taps))*.09;
    }
    // Ink the dark side of abrupt edges only. This catches irregular landmarks
    // and moving silhouettes that have no rectangular wall coordinates.
    float3 luma=float3(.26,.63,.11);
    float bright=max(max(dot(n,luma),dot(s,luma)),max(dot(w,luma),dot(e,luma)));
    float rim=bright-dot(base,luma);
    float stroke=smoothstep(.125,.38,rim)*smoothstep(5.,19.,screen.z/offset.z);
    float3 c=base+clamp((base-local)*.125,-.016,.016);
    float light=dot(c,float3(.2126,.7152,.0722));
    c=lerp(light.xxx,c,1.065);
    c+=.245*c*(1-c)*(2*c-1);
    c+=float3(.001,.011,.021)*(1-smoothstep(.08,.58,light));
    c+=float3(.044,.019,-.016)*smoothstep(.4,.96,light);
    c+=bloom*(1.-saturate(c))*(.16+.59*offset.w);
    c+=offset.w*float3(.012,.026,.052)*(1-smoothstep(.09,.41,light));
    c=lerp(c,float3(.036,.045,.042),.59*stroke);
    // Fine flecks in the paper are stationary, even while the water moves.
    float tooth=noise2(floor(position.xy));
    c+=(tooth-.5)*(.028+.036*saturate(1-abs(light-.48)*2.));
    // Distance haze follows view pitch and falls away in the overhead view.
    // The finishing pass resolves before Direct2D draws labels and counters.
    float farBank=1-smoothstep(.04,.78,uv.y);
    float haze=farBank*farBank*screen.w*(.19+.14*weather.y);
    c=lerp(c,lerp(float3(.62,.74,.79),float3(.27,.32,.46),offset.w),haze);
    float2 lens=(uv-float2(.37,.5))*float2(2.26,1.75);
    c*=1-.15*smoothstep(.48,1.62,dot(lens,lens));
    if (weather.y>0) {
        float2 p=position.xy/offset.z;
        float streaks=.15*drizzle(p,359.,.62*weather.y)+.075*drizzle(p*1.67,428.,weather.y);
        c=lerp(c,c*float3(.8,.87,.95)+float3(.016,.027,.042),weather.y);
        c+=float3(.67,.85,1.)*streaks*(1.-saturate(c));
    }
    return float4(saturate(c),1);
}
