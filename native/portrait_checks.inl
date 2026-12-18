static void verifyPortrait(Viewer& app,std::ostream& log,const fs::path& folder,const fs::path& preview) {
    auto check=[](bool ok,const char* message) {if (!ok) throw std::runtime_error(message);};
    {
        Film clips(folder/L"commanders"/L"vale");
        for (auto name:{"selection","idle","full"}) {
            check(clips.open(name),"Could not open a supplied portrait clip");
            check(clips.frame(clips.clip.count/2) && clips.frame(clips.clip.count-1),"Truncated portrait clip");
        }
    }
    // Synthetic presentation time, real Media Foundation decoding. Every
    // consumed frame must arrive in order, including both sides of each seam.
    PortraitMotion motion(folder/L"commanders"/L"vale");
    ULONGLONG clock=1000;
    auto waitFor=[&](auto predicate,auto advance) {
        auto deadline=GetTickCount64()+5000;
        while (!predicate() && GetTickCount64()<deadline) {advance();Sleep(1);}
        check(predicate(),"Portrait decoder did not reach the expected frame");
    };
    auto step=[&](bool idle,int frame) {
        waitFor([&]{return motion.isIdle()==idle && motion.currentFrame()==frame;},[&]{motion.advance(clock);});
    };
    motion.select(true,clock);step(false,0);
    for (int frame=1;frame<128;++frame) {
        clock=1000+(1000ull*frame+23)/24;step(false,frame);
        motion.select(true,clock);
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
    motion.select(false,clock);
    check(!motion.running() && motion.currentFrame()==-1,"Leaving Vale retained playback");
    for (int i=0;i<8;++i) {motion.select(true,clock);motion.select(false,clock);}
    motion.select(true,clock);step(false,0);motion.stop();
    log<<"Selection: all 128 frames once; idle: all 120 frames and wrap. Pause/resume, same-row selection and rapid re-entry passed.\n";

    // An absent index, missing MP4 and corrupt MP4 all settle on the static
    // fallback without retrying on each rendered frame.
    auto temporary=fs::temp_directory_path()/(L"RiskConsole-portrait-"+std::to_wstring(GetTickCount64()));
    check(fs::create_directory(temporary),"Could not create portrait test fixture");
    fs::create_directory(temporary/L"clips");
    for (int kind=0;kind<4;++kind) {
        if (kind==1) {std::ofstream index(temporary/L"clips.txt");index<<"selection 128 24 1 -\nidle 120 24 1 -\n";}
        if (kind==2) {std::ofstream bad(temporary/L"clips"/L"selection.mp4");bad<<"invalid video";}
        if (kind==3) {
            fs::copy_file(folder/L"commanders"/L"vale"/L"clips"/L"selection.mp4",
                          temporary/L"clips"/L"selection.mp4",fs::copy_options::overwrite_existing);
            std::ofstream bad(temporary/L"clips"/L"idle.mp4");bad<<"invalid idle video";
        }
        PortraitMotion broken(temporary);broken.select(true,clock);
        waitFor([&]{return !broken.running();},[&]{broken.advance(clock);clock+=42;});
        broken.select(true,clock+1000);
        check(!broken.running() && broken.currentFrame()==-1,"Missing portrait retried or retained stale frames");
    }
    fs::remove(temporary/L"clips"/L"selection.mp4");fs::remove(temporary/L"clips.txt");
    fs::remove(temporary/L"clips"/L"idle.mp4");
    fs::remove(temporary/L"clips");fs::remove(temporary);
    log<<"All three supplied clips decoded. Absent catalog, missing clip, corrupt selection and corrupt idle retained the fallback without a retry loop.\n";

    auto& play=app.play;
    auto command=[&](UINT id) {SendMessageW(app.window,WM_COMMAND,id,0);if (app.failure) std::rethrow_exception(app.failure);};
    auto saved=play.options;
    app.displayDpi(96);app.resize(1180,790);app.view.enabled=false;
    if (play.reducedMotion) command(reduceMotion);
    command(rosterOpen);command(rosterSlot+5);app.render();
    waitFor([&]{return play.portraitFrame()==0;},[&]{play.animate();});
    auto first=app.render(true);
    if (!preview.empty()) writeBitmap(preview,first);
    waitFor([&]{return play.portraitFrame()>=24;},[&]{play.animate();});
    check(app.render(true).pixels!=first.pixels,"Rendered portrait did not move");
    int paused=play.portraitFrame();
    play.finishFrame(false);Sleep(80);play.animate();
    check(play.portraitFrame()==paused,"Covered picker kept animating");
    app.render();
    waitFor([&]{return play.portraitFrame()>paused;},[&]{play.animate();});
    // Rendering can be skipped by a busy window; the selection must still
    // finish in order before the idle phase starts.
    auto deadline=GetTickCount64()+10000;
    while (!play.portraitIdling() && GetTickCount64()<deadline) {play.animate();Sleep(8);}
    check(play.portraitIdling(),"Picker did not transition into idle");
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"vale-idle.bmp",app.render(true));
    command(rosterSlot+6);
    check(play.portraitFrame()==-1,"Switching commander retained Vale");
    command(rosterSlot+5);command(reduceMotion);
    check(play.portraitFrame()==-1 && !play.animationRunning(),"Reduced motion kept a portrait timer");
    auto still=app.render(true);Sleep(80);play.animate();
    check(app.render(true).pixels==still.pixels,"Reduced-motion portrait was not static");
    for (UINT width:{820u,1920u}) {
        app.resize(width,width==820?550:1080);
        if (!preview.empty()) writeBitmap(preview.parent_path()/(width==820?L"vale-compact.bmp":L"vale-desktop.bmp"),app.render(true));
    }
    command(reduceMotion);command(rosterCancel);
    check(play.portraitFrame()==-1 && play.options.lineup()==saved.lineup(),"Cancel changed lineup or retained video");
    command(setupPlayers);command(setupEdit);command(rosterSlot+5);command(rosterAccept);
    check(play.playerSetup() && play.portraitFrame()==-1,"Setup sheet retained video");
    command(setupCancel);
    command(rosterOpen);command(rosterSlot+5);command(rosterAccept);
    check(!play.picking() && play.portraitFrame()==-1 && play.options.lineup()[0]==5,"Confirm failed or retained video");
    play.options=saved;play.refresh();
    log<<"Rendered selection and idle; menu visibility, commander changes, Reduced Motion, cancel, setup and confirm passed. Captured compact and desktop layouts.\n";
}
