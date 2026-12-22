// A replayable, legal 5 vs 3 encounter on a populated board. Seed 77
// gives both sides a natural six without hand-edited cells or forced dice.
static std::unique_ptr<Match> londonEncounter(const Board& city,const GameRules& rules) {
    auto district=[&](const wchar_t* id) {
        for (int i=0;i<int(city.districts.size());++i) if (city.districts[i].id==id) return i;
        throw std::runtime_error("Missing London benchmark district");
    };
    int from=district(L"WE_CHARING_CROSS"),to=district(L"WE_BUCKINGHAM_PALACE");
    Settings setup{};
    setup.seed=77;
    auto game=std::make_unique<Match>(city,rules,setup);
    const auto& cells=game->cells;
    if (cells[from].owner!=game->current || cells[to].owner!=1 || cells[to].troops!=3 ||
        !game->apply({Order::Deploy,-1,from,3}) || cells[from].troops!=5)
        throw std::runtime_error("London deployment changed");
    for (int i=0;game->draft && i<int(cells.size());++i) if (i!=from && cells[i].owner==game->current)
        game->apply({Order::Deploy,-1,i,game->draft});
    if (!game->apply({Order::EndPhase}) || !game->apply({Order::Roll,from,to,3}))
        throw std::runtime_error("London attack rejected");
    const auto& action=game->lastClash;
    if (!action.critical || action.lost[0]!=1 || action.lost[1]!=1)
        throw std::runtime_error("Critical hit changed in London benchmark");
    return game;
}

// Fixed-step export uses the same legal match and camera as the live check.
// Only the export clock and the silent video feed are stepped explicitly.
static void captureFocus(Viewer& app,const GameRules& rules,std::ostream& log,const fs::path& destination) {
    fs::create_directories(destination);
    app.resize(2560,1440);
    app.displayDpi(144);
    app.viewCommand(firstPreset+2);
    app.viewCommand(firstWeather);
    auto& play=app.play;
    play.game=londonEncounter(app.board(),rules);
    play.options=play.game->settings;
    play.refresh();
    app.inputMode(true);
    app.view.turnMap();
    auto& track=play.fieldBattle;
    app.view.captureClock=10000;
    app.render();
    const auto fingerprint=play.game->fingerprint();
    for (int n=0;n<360;++n) {
        const auto now=app.view.captureClock=10000+(n*1000+30)/60;
        if (n==30) {
            track.start(play.game->lastClash,now,play.cameraRate());
            track.requestCamera=true;
        }
        if (track.action.active()) {
            track.forced=-1;
            track.forced=track.time(now);
            if (track.forced>=2.12f) track.finish();
        }
        play.previewFilm(n/2);
        writeBitmap(destination/(L"frame-"+std::to_wstring(1000+n)+L".bmp"),app.render(true));
        if (n==90 && !app.view.tracking()) throw std::runtime_error("Missing follow shot");
    }
    if (!app.view.wideMap() || fingerprint!=play.game->fingerprint())
        throw std::runtime_error("Camera export failed to restore the overview");
    log<<"London seed 77, Cinematic, clear weather. Overview, automatic tracking and return. Fixed-step capture.\n";
}

