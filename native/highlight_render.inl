// Fixed-step replay export. Keep the original Match alive and work only on
// a seekable copy. The HUD, private notes and untrusted reasons are excluded.
bool exportingHighlight=false,cancelHighlight=false;
void encodeHighlight(const fs::path& path,size_t begin,size_t end) {
    if (exportingHighlight || !play.tape || !play.game || begin>=end || end>play.tape->log.size())
        throw std::runtime_error("Choose a range with at least one order.");
    HighlightFile movie;
    movie.open(path);
    const auto priorSize=gpu.size();
    const auto priorView=view;
    const auto priorBattle=play.fieldBattle;
    const auto priorStats=play.tape->stats;
    const auto priorDpi=dpi,priorSplit=split,priorScale=scale;
    const auto priorPhoto=play.photoAt;
    const bool priorTurn=play.turnOverview,priorCity=play.inCity3D;
    const auto began=FieldPlayback::nowMs();
    auto original=std::move(play.game);
    exportingHighlight=true;cancelHighlight=false;
    auto restore=[&] {
        play.game=std::move(original);play.tape->stats=priorStats;
        play.fieldBattle=priorBattle;play.turnOverview=priorTurn;play.inCity3D=priorCity;play.photoAt=priorPhoto;
        view=priorView;
        const auto dt=FieldPlayback::nowMs()-began;
        view.delayMotion(dt);
        if (play.fieldBattle.action.active()) play.fieldBattle.began+=dt;
        split=priorSplit;scale=priorScale;dpi=priorDpi;
        exportingHighlight=false;
        if (view.animated) SetTimer(window,cityTimer,33,nullptr);
        else KillTimer(window,cityTimer);
        if (!isolated) SetWindowTextW(window,(RISK_WINDOW_TITLE+board().name).c_str());
        gpu.resize(priorSize.width,priorSize.height);
        checkLighting();checkAA();
        InvalidateRect(window,nullptr,FALSE);
    };
    try {
        gpu.resize(HighlightFile::width,HighlightFile::height);
        dpi=96;
        play.turnOverview=false;play.fieldBattle={};
        view.turnMap();
        play.tape->seek(play.game,begin);
        UINT64 frame=0;
        auto clock=[&]{return 10000ull+frame*1000/HighlightFile::fps;};
        auto capture=[&](size_t index) {
            if (!isolated) {
                if (frame%6==0) {
                    auto message=L"Exporting MP4   ·   order "+std::to_wstring(index-begin)+L" / "+
                               std::to_wstring(end-begin)+L"   ·   Esc to cancel";
                    SetWindowTextW(window,message.c_str());
                }
                MSG msg{};
                while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                    if (msg.message==WM_QUIT) {cancelHighlight=true;PostQuitMessage(int(msg.wParam));break;}
                    TranslateMessage(&msg);DispatchMessageW(&msg);
                }
                if (cancelHighlight) return;
            }
            view.captureClock=play.photoAt=clock();
            view.forcedKey=int((frame*30/HighlightFile::fps)%300);
            auto drawing=layoutBoard(float(HighlightFile::width),float(HighlightFile::height));
            auto image=gpu.frame(drawing,[&](ID2D1DeviceContext* ctx) {
                if (!brush) check_hresult(ctx->CreateSolidColorBrush(D2D1::ColorF(paper),&brush));
                field::Panel ui(ctx,brush.Get());
                auto& g=*play.game;
                auto actor=play.tape->actors.at(index-1);
                ui.fill({24,24,352,66},field::black,.91f);
                ui.fill({24,24,29,66},g.color(actor));
                ui.label(field::upper(g.board.name)+L"   /   ROUND "+std::to_wstring(g.round),
                         heading.Get(),{43,34,346,63},field::ivory);
                ui.fill({24,645,1256,697},field::black,.9f);
                ui.fill({24,645,29,697},g.color(actor));
                ui.label(play.highlightCaption(),heading.Get(),{43,659,1228,688},field::ivory);
                ui.fill({24,696,24+1232.f*float(index-begin)/float(end-begin),699},field::amber);
                if (!play.fieldBattle.following) {
                    int district=g.orders().back().targetDistrict();
                    if (district>=0 && g.visible(district)) {
                        auto q=view.markers.at(district);
                        ui.ring(q.x,q.y,20,field::black,5);ui.ring(q.x,q.y,20,field::amber,2);
                    }
                }
            },true);
            movie.push(image);++frame;
        };
        for (size_t n=begin+1;n<=end && !cancelHighlight;++n) {
            play.tape->seek(play.game,n);
            auto& combat=play.fieldBattle;
            auto& g=*play.game;
            const auto& battle=g.lastClash;
            const bool animate=battle.active() && !play.reducedMotion &&
                               g.visible(battle.district[0]) && g.visible(battle.district[1]);
            if (animate) {
                combat.start(battle,clock(),play.cameraRate()*(play.slowMotion?.58f:1.f));
                combat.requestCamera=play.battleCamera;
                while (combat.time(clock())<2.12f && !cancelHighlight) capture(n);
                combat.finish();
            }
            const auto until=clock()+(animate && play.battleCamera?view.travel(CityView::returnMs)+160:1000);
            while (clock()<until && !cancelHighlight) capture(n);
        }
        if (!cancelHighlight) movie.publish();
    } catch (...) {
        restore();
        throw;
    }
    restore();
    if (!isolated) MessageBoxW(window,cancelHighlight?L"Export cancelled.":path.c_str(),
                               cancelHighlight?L"Replay editor":L"MP4 highlight saved",MB_OK|MB_ICONINFORMATION);
}
