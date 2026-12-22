// Called from CityScene::stageField. Rigid aircraft and ordnance go through
// the same instance stream, depth test, reflection and shadow path as troops.
if (active && !fight.blocked && t<FieldFrame::settled) {
    const auto from=fight.district[0],to=fight.district[1];
    auto a=center(from),b=center(to);
    float yaw=std::atan2(b.x-a.x,b.z-a.z);
    const P side{std::cos(yaw),0,-std::sin(yaw)};
    const P teamPaint=tint(D2D1::ColorF(fight.color[0]));
    auto missile=[&](P origin,P destination,float u,float arc,float k) {
        if (u<=0 || u>=1) return;
        ++totals.missiles;
        auto path=[&](float v) {
            return mix(origin,destination,v)+P{0,4*arc*v*(1-v),0};
        };
        auto v=destination-origin;
        float angle=std::atan2(v.x,v.z);
        float pitch=std::atan2(v.y+4*arc*(1-2*u),std::hypot(v.x,v.z));
        emit(U::Missile,path(u),k,angle,teamPaint,1,0,1,0,0,pitch);
        for (int n=1;n<=13;++n) {
            float age=n*.017f;
            if (u<age) break;
            auto p=path(u-age);
            emit(U::Glint,p,k*(.118f+1.25f*age),age*13,{.59f,.63f,.65f},.71f-3*age,4,1,0,0,0,age*21);
            if (n<=4) emit(U::Glint,p,k*.36f,0,{1.9f,.84f,.11f},1-n*.14f,3);
        }
    };
    auto target=location(to,std::max(0,fight.strength[1]-1));
    if (fight.base) {
        auto launch=a+P{0,1.13f,0};
        missile(launch,target,(t-.04f)/.88f,6.15f,1.26f);
        emit(U::Glint,launch,1.7f,0,{1.5f,.6f,.3f},1-smooth(.03f,.32f,t),3);
        burst(target,t-.91f,1.34f);
    } else if (fight.strength[0]>=3) {
        ++totals.helicopters;
        auto chopper=[&](float time) {
            float u=time/FieldFrame::settled;
            auto p=mix(a,b,-.35f+1.82f*u);
            p.y=4.23f+1.15f*std::cos(6.283f*u)+.12f*std::sin(time*12);
            return p+side*(1.82f+.46f*std::sin(3.14159f*u));
        };
        auto p=chopper(t);
        float scaleK=1.08f*smooth(0,.13f,t)*(1-smooth(1.62f,FieldFrame::settled,t));
        emit(U::Helicopter,p,scaleK,yaw,teamPaint,1);
        emit(U::Rotor,p+P{0,.76f*scaleK,0},scaleK,yaw+t*20,teamPaint,1);
        emit(U::Ground,{p.x,.054f,p.z},scaleK*1.44f,yaw,{},.58f,1,1.55f);
        missile(chopper(.45f)+side*.84f,target,(t-.45f)/.47f,.52f,.87f);
    }
}
for (UINT i=0;i<frame.count;++i) {
    auto damage=field.ruin.sites[i];
    if (!damage.strikes) continue;
    auto hit=scorch(frame,int(i));
    if (hit[3]<=.001f) continue;
    float seed=hash(i+9821);
    P centerHit{hit[0],.04f,hit[1]};
    if (!visible(centerHit,10)) continue;
    auto pos=location(i,56,true);
    float yaw=seed*6.28318f;
    auto crater=location(i,58,true);
    emit(U::Ground,crater+P{0,.016f,0},.93f+hit[3],yaw,{},.92f,8,.84f,0,0,0,seed*11);
    ++totals.craters;
    for (int n=0;n<7;n++) {
        float x=n*2.39996f+seed;
        float r=.62f+hash(n+i*701)*1.43f;
        emit(U::Rubble,centerHit+P{r*std::cos(x),0,r*std::sin(x)},.46f+hit[3],x,{},1);
    }
    float heat=std::min(1.f,hit[3]*1.87f);
    if (damage.wrecks) {
        if (field.troops[i]>=2) pos=location(i,62,true);
        emit(U::Wreck,pos,1.14f,yaw,{},1);
        ++totals.wrecks;
        pos.y+=.49f;
    } else {
        pos=crater;
        heat*=.47f;
    }
    // Quantized idle clock keeps distant fire cheap and photo mode still.
    float age=field.embers+seed*5;
    float flicker=.81f+.11f*std::sin(age*14)+.08f*std::sin(age*31);
    emit(U::Glint,pos,1.39f*heat,0,{1.33f,.46f,.095f},.81f*flicker,3,1.15f);
    for (int j=0;j<7;j++) {
        float life=std::fmod(age*.37f+j/7.f,1.f);
        float phase=seed*33.f+j;
        float drift=std::sin(phase*3)*.27f;
        P q=pos+P{life*life*2.1f+drift,life*3.65f,.34f*life+std::cos(phase)*.25f};
        float flame=1-smooth(.06f,.28f,life);
        emit(U::Glint,q,(.36f+.76f*life)*(.68f+.49f*heat),phase+.76f*life,
             mix({.124f,.13f,.136f},{1.36f,.52f,.09f},flame*flicker),
             .78f*(1-life),4,1.2f,0,0,0,phase+life*4);
    }
}
