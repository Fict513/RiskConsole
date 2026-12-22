cbuffer Scene : register(b0) {
    float4 axisX;
    float4 axisY;
    float4 axisZ;
    float4 anchor; // X, Z, scale and facility type
    float4 rotation; // yaw and dish rotation, cosine/sine pairs
    float4 pivot; // model part origin, shadow pass flag
    float4 tint;
    uint4 mode;  // index in the light cache, effects, reflected pass, district material
    float4 eye;
    float4 orientation;
    float4 stretch;
    float4 craft;
    float4 flare;
};
Texture2D<float4> irradiance : register(t2);
#include "direct.hlsli"

struct Input {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD;
};
struct Surface {
    float4 position : SV_Position;
    noperspective centroid float3 normal : NORMAL;
    noperspective centroid float2 uv : TEXCOORD0;
    noperspective centroid float3 world : TEXCOORD1;
    noperspective centroid float4 indirect : TEXCOORD2;
    nointerpolation float4 building : TEXCOORD3; // face width and span, material, finish
};
float2 turn(float2 xz,float2 cs) {
    return float2(xz.x*cs.x+xz.y*cs.y,xz.y*cs.x-xz.x*cs.y);
}
float3 rigid(float3 p,float4 q) {
    return p+2*cross(q.xyz,cross(q.xyz,p)+q.w*p);
}
Surface CityVS(Input v,uint index : SV_VertexID) {
    Surface o;
    float3 p=v.position;
    float3 n=v.normal;
    if (anchor.w>=5) {
        float4 q=normalize(orientation);
        p=rigid(p*stretch.xyz,q);
        n=rigid(n/max(stretch.xyz,.00001),q);
    }
    p.xz=turn(p.xz,rotation.zw);
    n.xz=turn(n.xz,rotation.zw);
    p+=pivot.xyz;
    p.xz=turn(p.xz,rotation.xy);
    n.xz=turn(n.xz,rotation.xy);
    p=p*anchor.z+float3(anchor.x,0,anchor.y);
    if (anchor.w>=5) p.y+=tint.a;
    if (anchor.w==0 && orientation.w>0) {
        float fall=1-smoothstep(.30,1.,length(p.xz-orientation.xy)/orientation.z);
        p.y*=1-orientation.w*fall;
    }
    o.world=p;
    o.normal=n;
    o.uv=v.uv;
    o.building=0;
    if (anchor.w==0) {
        // Decorative city faces share the existing model vertex layout. Decode
        // their packed dimensions before interpolation. Actor UVs stay intact.
        float2 tags=floor(v.uv/1024.);
        float2 packed=v.uv-tags*1024.;
        o.building=float4(floor(packed)/16.,tags.x,tags.y/15.);
        o.uv=frac(packed)/.9;
    }
    o.indirect=0;
    if ((mode.y&3u)!=0 && pivot.w==0) {
        uint offset=mode.x+index;
        o.indirect=irradiance.Load(int3(offset%1024,1024+offset/1024,0));
    }
    if (mode.z!=0) p.y=-p.y;
    // Flatten each caster onto the board along the same light direction used for shading.
    if (pivot.w!=0) {
        p.xz+=float2(.52,-.38)*p.y;
        p.y=0;
    }
    float4 world=float4(p,1);
    o.position=float4(dot(world,axisX),dot(world,axisY),pivot.w!=0 ? .98 : dot(world,axisZ),1);
    return o;
}
Texture2D diffuse : register(t0);
SamplerState modelSampler : register(s0);

// All finish variations depend on the model, never on frame time or drawing order.
float materialNoise(float2 cell) {
    float3 p=frac(cell.xyx*float3(.1031,.1030,.0973));
    p+=dot(p,p.yzx+33.33);
    return frac((p.x+p.y)*p.z);
}

#include "ink.hlsli"

