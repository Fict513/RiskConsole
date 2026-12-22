#include "match_check.h"
#include "save.h"
#include "replay.h"
#include <psapi.h>
#include <winrt/base.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <chrono>
#include <ostream>
#include <stdexcept>

namespace {
void require(bool ok, const char* detail) { if (!ok) throw std::runtime_error(detail); }

void checkState(const Match& g) {
    std::vector<int> built(g.board.regions.size());
    for (size_t i = 0; i < g.cells.size(); ++i) {
        const auto& c = g.cells[i];
        require(c.troops >= 1 && c.owner >= 0 && c.owner < int(g.players.size()),"Invalid garrison or owner");
        if (c.hall) require(++built[g.board.districts[i].region] == 1,"Duplicate town hall in a region");
    }
    for (int p = 0; p < int(g.players.size()); ++p) {
        const auto& who = g.players[p];
        require(who.stars >= 0,"Negative star balance");
        require(who.commander < 0 || g.cells.at(who.commander).owner == p,"Commander lost its friendly garrison");
    }
    require(g.draft >= 0 && g.owned(g.current) > 0,"Invalid turn owner or draft count");
}
struct Result {
    int winner, rounds, commands;
    std::string state;
};
Result run(const Board& board, const GameRules& rules, Settings setup, int batch, int rotation=-1) {
    Match game(board,rules,setup);
    if(rotation>=0) for(int p=0;p<setup.seats;++p) game.players[p].style=Style((p+rotation)%3);
    int total=0;
    while (game.winner < 0) {
        for (int i=0;i<batch && game.winner<0;++i) {
            auto action=game.decide();
            require(game.apply(action),"Simulation selected an illegal order");
            checkState(game);
            if (++total > 50000 || game.round > 450) {
                std::string detail;
                for (int p=0;p<int(game.players.size());++p) {
                    int biggest=0; for (auto& c:game.cells) if(c.owner==p) biggest=std::max(biggest,c.troops);
                    detail += " [districts/halls/max stack " + std::to_string(game.owned(p)) + "/" +
                              std::to_string(game.halls(p)) + "/" + std::to_string(biggest) + "]";
                }
                throw std::runtime_error("Simulation failed to reach victory on " + winrt::to_string(board.name)
                                         + " seed " + std::to_string(setup.seed) + " round " + std::to_string(game.round) + detail);
            }
        }
    }
    require(game.halls(game.winner)>=setup.hallsToWin || game.owned(game.winner)==int(game.cells.size()),"Invalid victory");
    return {game.winner,game.round,total,game.fingerprint()};
}
Board testBoard() {
    Board b{}; b.name=L"Decision fixture";
    b.regions={{L"East",2},{L"West",2},{L"Isles",2}};
    for (int i=0;i<9;++i) { District d{}; d.name=std::to_wstring(i); d.region=i%3; b.districts.push_back(d); }
    auto link=[&](size_t a,size_t c){b.districts[a].links.push_back({c,false}); b.districts[c].links.push_back({a,false});};
    link(0,1);link(0,2);link(0,3);link(1,4);link(2,5);link(3,6);link(4,7);link(5,8);link(7,8);
    return b;
}
void setPosition(Match& g) {
    for (auto& c:g.cells) c={0,1,0,false};
    for (int i:{1,4,7,8}) g.cells[i].owner=1;
    for (auto& p:g.players) {p.commander=-1;p.stars=0;}
    g.phase=Phase::Attack;g.current=0;g.pendingRegion=-1;g.draft=0;g.captured=false;g.armed=false;
    g.cells[0].troops=4;g.cells[1].troops=2;
}
void checkForecast(const GameRules& rules,std::ostream& log) {
    auto board=testBoard();Settings settings{};settings.seats=2;settings.hallsToWin=2;
    Match control(board,rules,settings);
    setPosition(control);
    control.cells[0].troops=2;control.cells[1].troops=1;
    auto one=control.forecast(0,1,1,false);
    require(std::abs(one.capture-15./36)<1e-12 && std::abs(one.lost-21./36)<1e-12,"Single die forecast");
    control.cells[1].shield=2;
    require(control.forecast(0,1,3,false).blocked &&
            std::abs(control.forecast(0,1,3,true).capture-one.capture)<1e-12,"Shield forecast");
    setPosition(control);
    for (int flags=0;flags<8;++flags) {
        control.players[0].commander=(flags&1)?0:-1;
        control.players[1].commander=(flags&2)?1:-1;
        control.cells[1].hall=(flags&4)!=0;
        for (int a:{2,3,6,10,18}) for (int d:{1,2,5,12}) {
            control.cells[0].troops=a;control.cells[1].troops=d;
            auto before=control.fingerprint();
            auto base=control.battleOdds(0,1);
            auto preview=control.forecast(0,1,3,true);
            require(preview.full && std::abs(preview.capture-base.win)<1e-10 &&
                    std::abs(preview.lost+base.survivingAttackers-(a-1))<1e-10 &&
                    before==control.fingerprint(),"Repeated attack forecast diverged");
        }
    }
    control.cells[0].troops=99;
    require(!control.forecast(0,1,3,true).full,"Large stack must indicate a first roll preview");
    // Compare exact predictions against real gameplay using fixed, independent match seeds.
    constexpr int trials=2500;
    for (int power=0;power<10;++power) for (bool repeat:{false,true}) {
        Forecast f;
        double captures=0,lost=0,dealt=0,hits=0;
        int dice=1+(power+int(repeat))%3;
        for (int n=0;n<trials;++n) {
            settings.seed=unsigned(n*31+power*trials+707);
            Match g(board,rules,settings);setPosition(g);
            auto& p=g.players[0];
            p.faction=power%5;p.alternate=power>=5;p.commander=0;p.stars=1;g.powerCharges=1;
            g.cells[2].troops=g.cells[3].troops=2;
            g.cells[0].troops=5;g.cells[1].troops=3;
            g.cells[1].facility=power%2 ? Facility::Military:Facility::None;
            require(g.apply({Order::ArmPower}),"Power preview setup");
            if (!n) f=g.forecast(0,1,dice,repeat);
            do {require(g.apply({Order::Roll,0,1,dice}),"Forecast roll rejected");}
            while (repeat && g.cells[1].owner!=0 && g.cells[0].troops>1);
            bool won=g.cells[1].owner==0;
            captures+=won;
            lost+=5+((power==5 || power==6)?2:0)-g.cells[0].troops-(won?g.cells[1].troops:0);
            dealt+=won?3:3-g.cells[1].troops;
            hits+=won || g.cells[1].troops<3;
        }
        require(std::abs(captures/trials-f.capture)<.05 && std::abs(hits/trials-f.hit)<.05 &&
                std::abs(lost/trials-f.lost)<.11 && std::abs(dealt/trials-f.dealt)<.11,
                "Commander preview failed seeded outcome comparison");
    }
    log<<"160 exact combat comparisons and 50,000 seeded trials verified ten commander previews, shields, dice choice and expected losses.\n";
}

void checkFacilities(const GameRules& rules,std::ostream& log) {
    Board board=testBoard(); Settings s{};s.seats=2;s.hallsToWin=2;
    Match g(board,rules,s);setPosition(g);g.phase=Phase::Draft;g.players[0].stars=4;
    require(rules.facilityCosts==std::array<int,4>{0,1,2,1},"Original facility prices were not imported");
    require(g.apply({Order::Build,-1,2,int(Facility::Broadcast)}) &&
            g.apply({Order::Build,-1,3,int(Facility::Military)}) &&
            g.apply({Order::Build,-1,0,int(Facility::Missile)}) && g.players[0].stars==0,"Facility purchase costs");
    require(!g.apply({Order::Build,-1,1,int(Facility::Military)}) &&
            !g.apply({Order::Build,-1,0,int(Facility::Broadcast)}),"Disallowed facility placement");
    g.phase=Phase::Attack;g.cells[4].troops=9;
    require(g.mayFire(0,4) && !g.mayFire(0,7) && !g.mayFire(0,2),"Board missile range or allegiance");
    require(g.apply({Order::Fire,0,4}) && !g.apply({Order::Fire,0,4}),"Missile launcher fired twice");
    g.cells[3].troops=5; g.cells[3].owner=1;
    double defended=g.battleOdds(0,3).win;g.cells[3].facility=Facility::None;
    require(g.battleOdds(0,3).win>defended,"Military base did not affect combat odds");
    g.mayor=0;g.cells[5].owner=0;g.cells[0].troops=6;
    int total=g.cells[0].troops+g.cells[5].troops;
    require(!g.linked(0,5) && g.apply({Order::Airlift,0,5,5}) && !g.apply({Order::Airlift,5,0,1}) &&
            g.cells[0].troops==1 && total==g.cells[0].troops+g.cells[5].troops,"Mayor's airlift or garrison conservation");
    g.current=1;g.phase=Phase::Fortify;g.cells[0].hall=true;g.cells[1].hall=true;
    require(g.apply({Order::EndPhase}) && g.phase==Phase::Council && g.apply({Order::CouncilFunds}) &&
            g.players[0].stars>=2 && !g.airlifted && !g.cells[0].fired,"Facility income or per-turn reset");
    log<<"Imported facility prices, tower income, base defense, two-district missile range and mayor's airlift passed.\n";
}

void checkSaves(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log) {
    GUID id{}; winrt::check_hresult(CoCreateGuid(&id)); wchar_t unique[40]{};StringFromGUID2(id,unique,int(std::size(unique)));
    auto path=std::filesystem::temp_directory_path()/(std::wstring(L"RiskConsole-")+unique+L".sav");
    struct Clean {
        std::filesystem::path path,named;
        ~Clean(){
            std::error_code ec;
            std::filesystem::remove(path,ec);
            std::filesystem::remove(named,ec);
            for (const auto& file:autoSlots(path)) std::filesystem::remove(file,ec);
            std::filesystem::remove(autoSlots(path)[0].parent_path(),ec);
        }
    } cleanup{path,path.wstring()+L" - Bytur Øst.sav"};
    Settings s{};s.seed=97712;s.seats=4;s.spectator=true;
    Match g(boards[1],rules,s);
    for (int level=0;level<4;++level) {
        Settings preset=s;preset.difficulty=level;
        Match trial(boards[1],rules,preset);
        for (int n=0;n<31 && trial.winner<0;++n) {
            auto before=trial.fingerprint();
            auto c=trial.decide();
            require(trial.fingerprint()==before && trial.apply(c),"AI planning mutated play or made an illegal order");
        }
        saveMatch(cleanup.named,trial);
        auto copy=loadMatch(cleanup.named,boards,rules);
        require(copy->fingerprint()==trial.fingerprint() && copy->settings.difficulty==level,"Saved difficulty changed");
        std::ifstream input(cleanup.named,std::ios::binary);
        std::string header,city,setup;
        std::getline(input,header);std::getline(input,city);std::getline(input,setup);
        require(header==(level==1?"RISK-URBAN-SAVE 1":"RISK-URBAN-SAVE 2"),"Save version mismatch");
        std::ostringstream rest;rest<<input.rdbuf();input.close();
        for (int n=0;n<15 && trial.winner<0;++n)
            require(trial.apply(trial.decide()) && copy->apply(copy->decide()) && trial.fingerprint()==copy->fingerprint(),
                    "AI or dice changed after restoring difficulty");
        if (level==1) continue;
        for (int changed:{(level+1)%4,4,-1}) {
            std::ofstream output(cleanup.named,std::ios::binary);
            output<<header<<"\n"<<city<<"\n"<<setup.substr(0,setup.rfind(' ')+1)<<changed<<"\n"<<rest.str();
            output.close();
            bool rejected=false;
            try {loadMatch(cleanup.named,boards,rules);} catch(const std::exception&) {rejected=true;}
            require(rejected,"Accepted a changed difficulty");
        }
    }
    log<<"Normal v1 and Easy, Hard and Expert v2 save round trips, independent planning, resumed dice and tamper checks passed.\n";
    {
        Match turn(g);
        saveMatch(cleanup.named,turn);
        // Deny replacement only on the temporary fixture, forcing the atomic rename to fail.
        HANDLE guard=CreateFileW(cleanup.named.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        require(guard!=INVALID_HANDLE_VALUE,"Could not lock named test save");
        bool interrupted=false;
        try {
            Match different(turn);
            if (different.apply(different.decide())) saveMatch(cleanup.named,different);
        } catch (const std::exception&) {interrupted=true;}
        CloseHandle(guard);
        require(interrupted && loadMatch(cleanup.named,boards,rules)->fingerprint()==turn.fingerprint(),
                "Interrupted replacement damaged the previous save");
        log<<"Failed atomic replacement preserved the original named save and its dice state.\n";
        std::vector<std::string> expected;
        for (int i=0;i<5;++i) {
            expected.push_back(turn.fingerprint());
            writeCheckpoint(path,turn);
            require(turn.apply(turn.decide()),"Invalid order while testing checkpoints");
        }
        auto files=autoSlots(path);
        int skipped=0;
        for (int i=0;i<3;++i) {
            auto copy=recoverCheckpoint(path,boards,rules,skipped);
            require(skipped==i && copy->fingerprint()==expected[4-i],"Autosave recovery chose the wrong turn");
            auto file=std::find_if(files.begin(),files.end(),[&](auto& name){
                try {return loadMatch(name,boards,rules)->fingerprint()==copy->fingerprint();}
                catch(const std::exception&){return false;}
            });
            require(file!=files.end(),"Missing automatic save");
            auto stamp=std::filesystem::last_write_time(*file);
            std::filesystem::resize_file(*file,13);
            std::filesystem::last_write_time(*file,stamp);
        }
        bool rejected=false;
        try {recoverCheckpoint(path,boards,rules,skipped);} catch(const std::exception&) {rejected=true;}
        require(rejected && skipped==3,"All three corrupt checkpoints must be rejected");
        require(loadMatch(cleanup.named,boards,rules)->fingerprint()==g.fingerprint() &&
                !std::filesystem::exists(path),"Autosave touched a manual file");
        log<<"Unicode named save, five checkpoints, three-slot rotation, corruption recovery and manual file isolation passed.\n";
    }
    std::array<bool,5> seen{};
    auto roundTrip=[&](){
        saveMatch(path,g);
        auto copy=loadMatch(path,boards,rules);
        require(g.fingerprint()==copy->fingerprint() && g.message==copy->message && &g.board==&copy->board,"Save round trip");
        if (g.winner<0) {
            auto next=g.decide(); Match continued(g);
            require(continued.apply(next) && copy->apply(next) && continued.fingerprint()==copy->fingerprint(),"Dice or AI diverged after resume");
        }
    };
    for (int actions=0;actions<12000;++actions) {
        if(!seen[int(g.phase)]) { roundTrip();seen[int(g.phase)]=true; }
        if(g.winner>=0)break;
        require(g.apply(g.decide()),"Save coverage match produced an invalid order");
    }
    require(std::all_of(seen.begin(),seen.end(),[](bool tested){return tested;}),"Save coverage missed a phase");
    for(bool truncated:{false,true}) {
        saveMatch(path,g);
        if(truncated) std::filesystem::resize_file(path,17);
        else {std::ofstream out(path,std::ios::binary|std::ios::app);out<<"damaged";}
        bool rejected=false;
        try {loadMatch(path,boards,rules);} catch(const std::exception&) {rejected=true;}
        require(rejected,"Damaged save was accepted");
    }
    log<<"Save round trips passed in draft, attack, fortify, council and victory. Continued dice and decisions matched. Damaged saves were rejected.\n";
}

void checkMeridian(const Board& b,const GameRules& rules,std::ostream& log) {
    require(b.districts.size()==25 && b.routes.size()==5,"Port Meridian dimensions");
    for(int i=0;i<25;++i) {
        const auto& here=b.districts[i]; const auto& rotated=b.districts[(i+5)%25];
        size_t nextRegion=here.region==5?5:(here.region+1)%5;
        require(rotated.region==nextRegion && here.links.size()==rotated.links.size(),"Asymmetric port ward");
        for(auto e:here.links)
            require(std::any_of(rotated.links.begin(),rotated.links.end(),[&](auto f){return f.to==(e.to+5)%25 && f.ghost==e.ghost;}),
                    "Port has an asymmetric route");
        std::array<bool,25> seen{};seen[i]=true;
        std::vector<int> todo{(i+1)%25};seen[todo.front()]=true;
        for(size_t p=0;p<todo.size();++p) for(auto edge:b.districts[todo[p]].links)
            if(!edge.ghost && !seen[edge.to]) {seen[edge.to]=true;todo.push_back(int(edge.to));}
        require(todo.size()==24,"A single port district can isolate part of the map");
    }
    for(int seats=2;seats<=5;++seats) for(int faction=0;faction<5;++faction) {
        Settings s{};s.seats=seats;s.humanFaction=faction;s.seed=4491+faction;
        Match g(b,rules,s);checkState(g);
        int expected[]={0,0,40,35,30,25};
        for(int p=0;p<seats;++p) {
            int sum=0;for(auto& c:g.cells) if(c.owner==p) sum+=c.troops;
            require(g.players[p].commander>=0 && sum==expected[seats] && std::abs(g.owned(0)-g.owned(p))<=1,
                    "Unequal harbour starting forces");
        }
    }
    log<<"Port Meridian: all five ward rotations preserve the graph. Removing any one district leaves all others connected. All faction and seat-count starts passed.\n";
}
void checkDecisions(const GameRules& rules, std::ostream& log) {
    Board fixture=testBoard(); Settings config{};config.seats=2;config.hallsToWin=2;config.seed=85;
    Match g(fixture,rules,config);setPosition(g);
    // Keep other owned districts inactive so the only possible attack is 0 -> 1.
    auto odds=g.battleOdds(0,1);
    require(odds.win>.64 && odds.win<.68,"Unexpected three-on-two combat odds");
    for (int s=0;s<3;++s) {
        g.players[0].style=static_cast<Style>(s);
        auto order=g.decide();
        log << winrt::to_string(styleName(g.players[0].style)) << " on marginal three-on-two attack: "
            << (order.order==Order::Roll?"attack":"hold") << "\n";
        if (s==0) require(order.order==Order::EndPhase,"Defensive preset risked a marginal attack");
        if (s==2) require(order.order==Order::Roll,"Aggressive preset passed a favorable attack");
    }
    g.players[0].style=Style::Balanced;g.cells[0].troops=8;
    g.cells[4].troops=1;
    require(g.decide().order==Order::Roll,"Balanced missed a favorable capture");
    g.cells[4].troops=32;
    require(g.decide().order==Order::EndPhase,"Balanced ignored a large visible counterattack");
    {
        Match atRisk(fixture,rules,config);setPosition(atRisk);
        atRisk.cells[0].hall=true;atRisk.cells[1].hall=true;atRisk.cells[1].troops=12;
        atRisk.phase=Phase::Draft;atRisk.draft=2;atRisk.players[0].stars=2;
        for (int i=0;i<3;++i) {
            atRisk.players[0].style=Style(i);
            require(atRisk.decide().order==Order::Trade,"Rehired a commander before funding urgent hall defense");
        }
        Match ready(fixture,rules,config);setPosition(ready);
        ready.players[0].style=Style::Defensive;
        ready.players[0].commander=0;ready.players[0].faction=0;ready.players[0].alternate=false;
        ready.cells[0].troops=3;ready.cells[1].troops=4;ready.powerCharges=0;
        require(ready.decide().order==Order::EndPhase,"Defensive ignored unfavorable odds");
        ready.powerCharges=1;
        require(ready.decide().order==Order::ArmPower,"Defensive missed a favorable commander intervention");
        log<<"All presets prioritized a threatened final hall. Defensive used commander odds to distinguish a strong move from an unfavorable one.\n";
    }
    for (bool threatened:{false,true}) {
        Match capture(fixture,rules,config);setPosition(capture);capture.players[0].style=Style::Aggressive;
        capture.cells[0].troops=16;capture.cells[1].troops=1;
        if (threatened) {capture.cells[2].owner=1;capture.cells[2].troops=7;}
        while(capture.cells[1].owner!=0) require(capture.apply({Order::Roll,0,1,3}),"Capture fixture failed");
        if (threatened) require(capture.cells[0].troops>1,"Aggressive abandoned its exposed border");
        else require(capture.cells[0].troops==1,"Aggressive failed to concentrate rear troops");
        log << "Aggressive retained " << capture.cells[0].troops << " at its "
            << (threatened?"exposed border":"safe rear") << " after capturing the same target.\n";
        if (threatened) {
            // An available stack can afford to shore up a town hall after a capture.
            require(capture.apply({Order::PlaceHall,-1,0}),"Missing occupation fixture hall");
            for (int level:{2,3}) {
                Match test(capture);test.settings.difficulty=level;
                auto order=test.decide();
                require(order.order==Order::Occupy && order.amount>=test.occupationMinimum && test.apply(order),
                        "AI did not redistribute to protect a vulnerable hall");
                require(test.cells[0].troops>capture.cells[0].troops && test.decide().order!=Order::Occupy,
                        "Repeated or ineffective occupation choice");
            }
        }
    }
    for(int f=0;f<5;++f) for(bool alt:{false,true}) {
        config.humanFaction=f;config.newLeader=alt;
        Match m(fixture,rules,config);setPosition(m);
        m.players[0].commander=0;m.players[0].stars=4;m.cells[0].troops=12;
        m.cells[1].troops=13;m.cells[2].troops=4;m.cells[3].troops=4;
        int charges=m.powerCharges;
        require(m.apply({Order::ArmPower}) && m.apply({Order::Roll,0,1,3}),"Commander power failed");
        require(m.powerCharges==charges-1 && !m.armed,"Incorrect commander charge consumption");
        if (alt && f==0) require(m.players[0].stars==3,"Field reserve cost");
        if (alt && f==1) require(m.cells[2].troops==3 && m.cells[3].troops==3,"Street relay transfers");
        if (f==2) require(m.cells[0].shield==(alt?1:3),"Forcefield duration");
        checkState(m);
    }
    auto before=g.fingerprint();
    require(!g.apply({Order::Roll,1,0,3}) && !g.apply({Order::Trade,-1,-1,1}) && g.fingerprint()==before,
            "Illegal actions changed simulation state");
    log << "Balanced accepted a favorable capture and declined the same capture under a strong counterattack.\n"
        << "All ten commander selections exercised, illegal orders preserved state.\n";
}
}

void runLeague(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log,unsigned openings,unsigned start,int difficulty) {
    require(difficulty>=0 && difficulty<=3,"Use difficulty 0 through 3");
    log<<"Difficulty "<<winrt::to_string(difficultyName(difficulty))<<"\n";
    require(openings>0 && openings<=250 && start<=100000,"Use 1 to 250 openings per board, starting at 0 to 100000");
    struct Stats {
        int wins=0,turns=0,deployments=0,trades=0,builds=0,powers=0,rolls=0;
        int captured=0,recaptured=0,halls=0,exposed=0,one=0,front=0;
    };
    auto cpu=[](){
        FILETIME created,finished,kernel,user;
        winrt::check_bool(GetProcessTimes(GetCurrentProcess(),&created,&finished,&kernel,&user));
        auto ticks=[](FILETIME t){return (UINT64(t.dwHighDateTime)<<32)+t.dwLowDateTime;};
        return ticks(kernel)+ticks(user);
    };
    const auto startCpu=cpu();
    std::array<Stats,3> totals{};
    std::array<int,3> seats{};
    std::array<int,10> leaders{};
    unsigned matches=0;
    UINT64 orders=0,rounds=0,signature=0;
    int longest=0;
    log<<"Three-player custom matches, all six preset permutations. Openings "<<start<<" to "<<start+openings-1
       <<" per board. Three halls to win.\n"
       <<"Recaptures count districts lost before the captor starts another draft. Exposed halls have an adjacent "
          "enemy with at least 65% base odds at the end of fortification. One-troop frontiers exclude the rear.\n";
    for (size_t city=0;city<boards.size();++city) {
        const auto& b=boards[city];
        std::array<unsigned,3> local{};
        for (unsigned trial=start;trial<start+openings;++trial) {
            Settings s{};s.spectator=true;
            s.difficulty=difficulty;
            s.seed=7100003u+trial*13007u+unsigned(city)*397u;
            s.humanFaction=trial%5;s.newLeader=trial%2==0;
            s.connectedFortify=(trial+city)%2==0;
            std::array<int,3> permutation{0,1,2};
            do {
                Match g(b,rules,s);
                for (int side=0;side<3;++side) {
                    g.players[side].style=Style(permutation[side]);
                    auto& p=g.players[side];
                    ++leaders[p.faction*2+int(p.alternate)];
                }
                std::vector<int> recent(g.cells.size(),-1);
                int count=0;
                while (g.winner<0) {
                    const int side=g.current;
                    auto& stat=totals[permutation[side]];
                    auto c=g.decide();
                    bool end=c.order==Order::EndPhase && g.phase==Phase::Fortify;
                    if (end) {
                        ++stat.turns;
                        for (int i=0;i<int(g.cells.size());++i) {
                            auto& cell=g.cells[i];
                            if (cell.owner!=side) continue;
                            if (g.pressure(i,side)) {++stat.front;stat.one+=cell.troops==1;}
                            if (!cell.hall) continue;
                            ++stat.halls;
                            for (auto e:b.districts[i].links) {
                                if (e.ghost || g.cells[e.to].owner==side) continue;
                                if (g.battleOdds(int(e.to),i).win>=.65) {++stat.exposed;break;}
                            }
                        }
                    }
                    if (c.order==Order::Deploy) stat.deployments+=c.amount;
                    if (c.order==Order::Trade) stat.trades+=c.amount;
                    if (c.order==Order::Build) ++stat.builds;
                    if (c.order==Order::ArmPower) ++stat.powers;
                    if (c.order==Order::Roll) ++stat.rolls;
                    auto oldPhase=g.phase;
                    if (!g.apply(c) || ++count>50000 || g.round>450) {
                        for (int p=0;p<3;++p) {
                            log<<"Side "<<p<<" halls "<<g.halls(p)<<", commander "<<g.players[p].commander<<", frontier";
                            for(int i=0;i<int(g.cells.size());++i) if (g.cells[i].owner==p && g.pressure(i,p)) {
                                log<<" "<<i<<"("<<g.cells[i].troops<<"/"<<g.pressure(i,p)<<")";
                                for (auto edge:b.districts[i].links) if (!edge.ghost && g.cells[edge.to].owner!=p)
                                    log<<"->"<<edge.to<<"@"<<int(100*g.battleOdds(i,int(edge.to)).win);
                            }
                            log<<"\n";
                        }
                        throw std::runtime_error("Illegal move or stalled match on "+winrt::to_string(b.name)+
                            " seed "+std::to_string(s.seed)+" first seats "+std::to_string(permutation[0])+
                            std::to_string(permutation[1])+" order "+std::to_string(count));
                    }
                    checkState(g);
                    if (c.order==Order::Roll && g.cells[c.to].owner==side) {
                        ++stat.captured;
                        if (recent[c.to]>=0) ++totals[permutation[recent[c.to]]].recaptured;
                        recent[c.to]=side;
                    }
                    if (g.phase==Phase::Draft && (g.current!=side || oldPhase!=Phase::Draft))
                        std::replace(recent.begin(),recent.end(),g.current,-1);
                }
                require(g.halls(g.winner)>=s.hallsToWin || g.owned(g.winner)==int(g.cells.size()),"Invalid league victory");
                int winner=permutation[g.winner];
                ++local[winner];++totals[winner].wins;++seats[g.winner];++matches;
                signature=(signature^g.history)*1099511628211ull;
                rounds+=g.round;orders+=count;
                longest=std::max(longest,g.round);
            } while(std::next_permutation(permutation.begin(),permutation.end()));
        }
        log<<winrt::to_string(b.name)<<", D/B/A "<<local[0]<<"/"<<local[1]<<"/"<<local[2]<<"\n"<<std::flush;
    }
    auto ratio=[](double a,double b){return b>0 ? 100*a/b:0.;};
    log<<std::fixed<<std::setprecision(2);
    for (int i=0;i<3;++i) {
        auto& s=totals[i];
        log<<winrt::to_string(styleName(Style(i)))<<": "<<s.wins<<" wins ("<<ratio(s.wins,matches)<<"%), "
           <<s.captured<<" captures, "<<s.recaptured<<" quickly lost ("<<ratio(s.recaptured,s.captured)<<"%), "
           <<s.exposed<<"/"<<s.halls<<" halls exposed ("<<ratio(s.exposed,s.halls)<<"%), "
           <<s.one<<"/"<<s.front<<" frontier singles ("<<ratio(s.one,s.front)<<"%).\n"
           <<"  "<<s.turns<<" completed turns, "<<s.deployments<<" troops deployed, "<<s.trades<<" stars traded, "
           <<s.builds<<" facilities, "<<s.powers<<" powers armed, "<<s.rolls<<" rolls.\n";
    }
    log<<"Seat wins "<<seats[0]<<"/"<<seats[1]<<"/"<<seats[2]<<". Commander appearances";
    for (int n:leaders) log<<" "<<n;
    log<<".\n"<<matches<<" victories, "<<orders<<" legal orders, mean "<<double(rounds)/matches<<" rounds, max "
       <<longest<<", 0 stalls. Order history signature "<<signature<<".\n"
       <<"Process CPU including invariant checks "<<double(cpu()-startCpu)/10000<<" ms.\n";
}

void runLadder(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log,unsigned openings,unsigned start) {
    require(openings>0 && openings<=100 && start<=100000,"Use 1 to 100 ladder openings per board");
    auto clock=std::chrono::steady_clock::now();
    int victories=0,longest=0;
    std::uint64_t turns=0,orders=0,signature=0;
    int wins[4]{},seats[4]{},styles[3][4]{},leaders[10]{};
    log<<"Four seats with the same personality. All 24 difficulty permutations on each opening.\n"
       <<"Openings "<<start<<" through "<<start+openings-1<<" per city. Three halls to win.\n";
    for (size_t city=0;city<boards.size();++city) {
        int local[4]{};
        for (unsigned seed=start;seed<start+openings;++seed) {
            Settings s{};s.spectator=true;s.seats=4;
            s.seed=721127u+seed*13007u+unsigned(city)*397u;
            s.humanFaction=seed%5;s.newLeader=seed%2==0;
            s.forcedStyle=int((seed+city)%3);
            s.connectedFortify=(seed+city)%2==0;
            std::array<int,4> level{0,1,2,3};
            do {
                Match g(boards[city],rules,s);
                for (const auto& p:g.players) ++leaders[p.faction*2+int(p.alternate)];
                int count=0;
                while (g.winner<0) {
                    auto order=g.decideFor(level[g.current]);
                    if (!g.apply(order) || ++count>50000 || g.round>450) {
                        log<<"Seed "<<s.seed<<", "<<winrt::to_string(boards[city].name)<<", round "<<g.round
                           <<", orders "<<count<<", last order "<<int(order.order)<<"\n";
                        for(int side=0;side<4;++side) {
                            log<<"Tier "<<level[side]<<", halls "<<g.halls(side)<<", frontier";
                            for(int i=0;i<int(g.cells.size());++i)
                                if(g.cells[i].owner==side && g.pressure(i,side))
                                    log<<" "<<i<<"("<<g.cells[i].troops<<"/"<<g.pressure(i,side)<<")";
                            log<<"\n";
                        }
                        throw std::runtime_error("Illegal order or stalled ladder match at "+std::to_string(s.seed));
                    }
                    checkState(g);
                }
                int winner=level[g.winner];
                require(g.halls(g.winner)>=s.hallsToWin || g.owned(g.winner)==int(g.cells.size()),"Invalid ladder victory");
                ++wins[winner];++local[winner];++seats[g.winner];++styles[s.forcedStyle][winner];
                ++victories;turns+=g.round;orders+=count;longest=std::max(longest,g.round);
                signature=(signature^g.history)*1099511628211ull;
            } while (std::next_permutation(level.begin(),level.end()));
        }
        log<<winrt::to_string(boards[city].name)<<", Easy/Normal/Hard/Expert "<<local[0]<<"/"<<local[1]<<"/"<<local[2]<<"/"<<local[3]<<"\n"<<std::flush;
    }
    log<<std::fixed<<std::setprecision(2);
    for (int level=0;level<4;++level)
        log<<winrt::to_string(difficultyName(level))<<" won "<<wins[level]<<" ("<<100.*wins[level]/victories<<"%). D/B/A "
           <<styles[0][level]<<"/"<<styles[1][level]<<"/"<<styles[2][level]<<".\n";
    log<<"Seats "<<seats[0]<<"/"<<seats[1]<<"/"<<seats[2]<<"/"<<seats[3]<<". Commander appearances";
    for (int n:leaders) log<<" "<<n;
    log<<".\n"<<victories<<" victories, "<<orders<<" legal orders, mean "<<double(turns)/victories<<" rounds, max "
       <<longest<<", 0 stalls. Order history signature "<<signature<<".\n"
       <<"Elapsed time including checks "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-clock).count()<<" s.\n";
}

