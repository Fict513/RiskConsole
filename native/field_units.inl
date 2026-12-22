// Miniatures use the same view and depth buffer as the buildings. Geometry
// and materials are shared across districts. The streamed data only contains
// a pose, placement and uniform color for each visible instance.
void FieldUnits::init(ID3D11Device* device) {
    static_assert(sizeof(UnitVertex)==44 && sizeof(Instance)==64);
    check_hresult(device->CreateVertexShader(unitVS,sizeof(unitVS),nullptr,&vs));
    check_hresult(device->CreatePixelShader(unitPS,sizeof(unitPS),nullptr,&ps));
    const D3D11_INPUT_ELEMENT_DESC input[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"BLENDINDICES",0,DXGI_FORMAT_R32_FLOAT,0,40,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"TEXCOORD",1,DXGI_FORMAT_R32G32B32A32_FLOAT,1,16,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"TEXCOORD",2,DXGI_FORMAT_R32G32B32A32_FLOAT,1,32,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"TEXCOORD",3,DXGI_FORMAT_R32G32B32A32_FLOAT,1,48,D3D11_INPUT_PER_INSTANCE_DATA,1}
    };
    check_hresult(device->CreateInputLayout(input,UINT(std::size(input)),unitVS,sizeof(unitVS),&layout));
    D3D11_BUFFER_DESC cb{};
    cb.ByteWidth=sizeof(Camera);cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;cb.Usage=D3D11_USAGE_DEFAULT;
    check_hresult(device->CreateBuffer(&cb,nullptr,&constants));
    std::vector<UnitVertex> mesh;
    std::vector<UINT> faces;
    constexpr UINT team=0x1000000,ink=0x182326,boots=0x222729,pad=0x344344;
    constexpr UINT cloth=team|0xa7ada9,trim=team|0xf6faff,panel=team|0x7e8b87;
    auto quad=[&](V3 a,V3 b,V3 c,V3 d,V3 n,UINT color,float joint) {
        UINT base=UINT(mesh.size());
        for (auto p:{a,b,c,d}) mesh.push_back({p,n,((color>>16)&255)/255.f,((color>>8)&255)/255.f,
            (color&255)/255.f,(color&team)?1.f:0.f,joint});
        for (UINT i:{0u,1u,2u,2u,3u,0u}) faces.push_back(base+i);
    };
    auto box=[&](float x,float y,float z,float w,float h,float d,UINT color,float joint=0.f,float pitch=0.f) {
        float cs=std::cos(pitch),sn=std::sin(pitch);
        auto rotate=[&](V3 p)->V3{return {p.x,p.y*cs-p.z*sn,p.z*cs+p.y*sn};};
        V3 p[8];
        for (int i=0;i<8;++i) p[i]=V3{x,y,z}+rotate({(i&1?.5f:-.5f)*w,(i&2?.5f:-.5f)*h,(i&4?.5f:-.5f)*d});
        quad(p[0],p[4],p[6],p[2],{-1,0,0},color,joint);
        quad(p[1],p[3],p[7],p[5],{1,0,0},color,joint);
        quad(p[2],p[6],p[7],p[3],rotate({0,1,0}),color,joint);
        quad(p[0],p[1],p[5],p[4],rotate({0,-1,0}),color,joint);
        quad(p[0],p[2],p[3],p[1],rotate({0,0,-1}),color,joint);
        quad(p[4],p[5],p[7],p[6],rotate({0,0,1}),color,joint);
    };
    auto bevel=[&](float y,float h,float w,float d,float taper,UINT color,float z=0.f) {
        for (int i=0;i<8;i++) {
            float a=(i-.5f)*.78539816f,b=a+.78539816f;
            auto ring=[&](float angle,float k,float level)->V3 {
                return {w*std::sin(angle)*k,level,z+d*std::cos(angle)*k};
            };
            auto x=ring(a,taper,y+h),u=ring(b,taper,y+h);
            quad(ring(a,1,y),ring(b,1,y),u,x,{.94f*std::sin((a+b)*.5f),.32f,.94f*std::cos((a+b)*.5f)},color,0);
            quad(x,u,{0,y+h,z},{0,y+h,z},{0,1,0},color,0);
        }
    };
    for (int part=0;part<Count;part++) {
        auto& batch=batches[part];
        batch.first=UINT(faces.size());
        if (part>=Ground) {
            quad({-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0},{0,0,1},0xffffff,0);
        } else if (part==Helicopter) {
            // Chin turret, faceted canopy, short hardpoints, tail and skids.
            bevel(-.27f,.31f,.53f,1.19f,1.1f,panel);
            bevel(.04f,.37f,.58f,1.26f,.63f,cloth);
            box(0,.26f,.56f,.78f,.39f,1.01f,0x397d87,0,.24f);
            box(0,.26f,.56f,.052f,.409f,1.04f,ink,0,.24f);
            box(0,.035f,1.13f,.54f,.064f,.19f,0xbff4ed);
            box(0,-.22f,.93f,.25f,.23f,.42f,ink);
            box(0,-.19f,1.29f,.088f,.077f,.52f,pad);
            box(0,.13f,-1.71f,.19f,.23f,2.36f,panel,0,.13f);
            box(0,.45f,-2.68f,.1f,.86f,.32f,trim,0,-.36f);
            box(0,.37f,-2.43f,1.05f,.07f,.23f,ink);
            box(0,.57f,0,.12f,.32f,.12f,ink);
            box(0,-.04f,0,2.13f,.096f,.38f,trim);
            for (float side:{-1.f,1.f}) {
                box(.29f*side,.36f,-.36f,.32f,.27f,.94f,pad);
                box(.29f*side,.38f,-.84f,.25f,.17f,.035f,ink);
                box(.87f*side,-.18f,.11f,.25f,.25f,.78f,panel);
                box(.87f*side,-.18f,.51f,.16f,.15f,.048f,0xf89c3e);
                for (float z:{-.58f,.49f}) box(.36f*side,-.37f,z,.067f,.31f,.079f,ink);
                box(.36f*side,-.53f,0,.09f,.085f,1.94f,ink);
            }
        } else if (part==Rotor) {
            for (float side:{-1.f,1.f}) {
                box(side*1.29f,0,0,2.5f,.045f,.142f,ink);
                box(0,0,side*1.29f,.142f,.045f,2.5f,ink);
                box(side*2.55f,0,0,.16f,.047f,.142f,0xf6d484);
                box(0,0,side*2.55f,.142f,.047f,.16f,0xf6d484);
            }
            box(0,.04f,0,.29f,.11f,.29f,pad);
        } else if (part==Missile) {
            box(0,0,0,.22f,.22f,1.38f,0xd2d8cf);
            box(0,0,.71f,.184f,.184f,.21f,0xf16733);
            box(0,0,.86f,.103f,.103f,.13f,0xffab3b);
            box(0,0,-.54f,.60f,.05f,.35f,ink);
            box(0,0,-.54f,.05f,.59f,.35f,ink);
            box(0,0,-.72f,.255f,.255f,.12f,0xfcbe46);
        } else if (part==Wreck) {
            for (float side:{-1.f,1.f}) {
                box(side*.36f,.15f,0,.23f,.25f,1.34f,0x252220);
                for (int j=-3;j<=3;++j) box(side*.48f,.14f,j*.185f,.035f,.14f,.13f,0x524037);
            }
            box(0,.32f,0,.62f,.24f,1.12f,0x442f23,0,.06f);
            bevel(.36f,.17f,.38f,.43f,.83f,0x27201d,-.06f);
            box(0,.39f,.62f,.123f,.11f,.98f,0x292424,0,.33f);
        } else if (part==Rubble) {
            box(0,.087f,0,.52f,.19f,.39f,0x564c45,0,.18f);
            box(.07f,.24f,0,.25f,.14f,.32f,0x8b7460,0,-.38f);
        } else if (part==Vehicle) {
            for (float s:{-1.f,1.f}) {
                box(s*.39f,.16f,0,.24f,.27f,1.36f,ink);
                for (int i=-3;i<=3;i++) box(s*.495f,.14f,i*.182f,.045f,.15f,.136f,0x41494b);
                box(s*.38f,.31f,0,.3f,.095f,1.44f,pad);
                for (int i=-4;i<=4;i++) box(s*.403f,.366f,i*.15f,.205f,.026f,.074f,0x202c2b);
                box(s*.36f,.364f,.42f,.28f,.019f,.105f,0xffe4a1);
                box(s*.29f,.276f,.697f,.135f,.085f,.032f,0xffd07e);
            }
            box(0,.31f,0,.65f,.22f,1.36f,panel);
            box(0,.425f,.43f,.68f,.084f,.47f,panel,0,.16f);
            bevel(.43f,.049f,.409f,.48f,.90f,ink,-.07f);
            bevel(.476f,.189f,.4f,.47f,.79f,cloth,-.07f);
            bevel(.665f,.055f,.191f,.19f,.9f,pad,-.13f);
            box(0,.564f,.727f,.098f,.09f,.93f,ink);
            box(0,.565f,1.15f,.135f,.125f,.19f,pad);
            box(.21f,.696f,-.24f,.065f,.079f,.125f,trim);
            for (int i=0;i<4;++i) box(0,.428f,-.60f+.059f*i,.45f,.027f,.029f,pad);
        } else {
            bool simplified=part==Small,melee=part==Runner || part==Slugger;
            for (int j=1;j<=2;j++) {
                float side=j==1?-1.f:1.f;
                box(.079f*side,.256f,0,.121f,.36f,.148f,panel,float(j));
                if (!simplified) {
                    box(.079f*side,.218f,.062f,.126f,.118f,.07f,pad,float(j));
                    box(.079f*side,.076f,.027f,.135f,.15f,.211f,boots,float(j));
                    box(.19f*side,.675f,.018f,.106f,.169f,.142f,trim,3);
                    box(.168f*side,.611f,.135f,.105f,.102f,.227f,pad,3,-.23f);
                    box(.162f*side,.646f,.239f,.104f,.105f,.10f,boots,3);
                }
            }
            box(0,.569f,0,.295f,.347f,.208f,cloth);
            if (simplified) {
                box(0,.80f,.019f,.261f,.151f,.229f,0x493d33);
                box(0,.965f,0,.287f,.178f,.266f,trim);
                box(.115f,.67f,.306f,.085f,.09f,.465f,ink,3);
            } else {
                box(0,.461f,0,.33f,.083f,.235f,ink);
                box(0,.625f,-.133f,.254f,.29f,.141f,pad);
                box(0,.641f,-.209f,.23f,.064f,.018f,trim);
                box(0,.656f,.111f,.248f,.143f,.041f,0x344347);
                for (float s:{-1.f,1.f}) box(.085f*s,.53f,.123f,.114f,.102f,.05f,0x606047);
                box(0,.743f,0,.273f,.07f,.223f,ink);
                box(0,.853f,.02f,.195f,.195f,.194f,0xd19462);
                box(0,.881f,.116f,.212f,.066f,.025f,ink);
                box(0,.891f,.132f,.147f,.026f,.013f,0x87dada);
                bevel(.907f,.043f,.145f,.166f,1.f,ink);
                bevel(.947f,.086f,.145f,.164f,.77f,trim);
                box(0,1.036f,0,.035f,.008f,.179f,0xfbe6c6);
                if (part==Scout) {
                    for (float s:{-1.f,1.f}) {
                        box(s*.065f,.86f,.208f,.104f,.109f,.18f,ink,3);
                        box(s*.065f,.86f,.30f,.073f,.071f,.018f,0x7cf0e8,3);
                        box(s*.15f,.745f,.225f,.082f,.215f,.104f,pad,3);
                    }
                } else if (melee) {
                    box(.166f,.809f,.298f,.058f,.507f,.063f,part==Runner?ink:0x966041,3,.37f);
                    box(.166f,.987f,.373f,part==Runner?.07f:.094f,.307f,.091f,
                        part==Runner?0x3e4946:0xffb96a,3,.37f);
                } else if (part==Support) {
                    box(.204f,.79f,.112f,.145f,.15f,.943f,0x4e5932,3);
                    box(.204f,.79f,-.31f,.162f,.17f,.109f,ink,3);
                    box(.204f,.79f,.483f,.156f,.16f,.078f,0xffc144,3);
                    box(.204f,.79f,.65f,.084f,.088f,.16f,ink,3);
                } else {
                    box(.128f,.694f,.237f,.089f,.125f,.472f,ink,3);
                    box(.128f,.714f,.545f,.056f,.062f,.288f,0x283336,3);
                    box(.128f,.579f,.317f,.076f,.148f,.082f,ink,3,.2f);
                    box(.128f,.77f,.283f,.055f,.046f,.141f,0x716448,3);
                }
            }
        }
        batch.count=UINT(faces.size())-batch.first;
        if (part<Ground) for (UINT i=batch.first;i<batch.first+batch.count;i++) {
            const auto& v=mesh[faces[i]];
            joints[part*4+int(v.joint)].push_back(v.p);
        }
    }
    immutable(device,UINT(mesh.size()*sizeof(UnitVertex)),D3D11_BIND_VERTEX_BUFFER,mesh.data(),&vertex);
    immutable(device,UINT(faces.size()*sizeof(UINT)),D3D11_BIND_INDEX_BUFFER,faces.data(),&indices);
}

