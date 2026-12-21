// Match reports are rebuilt only on demand. A private replay gives the same
// figures after loading a save or stepping through an archive. It never calls
// Play::act, so no achievements, autosaves or sounds are emitted here.
void Play::compileReport() {
    results={};holdings.clear();
    if (!game) return;
    Match replay(game->board,rules,game->settings);
    const auto& history=game->orders();
    const size_t stride=std::max<size_t>(1,(history.size()+799)/800);
    auto sample=[&] {
        std::array<int,5> sample{};
        for (int seat=0;seat<int(replay.players.size());++seat) sample[seat]=replay.owned(seat);
        holdings.push_back(sample);
    };
    sample();
    auto tallyDice=[](Results& totals,const auto& faces) {
        for (int face:faces) if (face>=1 && face<=6) {
            ++totals.rolls;totals.faces+=face;totals.sixes+=face==6;
        }
    };
    size_t index=0;
    for (auto c:history) {
        const int seat=replay.current;
        const int defender=c.order==Order::Roll || c.order==Order::Fire?replay.cells.at(c.to).owner:-1;
        const bool commander=defender>=0 && replay.players.at(defender).commander==c.to;
        if (!replay.apply(c)) throw std::runtime_error("Invalid match history");
        auto& row=results.at(seat);
        if (c.order==Order::ArmPower) ++row.powers;
        if (defender>=0) {
            auto& other=results.at(defender);
            row.lost+=replay.lastClash.lost[0];other.lost+=replay.lastClash.lost[1];
            if (c.order==Order::Roll) {
                tallyDice(row,replay.rolledAttack);tallyDice(other,replay.rolledDefense);
                if (replay.cells[c.to].owner==seat) {++row.taken;row.leaders+=commander;}
            }
        }
        ++index;
        if (index%stride==0 || index==history.size()) sample();
    }
}

void Play::unlock() {
    if (!game || tape || library || game->settings.spectator) return;
    unsigned fresh=game->achievements()&~badges;
    if (!fresh) return;
    badges|=fresh|GetPrivateProfileIntW(L"Progress",L"Achievements",0,settings.c_str());
    std::error_code ec;
    std::filesystem::create_directories(settings.parent_path(),ec);
    if (!WritePrivateProfileStringW(L"Progress",L"Achievements",std::to_wstring(badges).c_str(),settings.c_str()))
        notice=L"Could not save achievement progress.";
    else if (!showing && !fast && notice.empty()) {
        sound.effect("Toast_MedalEarned");
        for (int i=0;i<achievementCount;++i) if (fresh&(1u<<i)) {
            notice=L"Unlocked   /   "+std::wstring(achievementNames[i]);break;
        }
    }
}

