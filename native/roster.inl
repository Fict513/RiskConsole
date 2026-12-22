// The setup sheet stages its assignments until Apply. The commander list can
// also be entered directly with C, preserving the one-step selection flow.
void Play::rosterCommand(UINT id) {
    buttons.clear();focus=-1;
    if (id==rosterOpen) {
        editingSetup=setupPage=false;
        rosterSeat=0;rosterChoice=options.lineup()[0];
    } else if (id==setupPlayers) {
        pendingSetup=options;
        editingSetup=setupPage=true;
        setupFocus=rosterSeat=0;rosterChoice=pendingSetup.lineup()[0];
    } else if (!picking()) return;
    else if (setupPage) {
        auto& s=pendingSetup;
        if (id==setupAccept || id==setupCancel) {
            if (id==setupAccept) options=s;
            editingSetup=setupPage=false;rosterChoice=-1;
        } else if (id==setupMore || id==setupFewer) {
            const int count=std::clamp(s.seats+(id==setupMore?1:-1),2,5);
            s.seats=count;
            s.resizeLocal(std::min(count,s.humans));
            if (count>2) s.neutrals=0;else s.manual=false;
            setupFocus=count+1;
            rosterSeat=std::min(rosterSeat,s.humans-1);
        } else if (id>=setupRole && id<setupRole+UINT(s.seats)) {
            const int seat=int(id-setupRole);
            // Local seats are contiguous in the save format. A role change
            // moves the human / AI boundary, keeping everyone's faction.
            if (seat>0) {
                auto cards=s.lineup();
                int old=s.humans;
                s.resizeLocal(seat<old?seat:seat+1);
                for (int i=old;i<s.humans;++i) s.guests[i-1]=cards[i];
                rosterSeat=std::min(seat,s.humans-1);
            }
            setupFocus=seat;
        } else if (id>=setupEdit && id<setupEdit+UINT(s.humans)) {
            setupFocus=rosterSeat=int(id-setupEdit);
            rosterChoice=s.lineup()[rosterSeat];setupPage=false;
        }
    } else {
        auto& s=editingSetup?pendingSetup:options;
        if (id>=rosterSeatMenu && id<rosterSeatMenu+UINT(s.humans)) {
            rosterSeat=int(id-rosterSeatMenu);rosterChoice=s.lineup()[rosterSeat];
        } else if (id>=rosterSlot && id<rosterSlot+15) rosterChoice=int(id-rosterSlot);
        else if (id==rosterAccept || id==rosterCancel) {
            if (id==rosterAccept) s.chooseLocal(rosterSeat,rosterChoice);
            if (editingSetup) {
                setupFocus=rosterSeat;setupPage=true;rosterChoice=s.lineup()[rosterSeat];
            } else rosterChoice=-1;
        }
    }
}