#include "soak.inl"

void verifyMatches(const std::vector<Board>& boards, const GameRules& rules, std::ostream& log) {
    checkClosingDecisions(rules,log);
    {
        // Legacy Normal with four Defensive sides used to accumulate thousands
        // of troops on a static frontier without ever engaging.
        auto b=std::find_if(boards.begin(),boards.end(),[](auto& board){return board.name==L"New York";});
        require(b!=boards.end(),"Missing New York");
        Settings s{};s.seats=4;s.seed=243219;s.forcedStyle=0;s.difficulty=1;s.spectator=true;
        s.humanFaction=4;s.newLeader=true;s.connectedFortify=true;s.hallsToWin=5;
        auto result=run(*b,rules,s,1);
        require(result.rounds<100,"Stalled New York Normal game");
        log<<"New York 243219, four Defensive sides on Normal reached victory in round "<<result.rounds
           <<" after "<<result.commands<<" legal orders.\n";
    }
    {
        auto board=std::find_if(boards.begin(),boards.end(),[](auto& b){return b.name==L"Port Meridian";});
        require(board!=boards.end(),"Missing Port Meridian");
        Settings s{};s.seats=5;s.seed=265932;s.forcedStyle=0;s.difficulty=0;s.spectator=true;
        s.humanFaction=1;s.newLeader=false;s.connectedFortify=true;s.hallsToWin=3;s.conquest=true;
        Match g(*board,rules,s);
        while (g.winner<0) {
            if (g.round>=100) {
                for (size_t i=0;i<g.cells.size();++i) for (auto e:board->districts[i].links) {
                    auto t=g.cells[i],other=g.cells[e.to];
                    if (!e.ghost && t.owner!=other.owner)
                        log<<t.owner<<" from "<<i<<" ("<<t.troops<<") toward "<<e.to<<" ("<<other.troops
                           <<") odds "<<g.battleOdds(int(i),int(e.to)).win<<" / +8 "<<g.battleOdds(int(i),int(e.to),8).win<<"\n";
                }
                throw std::runtime_error("Stalled Port Meridian conquest");
            }
            require(g.apply(g.decide()),"Invalid Port Meridian order");
        }
        log<<"Port Meridian 265932, five Defensive sides on Easy completed conquest in round "<<g.round
           <<" after "<<g.orders().size()<<" legal orders.\n";
    }
    verifyCampaign(boards,rules,log);
    checkDecisions(rules,log);
    checkFacilities(rules,log); checkSaves(boards,rules,log); checkForecast(rules,log);
    for(const auto& board:boards) if(board.name==L"Port Meridian") checkMeridian(board,rules,log);
    int count=0,actions=0;
    for(size_t i=0;i<boards.size();++i) {
        const auto& b=boards[i];
        for(int seats=2;seats<=5;++seats) {
            Settings s{};s.spectator=true;s.seats=seats;s.humanFaction=(int(i)+seats)%5;
            s.seed=7429u + unsigned(i)*701 + unsigned(seats)*89;
            s.newLeader=seats%2==1;s.connectedFortify=seats%2==0;s.hallsToWin=std::min(5,seats);
            auto normal=run(b,rules,s,1);auto fast=run(b,rules,s,8);
            require(normal.state==fast.state && normal.commands==fast.commands,"Playback speed altered match outcome or event history");
            log << winrt::to_string(b.name) << ", seed " << s.seed << ", " << seats << " sides, "
                << s.hallsToWin << "-hall objective: seat " << normal.winner+1 << " won in round " << normal.rounds
                << " after " << normal.commands << " legal orders. 1x/8x histories and RNG match.\n";
            ++count;actions+=normal.commands;
        }
    }
    log << count << " paired full matches reached victory, " << actions << " orders per playback mode.\n";
    std::array<int,3> wins{};std::array<int,3> seatWins{};int completed=0;
    for(size_t city=0;city<boards.size();++city) {
        Settings s{};s.spectator=true;s.seats=3;s.hallsToWin=3;
        for(int seed=0;seed<10;++seed) {
            s.seed=36011+unsigned(city)*257+seed*13; s.humanFaction=seed%5;s.newLeader=seed%2==0;
            for(int rotation=0;rotation<3;++rotation) {
                const auto result=run(boards[city],rules,s,1,rotation);
                ++wins[(result.winner+rotation)%3];++seatWins[result.winner];++completed;
            }
        }
        for(int style=0;style<3;++style) {
            s.forcedStyle=style;s.seed=41733+unsigned(city)*77+style;
            run(boards[city],rules,s,1);
        }
    }
    log<<completed<<" three-player comparisons on "<<boards.size()*10<<" fixed openings, each preset played every seat in each opening.\n";
    for(int i=0;i<3;++i) {
        require(wins[i]>0,"A preset never won across the fixed comparison suite");
        log<<winrt::to_string(styleName(Style(i)))<<" won "<<wins[i]<<" of "<<completed<<". Seat "<<i+1<<" won "<<seatWins[i]<<".\n";
    }
    log<<"All "<<boards.size()*3<<" same-preset matches also reached victory.\n";
    int pairs=0;
    for (size_t city=0;city<boards.size();++city) for (int style=0;style<5;++style) {
        for (int level=0;level<4;++level) {
            Settings s{};s.spectator=true;s.seats=4;s.difficulty=level;s.forcedStyle=style;
            s.seed=90003+unsigned(city)*853+style*17;s.connectedFortify=city%2==0;
            auto single=run(boards[city],rules,s,1),fast=run(boards[city],rules,s,16);
            require(single.state==fast.state && single.commands==fast.commands,"AI tier changed at instant playback");
            ++pairs;
        }
    }
    log<<pairs<<" paired matches covering four difficulty levels, five personalities and "<<boards.size()<<" cities finished with identical dice and orders.\n";
    for (const auto& board:boards) if (board.name==L"Shanghai") {
        Settings s{};s.spectator=true;s.seats=4;s.seed=7226215;s.forcedStyle=0;s.connectedFortify=true;
        Match g(board,rules,s);
        int levels[]={2,3,1,0},steps=0;
        while (g.winner<0) {
            require(++steps<=50000 && g.round<=450 && g.apply(g.decideFor(levels[g.current])),"Shanghai stalemate regression");
            checkState(g);
        }
        log<<"Shanghai seed 7226215 reached victory in round "<<g.round<<" after "<<steps<<" orders.\n";
    }
    for (const auto& board:boards) if (board.name==L"London") {
        Settings s{};s.spectator=true;s.seed=38512305;s.difficulty=0;s.newLeader=false;s.connectedFortify=true;
        Match g(board,rules,s);
        g.players[0].style=Style::Defensive;g.players[1].style=Style::Aggressive;g.players[2].style=Style::Balanced;
        int steps=0;
        while (g.winner<0) {
            require(++steps<=50000 && g.round<=450 && g.apply(g.decide()),"London stalemate regression");
            checkState(g);
        }
        log<<"London seed 38512305 reached victory in round "<<g.round<<" after "<<steps<<" orders.\n";
    }
}