// Hold the camera, timeline, weather and MSAA constant. Only the requested
// lighting bit changes. Ignore tiny variations along rasterized edges.
static void compareLight(Viewer& app,std::ostream& log,const fs::path& shots,
                         UINT option,const char* name,float pose) {
    auto& renderer=app.gpu.boardRenderer();
    UINT flags=renderer.effects();
    if (!(flags&option)) throw std::runtime_error(std::string("Missing preset option: ")+name);
    app.play.fieldBattle.forced=pose;
    renderer.effects(flags&~option);
    auto off=app.render(true);
    renderer.effects(flags);
    auto on=app.render(true);
    if (off.width!=2560 || off.height!=1440 || on.width!=off.width || on.height!=off.height)
        throw std::runtime_error("Unexpected lighting comparison size");
    if (!shots.empty()) {
        writeBitmap(shots/(std::string(name)+"-off.bmp"),off);
        writeBitmap(shots/(std::string(name)+"-on.bmp"),on);
    }
    UINT right=UINT(std::round(app.pixels(app.split))),top=UINT(app.pixels(83)),bottom=on.height-UINT(app.pixels(38));
    size_t changed=0,hud=0,strong=0;
    for (size_t i=0;i<on.pixels.size();++i) {
        auto a=off.pixels[i],b=on.pixels[i];
        if (a==b) continue;
        if (i%on.width>=right || i/on.width<top || i/on.width>=bottom) {++hud;continue;}
        ++changed;
        int delta=0;
        for (int k:{0,8,16}) delta+=std::abs(int((a>>k)&255)-int((b>>k)&255));
        if (delta>8) ++strong;
    }
    log<<name<<" at "<<pose<<" s | "<<changed<<" changed map pixels, "<<strong<<" with RGB difference > 8, "
       <<hud<<" changed HUD pixels.\n";
    if (strong<32 || hud) throw std::runtime_error(std::string("Lighting comparison failed: ")+name);
}