// A graphic for each commander's ability. The orbital projection, shield,
// squadron, relay and support emblems share the same etched-glass palette.
static void abilityGraphic(Glass& ui,ID2D1DeviceContext* ctx,int card) {
    // Vale's portrait fills the right column. Fit her squad into the ability bar.
    if (card==PortraitMotion::vale) {
        for (float dx:{-12.f,0.f,12.f}) {
            const float y=dx==0?398.f:402.f;
            ui.disc(758+dx,y,3.5f,Glass::night);
            ui.line(758+dx,y+5,758+dx,y+12,Glass::night,8);
        }
        return;
    }
    const auto ink=ui.paper,edge=ui.mint;
    constexpr float x=915,y=460;
    const D2D1_RECT_F rect{790,390,1040,532};
    ctx->PushAxisAlignedClip(rect,D2D1_ANTIALIAS_MODE_ALIASED);
    ui.fill(rect,ui.solid?field::black:0x0c5651,ui.solid?1.f:.84f);
    if (!ui.solid) {
        for (float i=793;i<1040;i+=12) ui.line(i,390,i,532,edge,.7f,.22f);
        for (float j=394;j<532;j+=12) ui.line(790,j,1040,j,edge,.7f,.22f);
        for (float radius:{42.f,55.f,76.f}) ui.ring(x,y,radius,edge,.7f,.4f);
        for (float dx:{-100.f,100.f}) for(int i=0;i<7;++i)
            ui.line(x+dx-6,y-15+i*5,x+dx+(i==3?9:2),y-15+i*5,edge,1,.65f);
    }
    auto line=[&](float a,float b,float c,float d,float width=2.f){
        ui.line(x+a,y+b,x+c,y+d,ink,width);
    };
    if (card==0) {
        ui.disc(x-111,y+145,177,edge,.23f);ui.ring(x-111,y+145,177,edge,2);
        ui.ring(x-111,y+145,181,ink,1);
        auto at=[&](float a,float b){return D2D1_POINT_2F{x+.95f*a-.31f*b,y+.31f*a+.95f*b};};
        auto link=[&](float a,float b,float c,float d,float width) {
            auto p=at(a,b),q=at(c,d);ui.line(p.x,p.y,q.x,q.y,ink,width);
        };
        link(-88,0,88,0,3);
        for (float dir:{-1.f,1.f}) {
            for(float j:{-11.f,0.f,11.f}) link(dir*24,j,dir*88,j,1.5f);
            for(int i=0;i<=8;++i) link(dir*(24+i*8),-11,dir*(24+i*8),11,1.3f);
        }
        auto p=at(0,-23),q=at(0,23);
        ui.line(p.x,p.y,q.x,q.y,Glass::night,32);
        link(-16,-23,-16,23,2);link(16,-23,16,23,2);
        for (float j:{-23.f,-12.f,12.f,23.f}) link(-16,j,16,j,2);
        link(0,-23,0,-36,4);link(0,23,0,31,6);
        ui.disc(q.x-3,q.y+8,4,ink);
    } else if (card==1 || card==3 || card==11 || card==14) {
        for (float a:{-53.f,0.f,53.f}) {
            const float b=a==0?-22.f:10.f;
            line(a,b-24,a,b+27,5);line(a,b-12,a-24,b+9,4);line(a,b-12,a+24,b+9,4);
            line(a-9,b+24,a,b+16);line(a+9,b+24,a,b+16);
        }
        if (card==3) {ui.ring(x,y,51,ink,3);line(-36,36,36,-36,3);}
    } else if (card==2 || card==7 || card==10 || card==13) {
        ui.hex(x,y,51,edge,2);ui.hex(x,y,42,ink,3);
        for (float dir:{1.f,-1.f}) {
            line(0,-25,dir*20,-18,3);line(dir*20,-18,dir*15,10,3);line(dir*15,10,0,25,3);
        }
        if (card==7) {line(-10,0,-2,8,3);line(-2,8,11,-8,3);}
    } else if (card==4) {
        ui.hex(x,y,53,edge,2);
        for (float dir:{-1.f,1.f}) {
            line(0,-23,dir*25,-23,4);line(dir*25,-23,dir*31,5,4);line(dir*31,5,dir*14,23,4);
            line(dir*14,23,0,23,4);line(dir*18,-6,dir*5,-1,5);
            line(dir*13,11,dir*5,11,3);
        }
    } else if (card==6 || card==12) {
        for (int i=0;i<3;++i) {
            float a=float(i-1)*53,b=i==1?-31.f:21.f;
            ui.hex(x+a,y+b,18,ink,2);ui.disc(x+a,y+b,6,ink);
            if (i!=1) line(a*.74f,8,a*.26f,-17,3);
        }
        line(-34,21,34,21,3);
    } else if (card==8) {
        ui.hex(x,y,48,edge,2);line(-26,0,26,0,17);line(0,-26,0,26,17);
    } else {
        for (float dir:{-1.f,1.f}) {
            ui.ring(x+dir*34,y,26,ink,2);ui.disc(x+dir*34,y,6,ink);
            line(dir*34,-33,dir*34,33,1.4f);line(dir*67,0,dir*1,0,1.4f);
        }
    }
    ctx->PopAxisAlignedClip();
    ui.frame(rect,edge,9);
}

