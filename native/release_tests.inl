// Sample the live renderer on the authored clock. This also tests seeking
// backwards through an effect without advancing the simulation or a PRNG.
static void checkPlume(Viewer& app,std::ostream& log,const fs::path& destination,bool sequence) {
    auto check=[](bool pass,const char* error) {if (!pass) throw std::runtime_error(error);};
    auto send=[&](UINT message,UINT key) {
        SendMessageW(app.window,message,key,0);
        if (app.failure) std::rethrow_exception(app.failure);
    };
    auto& play=app.play;
    auto current=app.selected;
    auto weather=app.forcedWeather;
    app.forcedWeather=0;
    app.selected=13; // Charing Cross, central London
    app.render();
    auto scale=app.view.scale;
    auto generation=app.gpu.boardRenderer().lighting.generation;
    send(WM_COMMAND,previewNuclear);
    check(play.nuclearPreview && play.landingSite==app.selected,"DomCommander did not start");
    auto render=[&](float key) {play.forcedLanding=key;return app.render(true);};
    if (sequence) {
        fs::create_directories(destination);
        for (int i=0;i<120;++i)
            writeBitmap(destination/(L"frame-"+std::to_wstring(1000+i)+L".bmp"),render(float(i)));
    }
    auto capture=[&](float key,const wchar_t* name) {
        auto c=render(key);
        if (!destination.empty() && !sequence)
            writeBitmap(destination.parent_path()/(std::wstring(name)+L"-3d.bmp"),c);
        return c;
    };
    auto flash=capture(3,L"nuclear-flash");
    auto peak=capture(34.5f,L"nuclear-peak");
    auto smoke=capture(78,L"nuclear-smoke");
    auto clear=capture(121,L"nuclear-clear");
    auto replay=render(34.5f);
    auto changed=[](const Capture& a,const Capture& b) {
        size_t pixels=0;
        for (size_t i=0;i<a.pixels.size();++i) pixels+=a.pixels[i]!=b.pixels[i];
        return pixels;
    };
    size_t threshold=peak.pixels.size()/100;
    check(changed(flash,peak)>threshold && changed(peak,smoke)>threshold && changed(smoke,clear)>threshold,
          "Missing flash, crown, smoke or fade");
    check(changed(peak,replay)<=threshold/10,"DomCommander failed deterministic seek");
    send(WM_COMMAND,previewOrbital);
    check(!play.nuclearPreview && play.actionModel==CityFrame::Orbital && play.landingSite==app.selected,
          "Changing commander scenes stopped playback");
    auto before=render(44);
    auto impact=capture(45,L"orbital-impact");
    check(changed(before,impact)>threshold,"Orbital effect lost the impact cue");
    send(WM_COMMAND,previewNuclear);
    send(WM_KEYDOWN,VK_ESCAPE);
    app.render();
    check(!play.nuclearPreview && play.landingSite<0 && !app.view.previewing(),"Scene leaked preview state");
    check(app.view.scale==scale,"Scene did not restore scale");
    check(generation==app.gpu.boardRenderer().lighting.generation,"Scene invalidated static lighting");
    app.selected=current;
    app.forcedWeather=weather;
    log<<"DomCommander flash, cloud, drift, fade, fractional seek, frame 45, switching, cancel and lighting passed.\n";
}

