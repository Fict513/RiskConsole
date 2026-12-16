// The technical view projects the actual facility mesh into a small cached
// depth buffer. Ink visible edges only, including the pivots of tower dishes.
ID2D1Bitmap1* Play::schematic(ID2D1DeviceContext* ctx,const CityScene& city,int type) {
    auto& cache=schematics.at(type-1);
    if (cache) return cache.Get();
    const auto& model=city.models.at(type-1);
    constexpr int width=640,height=390;
    struct Pixel {float depth=-10000,light=0,edge=0;};
    struct Point {float x,y,z;};
    std::vector<Pixel> pixels(width*height);
    auto project=[](const CityScene::Vertex& v,const CityScene::Part& part) {
        float x=v.position[0]+part.pivot[0];
        float y=v.position[1]+part.pivot[1];
        float z=v.position[2]+part.pivot[2];
        float d=.52f*x+.854f*z;
        return Point{.854f*x-.52f*z,.41f*d-.912f*y,.912f*d+.41f*y};
    };
    float x0=10000,x1=-10000,y0=10000,y1=-10000;
    for (const auto& part:model.pieces) for (const auto& vertex:part.points) {
        auto v=project(vertex,part);
        x0=std::min(v.x,x0);x1=std::max(v.x,x1);
        y0=std::min(v.y,y0);y1=std::max(v.y,y1);
    }
    if (!(x1>x0 && y1>y0)) return nullptr;
    float scale=std::min((width-28)/(x1-x0),(height-20)/(y1-y0));
    for (const auto& part:model.pieces) {
        std::vector<Point> points;
        points.reserve(part.points.size());
        for (const auto& vertex:part.points) {
            Point p=project(vertex,part);
            points.push_back({(p.x-(x0+x1)*.5f)*scale+width*.5f,(p.y-(y0+y1)*.5f)*scale+height*.5f,p.z*scale});
        }
        for (size_t k=0;k<part.triangles.size();k+=3) {
            auto a=points[part.triangles[k]],b=points[part.triangles[k+1]],c=points[part.triangles[k+2]];
            float det=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
            if (std::abs(det)<.001f) continue;
            float dx=((b.z-a.z)*(c.y-a.y)-(c.z-a.z)*(b.y-a.y))/det;
            float dy=((c.z-a.z)*(b.x-a.x)-(b.z-a.z)*(c.x-a.x))/det;
            float light=std::clamp((.39f+.35f*dx+.75f*dy)/std::sqrt(1+dx*dx+dy*dy),0.f,1.f);
            float wa=std::abs(det)/std::max(.1f,std::hypot(c.x-b.x,c.y-b.y));
            float wb=std::abs(det)/std::max(.1f,std::hypot(c.x-a.x,c.y-a.y));
            float wc=std::abs(det)/std::max(.1f,std::hypot(b.x-a.x,b.y-a.y));
            int l=std::max(1,int(std::min({a.x,b.x,c.x}))),r=std::min(width-2,int(std::max({a.x,b.x,c.x})));
            int top=std::max(1,int(std::min({a.y,b.y,c.y}))),bottom=std::min(height-2,int(std::max({a.y,b.y,c.y})));
            for (int j=top;j<=bottom;++j) for (int i=l;i<=r;++i) {
                float u=((i-a.x)*(c.y-a.y)-(j-a.y)*(c.x-a.x))/det;
                float v=((j-a.y)*(b.x-a.x)-(i-a.x)*(b.y-a.y))/det;
                float w=1-u-v;
                if (u<0 || v<0 || w<0) continue;
                auto& p=pixels[j*width+i];
                float depth=a.z*w+b.z*u+c.z*v;
                if (depth>p.depth) p={depth,light,std::min({wa*w,wb*u,wc*v})};
            }
        }
    }
    std::vector<UINT> image(width*height);
    for (int i=width+1;i<width*(height-1)-1;++i) {
        auto p=pixels[i];
        if (p.depth<=-9999) continue;
        bool edge=false;
        for (int delta:{-width,width,-1,1})
            if (std::abs(pixels[i+delta].depth-p.depth)>3 || std::abs(pixels[i+delta].light-p.light)>.18f) edge=true;
        float l=edge?1.f:p.edge<.66f?.69f:.13f+p.light*.28f;
        image[i]=0xff000000u|(UINT(19+220*l)<<16)|(UINT(80+175*l)<<8)|UINT(78+165*l);
    }
    auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    winrt::check_hresult(ctx->CreateBitmap({width,height},image.data(),width*4,props,&cache));
    return cache.Get();
}

