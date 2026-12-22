static void verifyPortrait(Viewer& app,std::ostream& log,const fs::path& folder,const fs::path& preview) {
    auto check=[](bool ok,const char* message) {if (!ok) throw std::runtime_error(message);};
    const auto root=folder/L"commanders";
    for (const auto* key:PortraitMotion::keys) {
        const auto path=root/key;
        if (!fs::exists(path/L"clips.txt") && path!=root/L"vale") continue;
        const auto catalog=PortraitMotion::readClips(path);
        check(!catalog.empty() && (path!=root/L"vale" || catalog.count("full")),"Incomplete commander catalog");
        Film clips(catalog);
        for (const auto& entry:catalog) {
            log<<"Checking "<<key<<"/"<<entry.first<<"\n";
            check(clips.open(entry.first),"Could not open a supplied portrait clip");
            check(clips.frame(clips.clip.count/2) && clips.frame(clips.clip.count-1),"Truncated portrait clip");
        }
    }
    // Synthetic presentation time, real Media Foundation decoding. Every
    // consumed frame must arrive in order, including both sides of each seam.
    PortraitMotion motion(root);
    ULONGLONG clock=1000;
    auto waitFor=[&](auto predicate,auto advance) {
        auto deadline=GetTickCount64()+5000;
        while (!predicate() && GetTickCount64()<deadline) {advance();Sleep(1);}
        check(predicate(),"Portrait decoder did not reach the expected frame");
    };
    auto step=[&](bool idle,int frame) {
        waitFor([&]{return motion.isIdle()==idle && motion.currentFrame()==frame;},[&]{motion.advance(clock);});
    };
    motion.select(PortraitMotion::vale,clock);step(false,0);
    for (int frame=1;frame<128;++frame) {
        clock=1000+(1000ull*frame+23)/24;step(false,frame);
        motion.select(PortraitMotion::vale,clock);
        check(motion.currentFrame()==frame,"Same commander restarted selection");
    }
    motion.visible(false,clock);clock+=60000;
    check(!motion.advance(clock) && motion.currentFrame()==127,"Hidden portrait advanced");
    motion.visible(true,clock);
    check(!motion.advance(clock) && !motion.isIdle(),"Resume skipped the final selection frame");
    clock+=42;step(true,0);
    const auto idleStart=clock;
    for (int frame=1;frame<120;++frame) {clock=idleStart+(1000ull*frame+23)/24;step(true,frame);}
    clock=idleStart+5000;step(true,0);
    motion.select(-1,clock);
    check(!motion.running() && motion.currentFrame()==-1,"Leaving Vale retained playback");
    for (int i=0;i<8;++i) {motion.select(PortraitMotion::vale,clock);motion.select(-1,clock);}
    motion.select(PortraitMotion::vale,clock);step(false,0);motion.stop();
    log<<"Selection: all 128 frames once; idle: all 120 frames and wrap. Pause/resume, same-row selection and rapid re-entry passed.\n";

    // An absent index, missing MP4 and corrupt MP4 all settle on the static
    // fallback without retrying on each rendered frame.
    auto temporary=fs::temp_directory_path()/(L"RiskConsole-portrait-"+std::to_wstring(GetTickCount64()));
    check(fs::create_directory(temporary),"Could not create portrait test fixture");
    struct Cleanup {
        fs::path path;
        ~Cleanup() {std::error_code ec;fs::remove_all(path,ec);}
    } cleanup{temporary};
    const auto testCard=temporary/L"brin";
    fs::create_directories(testCard/L"clips");
    for (int kind=0;kind<4;++kind) {
        if (kind==1) {std::ofstream index(testCard/L"clips.txt");index<<"selection 128 24 1 -\nidle 120 24 1 -\n";}
        if (kind==2) {std::ofstream bad(testCard/L"clips"/L"selection.mp4");bad<<"invalid video";}
        if (kind==3) {
            fs::copy_file(folder/L"commanders"/L"vale"/L"clips"/L"selection.mp4",
                          testCard/L"clips"/L"selection.mp4",fs::copy_options::overwrite_existing);
            std::ofstream bad(testCard/L"clips"/L"idle.mp4");bad<<"invalid idle video";
        }
        PortraitMotion broken(temporary);broken.select(0,clock);
        waitFor([&]{return !broken.running();},[&]{broken.advance(clock);clock+=42;});
        broken.select(0,clock+1000);
        check(!broken.running() && broken.currentFrame()==-1,"Missing portrait retried or retained stale frames");
    }
    for (auto invalid:{"full 3 -24 1 -","full 3 24 0 -","full 3 24 1 - extra","selection 2 10 1 -","../idle 3 24 1 -"}) {
        std::ofstream(testCard/L"clips.txt")<<"selection 2 10 1 -\nidle 3 5 1 -\n"<<invalid<<"\n";
        check(PortraitMotion::readClips(testCard).empty(),"Accepted malformed catalog");
    }
    log<<"Absent or invalid catalog, missing clip, corrupt selection and corrupt idle retained the fallback without a retry loop.\n";
    // Use short excerpts with different timing to detect cross-slot queue reuse.
    for (auto key:{"brin","rojas"}) {
        auto card=temporary/key;
        fs::create_directories(card/L"clips");
        for (auto file:{"selection.mp4","idle.mp4"})
            fs::copy_file(root/L"vale"/L"clips"/file,card/L"clips"/file,fs::copy_options::overwrite_existing);
        std::ofstream(card/L"clips.txt")<<"selection "<<(card==testCard?2:3)<<" 10 1 -\nidle 3 5 1 -\n";
    }
    fs::create_directory(temporary/L"chen");
    std::ofstream(temporary/L"chen"/L"clips.txt")<<"selection 2 10 1 -\nidle 3 5 1 -\n";
    PortraitMotion pair(temporary);
    auto expect=[&](bool idle,int frame) {
        waitFor([&]{return pair.isIdle()==idle && pair.currentFrame()==frame;},[&]{pair.advance(clock);});
    };
    pair.select(1,clock);
    waitFor([&]{return !pair.running();},[&]{pair.advance(clock);});
    pair.select(6,clock);expect(false,0);
    for (int i=0;i<16;++i) pair.select(i%2?6:0,clock);
    for (int card:{0,6,0}) {
        pair.select(card,clock);
        check(pair.running() && pair.currentFrame()==-1,"Switch retained a stale frame or pause");
        expect(false,0);
        clock+=100;expect(false,1);
        if (card==6) {clock+=100;expect(false,2);}
        clock+=100;expect(true,0);
        for (int frame:{1,2,0}) {clock+=200;expect(true,frame);}
        pair.visible(false,clock);
    }
    pair.select(9,clock);
    check(!pair.running() && pair.currentFrame()==-1,"Static commander retained playback");
    log<<"Temporary catalogs passed recovery after missing media, rapid switching, different selection lengths, idle wraps and static fallback.\n";

    auto& play=app.play;
    auto command=[&](UINT id) {SendMessageW(app.window,WM_COMMAND,id,0);if (app.failure) std::rethrow_exception(app.failure);};
    auto press=[&](UINT key) {SendMessageW(app.window,WM_KEYDOWN,key,0);if (app.failure) std::rethrow_exception(app.failure);};
    auto timer=[&] {SendMessageW(app.window,WM_TIMER,motionTimer,0);if (app.failure) std::rethrow_exception(app.failure);};
    auto menuCommand=[&](UINT action) {
        // Resolve enabled menu rows as the overlay does, then select them
        // through keyboard messages instead of bypassing dispatch with WM_COMMAND.
        std::vector<int> route;
        std::function<bool(HMENU)> find=[&](HMENU menu) {
            int row=0;
            for (int i=0;i<GetMenuItemCount(menu);++i) {
                MENUITEMINFOW item{sizeof(item)};wchar_t label[256]{};
                item.fMask=MIIM_FTYPE|MIIM_STATE|MIIM_SUBMENU|MIIM_STRING|MIIM_ID;
                item.dwTypeData=label;item.cch=UINT(std::size(label)-1);
                if (!GetMenuItemInfoW(menu,i,TRUE,&item) || (item.fType&MFT_SEPARATOR) ||
                    (item.fState&MFS_DISABLED) || !label[0]) continue;
                route.push_back(row++);
                if ((item.hSubMenu && find(item.hSubMenu)) || (!item.hSubMenu && item.wID==action)) return true;
                route.pop_back();
            }
            return false;
        };
        check(find(GetMenu(app.window)),"Required presentation setting is not accessible in the picker menu");
        press(VK_F2);check(app.commands.active(),"F2 did not open presentation settings");app.render();
        for (int row:route) {
            press(VK_HOME);
            for (int i=0;i<row;++i) press(VK_DOWN);
            press(VK_RETURN);app.render();
        }
        check(!app.commands.active() && play.picking(),"Menu setting did not dismiss the menu and retain the picker");
    };
    auto menuPause=[&](bool controller,UINT closeKey) {
        const int frame=play.portraitFrame(),choice=play.rosterChoice;
        const bool idle=play.portraitIdling();
        const auto lineup=play.options.lineup();
        if (controller) app.controller(XINPUT_GAMEPAD_START);else press(VK_F2);
        check(app.commands.active(),"F2/Start did not open the menu from the commander picker");
        app.render();
        check(!play.animationRunning(),"Portrait timer remained active behind the menu");
        if (!preview.empty() && !controller && !idle)
            writeBitmap(preview.parent_path()/L"vale-menu-paused.bmp",app.render(true));
        // Navigate the real menu, including a submenu and back. These keys
        // must never reach the commander list underneath it.
        press(VK_DOWN);press(VK_UP);press(VK_RIGHT);press(VK_ESCAPE);
        check(app.commands.active(),"Esc from a submenu closed the entire menu");
        for (int i=0;i<16;++i) {Sleep(16);timer();app.render();}
        check(play.portraitFrame()==frame && play.portraitIdling()==idle,
              "Portrait advanced while the actual menu was open");
        check(play.rosterChoice==choice && play.options.lineup()==lineup,"Menu navigation changed commander selection");
        if (controller) app.controller(XINPUT_GAMEPAD_B);else press(closeKey);
        check(!app.commands.active() && play.picking(),"Closing the menu also left the picker");
        app.render();
        check(play.portraitFrame()==frame && play.portraitIdling()==idle,"Menu dismissal restarted the portrait");
        waitFor([&]{return play.portraitFrame()!=frame;},timer);
        check(play.portraitFrame()==frame+1 && play.portraitIdling()==idle,
              "Menu resume skipped frames or restarted the gesture");
    };
    auto saved=play.options;
    app.displayDpi(96);app.resize(1180,790);app.view.enabled=false;
    if (play.reducedMotion) command(reduceMotion);
    command(rosterOpen);command(rosterSlot+5);app.render();
    waitFor([&]{return play.portraitFrame()==0;},[&]{play.animate();});
    auto first=app.render(true);
    if (!preview.empty()) writeBitmap(preview,first);
    waitFor([&]{return play.portraitFrame()>=24;},[&]{play.animate();});
    check(app.render(true).pixels!=first.pixels,"Rendered portrait did not move");
    menuPause(false,VK_F2);
    // Rendering can be skipped by a busy window; the selection must still
    // finish in order before the idle phase starts.
    auto deadline=GetTickCount64()+10000;
    while (!play.portraitIdling() && GetTickCount64()<deadline) {play.animate();Sleep(8);}
    check(play.portraitIdling(),"Picker did not transition into idle");
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"vale-idle.bmp",app.render(true));
    waitFor([&]{return play.portraitFrame()>=12;},timer);
    menuPause(false,VK_ESCAPE);
    menuPause(true,VK_ESCAPE);
    log<<"Actual WM_KEYDOWN F2 opened the picker menu; selection and idle stayed paused through navigation and WM_TIMER events. F2/Esc and synthetic controller Start/B resumed at the next frame without restarting or changing the lineup.\n";
    for (int card=0;card<int(PortraitMotion::keys.size());++card) {
        if (card==PortraitMotion::vale) continue;
        const auto* key=PortraitMotion::keys[card];
        command(rosterSlot+card);
        check(play.portraitFrame()==-1,"Switching commander retained a frame");
        app.render();
        if (fs::exists(root/key/L"clips.txt")) {
            waitFor([&]{return play.portraitFrame()==0;},timer);
            if (!preview.empty()) writeBitmap(preview.parent_path()/(std::string(key)+"-selection.bmp"),app.render(true));
        } else {
            check(play.animationRunning(),"Illustrated commander did not animate");
            auto firstInk=app.render(true);
            Sleep(96);timer();
            auto moved=app.render(true);
            check(play.portraitFrame()>0 && moved.pixels!=firstInk.pixels,"Illustrated portrait stayed still");
            if (!preview.empty()) writeBitmap(preview.parent_path()/(std::string(key)+"-selection.bmp"),moved);
            PortraitMotion test(root);
            test.select(card,1000,true);test.advance(2200);
            check(test.isIdle() && test.currentFrame()==36,"Idle handoff changed");
            test.visible(false,2200);test.advance(4200);
            check(!test.running() && test.currentFrame()==36,"Hidden ink animation advanced");
            test.visible(true,4200);test.advance(10200);
            check(test.currentFrame()==36,"Illustrated idle failed to wrap");
        }
    }
    log<<"Checked all "<<PortraitMotion::keys.size()<<" picker slots, illustrated gestures, idle loops and hidden state.\n";
    command(rosterSlot+5);menuCommand(reduceMotion);
    check(play.portraitFrame()==-1 && !play.animationRunning(),"Reduced motion kept a portrait timer");
    auto still=app.render(true);Sleep(80);play.animate();
    check(app.render(true).pixels==still.pixels,"Reduced-motion portrait was not static");
    for (UINT width:{820u,1920u}) {
        app.resize(width,width==820?550:1080);
        if (!preview.empty()) writeBitmap(preview.parent_path()/(width==820?L"vale-compact.bmp":L"vale-desktop.bmp"),app.render(true));
    }
    menuCommand(reduceMotion);command(rosterCancel);
    check(play.portraitFrame()==-1 && play.options.lineup()==saved.lineup(),"Cancel changed lineup or retained video");
    check(!(GetMenuState(GetMenu(app.window),2,MF_BYPOSITION)&MFS_DISABLED),"Setup menu stayed disabled after closing the picker");
    command(setupPlayers);
    press(VK_F2);app.render();check(app.commands.active(),"F2 did not open from staged player setup");
    press(VK_ESCAPE);app.render();check(!app.commands.active() && play.playerSetup(),"Esc dismissed staged player setup");
    command(setupEdit);command(rosterSlot+5);
    check((GetMenuState(GetMenu(app.window),2,MF_BYPOSITION)&MFS_DISABLED)!=0,"Live Setup menu can overwrite staged player edits");
    menuCommand(reduceMotion);check(play.reducedMotion && play.rosterChoice==5,"Reduced Motion lost staged commander");
    menuCommand(reduceMotion);check(!play.reducedMotion && play.rosterChoice==5,"Motion toggle lost staged commander");
    check(play.options.lineup()==saved.lineup(),"Presentation menu committed staged player edits");
    command(rosterAccept);
    check(play.playerSetup() && play.portraitFrame()==-1,"Setup sheet retained video");
    command(setupEdit);check(play.rosterChoice==5,"Menu use discarded pending commander assignment");command(rosterCancel);
    command(setupCancel);
    command(rosterOpen);command(rosterSlot+5);command(rosterAccept);
    check(!play.picking() && play.portraitFrame()==-1 && play.options.lineup()[0]==5,"Confirm failed or retained video");
    play.options=saved;play.refresh();
    log<<"Reduced Motion selected through the actual Presentation menu; staged player edits survived menu open/close and settings changes. Live Setup menu is disabled while picking and restored on exit.\n";
    log<<"Rendered selection and idle; commander changes, cancel, setup and confirm passed. Captured paused-menu, compact and desktop layouts.\n";
}
