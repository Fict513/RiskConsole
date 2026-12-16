// Each texel holds distance to a street edge, the worn centre marking,
// distance to a green, and distance to a paved square. Values are in city
// coordinates so sidewalks and paint stay put during pan, zoom and orbit.
Texture2D<float4> paving : register(t4);
Texture2D<float4> streetMirror : register(t6);
float3 wetRoad(float3 base,float2 p,float2 pixel,float scale,float wash,float grit,float detail,float curb) {
    // Water collects in depressions and along the gutters. Use the continuous
    // road mask and world-fixed grain so puddles stay attached while orbiting.
    float rain=toEye.w;
    float level=.52*wash+.27*grit+.21*aggregate(p*float2(.73,1.1))+.13*curb+.12*rain;
    float water=smoothstep(.41,.58,level);
    float2 uv=pixel*pixelSize;
    float2 ripple=float2(grit-.5,detail-.5)*1.7;
    float wave=sin(p.x*11.+p.y*17.+.91*grit+groundX.w*6.)*rain;
    ripple.y+=.55*wave;
    float2 offset=pixelSize*min(3.4,scale*.09);
    uv+=offset*ripple;
    float4 reflected=streetMirror.SampleLevel(lightFilter,uv,0);
    float4 blur=.5*(streetMirror.SampleLevel(lightFilter,uv+offset,0)+
                    streetMirror.SampleLevel(lightFilter,uv-offset,0));
    reflected=lerp(blur,reflected,.28+.44*water);
    float visibility=reflected.a;
    [branch] if (directFlags&512u) {
        float depthFade=directMap.SampleLevel(lightFilter,uv,0).a;
        visibility=saturate(.18*visibility+.86*depthFade);
    }
    float amount=.47+.53*(1.-toEye.y);
    float3 sky=lerp(float3(.37,.53,.64),float3(.68,.81,.89),wash);
    if (directFlags&16u) sky=float3(.21,.27,.46);
    float3 mirror=lerp(sky,reflected.rgb*float3(.82,.94,1.),visibility);
    float3 color=base*float3(.61,.72,.79);
    color=lerp(color,mirror,(.14+.48*water+.13*rain)*amount);
    color+=float3(.19,.24,.27)*water*pow(saturate(.34+.49*detail+.14*wave),7);
    // A specular return appears on the camera side of each fireball.
    [loop] for(uint j=0;j<flashCount;j++) {
        float4 src=sources[j];
        float2 d=p-src.xz-toEye.xz*(src.y/max(.16,toEye.y));
        float highlight=exp2(-dot(d,d)*(src.w<0?.026:.52));
        color+=float3(1.,.59,.18)*abs(src.w)*highlight*(.21+.64*water);
    }
    return color;
}
float3 streetSurface(float3 base,float2 p,float scale,float3 stone,float wash,float grit,float2 pixel) {
    float4 layout=paving.SampleLevel(mapSampler,(p+120.)/240.,0)*255.;
    float port=lighting.y==0?1.:0.;
    float width=lerp(.71,1.17,port);
    float walk=lerp(.30,.44,port);
    float aa=clamp(.60/scale,.007,.18);
    float nearView=smoothstep(5.,23.,scale);
    float fleck=aggregate(p*7.3);
    float road=(layout.r-96.)/80.;
    float main=smoothstep(76.,122.,layout.g);
    float green=(layout.b-128.)/48.;
    float yard=(layout.a-128.)/48.;
    float rough=(fleck-.5)*.043+(grit-.5)*.066;
    float3 dirt=stone*(.65+.19*grit)+float3(.025,.048,.03);
    float hatch=strokes(p,scale);

    // Patchy grass, a gravel walk just inside the common, and a worn
    // octagonal apron in front of each civic building.
    float3 meadow=lerp(float3(.15,.225,.118),float3(.58,.59,.265),
                       smoothstep(.23,.83,.43*wash+.34*grit+.23*fleck));
    meadow*=.83+.35*fleck-.26*hatch;
    meadow=lerp(meadow,dirt,.76*(1-smoothstep(.09,.18+aa,abs(green+.57+rough))));
    float verge=(1-smoothstep(.33,.82,abs(road-.69)))*smoothstep(.17,.66,wash);
    base=lerp(base,meadow,max(verge*.81,1-smoothstep(-.30,.37,green+rough*4)));
    float seam=1-smoothstep(.016,.049+aa,abs(yard+.20+rough*.43));
    float3 square=lerp(dirt,base,.24)+float3(.090,.068,.056);
    square=lerp(square,nib,.49*seam);
    base=lerp(base,square,1-smoothstep(-.04-aa,.05+aa,yard+rough));

    // Setts, charcoal gutters and a sunlit curb. Merge both sidewalks
    // at the intersection before painting the asphalt on top.
    float3 stones=lerp(dirt,float3(.76,.68,.53),.63)*(.76+.32*fleck);
    float lip=1-smoothstep(.022,.067+aa,abs(road-.075+rough*.26));
    float joint=1-smoothstep(.012,.038+aa,abs(road-walk+.03+rough*.32));
    float2 block=abs(frac(float2(dot(p,float2(1.32,1.14)),dot(p,float2(-1.14,1.32)))+rough*.18)-.5);
    stones*=1.-.26*nearView*(1.-smoothstep(.015,.072+aa,min(block.x,block.y)));
    stones+=ivory*.21*lip*(.48+grit*.63);
    stones=lerp(stones,nib,.58*joint);
    base=lerp(base,stones,1-smoothstep(walk-aa,walk+aa,road+rough));

    // Two faded wheel paths, tar patches and interrupted ochre markings.
    float track=1-smoothstep(.026,.125+aa,abs(road+width*.45+rough));
    float gutter=1-smoothstep(.01,.072+aa,abs(road+rough*.28));
    float3 asphalt=lerp(float3(.119,.152,.169),float3(.36,.35,.33),
                         .13+.39*wash+.31*grit);
    asphalt*=.76+.22*fleck+.21*track+.16*grit-.15*hatch;
    asphalt=lerp(asphalt,dirt,(1-main)*.33+.13*smoothstep(.67,.85,grit));
    [branch] if ((directFlags&128u) && road<aa && yard>-.44)
        asphalt=wetRoad(asphalt,p,pixel,scale,wash,grit,fleck,gutter);
    asphalt=lerp(asphalt,nib,.69*gutter);
    float center=abs(road+width+rough*.17);
    float stripe=1-smoothstep(.025,.051+aa,center);
    float worn=smoothstep(.04,.49,fleck)*(.65+.33*grit);
    float paint=main*stripe*smoothstep(161.,195.,layout.g)*worn;
    // Stop bars and parallel zebra markings at the avenue mouths. Derive
    // both from the square and street fields so they follow curved lanes.
    float apronDist=yard/width;
    float crossingWidth=1-smoothstep(.28,.35+aa,abs(apronDist-.79));
    float crossing=1-smoothstep(.018,.056+aa,abs(frac(center*3.5/width)-.5)*width/3.5);
    float stop=1-smoothstep(.018,.052+aa,abs(1.35-apronDist)*width);
    float margin=1-smoothstep(.011,.025+aa,abs(road+.105));
    float lines=max(crossingWidth*crossing,stop)*smoothstep(.02,.14,-road);
    paint*=smoothstep(1.45,1.63,apronDist);
    asphalt=lerp(asphalt,float3(1.,.73,.28),paint*(.56+.44*nearView));
    asphalt=lerp(asphalt,float3(.96,.92,.78),main*worn*nearView*max(lines,margin*.48));
    float3 lane=lerp(base,asphalt,1-smoothstep(-aa,aa,road+rough*.22));
    // Vehicles give way to the worn cobbles of the forecourt. The pale
    // paving continues along the waterfront at the end of a street.
    float apron=1-smoothstep(-.38,.075,yard+rough*1.75);
    return lerp(lane,square,apron);
}