// Exercise the same message handlers and XInput button dispatch used in play.
// The caller creates a unique temporary slot and settings file for this window.
static void verifyRelease(Viewer& app,std::ostream& log,const fs::path& preview,const fs::path& slot,const fs::path& ini,
                          const GameRules& rules) {
    auto check=[](bool ok,const char* error){if (!ok) throw std::runtime_error(error);};
    auto sent=[&](UINT msg,WPARAM key,LPARAM extra=0){
        SendMessageW(app.window,msg,key,extra);
        if (app.failure) std::rethrow_exception(app.failure);
    };
    auto press=[&](UINT key){sent(WM_KEYDOWN,key);};
    auto command=[&](UINT id){sent(WM_COMMAND,id);};
    auto pad=[&](WORD mask){app.controller(mask);if (app.failure) std::rethrow_exception(app.failure);};
    auto shot=[&](const wchar_t* name){
        if (!preview.empty()) writeBitmap(preview.parent_path()/(std::wstring(name)+L"-3d.bmp"),app.render(true));
        else app.render();
    };
    auto& play=app.play;
    auto london=std::find_if(app.boards.begin(),app.boards.end(),[](const Board& b){return b.name==L"London";});
    check(london!=app.boards.end(),"Missing London");
    auto clear=[&] {
        play.skipFilm();play.stopLanding();play.game.reset();play.handoff=false;play.focus=-1;
        play.campaignPage=false;play.pactsOpen=false;play.source=-1;play.refresh();
        app.choose(size_t(london-app.boards.begin()));
        app.hover(-1,-1);
    };
    clear();
    app.displayDpi(96);
    app.resize(1280,800);
    app.view.enabled=true;app.render();
    {
        auto& renderer=app.gpu.boardRenderer();
        auto original=renderer.effects(),samples=renderer.samples();
        // Options is the final top-level menu. Open Lighting and its second
        // entry (Graphics presets) through the same keyboard path as the player.
        press(VK_F2);press(VK_END);press(VK_UP);press(VK_RIGHT);press(VK_DOWN);
        shot(L"lighting-menu");
        press(VK_RIGHT);press(VK_END);
        shot(L"graphics-presets");
        press(VK_RETURN);
        check(!app.commands.active() && (renderer.effects()&WetStreets) && (renderer.effects()&CinematicLight),
              "F2 could not select Cinematic in clear weather");
        command(firstPreset+1);
        if (renderer.samples()!=samples) app.antiAliasing(samples);
        for (UINT bit=0;bit<lightCount;++bit)
            if ((renderer.effects()^original)&(1u<<bit)) command(firstLight+bit);
        check(renderer.effects()==original && renderer.samples()==samples,"Graphics menu did not restore startup choices");
        log<<"F2 lighting menu and Cinematic preset passed in clear weather.\n";
    }
    checkPlume(app,log,preview,false);
    {
        command(directorSpeed);app.render();
        const auto slow=app.view.travel(CityView::focusMs);
        command(directorSpeed+2);app.render();
        const auto brisk=app.view.travel(CityView::focusMs);
        command(directorSpeed+1);app.render();
        const auto normal=app.view.travel(CityView::focusMs);
        check(slow>normal && normal>brisk && brisk>820 && app.view.travel(CityView::returnMs)>760,
              "Camera speed settings did not change the travel time");
        log<<"District transitions "<<slow<<" / "<<normal<<" / "<<brisk<<" ms.\n";
        auto selected=app.selected;
        auto generation=app.gpu.boardRenderer().lighting.generation;
        auto& battle=play.fieldBattle;
        app.selected=13;
        command(previewClash);
        check(battle.demo && !play.game && battle.action.runners()==1,"Street battle preview failed");
        auto sample=[&](float t,const wchar_t* name) {
            battle.forced=t;
            shot(name);
            return app.gpu.boardRenderer().city().population();
        };
        auto charge=sample(.53f,L"charge");
        const int sourceIndex=battle.action.district[0],targetIndex=battle.action.district[1];
        check(charge.helicopters==1 && charge.missiles==1,"Missing helicopter or ordnance during the charge");
        check(charge.people==8 && charge.running==1 && charge.standing[sourceIndex]==5 && charge.standing[targetIndex]==3,
              "Street battle population failed");
        // A single soldier can be between shots at a particular pose.
        int shots[2]{};
        for (int step=0;step<6;++step) {
            battle.forced=.25f+step*.04f;
            app.render();
            auto& m=app.gpu.boardRenderer().city().population();
            for (int side=0;side<2;++side) shots[side]+=m.shots[side];
        }
        check(shots[0] && shots[1],"Street battle return fire failed");
        sample(.89f,L"melee");
        sample(1.01f,L"impact");
        auto hit=sample(1.36f,L"fall");
        auto after=sample(2.05f,L"aftermath");
        check(after.craters==2 && after.wrecks==1,"Aftermath lost the vehicle or surface damage");
        check(hit.falls==3 && hit.standing[sourceIndex]==4 && hit.standing[targetIndex]==1 &&
              after.stains==3 && after.people==5 && after.standing[sourceIndex]==4 && after.standing[targetIndex]==1,
              "Street battle loss accounting failed");
        battle.forced=-1;battle.rate=1;
        auto slowed=battle.time(battle.began+1400);
        battle.action.critical=0;
        check(slowed>1.2f && slowed<1.25f && battle.time(battle.began+1400)>1.39f,"Critical time dilation changed");
        battle.action.strength[0]=4;
        check(!battle.action.runners(),"Charge triggered with four troops");
        press(VK_ESCAPE);app.selected=selected;app.render();
        check(!battle.demo && !app.view.previewing() && !play.game &&
              app.gpu.boardRenderer().lighting.generation==generation,"Street battle leaked preview state");
        log<<"Street battle preview, 8 people, opposing fire, one runner, four-troop cutoff, 3 falls and decals, cancel and light cache passed.\n";
    }
    // Exercise the actual pointer targets on the field console, including a
    // compact client where neither the portrait grid nor its buttons may clip.
    auto clickTool=[&](float offset) {
        app.click(app.pixels(app.split-offset),app.pixels(34));
        app.render();
    };
    clickTool(51);check(app.commands.active(),"Header menu did not open");
    press(VK_ESCAPE);app.render();
    clickTool(142);check(!app.view.enabled,"Header 2D switch failed");
    clickTool(142);check(app.view.enabled,"Header 3D switch failed");
    clickTool(215);check(&app.board()!=&*london,"Header next city failed");
    clickTool(332);check(&app.board()==&*london,"Header previous city failed");
    const auto previousSetup=play.options;
    play.options=Settings{};
    auto originalLineup=play.options.lineup();
    for (UINT width:{820u,1920u}) {
        app.resize(width,width==820?550:1080);
        shot(width==820?L"compact":L"city-overview");
        press('C');
        command(rosterSlot);
        shot(width==820?L"compact-roster":L"commander-grid");
        auto selectControl=[&](UINT id) {
            for (float y=10;y<app.gpu.size().height;y+=10)
                for (float x=10;x<width;x+=10) if (play.buttonAt({x,y})==id) {
                    app.click(x,y);app.render();return;
                }
            throw std::runtime_error("Missing commander or player control "+std::to_string(id));
        };
        for (int i=0;i<15;++i) {
            if (i==5 || i==10) {press(VK_RIGHT);app.render();}
            selectControl(rosterSlot+i);
            check(play.rosterChoice==i,"Roster pointer selected wrong commander");
            if (i==4 && width==820) shot(L"compact-ability");
            if (i==11) shot(width==820?L"compact-vanguard":L"commander-vanguard");
            if (i==5) shot(width==820?L"compact-vale":L"commander-vale");
        }
        selectControl(rosterCancel);
        check(!play.picking() && originalLineup==play.options.lineup(),"Dismissed roster changed the lineup");
        const auto saved=play.options;
        selectControl(setupPlayers);
        for (int i=saved.seats;i<5;++i) selectControl(setupMore);
        selectControl(setupRole+3);
        check(play.playerSetup() && play.rosterSeats()==4,"Player role adjustment failed");
        shot(width==820?L"compact-setup":L"player-setup");
        selectControl(setupEdit+2);
        press(VK_DOWN);app.render();selectControl(rosterAccept);
        check(play.playerSetup() && play.options.lineup()==originalLineup,"Unconfirmed setup escaped");
        selectControl(setupCancel);
        check(!play.picking() && play.options.seats==saved.seats && play.options.humans==saved.humans &&
              play.options.lineup()==originalLineup,"Cancelling player setup changed match options");
        command(setupPlayers);pad(XINPUT_GAMEPAD_DPAD_DOWN);pad(XINPUT_GAMEPAD_DPAD_RIGHT);
        pad(XINPUT_GAMEPAD_A);pad(XINPUT_GAMEPAD_DPAD_DOWN);pad(XINPUT_GAMEPAD_A);pad(XINPUT_GAMEPAD_X);
        check(!play.picking() && play.options.humans==2 && play.options.lineup()[1]!=originalLineup[1],
              "Controller could not edit or confirm local player two");
        play.options=saved;play.refresh();app.render();
    }
    play.options=previousSetup;play.refresh();
    log<<"Header, fifteen portraits, three commander lists, five seats, staged local edits, controller confirmation and cancellation passed at 820x550 and 1920x1080.\n";
    app.resize(1280,800);
    app.render();
    // Rebind to an unused key, then swap an occupied shortcut without losing either operation.
    command(830);press('Q');press('V');check(app.view.enabled,"Old view shortcut stayed active");
    press('Q');check(!app.view.enabled,"Rebound view shortcut failed");
    command(830);press('Z');press('Z');check(app.view.enabled && app.keys[1]=='Q',"Key swap failed");
    wchar_t saved[64]{};
    GetPrivateProfileStringW(L"Controls",L"Keys",L"",saved,64,ini.c_str());
    check(app.keys==saved,"Rebound controls were not persisted");
    command(830);press(VK_ESCAPE);command(850);
    check(app.keys==app.defaultKeys && app.binding<0,"Shortcut reset failed");
    wchar_t title[160]{};
    GetWindowTextW(app.window,title,160);
    check(RISK_WINDOW_TITLE+app.board().name==title,"Version or city missing after shortcut reset");
    log<<"Verified window title: "<<winrt::to_string(title)<<".\n";
    command(810);command(811);command(815);command(812);command(818);
    check(app.pixels(100)>129 && play.contrast && play.symbols && !app.gpu.vsync && app.frameCap==2,"Accessibility or pacing menu failed");
    check(GetPrivateProfileIntW(L"Controls",L"Cap",0,ini.c_str())==2 &&
        GetPrivateProfileIntW(L"Controls",L"Vsync",1,ini.c_str())==0,"Frame options did not persist");
    app.render();
    pad(XINPUT_GAMEPAD_START);pad(XINPUT_GAMEPAD_DPAD_DOWN);pad(XINPUT_GAMEPAD_A);
    check(app.commands.active(),"Controller menu did not open");
    shot(L"control-menu");
    pad(XINPUT_GAMEPAD_B);press(VK_F2);
    check(!app.commands.active(),"Command menu did not close");
    command(817);check(app.frameCap==1,"60 fps setting failed");
    command(816);command(812);check(!app.frameCap && app.gpu.vsync,"V-Sync restore failed");
    log<<"Menu, shortcut assignment, swap, persistence, reset, V-Sync, 30/60/unlimited, high contrast, interface scaling and ownership numbers passed.\n";
    const auto namedFolder=slot.parent_path()/(slot.stem().wstring()+L"-Saves");
    const auto named=namedFolder/L"Øst – 上海.sav";
    int picks=0;
    bool accept=true;
    play.fileChoice=[&](OPENFILENAMEW& dlg,bool writing){
        ++picks;
        check(dlg.hwndOwner==app.window && fs::path(dlg.lpstrInitialDir)==namedFolder &&
              (dlg.Flags&OFN_NOCHANGEDIR) && (dlg.Flags&OFN_DONTADDTORECENT) &&
              (dlg.Flags&(writing?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST)) && std::wstring(dlg.lpstrDefExt)==L"sav",
              "File dialog configuration mismatch");
        if (accept) wcscpy_s(dlg.lpstrFile,dlg.nMaxFile,named.c_str());
        return accept;
    };
    auto shortcut=[&](UINT key,bool shift=false) {
        app.testCtrl=true;app.testShift=shift;press(key);app.testCtrl=false;app.testShift=false;
    };
    std::string previous;
    for (int path=0;path<3;++path) {
        clear();
        play.options={};play.options.seed=8397;play.options.resizeLocal(2);
        app.view.enabled=path!=1;
        app.resize(path==0?900:1280,path==0?600:800);
        app.render();
        auto confirm=[&]{if (path==2) pad(XINPUT_GAMEPAD_A);else press(VK_RETURN);};
        auto advance=[&]{if (path==2) pad(XINPUT_GAMEPAD_Y);else if (path==1) press(VK_RETURN);else command(nextPhase);};
        if (path==0) app.click(app.pixels(app.split+40),app.pixels(100));
        else if (path==1) {press(VK_DOWN);confirm();}
        else pad(XINPUT_GAMEPAD_A);
        if (path==2 && play.watchingFilm()) pad(XINPUT_GAMEPAD_B);
        else play.skipFilm();
        if (!play.game || play.watchingFilm() || play.game->phase!=Phase::Draft || play.game->pendingRegion>=0) {
            log<<"Input path "<<path<<" game "<<bool(play.game)<<" film "<<play.watchingFilm()
               <<" roster "<<play.rosterChoice<<" focus "<<play.focus<<" phase "<<(play.game?int(play.game->phase):-1)
               <<" menu "<<app.commands.active()<<" overlay "<<play.overlay()<<" handoff "<<play.handoff<<"\n";
            shot(L"local-start-failure");
            throw std::runtime_error("Expected local draft start");
        }
        auto& g=*play.game;
        app.render();
        if (path==0) {
            auto prior=g.fingerprint();
            auto recommendation=g.decideFor(2);
            check(recommendation.order==Order::Deploy,"Unexpected tactical advice fixture");
            command(voiceMenu);command(captionToggle);press('G');
            check(g.fingerprint()==prior && app.focusedDistrict()==recommendation.to && !play.subtitle().empty(),
                  "Silent IRIS tactical advice lacked caption or changed the simulation");
            command(captionToggle);command(voiceMenu+1);
            log<<"IRIS recommended a legal deployment with captions and voices off. Board and dice were unchanged.\n";
        }
        int first=0;while (first<int(g.cells.size()) && g.cells[first].owner!=g.current) ++first;
        check(first<int(g.cells.size()),"No starting district");
        if (path==2) pad(XINPUT_GAMEPAD_DPAD_RIGHT);
        else if (path==1) press(VK_RIGHT);
        if (path==2) shot(L"accessible");
        for (int attempt=0;g.draft && attempt<40;++attempt) {
            if (!path) {
                auto p=app.view.markers.at(first);app.click(app.pixels(p.x),app.pixels(p.y));
            } else confirm();
        }
        check(g.draft==0 && g.cells[first].troops>1,"Deployment with district focus failed");
        if (path==1) press(VK_ESCAPE);
        advance();
        check(g.phase==Phase::Attack,"Phase advance failed");
        if (path) {
            if (path==1) press(VK_RETURN); // focus off advances; reselect via arrows below if still attacking
            else {
                auto state=g.fingerprint();confirm();
                check(play.source==first,"Controller could not select attack origin");
                pad(XINPUT_GAMEPAD_B);
                check(play.source<0 && g.fingerprint()==state,"Controller cancel changed committed orders");
            }
        }
        if (g.phase==Phase::Attack) advance();
        check(g.phase==Phase::Fortify,"End attack failed");
        advance();
        check(play.handoff && g.current==1 && g.phase==Phase::Draft,"Local handoff failed");
        app.render();
        check(app.view.wideMap() && app.focusedDistrict()<0 && !play.fieldBattle.following &&
              play.recommendation().text.empty(),"New player inherited the previous focus or guidance");
        if (path==2) pad(XINPUT_GAMEPAD_A);else if (path==1) press(VK_RETURN);else command(handoffConfirm);
        check(!play.handoff,"Handoff confirmation failed");
        const auto end=g.fingerprint();
        if (path==0) previous=end;
        else check(previous==end,"Input path changed turn result");
        if (path==2) pad(XINPUT_GAMEPAD_BACK);else if (path==1) shortcut('S');else command(writeSave);
        clear();
        if (path==2) pad(XINPUT_GAMEPAD_BACK);else if (path==1) shortcut('O');else command(resumeSave);
        check(play.game && play.handoff && play.game->fingerprint()==end,"Input save or resume changed the handoff");
    }
    play.command(handoffConfirm,app.board());
    int initialPicks=picks;accept=false;
    shortcut('S',true);check(picks==initialPicks+1 && !fs::exists(named),"Cancelled named save wrote a file");
    accept=true;shortcut('S',true);check(fs::is_regular_file(named),"Unicode named save failed");
    clear();accept=false;shortcut('O',true);check(!play.game,"Cancelled named open replaced a match");
    accept=true;shortcut('O',true);
    check(play.game && play.game->fingerprint()==previous && picks==initialPicks+4,"Named open and checkpoint differ");
    log<<"Three equal full turns, local handoffs and save/resume through mouse and menu, keyboard and synthetic XInput dispatch. Named chooser configuration, cancel, Unicode save/open passed with injected file choices.\n";
    clear();command(813);command(810);command(811);
    app.resize(1440,900);
    app.view.enabled=true;
    {
        play.options={};play.options.seed=8397;play.options.resizeLocal(2);
        command(startMatch);play.skipFilm();app.render();
        auto& g=*play.game;
        const auto original=g.fingerprint();
        const float wide=app.view.scale;
        int goal=g.decideFor(2).to;
        check(app.view.wideMap() && play.recommendation().district==goal,"Missing automatic overview or IRIS marker");
        check(app.repeatDirection(XINPUT_GAMEPAD_DPAD_UP,100) && !app.repeatDirection(XINPUT_GAMEPAD_DPAD_UP,474) &&
              app.repeatDirection(XINPUT_GAMEPAD_DPAD_UP,475) && !app.repeatDirection(0,480),"Held D-pad repeat failed");
        pad(XINPUT_GAMEPAD_RIGHT_SHOULDER);
        if (!preview.empty()) play.previewFilm(38);
        shot(L"controller-overview");
        check(app.focusedDistrict()==goal && play.focus<0 && play.padInput,"RB did not reveal the suggested district");
        pad(XINPUT_GAMEPAD_X);app.render();
        check(play.focus>=0 && play.recommendation().district==goal,"Sidebar navigation lost the IRIS marker");
        pad(XINPUT_GAMEPAD_X);app.render();
        check(play.focus<0 && g.fingerprint()==original,"Changing focus submitted an order");
        pad(XINPUT_GAMEPAD_RIGHT_THUMB);app.render();
        check(!app.view.enabled,"Could not enter flat view");
        const int indicated=play.recommendation().order.amount;
        pad(XINPUT_GAMEPAD_A);app.render();
        check(g.orders().size()==1 && g.orders().back().to==goal && g.orders().back().amount==indicated &&
              app.view.enabled && app.view.moving(),
              "District press did not start a single deployment and 3D zoom");
        Sleep(CityView::focusMs+30);shot(L"controller-district");
        auto point=app.view.project(g.board.districts.at(goal).center);
        check(!app.view.moving() && app.view.scale>2*wide && std::abs(point.x-app.split/2)<1 &&
              app.hitDistrict(point.x,point.y)==goal,"District zoom ended off target");
        auto& camera=app.view;
        camera.captureClock=1000;
        const auto districtScale=camera.scale;
        camera.turnMap(true);app.render();
        check(camera.moving() && std::abs(camera.scale-districtScale)<.001f,"Turn cut before the return flight");
        camera.captureClock+=camera.travel(CityView::returnMs)/2;app.render();
        check(camera.moving() && camera.scale>wide && camera.scale<districtScale,"Return flight skipped its midpoint");
        camera.captureClock+=camera.travel(CityView::returnMs);app.render();
        check(camera.wideMap(),"Return flight did not settle");
        camera.captureClock=0;
        camera.districtView(goal,true);app.render();
        pad(XINPUT_GAMEPAD_LEFT_THUMB);app.render();
        check(app.view.wideMap(),"Left stick did not fit the map");
        for (int i=0;g.draft && i<4;i++) {
            pad(XINPUT_GAMEPAD_RIGHT_SHOULDER);pad(XINPUT_GAMEPAD_A);app.render();
        }
        check(!g.draft && play.recommendation().action==nextPhase,"Draft did not highlight Begin attack");
        auto before=g.fingerprint();
        pad(XINPUT_GAMEPAD_RIGHT_SHOULDER);shot(L"controller-phase");
        check(play.focus>=0 && g.fingerprint()==before,"RB submitted the phase change");
        pad(XINPUT_GAMEPAD_A);app.render();
        check(g.phase==Phase::Attack && g.orders().back().order==Order::EndPhase,"A did not confirm highlighted phase");
        // A valid custom origin must switch the highlight to a valid target.
        for (auto& legal:g.legalOrders(g.current)) if (legal.command.order==Order::Roll) {
            int from=legal.command.from;
            command(fitCity);app.render();
            auto p=app.view.markers[from];
            app.click(app.pixels(p.x),app.pixels(p.y));app.render();
            check(play.source==from && app.view.moving() && !play.padInput && play.targetHighlighted(play.recommendation().district),
                  "Mouse selection did not zoom and recommend a legal destination");
            pad(XINPUT_GAMEPAD_X);pad(XINPUT_GAMEPAD_B);
            check(play.source==from && play.focus<0,"Leaving actions cancelled the selected stack");
            pad(XINPUT_GAMEPAD_B);check(play.source<0,"B did not clear the selection");
            break;
        }
        command(fitCity);app.render();
        check(app.view.wideMap() && !app.view.moving(),"Fit did not stop district zoom");
        log<<"3D turn overview, 2D to city district zoom, controller hints, D-pad hold, RB preview, X toggle, B back, A confirm and legal target guidance passed.\n";
        clear();
    }
    {
        // Replay the local draft separately so confirming advice cannot affect the three input comparisons.
        play.options={};play.options.seed=8397;play.options.resizeLocal(2);
        command(startMatch);play.skipFilm();app.render();
        auto& g=*play.game;
        const auto advice=g.decideFor(2);
        const auto before=g.orders().size();
        press(VK_TAB);
        check(play.focus>=0 && advice.order==Order::Deploy,"Expected a focused sidebar and a deployment suggestion");
        const auto center=g.board.districts.at(advice.to).center;
        const auto bounds=g.board.bounds;
        app.view.command(focusSite,advice.to,true);
        app.view.drag(center.x*2<bounds.left+bounds.right?-10000.f:10000.f,
                      center.y*2<bounds.top+bounds.bottom?-10000.f:10000.f,false);
        app.render();
        auto inView=[&] {
            auto p=app.view.markers.at(advice.to);
            return app.view.overMap(p.x,p.y);
        };
        check(!inView(),"Expected advice target outside the zoomed map");
        press('G');app.render();
        check(play.focus<0 && app.focusedDistrict()==advice.to && inView(),
              "IRIS did not transfer sidebar focus to the district or reveal the target");
        press(VK_RETURN);
        check(g.orders().size()==before+1 && g.orders().back().order==Order::Deploy && g.orders().back().to==advice.to,
              "Enter did not deploy to the recommended district");
        log<<"IRIS brought a distant suggestion into view. Enter deployed to that district after sidebar navigation.\n";
        clear();
    }
    {
        Settings setup{};setup.seats=2;setup.seed=8308;setup.hallsToWin=2;setup.humanFaction=3;setup.connectedFortify=true;
        play.options=setup;command(startMatch);play.skipFilm();
        auto& g=*play.game;
        auto index=[&](const wchar_t* id) {
            for (int i=0;i<int(g.cells.size());++i) if (london->districts[i].id==id) return i;
            throw std::runtime_error("Missing tutorial district");
        };
        const int from=index(L"WE_BELGRAVIA"),to=index(L"WE_PIMLICO"),other=index(L"LA_BATTERSEA");
        auto checkTargets=[&](Command test) {
            int count=0;
            for (int i=0;i<int(g.cells.size());++i) {
                test.to=i;
                check(play.targetHighlighted(i)==bool(g.validate(g.current,test)),"Map target did not match validator");
                count+=play.targetHighlighted(i);
            }
            check(count>0,"Missing legal targets in UI fixture");
        };
        play.refresh();app.render();
        auto initial=g.fingerprint();
        check(play.recommendation().district==g.decideFor(2).to,"IRIS used an earlier match's suggestion");
        play.districtClick(to);
        check(!play.currentTip().empty() && g.fingerprint()==initial,"Invalid deployment changed state or lacked feedback");
        app.click(app.pixels(app.split-70),app.pixels(880));
        auto advice=g.decideFor(2);
        check(play.currentTip().find(std::to_wstring(advice.amount))!=std::wstring::npos &&
              app.focusedDistrict()==advice.to && g.fingerprint()==initial,"Advice button did not quote the recommended amount");
        for (int expected:{g.draft,1,3}) {
            command(amountChoice);
            check(play.currentTip().empty(),"Deployment setting left an old IRIS amount on screen");
            app.render();
            app.click(app.pixels(app.split-70),app.pixels(880));
            auto displayed=play.recommendation().order;
            check(displayed.amount==expected && displayed.to==advice.to &&
                  play.currentTip().find(L"Deploy "+std::to_wstring(expected)+L" to ")!=std::wstring::npos &&
                  g.fingerprint()==initial,"IRIS press count or destination mismatched a deployment setting");
        }
        log<<"IRIS matched all three deployment settings without placing troops or rolling dice.\n";
        play.previewFilm(150);shot(L"advice");
        g.players[g.current].stars=8;
        command(buildTower);checkTargets({Order::Build,-1,0,2});play.districtClick(to);
        checkTargets({Order::Build,-1,0,2});command(cancelTarget);
        g.players[g.current].stars=0;
        check(g.apply({Order::Deploy,-1,from,3}) && g.apply({Order::Deploy,-1,other,3}) &&
              g.apply({Order::EndPhase}),"London forecast fixture failed");
        play.districtClick(from);
        checkTargets({Order::Roll,from,0,3});
        app.hover(-1,-1);app.render();
        for (int n=0;n<1500 && play.filmFrame()<0;++n) {Sleep(1);play.animate();}
        check(play.animationRunning() && play.filmFrame()>=0,"Expected visible phase video");
        play.previewFilm(7);
        auto before=g.fingerprint();
        auto point=app.view.markers.at(to);
        app.hover(app.pixels(point.x),app.pixels(point.y));
        auto count=play.forecastCalculations();
        app.render();
        check(play.forecastVisible,"Forecast did not appear over a legal target");
        check(play.forecastCalculations()==count+2,"Forecast did not compute both odds");
        check(!play.animationRunning(),"Forecast did not suspend the covered film");
        for (int i=0;i<12;++i) {play.animate();app.render();}
        check(play.forecastCalculations()==count+2 && play.filmFrame()==7,"Redraw recomputed odds or decoded hidden frames");
        command(rollChoice);app.render();
        check(play.forecastCalculations()==count+4 && g.fingerprint()==before,"Changed dice cap did not refresh odds");
        command(rollChoice);command(rollChoice);
        app.hover(-1,-1);app.render();
        check(play.animationRunning() && play.filmFrame()==7,"Feed did not resume at the paused pose");
        press(VK_F2);app.render();check(!play.animationRunning(),"Command menu kept the video timer alive");
        press(VK_F2);app.render();check(play.animationRunning(),"Command menu did not release the video");
        auto originalForce=g.cells[from].troops,originalGuard=g.cells[to].troops;
        check(play.battleCamera,"Automatic camera must default on");
        press(VK_F3);check(!play.battleCamera,"Could not disable auto-follow");
        press(VK_F3);check(play.battleCamera,"Could not restore auto-follow");
        play.districtClick(to);play.skipFilm();
        check(g.pendingRegion>=0 && play.source<0,"Capture left a stale attack selection");
        auto& engagement=play.fieldBattle;
        check(engagement.action.active() && engagement.action.strength[0]==originalForce &&
              engagement.action.lost[0]==originalForce-g.cells[from].troops-g.cells[to].troops &&
              engagement.action.lost[1]==originalGuard,"Capture confused occupation with casualties");
        auto history=g.fingerprint();
        engagement.forced=0;app.render();
        const auto start=app.view.scale;
        engagement.forced=.53f;shot(L"live-battle");
        check(engagement.following && app.view.tracking(),"Automatic battle camera did not follow a live attack");
        const auto initialTarget=app.view.markers[to];
        check(app.view.scale>start && app.view.overMap(initialTarget.x,initialTarget.y),"Automatic zoom lost the target");
        engagement.forced=1.2f;app.render();
        auto target=app.view.markers[to],origin=app.view.markers[from];
        check(std::abs(target.x-initialTarget.x)>1 && app.view.overMap(target.x,target.y) &&
              app.view.overMap(origin.x,origin.y),"Camera did not follow impact while retaining both districts");
        engagement.forced=.53f;app.render();
        auto& population=app.gpu.boardRenderer().city().population();
        check(population.defending==to && population.standing[from]==originalForce &&
              population.standing[to]==originalGuard,"Capture showed the result before the impact");
        engagement.forced=1.89f;app.render();
        check(population.defending==-1 && population.standing[from]==g.cells[from].troops &&
              population.standing[to]==g.cells[to].troops,"Occupation duplicated or dropped a survivor");
        press(VK_ESCAPE);
        check(!app.view.previewing() && !engagement.following,"Battle camera cancellation lost the previous view");
        engagement.forced=2.13f;play.animate();app.render();
        check(!engagement.action.active() && g.fingerprint()==history &&
              app.gpu.boardRenderer().city().population().stains==originalGuard+g.lastClash.lost[0],
              "Combat playback changed the result or lost a casualty decal");
        log<<"Live attack and capture, automatic camera, skip, occupation transfer and decals passed with identical match state.\n";
        checkTargets({Order::PlaceHall});before=g.fingerprint();
        play.districtClick(other);
        check(g.fingerprint()==before && !play.currentTip().empty(),"Wrong borough accepted a hall");
        press('G');
        check(g.fingerprint()==before && play.targetHighlighted(app.focusedDistrict()),"IRIS suggested an invalid hall");
        shot(L"hall-advice");
        clear();
        log<<"Order guidance, rejected clicks, facility and hall targets passed. Twelve redraws reused both forecasts, changed dice refreshed both, and a covered feed paused its timer and retained frame 7.\n";
    }
    // Exercise automatic archival via normal spectator turn handling.
    play.options={};play.options.seed=73091;command(speedMenu);command(watchMatch);
    {
        command(briefing);
        check(play.aiTurn() && play.watchingFilm(),"Expected a spectator briefing");
        auto chooser=std::move(play.fileChoice);
        bool paused=false;
        play.fileChoice=[&](OPENFILENAMEW& dlg,bool writing){
            // As in the native picker, the owner is disabled while its timers still receive messages.
            EnableWindow(dlg.hwndOwner,FALSE);
            const bool ended=play.skipFilm();
            SendMessageW(dlg.hwndOwner,WM_TIMER,playTimer,0);
            EnableWindow(dlg.hwndOwner,TRUE);
            paused=writing && ended && play.game->orders().empty();
            return false;
        };
        shortcut('S',true);
        play.fileChoice=std::move(chooser);
        check(paused,"AI advanced behind the save dialog after the briefing");
        sent(WM_TIMER,playTimer);
        check(play.game->orders().size()==1,"AI failed to resume after closing the save dialog");
        log<<"AI stayed paused when a briefing ended inside the simulated save picker and resumed on dismissal.\n";
    }
    command(speedMenu+4);
    for (int i=0;play.aiTurn() && i<5000;++i) {play.skipFilm();sent(WM_TIMER,playTimer);}
    check(play.game && play.game->winner>=0 && !play.fast && fs::is_directory(historyPath(slot)),"No archived AI result");
    auto finished=play.game->fingerprint();
    play.skipFilm();command(leaveMatch);
    auto campaign=loadMatch(missionPath(slot,0),app.boards,rules);
    check(campaign->winner>=0,"Missing finished campaign");
    archiveMatch(slot,*campaign);
    auto bad=historyPath(slot)/L"zz-damaged.sav";
    {std::ofstream file(bad);file<<"RISK-URBAN-SAVE 3\n"; }
    auto files=[&] {
        std::map<fs::path,std::pair<fs::file_time_type,std::string>> content;
        auto include=[&](const fs::path& file) {
            if (!fs::is_regular_file(file)) return;
            std::ifstream in(file,std::ios::binary);
            content[file]={fs::last_write_time(file),std::string(std::istreambuf_iterator<char>(in),{})};
        };
        include(slot);include(named);include(progressPath(slot));include(progressPath(slot).wstring()+L".bak");
        for (int i=0;i<missionCount;++i) include(missionPath(slot,i));
        for (auto& file:autoSlots(slot)) include(file);
        for (const auto& entry:fs::directory_iterator(historyPath(slot))) include(entry.path());
        return content;
    };
    auto broken=files();
    press('J');press(VK_RETURN);
    check(play.library && !play.game && !play.tape,"A damaged match opened in history");
    press(VK_ESCAPE);
    check(files()==broken,"Rejected match changed the archive");
    fs::remove(bad);
    auto original=files();auto medals=play.medals;int priorChoices=picks;
    press('J');shot(L"history");
    press(VK_HOME);
    check(play.tape && play.tape->log.size()==9 && !play.playing && play.game->orders().size()==1 &&
        !play.tape->untrustedReasons[0].empty(),"London example did not open at its first decision");
    press(VK_RIGHT);press(VK_RIGHT);press(VK_RIGHT);shot(L"london-example");
    check(play.game->pendingRegion>=0,"Missing first hall in the bundled example");
    {
        const auto prior=play.game->fingerprint();
        const auto output=preview.empty()?fs::path(slot.wstring()+L".mp4"):preview.parent_path()/L"highlight.mp4";
        auto chooser=std::move(play.fileChoice);
        play.fileChoice=[&](OPENFILENAMEW& dlg,bool writing) {
            check(writing && (dlg.Flags&OFN_OVERWRITEPROMPT) && !wcscmp(dlg.lpstrDefExt,L"mp4"),
                  "Replay editor picker failed");
            return wcscpy_s(dlg.lpstrFile,dlg.nMaxFile,output.c_str())==0;
        };
        command(markOut);press(VK_LEFT);command(markIn);
        check(play.clipIn==3 && play.clipOut==4,"Replay range marks drifted");
        command(previewHighlight);sent(WM_TIMER,18);
        check(!play.playing && play.game->fingerprint()==prior,"Clip preview did not stop at the out point");
        command(saveHighlight);
        check(play.game->fingerprint()==prior && play.clipIn==3 && play.clipOut==4 && fs::file_size(output)>10000,
              "Clip export changed replay position or failed");
        {
            HighlightFile media;
            ComPtr<IMFSourceReader> reader;
            check_hresult(MFCreateSourceReaderFromURL(output.c_str(),nullptr,&reader));
            ComPtr<IMFMediaType> type;
            constexpr DWORD track=DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
            check_hresult(reader->GetNativeMediaType(track,0,&type));
            UINT32 width=0,height=0;GUID format{};
            check_hresult(MFGetAttributeSize(type.Get(),MF_MT_FRAME_SIZE,&width,&height));
            check_hresult(type->GetGUID(MF_MT_SUBTYPE,&format));
            check(width==1280 && height==720 && format==MFVideoFormat_H264,"Wrong highlight codec or dimensions");
            type.Reset();
            check_hresult(MFCreateMediaType(&type));
            check_hresult(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));
            check_hresult(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_NV12));
            check_hresult(reader->SetCurrentMediaType(track,nullptr,type.Get()));
            unsigned frames=0;
            for (int k=0;k<500;++k) {
                ComPtr<IMFSample> sample;
                DWORD flags=0;
                check_hresult(reader->ReadSample(track,0,nullptr,&flags,nullptr,&sample));
                if (sample) ++frames;
                if (flags&MF_SOURCE_READERF_ENDOFSTREAM) break;
            }
            check(frames>=24 && frames<500,"Incomplete highlight video");
            log<<"Replay editor marked order 4, previewed it and decoded "<<frames<<" H.264 frames at 1280x720.\n";
        }
        if (preview.empty()) fs::remove(output);
        play.fileChoice=std::move(chooser);command(resetHighlight);
    }
    press(VK_END);
    check(play.game->winner==0 && play.game->halls(0)==2,"London example did not win");
    press(VK_ESCAPE);
    check(play.library && !play.tape && files()==original && medals==play.medals && picks==priorChoices,
          "Bundled example affected a profile or used the file chooser");
    log<<"Bundled nine-order London example opened in history, reached the second hall and left live data untouched.\n";
    bool sawCustom=false,sawCampaign=false;
    for (int i=0;i<2;++i) {
        if (i) pad(XINPUT_GAMEPAD_A);else press(VK_RETURN);
        check(play.tape && play.game && !play.aiTurn() && play.game->orders().empty(),"Replay failed to open at order zero");
        auto& tape=*play.tape;
        press(VK_SPACE);sent(WM_TIMER,18);press('F');press(VK_SPACE);sent(WM_TIMER,18);
        check(!play.playing && play.game->orders().size()==1,"Play, pause, speed or timer failed");
        pad(XINPUT_GAMEPAD_DPAD_RIGHT);check(play.game->orders().size()==2,"Step forward failed");
        pad(XINPUT_GAMEPAD_DPAD_LEFT);check(play.game->orders().size()==1,"Step back failed");
        press(VK_HOME);press(VK_DOWN);check(play.game->orders().size()==tape.turn(0,true),"Forward turn seek failed");
        press(VK_UP);check(play.game->orders().empty(),"Backward turn seek failed");
        press(VK_NEXT);check(play.game->orders().size()==std::max<size_t>(1,tape.log.size()/10),"Ten-percent seek failed");
        app.render();
        float center=(app.split+23+app.gpu.size().width/app.pixels(1)-16)*.5f;
        app.click(app.pixels(center),app.pixels(100));
        check(play.game->orders().size()==size_t(std::round(tape.log.size()*.5)),"Replay scrubber missed midpoint");
        auto middle=play.game->fingerprint();
        shortcut('S');shortcut('S',true);command(resumeAuto);command(campaignOpen);command(watchMatch);
        play.districtClick(0);sent(WM_TIMER,playTimer);sent(WM_TIMER,18);
        check(play.tape && play.game->fingerprint()==middle && !play.overlay() && play.confirmLeave(),"Viewer mutated replay");
        if (!i) shot(L"replay");
        press(VK_END);
        if (play.game->isCampaign()) {sawCampaign=true;check(play.game->fingerprint()==campaign->fingerprint(),"Campaign replay changed");}
        else {sawCustom=true;check(play.game->fingerprint()==finished,"Custom replay changed");}
        press(VK_SPACE);check(play.playing && play.game->orders().empty(),"Replay restart failed");
        pad(XINPUT_GAMEPAD_B);check(play.library && !play.game && !play.tape && !play.playing,"Replay exit failed");
        press(VK_DOWN);
    }
    press(VK_ESCAPE);
    check(sawCampaign && sawCustom && !play.library && priorChoices==picks && files()==original && medals==play.medals,
          "Match history changed saves, autosaves, campaign, medals or library");
    log<<"Automatic history, damaged entry rejection, campaign and custom playback, pause, speed, step, turn, scrub, restart and file isolation passed. No save, checkpoint, medal or archive timestamps or bytes changed.\n";
    {
        auto journal=namedFolder/L"Øst – 試合.jsonl";
        auto selector=journal;
        play.fileChoice=[&](OPENFILENAMEW& dlg,bool writing){
            check(!writing && std::wstring(dlg.lpstrDefExt)==L"jsonl" && (dlg.Flags&OFN_FILEMUSTEXIST),"Wrong journal picker");
            wcscpy_s(dlg.lpstrFile,dlg.nMaxFile,selector.c_str());return true;
        };
        seat::Host host(app.boards,rules,R"({"seed":8308,"seats":2,"halls":2,"commander":9})");
        host.execute(R"({"op":"submit","tick":0,"order":{"type":"deploy","to":"WE_BELGRAVIA","amount":3},"reason":"Pimlico is the last district needed for Westminster.","notes":"Private planning notes"})");
        while(host.match().winner<0 && host.records().size()<5000){
            auto tick=host.match().orders().size();
            host.execute("{\"op\":\"auto\",\"limit\":64,\"tick\":"+std::to_string(tick)+"}");
            check(host.match().orders().size()>tick,"Seat recording stalled");
        }
        check(host.match().winner>=0,"Agent replay fixture did not finish");
        {std::ofstream output(journal,std::ios::binary);for(auto& line:host.records())output<<line<<'\n';}
        auto date=fs::last_write_time(journal);
        press('J');selector=named;press(VK_INSERT);
        check(play.library && !play.tape && !play.game,"Invalid journal accepted");
        selector=journal;pad(XINPUT_GAMEPAD_X);
        check(play.tape && play.tape->untrustedReasons.size()==host.match().orders().size() &&
              play.tape->untrustedReasons.front()==L"Pimlico is the last district needed for Westminster.",
              "Agent reason or private notes handling failed");
        press(VK_RIGHT);shot(L"agent-replay");
        for (size_t i=1;i<play.tape->log.size();++i) {
            press(VK_RIGHT);
            if (play.tape->log[i].order==Order::Roll) {shot(L"agent-route");break;}
        }
        press(VK_END);
        check(play.game->fingerprint()==host.match().fingerprint(),"Agent playback changed the match");
        press(VK_ESCAPE);press(VK_ESCAPE);
        check(!play.tape && !play.library && files()==original && medals==play.medals && fs::last_write_time(journal)==date,
              "Journal replay wrote to live files");
        fs::remove(journal);
        log<<"Agent journal rejected an invalid file, displayed a recorded reason, reached the exact result and left profile, history and source journal untouched.\n";
    }
    play.fileChoice={};fs::remove(named);fs::remove(namedFolder);
    unsigned controllers=0;
    for (DWORD i=0;i<XUSER_MAX_COUNT;++i) {
        XINPUT_STATE state{};
        controllers+=XInputGetState(i,&state)==ERROR_SUCCESS;
    }
    log<<"XInput devices present at test time: "<<controllers<<". Button dispatch uses synthetic input.\n";
    {
        const bool contrast=play.contrast;
        app.displayDpi(96);
        for (UINT width:{820u,1280u}) {
            clear();
            app.resize(width,width==820?550:800);
            Settings setup{};setup.seed=8397;
            play.game=std::make_unique<Match>(app.board(),rules,setup);
            auto& g=*play.game;
            auto& stars=g.players[g.current].stars;
            stars=8;
            const auto before=g.fingerprint();
            auto findButton=[&](UINT action) {
                for (float y=10;y<app.gpu.size().height;y+=10)
                    for (float x=10;x<width;x+=10)
                        if (play.buttonAt({x,y})==action) return D2D1_POINT_2F{x,y};
                return D2D1_POINT_2F{-1,-1};
            };
            auto hit=[&](UINT action) {
                const auto pos=findButton(action);
                check(pos.x>=0,"Missing exchange button");
                app.click(pos.x,pos.y);
                app.render();
            };
            play.contrast=false;
            command(chooseFacility);app.render();
            check(play.choosingAction() && findButton(buildMilitary).x>=0 && findButton(buildTower).x>=0 &&
                  findButton(buildMissile).x>=0,"Facility choices unavailable");
            if (width==820) press(VK_DOWN);
            shot(width==820?L"compact-facilities":L"facilities");
            hit(tradeStars);
            pad(XINPUT_GAMEPAD_DPAD_DOWN);
            shot(width==820?L"compact-trading":L"star-trading");
            hit(761);
            check(findButton(tradeMenu+8).x>=0 && findButton(tradeMenu+9).x<0,"Trade page exposed an invalid cost");
            hit(760);press(VK_ESCAPE);
            check(!play.choosingAction() && g.fingerprint()==before,"Preview or cancellation spent stars");
            stars=1;
            play.contrast=true;
            command(chooseFacility);app.render();
            check(findButton(buildTower).x<0,"Unaffordable facility is clickable");
            pad(XINPUT_GAMEPAD_DPAD_DOWN);
            if (width==1280) shot(L"contrast-facilities");
            pad(XINPUT_GAMEPAD_B);
            stars=8;
            int site=0;
            while (site<int(g.cells.size()) && !g.mayBuild(site,Facility::Military)) ++site;
            for (int attempt=0;attempt<2;++attempt) {
                command(chooseFacility);app.render();hit(buildMilitary);
                check(play.targetHighlighted(site) && stars==8,"Re-selecting a facility canceled placement");
            }
            const int draft=g.draft;
            command(tradeStars);app.render();press(VK_RETURN);
            check(!play.choosingAction() && !play.targetHighlighted(site) && stars==7 && g.draft==draft+rules.starTrades[1],
                  "Keyboard star trade repeated or left a placement pending");
        }
        play.contrast=contrast;
        clear();
        log<<"Compact and standard exchange controls, paging, disabled prices, high contrast, cancellation and single purchase passed.\n";
    }
    // The regular launcher and the portable archive run the same UI tests.
    // All writes go to this test window's temporary profile.
    {
        clear();
        app.displayDpi(96);app.resize(1280,800);
        play.options={};play.options.seed=477;
        command(styleMenu+4);check(play.options.forcedStyle==3,"Opportunistic AI missing");
        command(styleMenu+5);check(play.options.forcedStyle==4,"Strategic AI missing");
        press(VK_F4);shot(L"achievements");check(play.reportOpen,"Achievement page missing");
        pad(XINPUT_GAMEPAD_B);check(!play.reportOpen,"Controller did not dismiss achievements");
        command(campaignOpen);command(campaignSlot+5);shot(L"campaign-harbour");
        check(play.campaignPage && play.missionPick==5,"Port Meridian mission unavailable");
        pad(XINPUT_GAMEPAD_DPAD_DOWN);shot(L"campaign-signal");
        check(play.missionPick==6,"Signal mission unavailable");
        for (int i=7;i<missionCount;++i) {
            pad(XINPUT_GAMEPAD_DPAD_DOWN);
            check(play.missionPick==i,"Expansion campaign slot unreachable");
        }
        shot(L"campaign-expansion");
        pad(XINPUT_GAMEPAD_DPAD_DOWN);check(!play.missionPick,"Mission selection did not wrap");
        command(campaignBack);
        for (UINT id=skirmish;id<=dailyChallenge;++id) {
            command(id);play.skipFilm();
            check(play.game && !play.game->settings.spectator,"Skirmish failed to start");
            auto& g=*play.game;
            auto expected=presetSettings(int(id-skirmish),g.settings.seed,play.options.lineup()[0]);
            check(g.settings.seats==expected.seats && g.settings.conquest==expected.conquest &&
                  g.settings.forcedStyle==expected.forcedStyle && g.settings.finalRound==expected.finalRound,
                  "Skirmish setting changed");
            if (id==dailyChallenge) check(g.settings.seed>20000000 && &g.board==&app.boards.at(dailyBoard(g.settings.seed)),
                                          "Daily challenge did not use date and city");
            clear();
        }
        if (play.reducedMotion) command(reduceMotion);
        command(vibration);check(!app.haptics,"Vibration toggle unavailable");command(vibration);
        command(slowBattles);app.viewCommand(previewClash);
        check(play.fieldBattle.demo && play.fieldBattle.rate<.5f,"Slow-motion preview did not start");
        app.viewCommand(previewClash);command(slowBattles);
        play.game=std::make_unique<Match>(app.board(),rules,play.options);
        auto& g=*play.game;
        for (int i=0;i<170 && g.winner<0;++i) check(g.apply(g.decide()),"Report sample rejected");
        play.refresh();app.render();
        const auto before=g.fingerprint();
        press(VK_F4);shot(L"statistics");check(play.reportOpen,"Match report missing");
        sent(WM_TIMER,playTimer);press(VK_ESCAPE);
        check(!play.reportOpen && g.fingerprint()==before,"Report mutated live game");
        app.view.turnMap();app.render();
        press(VK_F6);app.render();
        check(play.photoAt && !GetMenu(app.window),"Photo mode did not hide UI");
        auto still=app.render(true);
        sent(WM_TIMER,playTimer);sent(WM_TIMER,motionTimer);sent(WM_LBUTTONDOWN,0,MAKELPARAM(243,224));
        check(still.pixels==app.render(true).pixels,"Frozen photo changed");
        press('Q');press(VK_ADD);shot(L"photo-mode");press(VK_F12);
        check(still.pixels!=app.render(true).pixels && fs::file_size(app.lastPhoto)>1024,"Photo camera or capture failed");
        fs::remove(app.lastPhoto);fs::remove(app.lastPhoto.parent_path());
        pad(XINPUT_GAMEPAD_B);app.render();
        check(!play.photoAt && GetMenu(app.window) && g.fingerprint()==before && app.view.wideMap(),
              "Photo mode did not restore previous view or paused match");
        clear();
        log<<"Daily challenge, three skirmishes, new AI profiles, twelve campaign slots, achievements, statistics, vibration switch, slow motion and frozen photo capture passed.\n";
    }
    {
        for (int i=0;i<missionCount;++i) {
            auto& mission=missions[i];
            auto board=std::find_if(app.boards.begin(),app.boards.end(),[&](const Board& b){
                return b.name==mission.city && b.art==mission.key;
            });
            check(board!=app.boards.end(),"Mission has no matching city");
            play.game=std::make_unique<Match>(*board,rules,missionSettings(i,mission.factions[0],1,8397));
            for (int k=0;k<5;++k) check(!Play::goalProgress(*play.game,k).empty(),"Blank mission goal counter");
            if (i==missionCount-1) {
                app.choose(size_t(board-app.boards.begin()));
                command(campaignOpen);
                shot(L"expansion-goals");
                command(campaignBack);
            }
            play.game.reset();
        }
        clear();
        log<<"All "<<missionCount*5<<" mission counters found with live objective data.\n";
    }
    // Hidden pieces must disappear from GPU geometry as well as hover labels,
    // counters and district picking. Vary a remote army without moving the camera.
    {
        Settings setup{};setup.seed=8397;setup.fog=true;
        play.game=std::make_unique<Match>(app.board(),rules,setup);
        auto& fog=*play.game;
        int hidden=0;
        while (hidden<int(fog.cells.size()) && fog.visible(hidden)) ++hidden;
        check(hidden<int(fog.cells.size()),"No isolated fog of war district");
        auto& cell=fog.cells[hidden];
        app.view.turnMap();app.render();
        auto marker=app.view.markers[hidden];
        app.hover(app.pixels(marker.x),app.pixels(marker.y));
        auto before=app.render(true);
        cell.facility=Facility::Military;cell.troops=333;
        const auto after=app.render(true);
        check(before.pixels==after.pixels && !app.gpu.boardRenderer().city().population().standing[hidden],
              "Hidden facility or army visible through fog");
        shot(L"fog-of-war");
        play.game.reset();app.hover(-1,-1);
        log<<"Changing a hidden army and facility left all city and HUD pixels unchanged.\n";
    }
    // Check the camera with live territory markers across every city, in both modes.
    struct Size {UINT w,h,dpi;};
    size_t hits=0,focusVisits=0;
    for (auto size:{Size{820,550,96},Size{1920,1080,96},Size{2560,1440,144},Size{3840,2160,192}}) {
        app.displayDpi(size.dpi);app.resize(size.w,size.h);
        for (size_t i=0;i<app.boards.size();++i) {
            app.choose(i);
            Settings settings{};settings.seed=8397;
            play.game=std::make_unique<Match>(app.board(),rules,settings);
            auto snapshot=play.game->fingerprint();
            for (int camera=0;camera<3;++camera) {
                app.view.enabled=camera>0;
                if (camera==2) app.view.drag(88,33,true);
                app.render();
                if (camera>0) {
                    int population=0;
                    for (const auto& cell:play.game->cells) if (cell.owner>=0) population+=cell.troops;
                    const auto& figures=app.gpu.boardRenderer().city().population();
                    check(figures.people==population && figures.lookouts>0,"Garrison count or rooftop coverage failed");
                    for (size_t n=0;n<play.game->cells.size();++n) {
                        const auto& cell=play.game->cells[n];
                        check(figures.standing[n]==(cell.owner>=0?cell.troops:0),"District does not show one soldier per troop");
                    }
                }
                const int n=int(play.game->cells.size());
                app.hover(-1,-1);
                for (int j=0;j<n;++j) {
                    auto p=app.view.markers.at(j);
                    int picked=app.hitDistrict(p.x,p.y);
                    if (picked!=j) {
                        log<<"Picking "<<winrt::to_string(app.board().name)<<" camera "<<camera<<" "<<size.w<<"x"<<size.h
                           <<" marker "<<j<<" at "<<p.x<<","<<p.y<<" hit "<<picked<<"\n";
                        throw std::runtime_error("Live territory picking after resize");
                    }
                    ++hits;
                    if (camera==1) pad(XINPUT_GAMEPAD_X|XINPUT_GAMEPAD_DPAD_RIGHT);else press(VK_NEXT);
                    check(app.focusedDistrict()==j,"Sequential district focus skipped a site");
                    ++focusVisits;
                }
                press(VK_NEXT);check(app.focusedDistrict()==0,"District focus did not wrap");
                pad(XINPUT_GAMEPAD_X|XINPUT_GAMEPAD_DPAD_LEFT);check(app.focusedDistrict()==n-1,"Reverse district focus did not wrap");
            }
            app.view.command(focusSite,0,true);app.render();
            auto p=app.view.markers.front();
            check(app.hitDistrict(p.x,p.y)==0,"Focused marker hit failed");++hits;
            check(play.game->fingerprint()==snapshot,"Focus changed game state");
            play.game.reset();app.keyFocus=false;
        }
        log<<size.w<<"x"<<size.h<<" at "<<size.dpi*100/96<<"% scaling passed all "<<app.boards.size()<<" maps in 2D, 3D, orbit and focus.\n";
    }
    log<<hits<<" marker picks and "<<focusVisits<<" keyboard or controller district visits passed.\n";
}