// Physical size per repeat sets a continuous mip level. Wrapped floors,
// trimmed corners and neighbouring faces never enter the LOD calculation.
float3 paint(float tile,float2 uv,float span) {
    return printed.SampleLevel(printSampler,float3(uv,tile),log2(512./max(1.,span))-.48).rgb;
}
float3 roofFinish(float2 uv,float2 size,float code,float kind,float scale,float visibility) {
    bool ceramic=kind==1 && (code<3 || code==6 || code==8 || code==12);
    float2 p=float2(uv.x,1-uv.y)*size;
    float3 roof=paint(ceramic?3:4,p*(ceramic?.87:.79)+float2(.13*code,0),scale*visibility);
    float2 d=min(uv,1-uv)*size;
    float border=min(d.x,d.y);
    float detail=smoothstep(5.,17.,scale*min(size.x,size.y));
    if (ceramic) {
        roof*=lerp(float3(.72,.66,.69),float3(1.08,1.10,.93),frac(code*.451+.18));
    } else {
        float3 zinc=lerp(float3(.65,.81,.93),float3(1.44,1.28,1.10),frac(code*.373+.1));
        roof=roof*zinc+float3(.09,.068,.038);
    }
    if (kind==1) {
        float ridge=1-smoothstep(.01,.07,(1-uv.y)*size.y);
        roof=lerp(roof,ivory,.68*ridge*detail);
    } else {
        // A pale parapet, a recessed clerestory and hand-painted louvres.
        roof+=ivory*detail*.27*(1-smoothstep(.006,.042,abs(border-.067)));
        if (kind==2 || (code>6 && min(size.x,size.y)>.56)) {
            float2 aperture=kind==2?float2(.33,.31):float2(.27,.19);
            float2 xy=(abs(uv-.5)-aperture)*size;
            float pane=max(xy.x,xy.y);
            float bars=abs(frac(uv.x*(kind==2?4.:8.))-.5);
            float3 glass=lerp(nib,float3(.34,.46,.50),smoothstep(.06,.19,bars));
            roof=lerp(roof,ivory,.77*(1-smoothstep(.01,.054,pane))*detail);
            roof=lerp(roof,glass,(1-smoothstep(-.02,.005,pane))*detail);
        }
    }
    return roof;
}
// Imported civic landmarks retain their sculpted forms. Copper domes and
// limestone courses use world coordinates instead of repeating shop fronts.
float3 civicFinish(float3 world,float3 n,float scale) {
    float2 side=abs(n.x)>abs(n.z)?float2(world.z,world.y):world.xy;
    float3 patina=paint(4,world.xz*.52+world.y*float2(.09,.34),scale*1.9);
    float3 copper=patina*float3(.63,.98,.89)+float3(.037,.063,.018);
    float detail=smoothstep(8.,28.,scale);
    float2 panel=side*float2(2.1,3.9);
    panel.x+=.5*floor(panel.y);
    float2 joint=abs(frac(panel+.5)-.5);
    float mortar=1-smoothstep(.016,.084,min(joint.x,joint.y));
    float stock=valueOf(paint(5,side*.44,scale*2.2));
    float3 limestone=float3(.89,.79,.63)*(.47+.80*stock);
    float2 bay=frac(side*float2(2.17,1.52))-.5;
    float arch=max(abs(bay.x)-.193,max(-bay.y-.27,length(float2(bay.x,max(0,bay.y-.12)))-.193));
    float3 bands=lerp(limestone,ivory,.6*(1-smoothstep(.012,.057,abs(arch-.04))));
    bands=lerp(bands,nib,.3*mortar);
    bands=lerp(bands,nib,(1-smoothstep(-.026,.021,arch))*(.90-.35*step(abs(bay.x),.021)));
    bands*=.70+.30*smoothstep(.015,.068,abs(bay.y+.39));
    float3 stone=lerp(limestone*.86,bands,detail);
    float ring=abs(frac(world.y*2.1)-.5);
    copper=lerp(copper,ivory,.37*detail*(1-smoothstep(.01,.057,ring)));
    float cap=smoothstep(.03,.19,n.y);
    float3 result=lerp(stone,copper,cap);
    return lerp(result,nib,.26*strokes(side,scale)*(1-cap));
}

