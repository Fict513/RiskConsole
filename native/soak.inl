namespace {
void checkClosingDecisions(const GameRules& rules,std::ostream& log) {
    auto board=testBoard();
    Settings s{};s.seats=2;s.finalRound=10;s.diplomacy=true;s.conquest=true;
    Match g(board,rules,s);setPosition(g);
    g.round=10;g.current=1;g.phase=Phase::Draft;g.players[1].stars=13;
    g.cells[1].troops=13;
    for (int level=0;level<4;++level) for (int style=0;style<5;++style) {
        auto a=g;a.players[1].style=Style(style);
        auto before=a.fingerprint();
        auto c=a.decideFor(level);
        require(before==a.fingerprint() && c.order==Order::Trade && c.amount==10 && a.apply(c),"Final-round trade failed");
        c=a.decideFor(level);
        require(c.order==Order::Trade && c.amount==3 && a.apply(c) && !a.players[1].stars,"Unspent final turn trade");
        require(a.decideFor(level).order==Order::Deploy,"Repeated trade after exhausting stars");
        a.phase=Phase::Attack;a.draft=0;
        require(a.decideFor(level).order==Order::Roll,"Last seat gave up a recoverable card victory");
        a.cells[0].owner=1;
        require(a.decideFor(level).order==Order::EndPhase,"Risked a secured ceasefire result");
        a.phase=Phase::Fortify;a.players[1].stars=3;
        require(a.decideFor(level).order!=Order::Offer,"Made a pointless final-turn offer");
    }
    // The only threatened border leads to seat two. Seat three is a distant leader.
    s.seats=3;s.finalRound=0;s.conquest=false;
    Match t(board,rules,s);setPosition(t);
    t.current=0;t.phase=Phase::Fortify;t.round=1;t.players[0].stars=4;
    t.cells[1].troops=15;t.cells[7].owner=t.cells[8].owner=2;
    t.cells[7].hall=t.cells[8].hall=true;
    for (int level:{2,3}) {
        auto c=t.decideFor(level);
        require(c.order==Order::Offer && c.to==1,"Did not choose a relevant ceasefire partner");
        auto copy=t;require(copy.apply(c),"Treaty fixture rejected");
        copy.phase=Phase::Attack;copy.cells[0].troops=28;
        auto order=copy.decideFor(level);
        require(order.order!=Order::Roll || copy.cells[order.to].owner!=1,"Broke a nondecisive ceasefire");
    }
    log<<"All 20 tier/personality pairings converted remaining stars, sought a final-turn capture and protected a secured lead. Hard and Expert chose the contested border for diplomacy.\n";
}
}
void runSoak(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log,unsigned batches,unsigned base) {
    require(batches>0 && batches<=2000 && base<4000000000u,"Use 1-2000 soak batches and a positive seed under four billion");
    using Clock=std::chrono::steady_clock;
    auto began=Clock::now();
    unsigned games=0,offers=0,breaches=0,trades=0,consecutive=0,manual=0,neutral=0,conquests=0,checked=0;
    UINT64 orders=0,signature=0,fronts=0,singles=0,exposed=0;
    int maxRounds=0,maxOrders=0;
    auto stamp=[&]{
        PROCESS_MEMORY_COUNTERS_EX info{};
        if (!GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info),sizeof(info))) winrt::throw_last_error();
        log<<games<<" complete | "<<orders<<" orders | "<<std::chrono::duration<double>(Clock::now()-began).count()
           <<" s | working / peak / private KiB "<<(info.WorkingSetSize>>10)<<" / "<<(info.PeakWorkingSetSize>>10)
           <<" / "<<(info.PrivateUsage>>10)<<"\n"<<std::flush;
    };
    log<<std::fixed<<std::setprecision(3)<<"Bounded native CPU soak. "<<batches<<" batches, six maps x four difficulties x five personalities.\n"
       <<"Seed = "<<base<<" + game index starting at zero. Legal state checks after orders. 50000-order or 450-round limits.\n";
    stamp();
    for (unsigned batch=0;batch<batches;++batch) {
        for (UINT map=0;map<boards.size();++map) for (int level=0;level<4;++level) for (int style=0;style<5;++style) {
            unsigned variant=(batch+map*3+level*7+style*5)%20;
            Settings s{};
            s.seed=base+games;s.seats=2+int(variant%4);s.forcedStyle=style;s.difficulty=level;
            s.humanFaction=int((batch+map+level+style)%5);s.newLeader=(batch+style)%2==1;
            s.connectedFortify=(batch+level)%2==0;s.spectator=true;s.hallsToWin=2+int((batch+map+style)%4);
            s.manual=s.seats>2 && variant%3==0;s.diplomacy=variant%3!=2;
            s.neutrals=s.seats==2 && variant!=0?int(1+batch%3):0;
            s.finalRound=variant%5==2?10+int(batch%3)*5:0;
            s.conquest=(variant%5==0 || variant==4 || variant==11);
            manual+=s.manual;neutral+=s.neutrals!=0;conquests+=s.conquest;
            Match g(boards[map],rules,s);
            auto fail=[&](const char* why){
                log<<why<<" | "<<winrt::to_string(g.board.name)<<" seed "<<s.seed<<" tier "<<level<<" style "<<style
                   <<" seats "<<s.seats<<" manual "<<s.manual<<" neutral "<<s.neutrals<<" conquest "<<s.conquest
                   <<" diplomacy "<<s.diplomacy<<" round "<<g.round<<" phase "<<int(g.phase)<<" orders "<<g.orders().size()<<"\n";
                for (int side=0;side<s.seats;++side) {
                    log<<" Seat "<<side+1<<":";
                    for (int j=0;j<int(g.cells.size());++j) if (g.cells[j].owner==side && g.pressure(j,side))
                        log<<" "<<j<<"("<<g.cells[j].troops<<"/"<<g.pressure(j,side)<<")";
                    log<<"\n";
                }
                throw std::runtime_error(why);
            };
            while (g.winner<0) {
                if (g.round>450 || g.orders().size()>=50000) fail("Stalled soak game");
                auto c=g.decide();
                if (c.order==Order::Offer) ++offers;
                if (c.order==Order::Trade) {
                    ++trades;
                    if (!g.orders().empty() && g.orders().back().order==Order::Trade) ++consecutive;
                }
                if ((c.order==Order::Roll || c.order==Order::Fire) && g.agreement(g.current,g.cells.at(c.to).owner)) ++breaches;
                if (g.phase==Phase::Fortify && c.order==Order::EndPhase) {
                    for (size_t i=0;i<g.cells.size();++i) {
                        auto& cell=g.cells[i];if (cell.owner!=g.current) continue;
                        bool border=false,danger=false;
                        for (auto edge:g.board.districts[i].links) if (!edge.ghost) {
                            auto& other=g.cells[edge.to];
                            if (other.owner!=g.current && !g.neutral(other.owner)) {
                                border=true;danger|=other.troops>2;
                            }
                        }
                        if (border) {++fronts;singles+=cell.troops==1;exposed+=cell.troops==1 && danger;}
                    }
                }
                if (!g.apply(c)) fail("Rejected soak order");
                ++orders;
                if (g.phase!=Phase::Claim) {
                    try {checkState(g);}
                    catch (const std::exception&) {fail("Soak invariant failed");}
                }
            }
            if (g.winner>=s.seats || !g.owned(g.winner) || (!g.cardWinners &&
                (s.conquest || g.halls(g.winner)<s.hallsToWin) &&
                (s.neutrals?g.owned(1-g.winner)>0:g.owned(g.winner)!=int(g.cells.size())))) fail("Invalid soak winner");
            if (games%97==0) {verifyTimeline(g);++checked;}
            ++games;
            maxRounds=std::max(maxRounds,g.round);maxOrders=std::max(maxOrders,int(g.orders().size()));
            signature=(signature^g.history)*1099511628211ull;
        }
        if (batch==0 || (batch+1)%std::max(1u,batches/12)==0 || batch+1==batches) stamp();
    }
    require(games==batches*boards.size()*4*5,"Missing AI difficulty or personality");
    log<<"Seeds "<<base<<".."<<base+games-1<<", "<<games<<" victories, "<<orders<<" legal orders. Max "<<maxRounds
       <<" rounds and "<<maxOrders<<" orders. No stalls or invalid states.\n"
       <<manual<<" manual, "<<neutral<<" neutral, "<<conquests<<" conquest starts. "<<checked<<" replay round trips.\n"
       <<offers<<" offers, "<<breaches<<" breaches, "<<trades<<" trades, "<<consecutive<<" consecutive trades.\n"
       <<singles<<" single garrisons on "<<fronts<<" contested borders. "<<exposed<<" next to three or more opposing troops.\n"
       <<"History signature "<<signature<<".\n";
}
