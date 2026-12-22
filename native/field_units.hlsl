#include "direct.hlsli"
cbuffer Camera : register(b0) {
    float4 axisX,axisY,axisZ,right,up;
};
struct Vertex {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 ink : COLOR;
    float joint : BLENDINDICES;
    float4 origin : TEXCOORD0;
    float4 turn : TEXCOORD1;   // sine, cosine, sprite type, sprite aspect
    float4 paint : TEXCOORD2;
    float4 pose : TEXCOORD3;   // leg swing, arm swing, fall, variation
};
struct Surface {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation float4 ink : COLOR0;
    nointerpolation float2 style : TEXCOORD1;
    float3 world : TEXCOORD2;
    float3 normal : TEXCOORD3;
};
float2 rotate2(float2 p,float2 sc) {
    return float2(sc.y*p.x-sc.x*p.y,sc.x*p.x+sc.y*p.y);
}
float2 pivot(float2 p,float a) {
    return rotate2(p,float2(sin(a),cos(a)));
}
Surface UnitVS(Vertex v) {
    Surface o;
    float3 p=v.position,n=v.normal;
    float4 paint=v.paint;
    float kind=v.turn.z;
    o.uv=p.xy;
    o.style=float2(right.w!=0?-1:kind,v.pose.w);
    [branch] if (kind==0) {
        if (v.joint>0) {
            float h=v.joint<3?.44:.715;
            float angle=v.joint==1?v.pose.x:v.joint==2?-v.pose.x:v.pose.y;
            p.yz=pivot(p.yz-float2(h,0),angle)+float2(h,0);
            n.yz=pivot(n.yz,angle);
        }
        p.yz=pivot(p.yz,-v.pose.z);
        n.yz=pivot(n.yz,-v.pose.z);
        p.y+=.133*sin(v.pose.z)+.048*abs(v.pose.x);
        p.zx=rotate2(p.zx,v.turn.xy);
        n.zx=rotate2(n.zx,v.turn.xy);
        float diffuse=dot(n,float3(-.437,.84,.319));
        float rim=1-abs(dot(n,axisZ.xyz)*512);
        float3 fabric=lerp(v.ink.rgb,v.ink.rgb*(.12+paint.rgb*1.26),v.ink.a);
        paint.rgb=saturate(fabric*(.76+.42*diffuse)+.09*max(0,rim)*float3(.66,.8,1));
    } else if (kind==1 || kind==2 || kind==6 || kind==8) {
        p=float3(p.x,0,p.y*v.turn.w);
        p.zx=rotate2(p.zx,v.turn.xy);
    } else if (kind==5) {
        // Oriented streak. The normal through the camera gives it a constant
        // screen width even if the two districts lie along the view axis.
        float3 dir=float3(v.turn.x,v.pose.x,v.turn.y);
        float3 edge=cross(dir,axisZ.xyz*512);
        p=dir*p.x+edge*rsqrt(max(.00001,dot(edge,edge)))*p.y*v.turn.w;
    } else {
        float2 q=rotate2(p.xy,v.turn.xy);
        p=right.xyz*q.x+up.xyz*q.y*v.turn.w;
    }
    float4 world=float4(v.origin.xyz+p*v.origin.w,1);
    o.clip=float4(dot(axisX,world),dot(axisY,world),dot(axisZ,world),1);
    o.world=world.xyz;o.normal=n;
    o.ink=paint;
    return o;
}

[earlydepthstencil]
float4 UnitPS(Surface i) : SV_Target {
    float kind=i.style.x,seed=i.style.y;
    float2 v=i.uv;
    float a=i.ink.a;
    if (kind<0) return float4(i.ink.rgb,.98);
    if (kind==0) return float4(illuminate(i.ink.rgb,i.world,i.normal,i.clip.xy,.38),1);
    float q=dot(v,v);
    if (kind==1) {
        float f=a*(1-smoothstep(.12,1,q))*(rayCount?.47:1.);
        return float4(.025*f,.031*f,.033*f,f);
    }
    if (kind==2) {
        // Ground decal with an uneven edge and a few detached droplets.
        float2 p=v+float2(.12,.03);
        float d=dot(p,p)+.047*sin(p.x*14+seed)*cos(p.y*21)+.053*sin(p.y*11+seed*3);
        float pool=1-smoothstep(.22,.31,d);
        float2 drops=frac(v*2.35+seed)-.5;
        float dotA=(1-smoothstep(.004,.030,dot(drops,drops)))*(1-smoothstep(.46,.98,q));
        float f=saturate(pool+dotA)*a;
        return float4(lerp(float3(.23,.019,.021),float3(.63,.031,.025),smoothstep(.09,.31,d))*f,f);
    }
    if (kind==5) {
        float f=a*saturate(1-abs(v.y))*saturate(1-abs(v.x)*.89);
        return float4(i.ink.rgb*f,.77*f);
    }
    float rad=sqrt(q);
    if (kind==8) {
        float d=rad+.044*sin(v.x*17+seed)*sin(v.y*14)+.03*cos(v.x*26+v.y*17);
        float edge=smoothstep(.35,.64,d)*(1-smoothstep(.64,.8,d));
        float f=a*(1-smoothstep(.54,.99,d));
        float3 stone=lerp(float3(.055,.04,.029),float3(.52,.35,.21),edge*(.65+.33*v.y));
        return float4(stone*f,f);
    }
    if (kind==6) {
        float band=abs(rad-.84+.022*sin(17*v.x)*cos(11*v.y));
        float f=a*(1-smoothstep(.01,.12,band));
        return float4(i.ink.rgb*f,f*.78);
    }
    if (kind==7) {
        float edge=max(abs(v.x+.34*v.y),abs(v.y-.17*v.x));
        float f=a*(1-smoothstep(.62,.86,edge));
        return float4(i.ink.rgb*(v.y>.1?1.3:.67)*f,f);
    }
    if (kind==4) {
        float g=sin(12*v.x+seed+sin(v.y*9))*cos(11*v.y+seed)+.33*sin(v.x*28+v.y*17+seed);
        float f=a*(1-smoothstep(.32,.96,rad+.10*g))*(1-smoothstep(.85,1,rad));
        return float4(i.ink.rgb*(.97+v.y*.21+.11*g)*f,f);
    }
    float f=saturate(1-rad);
    float core=saturate(f*f*2.15);
    return float4((i.ink.rgb+core*float3(.37,.61,.83))*a*core,.39*a*core);
}