void Play::drawRoster(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,IDWriteTextFormat* title,
                      IDWriteTextFormat* heading,IDWriteTextFormat* body,float w,float h) {
    buttons.clear();forecastVisible=false;
    Glass ui(ctx,brush,w,h,pointer,contrast);
    const auto paper=ui.paper,mint=ui.mint,gold=ui.gold,dark=Glass::night;
    const auto center=Glass::center;
    auto hit=[&](D2D1_RECT_F r,UINT id){buttons.push_back({ui.hit(r),id});};
    auto tab=[&](D2D1_RECT_F r,UINT id,const std::wstring& text,bool active=false) {
        ui.tab(r,text,heading,active);hit(r,id);
    };
    const auto& s=editingSetup?pendingSetup:options;
    const auto cards=s.lineup();
    if (setupPage) {
        ui.headingBar(L"PLAYER SETUP",title,329,797);
        const bool countFocus=setupFocus==s.seats+1;
        const D2D1_RECT_F fewer{810,70,845,106},more{1031,70,1066,106};
        ui.tab(fewer,L"−",heading,false,s.seats>2);
        ui.tab(more,L"+",heading,false,s.seats<5);
        if (s.seats>2) hit(fewer,setupFewer);
        if (s.seats<5) hit(more,setupMore);
        if (countFocus) ui.brackets({852,70,1024,106},true);
        ui.fill({852,102,1024,106},countFocus?gold:mint);
        ui.label(std::to_wstring(s.seats)+L" PLAYERS",heading,{853,77,1023,102},paper,center);
        for (int i=0;i<5;++i) {
            const float y=157+i*76.f;
            if (i>=s.seats) {
                const D2D1_RECT_F empty{135,y+9,1047,y+49};
                if (i==s.seats) {
                    ui.tab({135,y+9,389,y+49},L"+    ADD SEAT",heading,false);
                    hit(empty,setupMore);
                }
                ui.line(430,y+30,1037,y+30,mint,1,contrast?1.f:.35f);
                continue;
            }
            const bool human=i<s.humans,active=setupFocus==i;
            const int cardId=cards[i];
            const auto& side=factions[cardId%5];
            auto style=Style(s.forcedStyle<0?(i+1)%3:s.forcedStyle);
            std::wstring role=human?L"HUMAN PLAYER":L"AI   "+field::upper(styleName(style));
            const D2D1_RECT_F roleBtn{135,y+9,389,y+49};
            unsigned tint=active?gold:contrast?mint:0x68cebb;
            ui.fill({164,y+9,360,y+49},tint,contrast||active?1.f:.84f);
            ui.fill({135,y+9,161,y+49},tint,contrast||active?1.f:.84f);
            ui.fill({363,y+9,389,y+49},tint,contrast||active?1.f:.84f);
            ui.label(role,heading,{165,y+18,359,y+44},dark,center);
            if (i) {
                ui.chevron(149,y+29,-1,6,dark,3);ui.chevron(376,y+29,1,6,dark,3);
                hit(roleBtn,setupRole+i);
            } else {
                ui.rank(148,y+27,7,dark);ui.rank(376,y+27,7,dark);hit(roleBtn,setupEdit);
            }
            if (active || ui.hot(roleBtn)) ui.brackets(roleBtn,active);
            const D2D1_RECT_F assign{433,y,968,y+57};
            constexpr unsigned stripes[]={0x43e0f2,0xff666f,0xffdf48,0x62e18d,0xcbaef1};
            const unsigned stripe=contrast?mint:stripes[cardId%5];
            ui.fill({433,y+3,713,y+22},stripe);
            ui.fill({433,y+22,713,y+43},dark,contrast?1.f:.86f);
            ui.fill({433,y+43,713,y+57},stripe,contrast?1.f:.44f);
            ui.label(field::upper(side.name),heading,{438,y+2,697,y+24},dark);
            const auto name=field::upper(cardName(cardId));
            ui.label((cardId>=5?L"COMMANDER   ":L"LEADER   ")+name,body,{438,y+22,697,y+43},paper);
            ui.factionMark(718,y+30,cardId%5,stripe);
            ui.fill({758,y,968,y+57},human?mint:contrast?dark:0x308474,contrast?1.f:.84f);
            ui.frame({758,y,968,y+57},paper,7,1.4f);
            if (human) {
                ui.label(L"PLAYER "+std::to_wstring(i+1),heading,{767,y+10,959,y+34},dark,center);
                ui.label(L"Choose commander",body,{767,y+31,959,y+55},dark,center);
                hit(assign,setupEdit+i);
            } else {
                ui.label(L"READY",heading,{767,y+18,959,y+46},paper,center);
                hit(assign,setupRole+i);
            }
            if (ui.hot(assign)) ui.brackets({758,y,968,y+57},true);
            ui.line(969,y+28,987,y+28,mint,1.5f);
            ui.frame({988,y,1047,y+57},paper,7);
            if (human) {
                ui.fill({1005,y+13,1030,y+37},dark);
                for (float dir:{-1.f,1.f}) {
                    const float a=1017.5f+dir*12,b=1017.5f+dir*18;
                    ui.disc(a,y+24,11,dark);
                    ui.line(a,y+24,b,y+39,dark,16);
                    ui.disc(b,y+39,8,dark);
                }
                ui.line(998,y+25,1006,y+25,mint,2);
                ui.line(1002,y+21,1002,y+29,mint,2);
                ui.disc(1030,y+27,1.7f,mint);ui.disc(1035,y+23,1.7f,mint);
            }
            ui.label(human?std::to_wstring(i+1):L"AI",heading,{989,y+(human?14.f:17.f),1046,y+46},paper,center);
        }
        ui.label(L"Local players share this PC and take the first seats, followed by AI.",body,{95,548,703,571},paper);
        ui.label(padInput?L"↑ ↓   Select     ← →   Role     LB / RB   Seats     A   Edit     X   Apply":
                 L"↑ ↓   Select       ← →   Change       Enter   Edit       Space   Apply",body,{95,575,710,601},mint);
        tab({723,554,862,596},setupCancel,padInput?L"BACK   B":L"BACK   Esc");
        tab({882,554,1068,596},setupAccept,padInput?L"APPLY   X":L"APPLY",setupFocus==s.seats);
        return;
    }

    const int faction=rosterChoice%5;
    const int list=rosterChoice/5;
    const auto& person=factions[faction];
    ui.headingBar(L"PICK COMMANDER",title,373,s.humans>1?783.f:1068.f);
    if (s.humans>1) {
        const float step=272.f/s.humans;
        for (int j=0;j<s.humans;++j) {
            const float x=798+step*j;
            tab({x,71,x+step-9,106},rosterSeatMenu+j,L"P"+std::to_wstring(j+1),j==rosterSeat);
        }
    }
    constexpr const wchar_t* tabs[]={L"LEADERS",L"FIELD",L"VANGUARD"};
    for (int row=0;row<3;++row) {
        float x=138.f+106*row;
        D2D1_RECT_F r{x,126,x+102,155};
        ui.tab(r,tabs[row],body,row==list);hit(r,rosterSlot+row*5+faction);
        if (row==list) ui.fill({x,153,x+102,156},mint);
    }
    const unsigned ranks[]={paper,0xd79b71,0xb1dcff,gold};
    for (int i=0;i<5;++i) {
        const int entry=i+5*list;
        float y=171+74.f*i;
        const bool active=entry==rosterChoice;
        D2D1_RECT_F r{138,y,452,y+60};
        const bool hot=ui.hot(r);
        ui.fill({189,y,430,y+20},active?gold:hot?0x357d6c:Glass::teal,contrast||active?1.f:.89f);
        ui.fill({189,y+20,430,y+43},dark,contrast?1.f:.82f);
        ui.fill({189,y+43,430,y+60},mint,contrast?1.f:.34f);
        auto face=cardArt(ctx,entry);
        const auto size=face->GetSize();
        const D2D1_RECT_F crop{size.width*.108f,0,size.width*.892f,size.height};
        ctx->DrawBitmap(face,{138,y,185,y+60},1,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC,&crop);
        if (auto grade=rank(entry)) ui.frame({138,y,185,y+60},ranks[grade],6,2.f);
        ui.label(field::upper(cardName(entry)),heading,{193,y-1,407,y+20},active?dark:paper);
        ui.label(field::upper(cardAbility(entry)),heading,{193,y+21,407,y+44},paper);
        ui.insignia(428,y+30,29,active?gold:mint);
        if (active || hot) ui.brackets(r,active);
        for (int p=0;p<s.humans;++p) if (cards[p]==entry) {
            ui.fill({370,y,400,y+20},dark);
            ui.label(L"P"+std::to_wstring(p+1),body,{370,y,400,y+21},paper,center);
        }
        hit(r,rosterSlot+entry);
    }

    int swapWith=-1;
    for (int i=0;i<s.humans;++i) if (i!=rosterSeat && cards[i]%5==faction) swapWith=i;
    const wchar_t* profiles[]={
        L"Brin directs Future Corp’s orbital network. He can thin a large garrison before his troops contest the district.",
        L"Chen commands the Cartel’s air wing. His gunships amplify a successful roll against a heavily held district.",
        L"Ross shields Arkadia’s front line. His field protects the district his forces march from, even after the offensive ends.",
        L"Brook leads Gaia’s defenders from the front. Her cover helps preserve troops during a costly advance.",
        L"Weller brings the Obsidian Order’s walkers into the fight. Their support can turn a roll, but it carries a risk to his own troops.",
        L"Anika Vale coordinates Future Corp’s reserves. A star in hand lets her reinforce her district without waiting for the next draft.",
        L"Mateo Rojas draws on the Cartel’s neighborhood network. He gathers spare troops from friendly districts close to the front.",
        L"Mara Venn watches Arkadia’s borders. Her shield follows a successful advance and protects her starting district if she stays.",
        L"Nia Okoro heads Gaia’s field medical team. She keeps a hard-pressed force together through the next roll.",
        L"Jun Kade coordinates the Obsidian Order’s field reports. His ability matters when his force can roll at least two dice.",
        L"Liv Solberg keeps Future Corp’s supply lanes open through the polar winter. Her shields give a small assault team time to regroup.",
        L"Ren Mori flies reconnaissance for the Cartel. He times the first strike to catch the defenders as they change shifts.",
        L"Imani Noor hides Arkadia’s supplies along the advance. A winning roll opens her stores for the next round.",
        L"Tariq Hale commands Gaia’s engineers. He can breach a shielded position before the defenders bring their full strength to bear.",
        L"Elin Voss runs the Obsidian Order’s airlift. Her reserve arrives at the front just as an attack begins."
    };
    const D2D1_RECT_F dossier{497,161,1040,532};
    ui.fill(dossier,dark,contrast?1.f:.7f);
    if (!contrast) for (float y=194;y<532;y+=3) ui.line(498,y,1040,y,mint,.7f,.12f);
    ui.fill({497,161,1040,191},mint,contrast?1.f:.83f);
    ui.label(L"COMMANDER "+field::upper(cardName(rosterChoice)),heading,{499,166,1038,191},dark,center);
    ui.fill({508,217,514,235},person.color);
    syncPortrait();
    portraitDrawn=true;
    const bool showVale=rosterChoice==PortraitMotion::vale;
    const bool tall=showVale || list==2 || (portraitMotion.active() && !portraitMotion.illustrated());
    ui.label(field::upper(person.name),heading,{521,216,tall?795.f:837.f,241},mint);
    ui.label(profiles[rosterChoice],body,{509,252,tall?795.f:833.f,385},paper);
    const D2D1_RECT_F column{814,192,1040,531};
    if (!portraitMotion.draw(ctx,column)) {
        const D2D1_RECT_F square=tall?D2D1_RECT_F{814,248,1040,474}:D2D1_RECT_F{844,192,1040,388};
        if (portraitMotion.illustrated())
            drawInk(ctx,ui,cardArt(ctx,rosterChoice,list==2),list==2?column:square,rosterChoice,
                    float(std::max(0,portraitFrame()))/30.f,Gesture::Pick);
        else ctx->DrawBitmap(cardArt(ctx,rosterChoice,showVale || list==2),
                        (showVale || list==2)?column:square,1,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
    }
    ui.fill({497,390,788,420},mint,contrast?1.f:.8f);
    ui.label(field::upper(cardAbility(rosterChoice)),heading,{505,395,tall?731.f:783.f,420},dark);
    ui.label(cardHelp(rosterChoice),body,{507,425,781,531},paper);
    if (tall && !showVale) {
        // Fit the existing ability illustration into the bar beside its title.
        D2D1::Matrix3x2F before;
        ctx->GetTransform(&before);
        ctx->SetTransform(D2D1::Matrix3x2F::Translation(-790,-390) *
                          D2D1::Matrix3x2F::Scale(.21f,.21f) *
                          D2D1::Matrix3x2F::Translation(735,390) * before);
        abilityGraphic(ui,ctx,rosterChoice);
        ctx->SetTransform(before);
    } else abilityGraphic(ui,ctx,rosterChoice);
    const auto grade=rank(rosterChoice);
    ui.frame(dossier,ranks[grade],8,grade?3.f:1.f);
    if (grade) {
        ui.fill({954,199,1031,224},dark,.9f);
        ui.label(L"RANK "+std::to_wstring(grade),body,{954,202,1031,225},ranks[grade],center);
    }
    ui.label(padInput?L"↑ ↓   Select    ← →   List    LB / RB   Player":L"↑ ↓   Select      ← →   Switch list      Enter   Confirm",body,{95,565,485,596},paper);
    if (!editingSetup) tab({497,554,671,596},setupPlayers,L"PLAYER SETUP");
    else ui.label(L"PLAYER "+std::to_wstring(rosterSeat+1),heading,{497,564,670,596},mint);
    tab({690,554,830,596},rosterCancel,padInput?L"BACK   B":L"BACK   Esc");
    tab({851,554,1040,596},rosterAccept,swapWith>=0?L"SWAP WITH P"+std::to_wstring(swapWith+1):padInput?L"CONFIRM   A":L"CONFIRM",true);
}
