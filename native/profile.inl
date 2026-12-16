namespace profile {
using Clock=std::chrono::steady_clock;
static double elapsed(Clock::time_point start) {
    return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
}
static std::string percentiles(std::vector<double> times) {
    std::sort(times.begin(),times.end());
    std::ostringstream out;
    out<<std::fixed<<std::setprecision(2);
    for (int p:{50,95,99}) {
        if (p!=50) out<<'/';
        out<<times[(times.size()*p+99)/100-1];
    }
    return out.str();
}
static void memory(std::ostream& log,Viewer& app) {
    PROCESS_MEMORY_COUNTERS_EX info{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info),sizeof(info)))
        winrt::throw_last_error();
    log<<"  MiB working/private/local "<<(info.WorkingSetSize>>20)<<'/'<<(info.PrivateUsage>>20)<<'/'<<(app.gpu.localUsage()>>20)
       <<"  peak working "<<(info.PeakWorkingSetSize>>20)<<'\n';
}
static void run(Viewer& app,const GameRules& rules,std::ostream& log,Clock::time_point start,const fs::path& shots) {
    log<<std::fixed<<std::setprecision(2)<<winrt::to_string(app.gpu.adapter())<<" | hidden HWND | fresh process | file system caches uncontrolled\n";
    log<<"Initialization to loaded London "<<elapsed(start)<<" ms";
    memory(log,app);
    auto& renderer=app.gpu.boardRenderer();
    app.view.enabled=true;
    app.render();
    log<<"Entry to first completed city frame "<<elapsed(start)<<" ms, V-Sync "<<app.gpu.vsync
       <<", "<<renderer.samples()<<"x MSAA, DXR "<<bool(renderer.effects()&GlobalLight)<<".\n";
    app.gpu.vsync=false;
    auto initial=app.play.options;
    initial.seed=8397;
    app.displayDpi(96);
    app.resize(1920,1080);
    size_t london=0;
    for (size_t i=0;i<app.boards.size();++i) {
        auto before=Clock::now();
        app.choose(i);
        double load=elapsed(before);
        app.render();
        log<<"City "<<winrt::to_string(app.board().name)<<"  load "<<load<<" ms  with first completed frame "<<elapsed(before)<<" ms";
        memory(log,app);
        if (app.board().name==L"London") london=i;
    }
    app.choose(london);
    app.play.game=std::make_unique<Match>(app.board(),rules,initial);
    auto fingerprint=app.play.game->fingerprint();
    app.gpu.startProfiling();
    if (!shots.empty()) fs::create_directories(shots);
    log<<"London | 8 warm-up frames then 120 camera updates | V-Sync off, no frame cap, stationary weather.\n"
       <<"Milliseconds p50/p95/p99. Record is CPU wall time through submission including 11-on-12 overhead. GPU is the D3D12 queue interval including gaps. Camera includes input, layout, Present and fence. No display latency measurement.\n";
    for (auto height:{1080u,1440u,2160u}) {
        UINT width=height*16/9;
        app.resize(width,height);
        app.displayDpi(height==2160?192:height==1440?144:96);
        for (UINT preset=0;preset<=2;++preset) {
            app.viewCommand(firstPreset+preset);
            app.viewCommand(fitCity);
            app.forcedWeather=0;
            std::vector<double> record,gpu,camera;
            for (int i=-8;i<120;++i) {
                auto before=Clock::now();
                if (i>=0) app.view.drag(i<60?2.f:-2.f,0,true);
                app.render();
                if (i>=0) {
                    camera.push_back(elapsed(before));
                    record.push_back(app.gpu.recordMs);
                    gpu.push_back(app.gpu.gpuMs);
                    if (!(gpu.back()>0 && gpu.back()<10000)) throw std::runtime_error("Invalid GPU timestamps");
                }
            }
            if (app.play.game->fingerprint()!=fingerprint) throw std::runtime_error("Camera changed the simulation");
            log<<width<<"x"<<height<<" "<<(preset==0?"Performance":preset==1?"Quality":"Cinematic")
               <<" "<<renderer.samples()<<"x MSAA "<<((renderer.effects()&GlobalLight)?"DXR":"raster")
               <<"  record "<<percentiles(record)<<"  GPU "<<percentiles(gpu)<<"  camera "<<percentiles(camera);
            memory(log,app);log.flush();
            if (!shots.empty() && preset==2) {
                app.viewCommand(fitCity);
                auto capture=app.render(true);
                if (capture.width!=width || capture.height!=height) throw std::runtime_error("Unexpected capture size");
                writeBitmap(shots/(L"London-"+std::to_wstring(height)+L".bmp"),capture);
            }
        }
    }
    app.resize(1920,1080);
    app.viewCommand(firstPreset+1);
    for (UINT cap:{1u,2u}) {
        app.frameCap=cap;
        app.paintLimited();
        std::vector<double> intervals;
        auto startLimit=app.lastPaint;
        for (int frame=0;frame<48;++frame) {
            auto last=app.lastPaint;
            app.view.drag(1,0,true);
            while (app.lastPaint==last) {
                app.paintLimited();
                if (app.framePending) {
                    if (WaitForSingleObject(app.frameClock.get(),2000)!=WAIT_OBJECT_0)
                        throw std::runtime_error("Frame clock did not signal");
                    app.framePending=false;
                } else if (app.lastPaint==last) Sleep(1);
                if (elapsed(last)>3000) throw std::runtime_error("Frame cap stalled");
            }
            double ms=std::chrono::duration<double,std::milli>(app.lastPaint-last).count();
            double duration=std::chrono::duration<double,std::milli>(app.lastPaint-startLimit).count();
            if (duration+0.02<(frame+1)*cap*1000./60) throw std::runtime_error("Frame cap exceeded");
            intervals.push_back(ms);
        }
        log<<"1080p Quality | "<<60/cap<<" fps limit, "<<(app.highResolution?"high resolution":"standard")
           <<" timer, 48 frame intervals p50/p95/p99 "<<percentiles(intervals)<<" ms.\n";
    }
    app.frameCap=0;
    app.gpu.vsync=true;
    for (int i=0;i<6;++i) {app.view.drag(1,0,true);app.paintLimited();}
    log<<"V-Sync enabled for six additional successful presents in a hidden window.\n";
    app.play.game.reset();
    std::vector<double> turns;
    double slow=0;std::string where;
    size_t orders=0;
    for (auto& board:app.boards) for (unsigned seed=82931;seed<82941;++seed) {
        Settings s{};s.spectator=true;s.difficulty=3;s.seats=4;s.seed=seed;
        Match g(board,rules,s);
        auto then=Clock::now();
        int count=0;
        while (g.winner<0) {
            int owner=g.current,round=g.round;
            if (!g.apply(g.decide()) || ++count>50000) throw std::runtime_error("Invalid or stalled AI turn in profile");
            ++orders;
            if (g.current!=owner || g.winner>=0 || g.round!=round) {
                double duration=elapsed(then);turns.push_back(duration);
                if (duration>slow) {
                    slow=duration;
                    where=winrt::to_string(board.name)+" seed "+std::to_string(seed)+" round "+std::to_string(round)+" seat "+std::to_string(owner+1);
                }
                then=Clock::now();
            }
        }
    }
    log<<"Expert, four seats, six maps, seeds 82931-82940. "<<orders<<" legal orders in "<<turns.size()
       <<" turn segments. AI p50/p95/p99 "<<percentiles(turns)<<" ms, worst "<<slow<<" ms "<<where<<".\n";
}
#include "light_checks.inl"
}