void FieldUnits::submit(ID3D11DeviceContext* ctx,ID3D11DepthStencilState* readOnly,const Camera& camera) {
    UINT total=0;
    for (const auto& batch:batches) total+=UINT(batch.instances.size());
    if (!total) return;
    if (total>capacity) {
        Ptr<ID3D11Device> device;ctx->GetDevice(&device);
        if (!vs) init(device.Get());
        UINT size=(total+1023)&~1023u;
        D3D11_BUFFER_DESC b{};
        b.ByteWidth=size*sizeof(Instance);b.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        b.Usage=D3D11_USAGE_DYNAMIC;b.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        check_hresult(device->CreateBuffer(&b,nullptr,instance.ReleaseAndGetAddressOf()));
        capacity=size;
    }
    // Both views use the exact same instance order. Stream each pose once
    // across the reflection and main passes and retain it during rain.
    if (uploadNeeded) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check_hresult(ctx->Map(instance.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped));
        auto dst=static_cast<Instance*>(mapped.pData);
        for (auto& batch:batches) if (!batch.instances.empty()) {
            std::memcpy(dst,batch.instances.data(),batch.instances.size()*sizeof(Instance));
            dst+=batch.instances.size();
        }
        ctx->Unmap(instance.Get(),0);
        uploadNeeded=false;
    }
    ctx->UpdateSubresource(constants.Get(),0,nullptr,&camera,0,0);
    ctx->VSSetConstantBuffers(0,1,constants.GetAddressOf());
    ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
    ctx->IASetInputLayout(layout.Get());
    ctx->IASetIndexBuffer(indices.Get(),DXGI_FORMAT_R32_UINT,0);
    ID3D11Buffer* slots[]={vertex.Get(),instance.Get()};
    UINT strides[]={sizeof(UnitVertex),sizeof(Instance)},offsets[]={0,0};
    ctx->IASetVertexBuffers(0,2,slots,strides,offsets);
    UINT start=0;
    for (int j=0;j<Count;++j) {
        if (j==Ground && camera.right[3]!=0) break;
        const auto& batch=batches[j];
        if (j==Ground) ctx->OMSetDepthStencilState(readOnly,0);
        if (batch.instances.empty()) continue;
        ctx->DrawIndexedInstanced(batch.count,UINT(batch.instances.size()),batch.first,0,start);
        start+=UINT(batch.instances.size());
    }
    ctx->OMSetDepthStencilState(nullptr,0);
}