void Play::drawReport(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,IDWriteTextFormat* title,
                      IDWriteTextFormat* heading,IDWriteTextFormat* body,float w,float h) {
    using namespace field;
    using std::to_wstring;
    buttons.clear();
    const float fit=std::min(w/1080,h/720),dx=(w-1080*fit)/2,dy=(h-720*fit)/2;
    Panel ui(ctx,brush,&paint);
    ui.fill({0,0,w,h},black,contrast?1.f:.91f);
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(fit,fit)*D2D1::Matrix3x2F::Translation(dx,dy));
    ui.fill({12,10,1068,710},base);
    ui.gradient({12,10,1068,75},steel,base);
    ui.frame({12,10,1068,710},dim,16);
    ui.rank(53,40,14,amber);
    ui.label(game?L"MATCH STATISTICS":L"ACHIEVEMENTS",title,{82,21,550,70},ivory);
    if (game) {
        const auto& g=*game;
        ui.label(g.board.name+L"    /    Round "+to_wstring(g.round)+L"    /    Seed "+to_wstring(g.settings.seed),
                 heading,{525,30,1035,71},mint,DWRITE_TEXT_ALIGNMENT_TRAILING);
        const wchar_t* columns[]={L"Held",L"Taken",L"Lost troops",L"Dice",L"Mean",L"Sixes",L"Armed",L"Leaders"};
        ui.label(L"COMMANDER",body,{39,84,243,108},mint);
        const auto center=DWRITE_TEXT_ALIGNMENT_CENTER;
        auto cell=[&](int col,float y,const std::wstring& label,unsigned color) {
            const float x=242.f+100.f*col;
            ui.label(label,body,{x,y,x+100,y+25},color,center);
        };
        for (int j=0;j<8;++j) cell(j,84,columns[j],mint);
        const int n=int(g.players.size());
        int maxHeld=4;
        for (const auto& point:holdings) for (int value:point) maxHeld=std::max(maxHeld,value);
        maxHeld=((maxHeld+3)/4)*4;
        const float y0=127.f+31*n,bottom=429;
        for (int j=0;j<=4;++j) {
            const float y=bottom-(bottom-y0)*j/4;
            ui.line(77,y,1035,y,seam,1,.62f);
            ui.label(to_wstring(j*maxHeld/4),body,{26,y-10,65,y+14},dim,DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        auto point=[&](size_t i,int seat) {
            return D2D1::Point2F(77+958.f*float(i)/float(std::max<size_t>(1,holdings.size()-1)),
                                 bottom-(bottom-y0)*holdings[i][seat]/maxHeld);
        };
        for (int i=0;i<n;++i) {
            const auto color=g.color(i);
            const auto& s=results[i];
            const float y=108.f+i*31;
            ui.fill({32,y,1043,y+29},i%2?black:steel);
            ui.fill({32,y,39,y+29},color);
            ui.label(g.neutral(i)?L"Neutral "+to_wstring(i+1-g.settings.seats):g.leaderName(i),
                     body,{49,y+4,241,y+29},ivory);
            unsigned mean=s.rolls?(100*s.faces+s.rolls/2)/s.rolls:0;
            const std::wstring values[]={to_wstring(g.owned(i)),to_wstring(s.taken),to_wstring(s.lost),to_wstring(s.rolls),
                s.rolls?to_wstring(mean/100)+L"."+field::index(mean%100):L"—",to_wstring(s.sixes),to_wstring(s.powers),to_wstring(s.leaders)};
            for (int j=0;j<8;++j) cell(j,y+4,values[j],ivory);
            for (size_t k=1;k<holdings.size();++k)
                ctx->DrawLine(point(k-1,i),point(k,i),ui.ink(color),2.4f);
            auto end=point(holdings.size()-1,i);
            ui.disc(end.x,end.y,4,color);
        }
        ui.label(L"Districts held    /    Start to order "+to_wstring(g.orders().size()),body,{76,436,536,464},dim);
        ui.label(L"Battle dice   ·   Powers armed   ·   Leaders captured",body,{518,436,1044,464},dim,DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    const float y=game?470.f:118.f,step=game?30.f:80.f;
    ui.label(L"LOCAL ACHIEVEMENTS     /     "+to_wstring(medalCount(badges))+L" of "+to_wstring(achievementCount),
             heading,{36,y,890,y+31},amber);
    for (int i=0;i<achievementCount;++i) {
        const float x=34+(i%2)*511.f,top=y+34+(i/2)*step;
        const bool earned=(badges&(1u<<i))!=0;
        ui.fill({x,top,x+502,top+step-3},earned?0x243b30:black);
        const float cy=top+step/2-2;
        if (earned) ui.rank(x+20,cy,8,amber);
        else ui.ring(x+20,cy,5,seam,1.6f);
        ui.label(achievementNames[i],game?body:heading,{x+40,cy-10,x+498,cy+15},earned?ivory:dim);
    }
    D2D1_RECT_F back{824,660,1046,698};
    ui.button(back,true);
    ui.label(padInput?L"BACK    B":L"BACK    Esc",heading,{824,668,1046,696},black,DWRITE_TEXT_ALIGNMENT_CENTER);
    buttons.push_back({{dx+824*fit,dy+660*fit,dx+1046*fit,dy+698*fit},statistics});
    ctx->SetTransform(D2D1::Matrix3x2F::Identity());
}