// Re-run an accepted attack using actual render deadlines, including the
// clock that advances rain. Exclude only warm-up and the return to the map.
static void liveBattle(Viewer& app,std::ostream& log,bool rain,bool vsync,UINT cap,int runs) {
    const auto& game=*app.play.game;
    const auto fingerprint=game.fingerprint();
    auto& track=app.play.fieldBattle;
    auto& renderer=app.gpu.boardRenderer();
    const auto generation=renderer.lighting.generation;
    app.gpu.vsync=vsync;
    app.view.forcedKey=-1;
    app.forcedWeather=-1;
    std::vector<double> intervals,work;
    intervals.reserve(160*runs);
    work.reserve(160*runs);
    double runtime=0;
    struct Sample {Graphics::Times parts; double wake,late,drain;int frame;};
    std::vector<Sample> samples;
    samples.reserve(160*runs);
    Graphics::Times parts;
    app.gpu.timings=&parts;
    for (int repeat=0;repeat<runs;++repeat) {
        app.viewCommand(firstWeather+(rain?3u:0u));
        app.viewCommand(fitCity);
        track={};
        track.start(game.lastClash,FieldPlayback::nowMs());
        track.requestCamera=true;
        track.forced=0;
        for (int i=0;i<4;++i) app.render();
        app.gpu.awaitRendering(); // Exclude outstanding warm-up work at both ends of the interval.
        if (!app.view.tracking() || !track.following || (rain && !(app.view.weatherMoving && app.view.animated)) ||
            renderer.effects()!=presetEffects(2,renderer.lighting.supported()) ||
            renderer.samples()!=availableSamples(renderer,4))
            throw std::runtime_error("Unexpected Cinematic settings or missing camera");
        track.forced=-1;
        app.frameCap=cap;
        track.began=FieldPlayback::nowMs();
        auto liveStart=Clock::now(),last=liveStart;
        while (track.action.active()) {
            auto before=Clock::now();
            auto previous=app.lastPaint;
            app.paintLimited();
            if (previous!=app.lastPaint) work.push_back(elapsed(before));
            app.queueScene();
            if ((!app.scenePending && !app.framePending) ||
                (app.framePending && WaitForSingleObject(app.frameClock.get(),2000)!=WAIT_OBJECT_0))
                throw std::runtime_error("Battle animation clock did not wake");
            auto wake=Clock::now();
            const double late=std::chrono::duration<double,std::milli>(wake-app.sceneDeadline).count();
            app.wakeFrame();
            if (previous!=app.lastPaint) {
                auto now=Clock::now();
                samples.push_back({parts,elapsed(wake),late,0,app.play.filmFrame()});
                intervals.push_back(std::chrono::duration<double,std::milli>(now-last).count());
                last=now;
            }
            if (elapsed(liveStart)>6000) throw std::runtime_error("Live battle did not finish");
        }
        // Include the final GPU completion even when its commands were
        // submitted just before the battle ended.
        app.gpu.awaitRendering();
        samples.back().drain=elapsed(last);
        intervals.back()+=samples.back().drain;
        runtime+=elapsed(liveStart);
        app.frameCap=0;
        app.paintLimited();
        // Verify the return flight at the same deadlines as interactive
        // play. Report the fight separately, so the old interval remains
        // comparable and the return cannot hide a slow final GPU frame.
        auto returnStart=Clock::now();
        while (app.view.moving()) {
            app.queueScene();
            if (!app.scenePending || (app.framePending && WaitForSingleObject(app.frameClock.get(),2000)!=WAIT_OBJECT_0) ||
                elapsed(returnStart)>2000) throw std::runtime_error("Battle camera did not return");
            app.wakeFrame();
            app.paintLimited();
        }
        if (rain) {app.viewCommand(firstWeather);app.render();}
        app.queueScene();
        if (app.framePending || app.scenePending || app.motionPriority.raised || !app.view.wideMap() || game.fingerprint()!=fingerprint ||
            renderer.lighting.generation!=generation || !renderer.lighting.shadowFailure.empty())
            throw std::runtime_error("Live camera, game or animation clock did not settle");
        const auto& totals=renderer.city().population();
        if (totals.people!=107 || totals.stains!=2 || totals.running)
            throw std::runtime_error("One-to-one live battle accounting failed");
    }
    app.gpu.timings=nullptr;
    auto late=[&](double limit) {
        return std::count_if(intervals.begin(),intervals.end(),[&](double ms){return ms>limit;});
    };
    log<<"Cinematic real-time "<<(rain?"heavy rain":"clear")<<" close-up, V-Sync "<<(vsync?"on":"off")
       <<", "<<(cap?"60 fps limit":"scene clock")<<", "<<runs<<(runs==1?" battle":" battles")<<" | "<<intervals.size()<<" frames in "
       <<runtime<<" ms | "<<intervals.size()*1000./runtime<<" FPS | intervals "<<percentiles(intervals)
       <<" ms | peak "<<*std::max_element(intervals.begin(),intervals.end())<<" ms | >20 ms "<<late(20.)
       <<" | >25 ms "<<late(25.)<<" | render "<<percentiles(work)<<" ms | "
       <<(app.highResolution?"high resolution":"standard")<<" timer returned to idle.\n";
    const size_t peak=std::max_element(intervals.begin(),intervals.end())-intervals.begin();
    for (size_t i=0;i<samples.size();++i) if (i==peak || intervals[i]>20.) {
        const auto& s=samples[i];
        log<<"  Interval "<<i+1<<" ("<<intervals[i]<<" ms) | reuse "<<s.parts.reuse<<" scene "<<s.parts.scene
           <<" HUD "<<s.parts.overlay<<" Present "<<s.parts.present<<" deadline miss "<<s.late
           <<" animate "<<s.wake<<" drain "<<s.drain<<" sidebar "<<s.frame<<"\n";
    }
    log.flush();
}

