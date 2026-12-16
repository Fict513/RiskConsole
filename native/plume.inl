// Sampling any point in the animation must give the same picture, even after
// a skip, a camera change, or a device reset. Never consume match randomness.
struct Puff {
    float x,y,z,r,heat,alpha,kind,seed,aspect,angle,depth,bias;
};
struct Plume {
    float x[4],y[4],z[4],side[4],up[4],phase[4];
    Puff particles[256];
};
static_assert(sizeof(Plume)==96+256*48);

UINT samplePlume(Plume& out,const Params& projection,const CityFrame& frame,
                 float x,float y,float z,float age) {
    std::copy_n(projection.x,4,out.x);
    std::copy_n(projection.y,4,out.y);
    std::copy_n(projection.z,4,out.z);
    float sn=std::sin(frame.heading),cs=std::cos(frame.heading),ct=std::cos(frame.tilt);
    out.side[0]=cs;out.side[2]=-sn;
    out.up[0]=-sn*ct;out.up[1]=std::sin(frame.tilt);out.up[2]=-cs*ct;
    out.phase[0]=age;
    auto smooth=[age](float lo,float hi) {
        float t=std::clamp((age-lo)/(hi-lo),0.f,1.f);
        return t*t*(3-2*t);
    };
    UINT count=0;
    auto add=[&](float dx,float dy,float dz,float radius,float heat,float alpha,
                 float kind,float seed,float aspect=1,float angle=0,float bias=0) {
        if (alpha<=.001f || radius<=.001f || count>=std::size(out.particles)) return;
        float depth=dx*projection.eye[0]+dy*projection.eye[1]+dz*projection.eye[2]+bias;
        out.particles[count++]={x+dx,y+dy,z+dz,radius,heat,alpha,kind,seed,aspect,angle,depth,bias};
    };
    auto rnd=[](UINT i) {
        i^=0x9747b28cu;i^=i>>16;i*=0x7feb352du;i^=i>>15;i*=0x846ca68bu;i^=i>>16;
        return float(i&65535)/65535.f;
    };
    const float t=age,flash=1-smooth(.005f,.155f),fire=1-smooth(.18f,.65f);
    const float growth=1-std::exp(-t*8),drift=4*t*t;
    const float height=1.4f+17*growth+10*t;
    const float radius=1.5f+8.1f*growth+2.2f*t;
    const float spread=std::sqrt(t);
    const float fade=1-smooth(.70f,1);
    // A short central flare, a circular wave and two layers of ground dust.
    add(0,.3f,0,13+40*spread,1,1.5f*flash+.34f*fire,1,0,.75f,0,3);
    add(0,.15f,0,3+42*spread,fire,.74f*(1-smooth(.15f,.55f)),2,0);
    add(0,.23f,0,1+31*spread,fire,.62f*(1-smooth(.08f,.45f)),2,0);
    for (UINT i=0;i<66;++i) {
        float a=i*2.399963f,seed=rnd(i),u=rnd(i+101);
        float ring=1.4f+(i%3?28.f:14.f)*spread*(.66f+.36f*u);
        float lift=.2f+(1.3f+seed*3)*growth;
        add(std::cos(a)*ring,lift*.52f,std::sin(a)*ring,
            (1.7f+3*seed)*(.35f+growth),flash*.7f+.095f*fire,
            (.49f+.32f*u)*(1-smooth(.23f+seed*.2f,.76f+u*.2f)),4,u,.53f+seed*.4f,.34f*(u-.5f));
    }
    // Rising central column with widening, curling shoulders at its top.
    for (UINT i=0;i<37;++i) {
        float u=i/37.f,seed=rnd(202+i),a=i*2.399963f+t*3;
        float w=.35f+growth*(1.3f+1.1f*std::abs(u-.45f)+2.7f*u*u*u*u);
        float r=w*(.28f+seed*.59f);
        add(drift*u+r*std::cos(a),u*height,r*std::sin(a),
            w*(.78f+.74f*rnd(304+i)),fire*(.52f+.55f*u)+flash*.56f,
            .91f*fade,0,seed,1.34f,.15f*std::sin(a));
    }
    add(drift,height,0,radius*.95f,fire,fade,0,.48f,.68f);
    // Rolling torus around the luminous underside, then a turbulent crown.
    for (UINT i=0;i<62;++i) {
        float seed=rnd(i+413),u=rnd(i+522),a=i*2.399963f+.08f*t;
        float roll=t*3.6f+seed*.85f;
        float radial=radius*(i<36?.65f+.11f*std::sin(roll):.53f*std::sqrt(u));
        float lift=radius*(i<36?.16f-.25f*std::cos(roll):.29f+.25f*seed);
        float hot=(i<36?.49f:.33f)*fire+.89f*flash+.17f*(u-.45f);
        add(drift+radial*std::cos(a),height+lift,radial*std::sin(a),
            radius*(.32f+.22f*u),std::max(hot,0.f),fade*.96f,0,seed,.88f,seed+t*.36f);
    }
    // Bright belt under the cap and a porous halo, separated in depth from
    // the crown so the smoke occludes the far side as the player orbits.
    for (UINT i=0;i<26;++i) {
        float a=i*(6.2831853f/26),u=rnd(i+700);
        add(drift+radius*.82f*std::cos(a),height-radius*(.19f+.09f*u),
            radius*.82f*std::sin(a),radius*(.26f+u*.1f),1.23f*fire,
            .94f*fire,0,u,.61f);
    }
    add(drift,height-.19f*radius,0,radius*2.06f,.52f,1.04f*fire,1,0,.34f,0,radius);
    add(drift,height,0,radius*1.9f,1,1.95f*flash+.16f*fire,1,0,1,0,radius);
    add(drift*.5f,height*.44f,0,8*growth,.14f,.6f*fire,1,0,1.5f,0,4);
    // Spark positions are analytic, so varying frame rates never affect them.
    for (UINT i=0;i<48;++i) {
        float a=i*2.399963f,u=rnd(900+i),life=t/(.21f+.39f*u);
        if (life<=0 || life>=1) continue;
        float d=(10+19*rnd(1001+i))*life,arc=3+15*rnd(1101+i);
        float dx=d*std::cos(a),dz=d*std::sin(a),dy=arc*4*life*(1-life);
        float angle=std::atan2((4*arc*(1-2*life))*out.up[1]-(dx*sn+dz*cs)*ct/life,
                               (dx*cs-dz*sn)/life);
        add(dx,dy,dz,.15f+.64f*(1-life),1,1-life,3,u,.17f,angle);
    }
    std::sort(out.particles,out.particles+count,[](const Puff& a,const Puff& b){return a.depth<b.depth;});
    return count;
}