float3 wallFinish(Surface i,float code,float scale,float facing,
                  bool dusk,out float glass,out float3 windows) {
    float2 size=i.building.xy;
    float2 bays=max(1.,round(size*float2(.78,.69)));
    float2 p=i.uv*bays;
    // Only the lowest storey gets a shop door. Repeat just the two rows
    // of upper windows on tall buildings. Preserve small gable ends as stone.
    bool gable=i.world.y>size.y+.05 || size.y<.25;
    float2 uv=float2(p.x,1-p.y);
    if (p.y>1.) uv.y=.61*(1-frac((p.y-1.)*1.5));
    float tile=code<5?0:code<10?1:2;
    float span=min(size.x/bays.x,size.y/bays.y);
    // Narrow elevations get just the bays that fit. Avoid squeezing a
    // whole row of four windows onto the narrow end of a terraced house.
    if (size.x<.92) uv.x=.025+uv.x*(size.x<.62?.27:.48);
    float3 face=paint(tile,uv,span*scale*facing);
    float value=valueOf(face);
    face=lerp(face,value.xxx,.2);
    face*=lerp(float3(.81,.82,.79),float3(1.18,1.12,.98),frac(code*.715+.14));
    if (gable) face=lerp(face,float3(.55,.40,.25),.83);
    float2 pane=frac(float2(uv.x*4.,uv.y*3.));
    float pick=materialNoise(floor(float2(p.x*4.,p.y*3.))+code*21.);
    glass=(1-smoothstep(.13,.27,value))*(gable?0:1)*smoothstep(7.,19.,scale*facing);
    float2 mask=1-smoothstep(float2(.21,.20),float2(.35,.35),abs(pane-.5));
    glass*=mask.x*mask.y;
    windows=(dusk?float3(1.,.61,.17):float3(.61,.34,.09))*glass*
             smoothstep(dusk?.39:.94,dusk?.76:.993,pick);
    if (dusk && !gable) {
        // Window temperature and the spill on each sill stay fixed to
        // the facade instead of crawling across it during an orbit.
        float cool=smoothstep(.80,.97,pick);
        windows*=lerp(float3(1.09,.98,.92),float3(.67,1.14,3.1),cool);
        float2 q=(pane-float2(.5,.67))*float2(2.6,3.4);
        float glow=saturate(1-dot(q,q))*smoothstep(.56,.8,pick)*smoothstep(6.,19.,scale*facing);
        windows+=float3(.16,.084,.034)*glow;
    }
    float grime=1-smoothstep(.02,.57,i.world.y);
    return face*(1-.32*grime)+float3(.056,.056,.046);
}

// Estimate stroke width in projected pixels. Only the outer rim is inked,
// never the diagonal between the two triangles making up a face.
float3 keyline(float3 color,Surface i,float code,float scale,float facing,float key) {
    float2 size=i.building.xy;
    float2 p=i.uv*size;
    float2 edge=min(p,size-p)*scale;
    float d=min(edge.x,edge.y)*lerp(.55,1.,facing);
    float wear=sin(14.*p.x+code)*sin(21.*p.y+5.*code);
    float detail=smoothstep(3.,14.,min(size.x,size.y)*scale);
    float pressure=.41+detail*.48+.19*wear;
    float stroke=1-smoothstep(pressure-.44,pressure+.43,d);
    float nick=1-smoothstep(.1,.62,abs(d-pressure-.72));
    color=lerp(color,ivory,.37*nick*key*detail*(.76+.24*wear));
    color=lerp(color,nib,.34*strokes(p+code,scale)*(1-key));
    return lerp(color,nib,stroke*(.48+.48*detail));
}

