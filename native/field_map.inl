// Viewer members. The tools use screen-space DIPs. Region tags use the same
// projection as the board and deliberately leave district hit testing alone.
    std::vector<std::pair<D2D1_RECT_F,UINT>> mapTools;
    std::vector<ComPtr<IDWriteTextLayout>> regionLabels;
    UINT mapTool(D2D1_POINT_2F p) const {
        for (const auto& tool:mapTools) if (field::inside(tool.first,p)) return tool.second;
        return 0;
    }
    void insignia(field::Panel& ui,float x,float y) {
        for (int i=0;i<3;++i) {
            const float d=30.f-4*i;
            ui.fill({x-d,y-6+6*i,x+d,y-2+6*i},i==0?0xf3cd79:0xc99c4c);
        }
        ui.disc(x,y,20,field::black);
        ui.ring(x,y,18,0xc6984e,1.3f);
        ui.ring(x,y,15,0x6a583b);
        // Five metal facets around the engraved center.
        for (int i=0;i<5;++i) {
            const float theta=1.25663706f*i;
            for (int j=-4;j<=4;++j) {
                const float dx=1.3f*j;
                const auto col=j<=0?0xffde8c:0xc28b3e;
                ui.line(x+std::sin(theta)*13,y-std::cos(theta)*13,x+std::cos(theta)*dx,
                        y+std::sin(theta)*dx,col,1.65f);
            }
        }
    }
    void consoleBar(ID2D1DeviceContext* ctx,float h,const std::wstring& facts) {
        field::Panel ui(ctx,brush.Get(),&play.paint);
        const auto center=DWRITE_TEXT_ALIGNMENT_CENTER;
        const auto& b=board();
        const bool game=bool(play.game),compact=split<625;
        ui.gradient({0,0,split,83},0x2f3a32,field::base);
        if (!b.art.empty() && !play.contrast) {
            if (!skyline || skylineArt!=b.art) {
                skyline=loadBitmap(ctx,mapArt/(L"pic"+b.art+L".png"));
                skylineArt=b.art;
            }
            const float end=std::min(570.f,split);
            const auto size=skyline->GetSize();
            float half=std::min(size.height*.5f,size.width*41.5f/end);
            ctx->DrawBitmap(skyline.Get(),{0,0,end,83},.48f,D2D1_INTERPOLATION_MODE_LINEAR,
                            {0,size.height*.5f-half,size.width,size.height*.5f+half});
            // Fade the mission photograph into the solid plate.
            constexpr int count=32;
            for (int i=0;i<count;++i) {
                float x=end*(.48f+.52f*i/count);
                ui.fill({x,0,x+end*.52f/count+.1f,83},0x1d2721,float(i)/count);
            }
        }
        ui.fill({0,0,split,80},field::black,play.contrast?1.f:.37f);
        if (!play.contrast) enamel.paint(ctx,{0,0,split,80});
        ui.fill({0,79,split,83},field::black);
        ui.line(0,79,split,79,0x6f7662);
        ui.fill({0,80,std::min(201.f,split*.33f),82},field::amber);
        if (!compact) insignia(ui,47,38);
        const float left=compact?17.f:94.f;
        float x=split-18;
        auto tool=[&](UINT id,float width,const std::wstring& label) {
            D2D1_RECT_F r{x-width,18,x,54};
            mapTools.push_back({r,id});
            const bool hot=field::inside(r,play.pointer);
            ui.button(r,false,hot);
            if (label.empty()) ui.chevron(x-width*.5f,35,id==VK_LEFT?-1.f:1.f,6,field::ivory,2);
            else ui.label(label,tag.Get(),{r.left,27,x,52},hot?field::mint:paper,center);
            x=r.left-7;
        };
        if (!play.handoff && !play.watchingFilm()) {
            if (!compact || !game) tool(VK_F2,compact?49.f:83.f,play.padInput?L"START":compact?L"F2":L"MENU   F2");
            if (split>720 || !game)
                tool(toggle3D,compact?56.f:72.f,std::wstring(view.enabled?L"3D   ":L"2D   ")+
                     (play.padInput?L"RS":std::wstring(1,play.keyLabel('V'))));
            if (game && split>650) tool(fitCity,128,play.padInput?L"OVERVIEW    LS":L"OVERVIEW    HOME");
        }
        if (!game && !play.library && play.landingSite<0 && !play.fieldBattle.demo && split>415) {
            x-=compact?0:12;
            tool(VK_RIGHT,33,L"");
            if (!compact) {
                ui.label(field::index(current+1)+L" / "+field::index(boards.size()),mono.Get(),
                         {x-70,28,x,50},field::mint,center);
                x-=77;
            }
            tool(VK_LEFT,33,L"");
        }
        if (game && !play.handoff) {
            const auto& g=*play.game;
            bool cyclePhase=g.phase==Phase::Draft || g.phase==Phase::Attack || g.phase==Phase::Fortify;
            float space=x-(left+(b.experimental?210.f:151.f));
            if (cyclePhase && space>=204) {
                const float cell=std::min(107.f,space/3);
                for (int i=2;i>=0;--i) {
                    bool live=int(g.phase)==i;
                    D2D1_RECT_F r{x-cell+2,18,x-2,53};
                    if (live) ui.button(r,true);
                    else ui.fill(r,field::black,.78f);
                    ui.fill({r.left,53,r.right,55},live?field::amber:field::seam);
                    ui.label(field::upper(phaseName(Phase(i))),tag.Get(),
                             {r.left,28,r.right,51},live?field::black:field::dim,center);
                    x-=cell;
                }
            } else if (space>90) {
                ui.label(field::upper(phaseName(g.phase)),tag.Get(),{x-94,27,x,49},field::amber,center);
                x-=95;
            }
        }
        const auto name=field::upper(b.name);
        auto* face=x-left<(b.experimental?210:154)?heading.Get():cityTitle.Get();
        float top=face==heading.Get()?19.f:6.f;
        ui.label(name,face,{left+1,top+2,x,56},0x000000);
        ui.label(name,face,{left,top,x,54},paper);
        ui.label(facts,tag.Get(),{left,55,split-6,77},play.contrast?0xffffff:0xc6dcc8);
        const float bottom=h-(game?39.f:play.landingSite>=0?35.f:33.f);
        ui.gradient({0,bottom,split,h},field::steel,0x111713);
        if (!play.contrast) enamel.paint(ctx,{0,bottom,split,h});
        ui.line(0,bottom,split,bottom,0x687969);
        if (!game) {
            std::wstring guide;
            if (play.fieldBattle.demo) {
                guide=play.padInput?L"Street battle    /    5 vs 3    /    B to stop":L"Street battle    /    5 vs 3    /    Esc to stop";
            } else if (play.landingSite>=0) {
                static const wchar_t* actions[]={L"Mech support",L"Air cover",L"Orbital strike"};
                guide=play.nuclearPreview?L"DomCommander   /   Nuclear explosion":
                    play.actionModel>=CityFrame::Walker?actions[play.actionModel-CityFrame::Walker]:
                    play.actionModel==CityFrame::Relay?L"Relay":play.actionModel==CityFrame::Flyover?L"Flyover":L"Dropship";
                guide+=play.padInput?L"    /    B to stop":L"    /    Esc to stop";
            } else if (play.padInput) {
                guide=play.library?L"A   Replay     LB   Example     X   Journal     B   Back":
                      compact?L"A   Select     Y   Roster     LB / RB   City     Start   Menu":
                      L"D-pad   Navigate      A   Select      Y   Commanders      LB / RB   Change city      Start   Menu";
            } else if (view.enabled && view.hasLayout()) guide=L"Structure preview    /    Tab to cycle    /    Home to fit";
            else if (view.enabled) guide=compact?L"Wheel zoom    /    Drag to orbit    /    Home to fit":
                L"Wheel to zoom      /      Right-drag to orbit      /      Middle-drag to pan      /      Home to fit";
            else guide=L"Select a district for connections    /    "+std::wstring(1,play.keyLabel('V'))+L" for 3D";
            ui.label(guide,tag.Get(),{21,h-24,split-12,h-1},play.contrast?0xffffff:field::dim);
            if (split>810 && play.landingSite<0 && !view.hasLayout()) ui.bolt(split-18,h-16);
        }
        constexpr unsigned brass=0xc7aa66;
        ui.frame({8,90,split-8,bottom-7},brass,19,2);
        for (float edge:{8.f,split-8}) {
            const float dir=edge<20?1.f:-1.f;
            for (int i=-7;i<=7;++i) {
                float y=(bottom+83)*.5f+i*10;
                ui.line(edge,y,edge+dir*(i%5?4:9),y,0xd6e8c9,1,.55f);
            }
        }
        if (!view.enabled) {
            for (float grid=42;grid<split-14;grid+=65) ui.line(grid,84,grid,bottom-1,field::mint,1,.065f);
            for (float y=113;y<bottom-1;y+=65) ui.line(2,y,split-2,y,field::mint,1,.065f);
        }
        if (!game && view.enabled && !play.library && split>575 && view.overview()) {
            const float cx=54,cy=136;
            ui.disc(cx,cy,29,field::black,.68f);
            ui.ring(cx,cy,28,0x928f6b,1);
            for (int i=0;i<36;++i) {
                float a=i*.174532925f+view.bearing(),dx=std::sin(a),dy=-std::cos(a);
                const float r=(i%9)?23.f:19.f;
                ui.line(cx+r*dx,cy+r*dy,cx+26*dx,cy+26*dy,i?field::dim:field::amber,1);
            }
            auto old=D2D1::Matrix3x2F::Identity();
            ctx->SetTransform(D2D1::Matrix3x2F::Rotation(view.bearing()*57.29578f,{cx,cy}));
            for (int i=-4;i<=4;++i) {
                ui.line(cx,cy-15,cx+i,cy+1,field::amber,1.45f);
                ui.line(cx,cy+15,cx+i,cy+1,field::dim,1.45f);
            }
            ui.disc(cx,cy,2.5f,field::black);
            ctx->SetTransform(old);
            float nx=cx+34*std::sin(view.bearing()),ny=cy-34*std::cos(view.bearing());
            ui.label(L"N",mono.Get(),{nx-7,ny-8,nx+7,ny+9},field::amber,center);
        }
    }

    void hintMarker(field::Panel& ui,const Play::Hint& hint,const D2D1_RECT_F& clip) {
        if (size_t(hint.district)>=view.radii.size() || play.choosingAction()) return;
        const auto pos=view.markers[hint.district];
        const float r=view.radii[hint.district]+9;
        const float x=std::clamp(pos.x,clip.left+r+8,clip.right-r-8);
        const float y=std::clamp(pos.y,clip.top+r+8,clip.bottom-r-8);
        if (std::abs(pos.x-x)>r || std::abs(pos.y-y)>r) {
            const float d=std::hypot(pos.x-x,pos.y-y);
            const float dx=(pos.x-x)/d,dy=(pos.y-y)/d;
            ui.disc(x,y,13,field::black,.92f);
            ui.ring(x,y,13,field::mint,1.5f);
            for (float sign:{-1.f,1.f})
                ui.line(x+dx*6,y+dy*6,x-4*dx+sign*6*dy,y-4*dy-sign*6*dx,field::mint,2.8f);
            return;
        }
        // Mint is always IRIS. A separate gold ring belongs to input focus.
        for (int pass:{0,1}) {
            const float width=pass?2.5f:5.5f;
            const unsigned color=pass?field::mint:field::black;
            ui.frame({pos.x-r,pos.y-r,pos.x+r,pos.y+r},color,9,width);
            for (float dir:{-1.f,1.f}) ui.line(pos.x,pos.y-r+3,pos.x+dir*7,pos.y-r-3,color,width);
        }
    }

    void actionBar(field::Panel& ui,float h,const Play::Hint& hint) {
        const auto& game=*play.game;
        const bool pad=play.padInput;
        float end=split-14;
        if (!hint.text.empty() && !play.choosingAction()) {
            const float size=std::min(split-28,std::clamp(split*.42f,330.f,460.f));
            adviceRect={end-size,h-34,end,h-5};
            const bool hot=field::inside(adviceRect,play.pointer);
            ui.fill(adviceRect,hot?0x295846:0x153b31);
            ui.fill({end-size,h-34,end-size+4,h-5},field::mint);
            ui.rank(end-size+18,h-20,6,field::mint);
            ui.label(L"IRIS",tag.Get(),{end-size+32,h-27,end-size+68,h-4},field::mint);
            ui.label(hint.text,tag.Get(),{end-size+74,h-27,end-44,h-5},field::ivory);
            ui.fill({end-38,h-31,end-4,h-8},field::black);
            ui.label(pad?L"RB":std::wstring(1,play.keyLabel('G')),tag.Get(),{end-38,h-27,end-4,h-5},
                     field::mint,DWRITE_TEXT_ALIGNMENT_CENTER);
            end-=size+12;
        }
        if (pad) {
            float x=16;
            auto key=[&](const wchar_t* code,const std::wstring& label,unsigned color,float width) {
                if (x+width>end) return;
                ui.disc(x+11,h-19,12,field::black);
                ui.disc(x+11,h-19,10,color);
                ui.label(code,tag.Get(),{x,h-27,x+22,h-4},field::black,DWRITE_TEXT_ALIGNMENT_CENTER);
                ui.label(label,tag.Get(),{x+29,h-27,x+width,h-4},field::ivory);
                x+=width;
            };
            if (play.tape) {
                key(L"A",play.playing?L"Pause":L"Play",0x82e199,94);
                key(L"B",L"History",0xff9987,95);
                ui.label(L"D-pad   Orders / turns     LB   Start     RB   Speed",tag.Get(),{x,h-27,end,h-4},field::dim);
            } else if (play.aiTurn()) {
                ui.label(L"LB / RB   AI speed      B   Leave close-up      LS   Overview",tag.Get(),{x,h-27,end,h-4},field::ivory);
            } else {
                key(L"A",play.confirmLabel(keyFocus?hovered:-1),0x82e199,104);
                if (!play.handoff) key(L"B",play.fieldBattle.following?L"Exit view":play.focus>=0?L"Back":play.targeting()?L"Cancel":L"Overview",0xff9987,100);
                if (!play.handoff && !play.choosingAction()) {
                    key(L"X",play.focus>=0?L"Map":L"Actions",0x81cfff,98);
                    if (game.validate(game.current,{Order::EndPhase}))
                        key(L"Y",game.phase==Phase::Fortify?L"End turn":L"Next phase",field::amber,117);
                    if (end-x>108)
                        ui.label(play.focus<0?L"D-pad   Districts":L"D-pad   Actions",tag.Get(),{x,h-27,end,h-4},field::dim);
                }
            }
        } else if (end>=247) {
            ui.fill({23,h-24,33,h-16},0xf4c974);
            ui.label(L"Town hall",body.Get(),{40,h-31,119,h-6},muted);
            ui.disc(132,h-20,4,paper);
            ui.label(L"Commander",body.Get(),{144,h-31,244,h-6},muted);
            if (end>=492 && std::any_of(game.cells.begin(),game.cells.end(),[](auto& c){return c.facility!=Facility::None;}))
                ui.label(L"M  Base    B  Tower    R  Missile",body.Get(),{248,h-31,end,h-6},muted);
        }
    }

    void showRoute(ID2D1DeviceContext* ctx,int from,int to) {
        const auto a=view.markers[from],b=view.markers[to];
        const float length=std::hypot(b.x-a.x,b.y-a.y);
        const float start=view.radii[from]+4,end=length-view.radii[to]-5;
        if (end-start<9) return;
        const float dx=(b.x-a.x)/length,dy=(b.y-a.y)/length;
        field::Panel ui(ctx,brush.Get());
        const float x=a.x+end*dx,y=a.y+end*dy;
        for (int pass=0;pass<2;++pass) {
            const unsigned color=pass?field::amber:field::black;
            const float width=pass?2.5f:5;
            ui.line(a.x+dx*start,a.y+dy*start,x,y,color,width);
            for (float side:{-1.f,1.f})
                ui.line(x+dx,y+dy,x-7*dx+side*5*dy,y-7*dy-side*5*dx,color,width);
        }
    }
    void regionTags(ID2D1DeviceContext* ctx,float h) {
        if (play.game || selected>=0 || play.landingSite>=0 || !view.overview() || split<530 || play.library) return;
        field::Panel ui(ctx,brush.Get(),&play.paint);
        const auto& b=board();
        regionLabels.resize(b.regions.size());
        std::vector<D2D1_RECT_F> used;
        for (size_t n=0;n<b.regions.size();++n) {
            const auto& region=b.regions[n];
            D2D1_POINT_2F mid{};
            int count=0;
            for (size_t i=0;i<b.districts.size();++i) if (b.districts[i].region==n) {
                const auto& p=view.markers[i];
                mid.x+=p.x;mid.y+=p.y;++count;
            }
            if (!count) continue;
            mid.x/=count;mid.y/=count;
            // Anchor to real land even when a borough contains offshore islands.
            float distance=1e9f;
            D2D1_POINT_2F anchor{};
            for (size_t i=0;i<b.districts.size();++i) if (b.districts[i].region==n) {
                const auto& p=view.markers[i];
                float d=std::hypot(p.x-mid.x,p.y-mid.y);
                if (d<distance) {anchor=p;distance=d;}
            }
            auto& run=regionLabels[n];
            if (!run) {
                const auto label=field::upper(region.name);
                check_hresult(write->CreateTextLayout(label.c_str(),UINT32(label.size()),tag.Get(),390,28,&run));
            }
            DWRITE_TEXT_METRICS metrics{};
            check_hresult(run->GetMetrics(&metrics));
            const float width=std::ceil(metrics.width)+42;
            const float left=std::round(std::clamp(anchor.x-width*.5f,20.f,split-20-width));
            const bool active=hovered>=0 && b.districts[hovered].region==n;
            for (float offset:{-36.f,14.f,-65.f,43.f,-93.f,71.f}) {
                const float y=std::round(anchor.y+offset);
                if (y<97 || y>h-69 || (left<88 && y<169)) continue;
                D2D1_RECT_F r{left,y,left+width,y+23};
                auto crosses=[&](D2D1_RECT_F a){
                    return a.left<r.right+4 && a.right>r.left-4 && a.top<r.bottom+5 && a.bottom>r.top-5;
                };
                if (std::any_of(used.begin(),used.end(),crosses)) continue;
                used.push_back(r);
                const unsigned light=active?field::amber:0xe2efda;
                ui.line(anchor.x,anchor.y,anchor.x,y+10,field::black,3);
                ui.line(anchor.x,anchor.y,anchor.x,y+10,light,1);
                ui.disc(anchor.x,anchor.y,3.7f,field::black);
                ui.disc(anchor.x,anchor.y,2,light);
                ui.fill({left-1,y-1,r.right+1,y+25},0x000000,.59f);
                ui.fill(r,0x0a1716,play.contrast?1.f:.92f);
                ui.fill({left,y,left+27,y+23},active?field::amber:palette[n%palette.size()]);
                ui.line(left+27,y+23,r.right,y+23,active?field::amber:palette[n%palette.size()],1.5f);
                ui.label(L"+"+std::to_wstring(region.bonus),tag.Get(),{left,y+4,left+27,r.bottom},
                         active?field::black:0xffffff,DWRITE_TEXT_ALIGNMENT_CENTER);
                ctx->DrawTextLayout({left+34,y+4},run.Get(),ui.ink(light));
                break;
            }
        }
    }