void CityScene::stageField(const CityFrame& frame,const FieldUnits::Camera& camera,float scale) {
    using U=FieldUnits;
    using P=U::V3;
    units.view=camera;
    units.uploadNeeded=true;
    units.flashCount=0;
    for (auto& batch:units.batches) batch.instances.clear();
    auto& totals=units.metrics;
    totals={};
    const auto& field=frame.field;
    const auto& fight=field.action;
    const float t=field.time;
    const bool active=fight.active() && UINT(fight.district[0])<frame.count && UINT(fight.district[1])<frame.count;
    if (!active && std::none_of(field.troops.begin(),field.troops.end(),[](int n){return n>0;})) return;
    auto hash=[](UINT i) {
        i^=i>>16;i*=0x7feb352du;i^=i>>15;i*=0x846ca68bu;i^=i>>16;
        return float(i&65535)/65535.f;
    };
    auto smooth=[](float a,float b,float v) {
        float u=std::clamp((v-a)/(b-a),0.f,1.f);
        return u*u*(3-2*u);
    };
    auto mix=[](P a,P b,float u) {return a+(b-a)*u;};
    auto tint=[](D2D1_COLOR_F c)->P {return {c.r,c.g,c.b};};
    auto center=[&](int district)->P {
        auto p=blocks[district].anchor;return {p.x,0,p.z};
    };
    auto visible=[&](P p,float margin) {
        auto inside=[&](const float* axis) {
            return std::abs(axis[0]*p.x+axis[1]*p.y+axis[2]*p.z+axis[3])<=1.f+
                margin*(std::abs(axis[0])+std::abs(axis[1])+std::abs(axis[2]));
        };
        return inside(camera.x) && inside(camera.y);
    };
    auto emit=[&](U::Model model,P pos,float size,float angle,P paint,float alpha,float type=0,
                  float aspect=1,float stride=0,float aim=0,float fall=0,float seed=0) {
        if (size<=.002f || alpha<=.001f || !visible(pos,size*2.f)) return;
        units.batches[model].instances.push_back({pos,size,std::sin(angle),std::cos(angle),type,aspect,
            paint.x,paint.y,paint.z,alpha,stride,aim,fall,seed});
    };
    // Slots are stable for the same district even when a squad is removed.
    // A newly built facility can occupy former standing positions.
    struct Slots {
        std::array<UINT,384> street;
        std::array<UINT,10> roof;
        UINT count,lookouts;
    };
    Slots slots[64];
    for (UINT i=0;i<frame.count;i++) {
        auto& map=slots[i];
        auto& block=blocks[i];auto& site=frame.sites[i];
        map.count=map.lookouts=0;
        if (!site.model) {
            // The map importer already sorted unobstructed positions.
            map.count=UINT(block.streetSpots.size());
            map.lookouts=site.blocks?std::min(UINT(block.roofSpots.size()),UINT(map.roof.size())):0;
            continue;
        }
        float clearance=dimensions(site.model).radius*site.scale;
        auto free=[&](float x,float z,float pad) {
            return (x-site.x)*(x-site.x)+(z-site.z)*(z-site.z)>(clearance+pad)*(clearance+pad);
        };
        if (site.blocks) for (UINT j=0;j<block.roofSpots.size() && map.lookouts<map.roof.size();j++) {
            auto roof=block.roofSpots[j];
            if (free(roof[0],roof[2],1.35f)) map.roof[map.lookouts++]=j;
        }
        for (UINT j=0;j<block.streetSpots.size() && map.count<map.street.size();j++) {
            auto spot=block.streetSpots[j];
            if (free(spot.x,spot.y,.24f)) map.street[map.count++]=j;
        }
    }
    auto location=[&](int district,int index,bool street=false)->P {
        const auto& block=blocks[district];
        const auto& s=slots[district];
        bool filtered=frame.sites[district].model!=0;
        if (!street && index%5==1 && UINT(index/5)<s.lookouts) {
            auto p=block.roofSpots[filtered?s.roof[index/5]:UINT(index/5)];
            const auto hit=scorch(frame,district);
            float fall=1-smooth(.3f,1.f,std::hypot(p[0]-hit[0],p[2]-hit[1])/hit[2]);
            return {p[0],p[1]*(1-hit[3]*fall)+.024f,p[2]};
        }
        if (s.count) {
            UINT slot=UINT(index)%s.count;
            auto p=block.streetSpots[filtered?s.street[slot]:slot];
            float d=index<int(s.count)?0:.22f;
            return {p.x+d*std::sin(index*2.4f),.025f,p.y+d*std::cos(index*2.4f)};
        }
        P p=center(district);
        float r=block.anchor.radius*(.42f+.49f*hash(index));
        return {p.x+r*std::cos(index*2.4f),.025f,p.z+r*std::sin(index*2.4f)};
    };
    const float size=std::clamp(13.f/scale,.98f,1.24f);
    auto stain=[&](P p,float seed,float progress) {
        ++totals.stains;
        emit(U::Ground,p+P{0,.012f,0},(.41f+seed*.19f)*progress,seed*6.f,{},.92f,2,.69f,0,0,0,seed*7);
    };
    for (const auto& set:field.stains) if (UINT(set.district)<frame.count) {
        for (int k=set.first;k<set.first+set.count;++k)
            stain(location(set.district,k),hash(set.district*417+k),1);
    }
    auto burst=[&](P p,float elapsed,float power) {
        if (elapsed<=0 || elapsed>=.97f) return;
        float f=1-smooth(.035f,.34f,elapsed);
        // Use the actual expanding fireball as the source, followed by a
        // softer ember tail. Light timing follows the same slowed clock.
        float tail=1-smooth(.09f,.71f,elapsed);
        units.flash(p+P{0,.58f+1.9f*elapsed,0},power*(1.56f*f+.35f*tail));
        emit(U::Glint,p,3.5f*power,0,{1.17f,.42f,.08f},.67f*f,3,.68f);
        // Ground shock front followed by tumbling pieces of masonry.
        // Closed-form trajectories keep pauses and replay seeks exact.
        emit(U::Ground,{p.x,.052f,p.z},(.34f+3.8f*std::sqrt(elapsed))*power,0,
             {.71f,.54f,.31f},.62f*(1-smooth(.06f,.47f,elapsed)),6);
        for (UINT j=0;j<9;j++) {
            const float arc=hash(j+327),life=elapsed/(.43f+.48f*arc);
            if (life>=1) continue;
            float angle=2.39996f*j;
            const float radius=life*power*(.78f+2.1f*hash(j+11));
            P bit={p.x+radius*std::cos(angle),.08f+.25f*(1-life)+4*life*(1-life)*(.58f+1.48f*arc),
                   p.z+radius*std::sin(angle)};
            emit(U::Glint,bit,power*(.073f+.095f*arc),angle+life*12,
                 mix({.22f,.17f,.14f},{1.18f,.54f,.11f},1-smooth(.03f,.36f,life)),
                 1-smooth(.76f,1.f,life),7,.76f);
        }
        for (UINT j=0;j<17;j++) {
            float v=hash(89+j),a=j*2.39996f,age=elapsed*(.75f+.47f*v);
            float w=(.11f+1.59f*age)*power;
            auto q=p+P{std::cos(a)*w,v*power*(.25f+2.51f*age),std::sin(a)*w};
            float glow=1-smooth(.02f,.43f,age);
            emit(U::Glint,q,(.24f+age*1.01f)*power,a+age,
                 mix({.30f,.31f,.32f},{1.25f,.58f,.12f},glow),.9f*(1-smooth(.25f,.69f,age)),4,1,0,0,0,a+age*3);
            emit(U::Glint,q,.61f*power,0,{1.42f,.63f,.15f},glow*.64f,3);
            emit(U::Glint,p+P{std::cos(a),2.2f*hash(j+210)-age*2,std::sin(a)}*(5*age*power),
                 (.07f+v*.12f)*power,a,{1.35f,.78f,.19f},1-smooth(.1f,.55f,age),3);
        }
    };
    // Emit animated streaks in both directions. Their clocks are offset by
    // figure, so repeated renders of a given time are deterministic.
    auto trail=[&](P a,P b,float phase,float width,P color) {
        auto d=b-a;
        float len=std::hypot(d.x,d.z);
        if (len<.08f) return;
        float half=std::min(.72f,len*.14f);
        emit(U::Glint,mix(a,b,phase),half,std::atan2(d.x,d.z),color,1,5,width/half,d.y/len);
    };
    #include "battle_effects.inl"
    const bool ended=t>=FieldFrame::settled;
    for (int i=0;i<int(frame.count);++i) {
        int side=!active?-1:i==fight.district[0]?0:i==fight.district[1]?1:-1;
        bool engaged=side>=0 && !ended;
        const int count=engaged?fight.strength[side]:field.troops[i];
        if (count<=0) continue;
        const int lost=engaged?fight.lost[side]:0;
        int against=engaged?fight.district[1-side]:i;
        const int opponents=engaged?fight.strength[1-side]:0;
        const P home=center(i),enemy=center(against);
        const P paint=tint(engaged?D2D1::ColorF(fight.color[side]):frame.sites[i].tint);
        float heading=std::atan2(enemy.x-home.x,enemy.z-home.z);
        float march=engaged && side==0?smooth(1.39f,FieldFrame::settled,t):0;
        bool captured=engaged && side==0 && fight.lost[1]==fight.strength[1];
        if (captured && march<.5f) totals.defending=against;
        bool close=scale>10.5f || engaged;
        for (int j=0;j<count;++j) {
            UINT id=i*417+j;
            float seed=hash(id),phase=hash(id+2981);
            bool run=engaged && side==0 && j<fight.runners();
            bool fallen=j>=count-lost;
            auto p=location(i,j,run);
            bool scout=p.y>.1f;
            float body=size*(.91f+.135f*seed);
            float stride=0,arm=0,fall=0;
            float start=.9f+seed*.129f;
            if (fallen) {
                float d=t-start;
                if (d>.14f) stain(p,seed,smooth(.14f,.33f,d));
                if (d>.76f) continue;
                if (d>0) {
                    ++totals.falls;
                    float k=smooth(0,.49f,d);
                    fall=1.55f*k;
                    p.y+=std::max(0.f,d*(.44f-d))*3.4f;
                    stride=std::sin(d*11)*.48f;
                    arm=.9f*k;
                    body*=1-smooth(.59f,.76f,d);
                }
            }
            ++totals.people;
            if (scout) ++totals.lookouts;
            auto target=opponents>0?location(against,(j*7+3)%opponents):home;
            float yaw=engaged?std::atan2(target.x-p.x,target.z-p.z):std::atan2(p.x-home.x,p.z-home.z)+(seed-.5f)*1.15f;
            bool firing=engaged && !fight.blocked && !run && !scout && !fight.base && t<start;
            auto model=scout?U::Scout:j%5==2?U::Support:U::Infantry;
            if (run) {
                ++totals.running;
                model=i%2?U::Runner:U::Slugger;
                float along=smooth(.045f+seed*.085f,.91f+phase*.1f,t);
                float step=t*24+j*1.41f;
                // Approach the front of the other formation, then rejoin.
                P forward{std::sin(heading),0,std::cos(heading)},right{forward.z,0,-forward.x};
                target=enemy-forward*2.15f;
                auto toward=target-p;
                yaw=std::atan2(toward.x,toward.z);
                p=mix(p,target,along*(1-march));
                p=p+right*(std::sin(along*3.14159f)*(.95f*seed-.48f));
                p.y=.026f+std::abs(std::cos(step))*.071f;
                stride=std::sin(step)*(.15f+.62f*(1-smooth(.85f,.99f,t)+march));
                float swing=std::sin((t-1.f)*16+phase*1.6f);
                arm=.26f+.34f*stride+smooth(.75f,.99f,t)*(.58f+.85f*swing);
                if (march>.12f && !captured) yaw+=3.14159f;
            } else if (firing) {
                float cycle=t*4.2f+phase;
                float u=cycle-std::floor(cycle);
                float heat=std::max(0.f,1-u*6);
                arm=-.18f*heat;
                auto a=p+P{std::sin(yaw)*.71f,.73f,std::cos(yaw)*.71f}*body;
                if (u<.34f) {
                    ++totals.shots[side];
                    P col=side?P{1.85f,.62f,.26f}:P{1.35f,1.39f,.63f};
                    trail(a,target+P{0,.44f,0},u/.34f,std::max(.044f,1.2f/scale),col);
                    emit(U::Glint,a,.49f,phase,col,heat,3);
                }
            }
            const bool transferring=captured && !fallen && j>=field.troops[i];
            if (transferring) {
                auto to=location(against,j-field.troops[i]);
                p=mix(p,to,march);
            }
            if (!fallen || t<=start) ++totals.standing[transferring && march>=.5f?against:i];
            if (!close) model=U::Small;
            emit(model,p,body,yaw,paint,1,0,1,stride,arm,fall,seed);
            emit(U::Ground,p+P{.048f,0,.034f},.39f*body,yaw,{},.63f,1,1.16f);
        }
        if (count>=2) {
            ++totals.armor;
            auto pos=location(i,56,true);
            float yaw=engaged?heading:std::atan2(pos.x-home.x,pos.z-home.z);
            auto dir=P{std::sin(yaw),0,std::cos(yaw)};
            float progress=engaged?t/.9f:0;
            // Advance under fire, kick back on recoil, then reverse into
            // the original slot so replacing the pose never jumps a tank.
            float roll=engaged && !fight.base?.68f*smooth(.02f,.48f,t)*(1-smooth(.99f,1.85f,t)):0;
            float kick=engaged?(1-smooth(0,.12f,t))*.19f:0;
            pos=pos+dir*roll;
            pos=pos-dir*kick;
            float wreck=engaged && count-lost<2?smooth(.94f,1.42f,t):0;
            emit(U::Vehicle,pos,1.19f*(1-wreck),yaw,paint*.87f,1);
            emit(U::Ground,pos,.94f,yaw,{},.71f,1,1.52f);
            if (opponents>0 && !fight.blocked && progress<=1 && !fight.base) {
                auto a=pos+dir*1.49f+P{0,.67f,0};
                auto b=location(against,opponents-1);
                auto q=mix(a,b,progress);q.y+=3.6f*progress*(1-progress);
                emit(U::Glint,q,.28f,yaw,{1.39f,.71f,.18f},1,3);
                emit(U::Glint,a,1.12f,yaw,{1.4f,.65f,.12f},1-smooth(0,.15f,t),3);
            }
        }
        if (lost>0) {
            for (int j=count-lost;j<count;++j)
                burst(location(i,j)+P{0,.28f,0},t-.90f-.041f*(j%3),fight.critical?1.38f:.88f);
        }
    }
    if (active && ended) for (int i=0;i<2;i++) {
        for (int j=fight.strength[i]-fight.lost[i];j<fight.strength[i];++j)
            stain(location(fight.district[i],j),hash(fight.district[i]*417+j),1);
    }
}