void Play::drawExchange(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,IDWriteTextFormat* title,
                        IDWriteTextFormat* heading,IDWriteTextFormat* body,float w,float h,const CityScene& city) {
    buttons.clear();forecastVisible=false;
    Glass ui(ctx,brush,w,h,pointer,contrast);
    const auto& g=*game;
    const auto& p=g.players[g.current];
    const bool build=choices.front().first<tradeMenu;
    const int first=optionPage*5,rows=build?3:std::min(5,int(choices.size())-first);
    const auto mint=ui.mint,gold=ui.gold,paper=ui.paper,dark=Glass::night;
    auto stars=[](int n){return std::to_wstring(n)+(n==1?L" star":L" stars");};
    auto hit=[&](D2D1_RECT_F r,UINT id){buttons.push_back({ui.hit(r),id});};
    auto tab=[&](D2D1_RECT_F r,const wchar_t* text,UINT id,bool active,bool enabled) {
        ui.tab(r,text,heading,active,enabled);
        if (enabled && !active) {
            if (int(buttons.size())==focus) ui.brackets(r,true);
            hit(r,id);
        }
    };
    ui.headingBar(L"STAR TRADING",title,336,730);
    ui.label(g.sideName(g.current),heading,{743,77,987,108},paper,Glass::trail);
    ui.label(L"★",body,{995,78,1017,105},mint,Glass::center);
    ui.label(std::to_wstring(p.stars),heading,{1019,77,1050,106},paper,Glass::center);
    ui.fill({1057,69,1069,108},mint);
    ui.rule(404,124,683,build?L"FACILITY TYPE":L"BONUS TROOPS",heading);
    ui.rule(688,124,1040,build?L"FACILITY INFO":L"REINFORCEMENTS",heading);

    int preview=first,next=first;
    auto rowRect=[](int j){return D2D1_RECT_F{413,172+j*67.f,676,226+j*67.f};};
    // Only enabled prices enter controller focus. A locked middle facility
    // keeps its place in the diagram without consuming a focus index.
    for (int j=0;j<rows;++j) {
        const UINT id=build?UINT(buildMilitary+j):choices[first+j].first;
        if (next>=int(choices.size()) || choices[next].first!=id) continue;
        const auto row=rowRect(j);
        if (ui.hot(row)) focus=int(buttons.size());
        if (focus==int(buttons.size())) preview=next;
        hit(row,id);++next;
    }
    for (int j=0;j<rows;++j) {
        const int cost=build?rules.facilityCosts[j+1]:first+j+1;
        const bool locked=build && !g.facilityEnabled(j+1);
        const bool enabled=!locked && p.stars>=cost;
        const D2D1_RECT_F row=rowRect(j);
        const bool chosen=enabled && choices[preview].first==(build?UINT(buildMilitary+j):choices[first+j].first);
        const unsigned base=chosen?gold:enabled?Glass::teal:0x25443e;
        float y=row.top;
        ui.fill({413,y,654,y+19},base,contrast||chosen?1.f:.91f);
        ui.fill({413,y+19,654,y+39},dark,contrast?1.f:.88f);
        ui.fill({413,y+39,654,y+54},mint,contrast?1.f:enabled?.32f:.11f);
        const auto name=build?field::upper(facilityName(Facility(j+1))):field::upper(choices[first+j].second);
        const wchar_t* roles[]={L"DEFENSIVE STRONG POINT",L"STAR INCOME",L"RANGED ATTACK"};
        const auto detail=locked?std::wstring(L"LOCKED"):!enabled?L"SHORT BY "+field::upper(stars(cost-p.stars)):
                          build?std::wstring(roles[j]):field::upper(stars(cost));
        ui.label(name,heading,{420,y-1,626,y+20},chosen?dark:paper);
        ui.label(detail,body,{420,y+18,636,y+40},enabled||contrast?paper:0xc4cfc9);
        ui.insignia(650,y+27,27,chosen?gold:enabled?mint:0xa3b2a9,build?j+1:0);
        if (chosen) ui.brackets(row,true);
        if (enabled && recommendation().option==(build?UINT(buildMilitary+j):choices[first+j].first))
            ui.rank(393,y+26,8,mint);
    }
    const bool canBuild=(g.facilityEnabled(1)&&p.stars>=rules.facilityCosts[1]) ||
                        (g.facilityEnabled(2)&&p.stars>=rules.facilityCosts[2]) ||
                        (g.facilityEnabled(3)&&p.stars>=rules.facilityCosts[3]);
    tab({128,172,375,210},L"BONUS TROOPS",tradeStars,!build,true);
    tab({128,234,375,272},L"BUY FACILITIES",chooseFacility,build,canBuild);
    tab({128,296,375,334},L"HIRE COMMANDER",recruitCommander,false,p.commander<0 && p.stars>=2);
    ui.label(p.commander>=0?L"Commander in the field":L"Recruit for 2 stars",body,
             {128,349,375,379},mint,Glass::center);
    if (choices.size()>5) tab({413,518,676,552},optionPage?L"PREVIOUS OPTIONS":L"MORE OPTIONS",
                              optionPage?760:761,false,true);
    tab({856,557,1040,595},padInput?L"CANCEL   B":L"CANCEL   Esc",cancelTarget,false,true);

    const UINT selected=choices[preview].first;
    const int type=build?int(selected-buildMilitary)+1:0;
    const int cost=build?rules.facilityCosts[type]:int(selected-tradeMenu);
    const D2D1_RECT_F panel{702,172,1040,537};
    ui.fill(panel,contrast?field::black:0x11594f,contrast?1.f:.78f);
    ui.fill({709,177,1033,201},mint,contrast?1.f:.86f);
    ui.label(field::upper(choices[preview].second),heading,{715,179,943,202},dark);
    ui.label(field::upper(stars(cost)),body,{940,179,1027,202},dark,Glass::trail);
    const wchar_t* info[]={L"Add these troops to this turn’s draft, then deploy them to your districts.",
        L"This stronghold adds 1 to each defending die in the district where you place it.",
        L"Earn 1 extra star at the start of each turn while you hold this district.",
        L"Attack a rival district up to two steps away once per turn. A roll of 1 destroys the base."};
    ui.label(info[type],body,{713,213,1026,287},paper);
    ui.fill({709,287,1033,309},mint,contrast?1.f:.84f);
    ui.label(build?L"TECHNICAL DETAILS":L"DRAFT TOTAL",heading,{715,288,1027,311},dark);
    if (!contrast) {
        for (float x=716;x<1033;x+=12) ui.line(x,313,x,500,mint,.7f,.24f);
        for (float y=320;y<500;y+=12) ui.line(709,y,1033,y,mint,.7f,.24f);
    }
    if (build) {
        if (auto mesh=schematic(ctx,city,type))
            ctx->DrawBitmap(mesh,{714,313,1028,504},1,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
    } else {
        ui.hex(872,393,66,mint,2);ui.hex(872,393,59,mint,1);
        ui.rank(872,365,17,paper);
        ui.label(std::to_wstring(g.draft+rules.starTrades[cost]),title,{819,397,925,443},paper,Glass::center);
        ui.label(L"Troops to deploy",body,{714,465,1028,495},paper,Glass::center);
    }
    ui.fill({709,505,1033,531},mint,contrast?1.f:.85f);
    ui.label(L"STARS REMAINING",body,{717,508,941,530},dark);
    ui.label(std::to_wstring(p.stars-cost),heading,{940,507,1027,530},dark,Glass::trail);
    ui.frame(panel,mint,9);
    ui.label(padInput?L"D-pad   Browse options       A   Select       B   Cancel":
             build?L"Select a facility, then choose an empty friendly district.":L"Select a trade to add the troops to your draft.",
             body,{129,565,811,593},paper);
}