static void battle(Viewer& app,const GameRules& rules,std::ostream& log,const fs::path& shots,bool endurance) {
    if (!app.isolated || app.board().name!=L"London") throw std::runtime_error("Expected isolated London test profile");
    if (!shots.empty()) fs::create_directories(shots);
    auto& gpu=app.gpu;
    auto& renderer=gpu.boardRenderer();
    auto& gi=renderer.lighting;
    auto& play=app.play;
    app.resize(2560,1440);
    app.displayDpi(144);
    app.view.enabled=true;
    app.view.forcedKey=0;
    app.viewCommand(firstWeather);
    gpu.vsync=false;
    app.frameCap=0;
    play.game=londonEncounter(app.board(),rules);
    const auto& game=*play.game;
    const auto fingerprint=game.fingerprint();
    play.options=game.settings;
    play.refresh();
    auto& track=play.fieldBattle;
    track.start(game.lastClash,FieldPlayback::nowMs());
    auto& clash=track.action;
    track.forced=.5f;
    gpu.startProfiling();
    log<<std::fixed<<std::setprecision(2)<<winrt::to_string(gpu.adapter())<<" | 2560x1440 | 150% | hidden window | V-Sync off\n"
       <<"London seed "<<game.settings.seed<<" | three seats | Charing Cross 5 vs Buckingham Palace 3"
       <<" | critical hit, one casualty on each side. All presets replay the same accepted order.\n"
       <<"Timings in ms, p50/p95/p99. Wall includes layout, scene, HUD and fence. Present includes the swap chain."
       <<" Offscreen skips only Present. Capped uses the 60 Hz game limiter and includes its wait.\n"
       <<"Submission is CPU wall time during Graphics::frame through command submission. GPU timestamps include queue gaps."
       <<" Intervals overlap. FPS = frame count / elapsed time. Results exclude 12 warmup frames, file writes and readbacks.\n";

    auto save=[&](const char* name,float pose) {
        if (shots.empty()) return;
        track.forced=pose;
        writeBitmap(shots/(std::string(name)+".bmp"),app.render(true));
    };
    enum class Run { Present, Offscreen, Capped };
    auto measure=[&](Run mode,int frames) {
        const bool capped=mode==Run::Capped;
        gpu.profileNoPresent=mode==Run::Offscreen;
        app.frameCap=capped?1:0;
        std::vector<double> wall,record,queue;
        wall.reserve(frames);record.reserve(frames);queue.reserve(frames);
        int under=0;
        double total=0;
        for (int i=-12;i<frames;++i) {
            auto begin=Clock::now();
            // Uniform samples through the same 2.4 s, including actual slow motion.
            auto time=UINT((i<0?i+frames:i)*2400/frames);
            track.forced=-1;
            track.forced=track.time(track.began+time);
            app.forcedWeather=2.f+float(time)*.001f;
            if (!capped) app.render();
            else {
                auto last=app.lastPaint;
                while (last==app.lastPaint) {
                    app.paintLimited();
                    if (app.framePending) {
                        if (WaitForSingleObject(app.frameClock.get(),2000)!=WAIT_OBJECT_0)
                            throw std::runtime_error("Frame clock did not signal");
                        app.framePending=false;
                    } else if (last==app.lastPaint) Sleep(1);
                    if (elapsed(begin)>3000) throw std::runtime_error("Battle frame limiter stalled");
                }
            }
            if (i<0) continue;
            double ms=elapsed(begin);
            wall.push_back(ms);total+=ms;
            under+=ms<=1000./60;
            record.push_back(gpu.recordMs);
            queue.push_back(gpu.gpuMs);
            if (!(gpu.gpuMs>0 && gpu.gpuMs<10000)) throw std::runtime_error("Invalid battle GPU timestamps");
        }
        gpu.profileNoPresent=false;
        app.frameCap=0;
        log<<"  "<<(capped?"Capped":mode==Run::Offscreen?"Offscreen":"Present")<<" "<<frames<<" frames | "
           <<1000.*frames/total<<" FPS | "<<100.*under/frames<<"% within 16.67 ms | wall "<<percentiles(wall)
           <<" | submission "<<percentiles(record)<<" | GPU "<<percentiles(queue)<<'\n';
        if (game.fingerprint()!=fingerprint) throw std::runtime_error("Playback changed the game");
        log.flush();
    };

    for (UINT scene=endurance?5:0;scene<5;++scene) {
        const bool overview=scene==4;
        const char* name=std::array<const char*,5>{"performance","quality","cinematic","rain","london"}[scene];
        app.viewCommand(firstPreset+std::min(2u,scene));
        app.viewCommand(firstWeather+(scene==3?3u:0u));
        app.viewCommand(fitCity);
        track.following=!overview;
        if (!overview) app.view.frameClash(clash.district[0],clash.district[1]);
        app.forcedWeather=2.f;
        track.forced=.53f;
        app.render();
        auto& population=renderer.city().population();
        if (population.people!=109 || population.running!=1 || !population.armor || !population.lookouts ||
            population.standing[clash.district[0]]!=5 || population.standing[clash.district[1]]!=3)
            throw std::runtime_error("Benchmark lost its populated city or charge");
        if (!gi.shadowFailure.empty()) throw std::runtime_error(gi.shadowFailure);
        if (gi.supported() && scene && (!gi.shadowsActive() || !gi.shadowActors))
            throw std::runtime_error("No DXR shadow casters on the battlefield");
        auto generation=gi.generation;
        log<<name<<" | "<<(overview?"Cinematic overview":scene==3?"Cinematic heavy rain":"daylight close-up")
           <<" | "<<renderer.samples()<<"x MSAA | "<<population.people<<" people | "<<population.armor<<" vehicles"
           <<" | DXR GI "<<gi.active()<<" | DXR shadows "<<gi.shadowsActive()<<" | "<<gi.shadowActors<<" shadow actors\n";
        save(name,scene==3?1.03f:.53f);
        // Compare the final composited output, including the boundaries
        // next to the opaque HUD, at the same camera, pose and weather.
        track.forced=scene==3?1.03f:.53f;
        auto visible=app.render(true);
        auto full=app.render(true,true);
        log<<"  Visible area vs full render: "<<countChanges(visible,full)<<" changed pixels of "<<full.pixels.size()<<".\n";
        if (!closeRedraw(visible,full)) throw std::runtime_error("Visible area optimization changed the scene");
        if (scene==2) {
            if (gi.supported()) compareLight(app,log,shots,SoftShadows,"shadows",.53f);
            compareLight(app,log,shots,BlastLight,"blast",1.03f);
            compareLight(app,log,shots,WetStreets,"wet",.53f);
        }
        measure(Run::Present,144);
        measure(Run::Offscreen,96);
        if (!overview) measure(Run::Capped,72);
        if (gi.generation!=generation) throw std::runtime_error("Combat rebuilt the static light cache");
    }
    app.viewCommand(firstPreset+2);
    app.viewCommand(firstWeather+3);
    track.forced=1.03f;
    app.forcedWeather=2;
    auto before=app.render(true);
    auto dispatch=gi.rayDispatches;
    app.forcedWeather=2.16f;
    auto cached=app.render(true);
    if (gi.rayDispatches!=dispatch || countChanges(cached,before)<10000)
        throw std::runtime_error("Weather did not animate independently");
    renderer.effects(renderer.effects()); // Force a full redraw at exactly the same time.
    auto fresh=app.render(true);
    renderer.effects(renderer.effects());
    auto second=app.render(true);
    log<<"Weather changed "<<countChanges(cached,before)<<" pixels with no new rays. Cache vs fresh "
       <<countChanges(cached,fresh)<<" changed pixels, fresh vs fresh "<<countChanges(second,fresh)
       <<" out of "<<fresh.pixels.size()<<".\n";
    if (!closeRedraw(cached,fresh) || !closeRedraw(second,fresh) || (gi.supported() && gi.rayDispatches!=dispatch+2))
        throw std::runtime_error("Weather cache diverged from a fresh render");
    gpu.stopProfiling();
    log<<"Real-time measurements include auto-zoom from the overview, tracking, actual scene waits and animation updates, four warm-up frames per battle. "
       <<"Render includes Present and any outstanding prior frame wait. Intervals measure the live animation clock. "
       <<"Each battle includes final GPU completion. Per-frame timestamp readback is off during live play.\n";
    int runs=endurance?5:1;
    for (bool rain:{false,true}) {
        liveBattle(app,log,rain,false,0,runs);
        liveBattle(app,log,rain,true,0,runs);
        liveBattle(app,log,rain,false,1,runs);
    }
    app.forcedWeather=-1;
    app.view.forcedKey=-1;
    play.game.reset();
    app.render();
    log<<"Lighting checks passed. Playback kept the same match fingerprint and static light cache.\n";
}