[earlydepthstencil]
float4 CityPS(Surface i) : SV_Target {
    // A single depth value and a strict LESS test prevent overlapping shadows from darkening twice.
    if (pivot.w!=0) {
        float ink=lerp(.54,.33,smoothstep(.15,5.5,i.world.y))+.12*strokes(i.world.xz+float2(.52,-.38)*i.world.y,tint.a);
        return float4(float3(.057,.079,.092)*ink,ink);
    }
    float3 n=i.normal*rsqrt(max(dot(i.normal,i.normal),.000001));
    float key=saturate(dot(n,normalize(float3(-.52,1,.38))));
    float roof=saturate(n.y);
    float3 color;
    float glassMask=0;
    float3 windows=0;
    bool dusk=(mode.y&16u)!=0;
    if (anchor.w>=8 && mode.w!=0) {
        float3 glow=lerp(tint.rgb,float3(.55,.93,1),.65);
        float rim=pow(1-saturate(abs(dot(eye.xyz,n))),2);
        if (mode.w==1) {
            float shaft=1-smoothstep(-.1,7,(i.world.y-tint.a)/anchor.z);
            float band=.5+.5*sin(i.world.y*4-stretch.w*.29);
            float a=shaft*(.038+.17*rim+.068*band*band*band);
            return float4(glow*a,a);
        }
        if (mode.w==3) {
            float width=saturate(1-abs(i.uv.y*2-1));
            float a=width*(.28+.48*width);
            return float4(float3(1.6,.78+.23*width,.29)*a,a*.72);
        }
        float4 textureColor=diffuse.Sample(modelSampler,i.uv);
        float gain=max(max(textureColor.r,textureColor.g),textureColor.b);
        if (mode.w==2 || mode.w==4) {
            float a=smoothstep(.024,.87,gain);
            return float4((float3(1.24,.33,.045)+.75*textureColor.rgb)*a,a*.86);
        }
        if (mode.w==7) {
            float pulse=.89+.11*cos(stretch.w*.88-i.world.y*1.7);
            float a=smoothstep(.01,.82,gain)*pulse;
            return float4(lerp(float3(1.15,.27,.045),float3(1.53,1.26,.91),gain)*a,a*.78);
        }
        float opacity=mode.w==7?.86:mode.w==6?.6:.44;
        float alpha=saturate(gain*1.45)*opacity;
        return float4((glow+textureColor.rgb*.65)*alpha,alpha);
    }
    if (anchor.w==6 && mode.w>=3) {
        float rim=1-saturate(abs(dot(eye.xyz,n)));
        float radius=length(i.uv*2-1);
        float halo=(1-smoothstep(.03,.96,radius));
        float wave=saturate(1-abs(radius-frac(stretch.w/35)) * 11);
        float a=mode.w==3?.021+.145*rim*rim:(.49*halo+.28*wave)*halo;
        return float4(lerp(float3(.14,.82,1.14),float3(.84,1.04,1.2),halo*halo)*a,a*.86);
    }
    if (anchor.w==7 && mode.w==1) {
        // Preserve the animated shaft geometry and tint it with the active side.
        float rim=pow(1-saturate(abs(dot(eye.xyz,n))),3);
        float height=saturate((i.world.y-tint.a)/anchor.z*.1+1);
        float fade=smoothstep(16,54,stretch.w)*(1-smoothstep(188,223,stretch.w));
        float scan=.5+.5*sin(i.world.y*3.2+stretch.w*.24);
        float alpha=fade*(1-height)*(.038+.19*rim+.065*scan*scan);
        return float4(lerp(tint.rgb,float3(.46,.88,1),.55)*alpha,alpha);
    }
    if (anchor.w==5 && mode.w==1) {
        // The source shaft mesh used a separate holographic material.
        float landing=smoothstep(84,116,stretch.w)*(1-smoothstep(182,210,stretch.w));
        float height=saturate((i.world.y-tint.a)/(anchor.z*14));
        float band=saturate(1-abs(frac(stretch.w*.016)-height)*18);
        float a=landing*(1-height)*(.028+.10*pow(1-saturate(abs(dot(eye.xyz,n))),3)+.091*band);
        return float4(float3(.35,.9,1)*a,a);
    }
    if (anchor.w==5 && mode.w>=2 && mode.w<10) {
        float3 jet=diffuse.Sample(modelSampler,i.uv).rgb;
        float pressure=.91+.06*sin(stretch.w*.74)+.03*cos(stretch.w*1.27+mode.w);
        float a=smoothstep(.01,.82,jet.b)*pressure;
        return float4((jet+float3(.16,.39,.64))*a,a*.82);
    }
    float scale=tint.a*(mode.z!=0?.5:1.);
    float facing=abs(dot(n,eye.xyz));
    float code=round(i.building.w*15);
    float kind=i.building.z;
    bool mapped=min(i.building.x,i.building.y)>.01;
    [branch] if (anchor.w==0) {
        float level=saturate(i.world.y*.8);
        float3 light=printLight(key,roof)*(.82+.18*level);
        if (kind==3) {
            // Pigment clumps cross the triangle seams. The smaller flecks
            // fade out before individual leaves shrink to a screen pixel.
            float2 q=i.world.xz+float2(.53,-.68)*i.world.y;
            float clump=materialNoise(floor(q*6.4));
            float leaf=materialNoise(floor(q*16.+clump));
            float shade=.44*roof+.38*key+.23*level+.33*(clump-.5)*smoothstep(6.,18.,scale);
            shade+=(leaf-.5)*.35*smoothstep(17.,47.,scale);
            float3 dark=float3(.057,.115,.067);
            float3 green=lerp(float3(.14,.29,.15),float3(.40,.42,.136),i.building.w);
            float3 yellow=lerp(float3(.45,.55,.22),float3(.76,.61,.21),i.building.w);
            color=lerp(dark,green,smoothstep(.17,.40,shade));
            color=lerp(color,yellow,smoothstep(.65,.94,shade));
            color=lerp(color,nib,.79*(1-smoothstep(.06,.29,facing)));
            color=lerp(color,nib,.39*strokes(q,scale)*(1-shade));
            color*=.8+.37*leaf;
        } else if (kind==6) {
            color=float3(.95,.70,.31);
            windows=dusk?float3(.86,.57,.17):float3(.088,.035,.008);
        } else if (kind==4 || kind==5) {
            float grain=materialNoise(floor(i.uv*float2(9,3)));
            color=(kind==4?float3(.36,.205,.105):float3(.57,.53,.40))*light*(.77+.39*grain);
        } else if (kind>=7) {
            // Car bodies, windscreens, market cloth and shipping crates.
            // Printed details fade before the entire prop hits pixel size.
            float2 uv=i.uv;
            float detail=smoothstep(6.,25.,scale)*smoothstep(.04,.35,facing);
            float3 coat=code<1 ? float3(.99,.62,.088) :
                        code<4 ? float3(.115,.152,.165) :
                        code<7 ? float3(.77,.193,.087) :
                        code<10? float3(.062,.42,.39) :
                        code<13? float3(.89,.79,.57) : float3(.17,.34,.48);
            color=coat*light;
            if (kind==7) {
                float2 q=float2(abs(uv.x-.5)*5.625-1.67,uv.y-.27);
                float tire=length(q);
                float3 rim=lerp(float3(.67,.65,.57),nib,smoothstep(.21,.28,tire));
                color=lerp(color,rim,1.-smoothstep(.46,.58,tire));
                color+=.13*ivory*smoothstep(.61,.88,uv.y);
            } else if (kind==8) {
                float2 edge=abs(uv-.5);
                float split=1.-smoothstep(.014,.048,edge.x);
                float glass=(1.-smoothstep(.38,.46,max(edge.x,edge.y)))*(1.-split*detail);
                float glint=smoothstep(.64,.81,uv.x+uv.y*.38);
                float3 pane=lerp(float3(.042,.10,.145),float3(.28,.57,.65),
                                 .12+.43*uv.y+.32*glint);
                color=lerp(color,pane,glass);
                glassMask=glass;
            } else if (kind==10) {
                float stripe=smoothstep(.43,.55,frac(uv.x*4));
                color=lerp(code<8?float3(.84,.13,.074):float3(.07,.496,.435),ivory,
                           lerp(.42,stripe,detail))*light;
            } else if (kind==11) {
                float2 plank=abs(uv-.5);
                float brace=1.-smoothstep(.026,.065,abs(plank.x-plank.y));
                float boards=smoothstep(.10,.18,frac(uv.x*5));
                color=lerp(coat,float3(.65,.395,.184),.64)*light;
                color*=.79+.21*boards*detail+.32*brace;
            } else if (kind==12) {
                float lamp=smoothstep(.16,.27,abs(uv.x-.5))*(1.-smoothstep(.08,.23,abs(uv.y-.65)));
                color*=.55+.45*smoothstep(.22,.4,uv.y);
                windows=ivory*lamp*(dusk?.84:.38);
            }
        } else {
            // The district remains legible when lots are only a few pixels
            // wide. Resolve individual brick and slate as the camera moves in.
            float detail=smoothstep(6.,24.,scale);
            float3 paintColor;
            if (!mapped) {
                paintColor=civicFinish(i.world,n,scale);
            } else if (kind==2 || roof>.50 || kind==1) {
                paintColor=roofFinish(i.uv,i.building.xy,code,kind,scale,max(.36,facing));
            } else {
                paintColor=wallFinish(i,code,scale,max(.34,facing),dusk,glassMask,windows);
            }
            float tone=valueOf(paintColor);
            float3 wash=tint.rgb*(.54+1.04*tone)+ivory*.048;
            float pigment=!mapped?.85:kind==2?.79:lerp(.23,.84,detail);
            color=lerp(wash,paintColor,pigment)*light;
            if (kind==2 && roof<.5) color*=.72;
        }
    } else {
        float3 image=diffuse.Sample(modelSampler,i.uv).rgb;
        float lum=valueOf(image);
        float bands=.29*smoothstep(.16,.24,lum)+.23*smoothstep(.41,.48,lum)
                    +.25*smoothstep(.62,.69,lum)+.23*smoothstep(.84,.91,lum);
        float3 enamel=image+(bands-lum)*.61;
        color=(enamel*1.15+float3(.048,.055,.057))*printLight(key,roof);
        color+=tint.rgb*.09*(1-roof);
        if (anchor.w<5) {
            float2 paper=i.world.xz+i.world.y*float2(.67,-.45);
            float speckle=valueOf(paint(5,paper*.5,scale*2.));
            color*=1+.31*(speckle-.61);
            color=lerp(color,nib,.5*strokes(paper,scale)*(1-key));
            color=lerp(color,nib,.86*(1-smoothstep(.04,.23,facing)));
        }
    }
    if (dusk) {
        color*=float3(.42,.50,.75);
        color+=float3(.19,.077,.027)*pow(key,4);
        float rim=1-saturate(abs(dot(eye.xyz,n)));
        color+=float3(.022,.046,.098)*(roof+.74*rim*rim);
    }
    if ((mode.y&1u)!=0) {
        color+=i.indirect.rgb*(.13+.36*color);
        color+=float3(.015,.024,.035)*roof;
    }
    if ((mode.y&2u)!=0) color*=1-.43*i.indirect.a;
    if ((mode.y&8u)!=0) {
        float3 halfVector=normalize(eye.xyz+normalize(float3(-.52,1,.38)));
        float spec=pow(saturate(dot(n,halfVector)),32);
        float rim=pow(1-saturate(abs(dot(eye.xyz,n))),4);
        color+=float3(1,.90,.74)*spec*(anchor.w==0?.092:.22);
        color+=float3(.08,.14,.18)*(glassMask*(.4+.6*rim)+.23*rim);
        if (eye.w>0) {
            // Wet roofs and window highlights stay fixed in world space.
            float waves=sin(dot(i.world.xz,float2(3.2,1.6))+.8*sin(i.world.x*7.));
            float wet=eye.w*saturate(roof*(.66+.25*waves)+glassMask*.45);
            color=lerp(color,color*float3(.72,.79,.89)+float3(.11,.16,.23)*(.37+rim),wet);
            color+=float3(.48,.66,.83)*wet*pow(saturate(dot(n,halfVector)),19);
        }
    }
    if (craft.w>0 && anchor.w<5 && i.world.y<craft.y && !(mode.y&32u)) {
        float height=craft.y-i.world.y;
        float2 q=(i.world.xz-craft.xz-height*float2(.52,-.38))/craft.w;
        float r=dot(q,q*float2(.125,.085));
        color*=1-.46*exp2(-r)*(1-smoothstep(1.5,19,height));
    }
    if (anchor.w==0 && mapped && kind!=3 && kind!=4)
        color=keyline(color,i,code,scale,facing,key);
    if (anchor.w==0 && orientation.w>0) {
        float scorch=1-smoothstep(.27,1.12,length(i.world.xz-orientation.xy)/orientation.z);
        float ash=materialNoise(floor(i.world.xz*8.));
        color=lerp(color,float3(.12,.084,.061)*(.8+ash),saturate(scorch*orientation.w*1.42));
    }
    if (mode.z==0) color=illuminate(color,i.world,n,i.position.xy,.23+.17*key);
    color+=windows;
    if (flare.w>0) {
        float3 q=flare.xyz-i.world;
        float dist=dot(q,q)+.1;
        float bounce=flare.w*exp2(-dist*.0026)*(.36+.64*saturate(dot(n,q)*rsqrt(dist)));
        color+=bounce*float3(1,.53,.17);
    }
    if (mode.z!=0) return float4(saturate(color),1-smoothstep(1.,13.,i.world.y)*.64);
    return float4(saturate(color),1);
}
