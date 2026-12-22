#include "match_check.h"
#include "replay.h"
#include "save.h"
#include "transfer.h"
#include <winrt/base.h>
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace fs=std::filesystem;
namespace {
void ensure(bool test,const char* error) {if (!test) throw std::runtime_error(error);}

// These are ordinary orders for the nominal human seat. The opponents always
// play their standard strategies. No test below writes a counter, result or die.
Command pursueMedal(const Match& g) {
    auto cmd=g.decide();
    int p=g.current,city=g.settings.mission;
    if (p!=g.hero || g.pendingRegion>=0) return cmd;
    if (city==1 && g.stats.broken<2) {
        if (g.phase==Phase::Fortify)
            for (int j=0;j<g.settings.seats;++j) if (g.canOffer(j)) return {Order::Offer,3,j,1};
        if (g.phase==Phase::Attack)
            for (int i=0;i<int(g.cells.size());++i) if (g.cells[i].owner==p && g.cells[i].troops>=2)
                for (auto e:g.board.districts[i].links) if (!e.ghost && g.agreement(p,g.cells[e.to].owner))
                    return {Order::Roll,i,int(e.to),3};
    }
    bool saving=city==3 && g.stats.maxSpent<20;
    if (saving && g.phase==Phase::Council) return {Order::CouncilFunds};
    if (g.phase!=Phase::Draft) return cmd;
    if (saving && g.players[p].stars+int(g.stats.spentTurn)>=20) return {Order::Trade,-1,-1,10};
    if ((saving && (cmd.order==Order::Trade || cmd.order==Order::Build || cmd.order==Order::Recruit)) ||
        (city==4 && cmd.order==Order::Trade)) {
        if (!g.draft) return {Order::EndPhase};
        int tile=cmd.to>=0?cmd.to:g.players[p].commander;
        if (tile<0) for (int i=0;i<int(g.cells.size());++i) if (g.cells[i].owner==p) {tile=i;break;}
        return {Order::Deploy,-1,tile,g.draft};
    }
    return cmd;
}
Match opening(const Board& b,const GameRules& rules,int city,unsigned index,unsigned seed,int difficulty) {
    auto& m=missions[city];
    int faction=m.factions[city?index%unsigned(m.choices):1u];
    Match g(b,rules,missionSettings(city,faction,difficulty,seed));
    if (!city && g.pendingRegion<0)
        ensure(g.apply({Order::Deploy,-1,g.players[g.hero].commander,3}),"Invalid London opening");
    return g;
}
struct Fixture {
    fs::path slot;
    Fixture() {
        GUID id{};winrt::check_hresult(CoCreateGuid(&id));wchar_t text[40]{};
        StringFromGUID2(id,text,40);
        slot=fs::temp_directory_path()/(std::wstring(L"RiskConsole-check-")+text+L".sav");
    }
    ~Fixture() {
        std::error_code ec;
        fs::remove(slot,ec);fs::remove(progressPath(slot),ec);
        fs::remove(progressPath(slot).wstring()+L".bak",ec);
    }
};
void goals(Match g) {
    auto& s=g.stats;
    auto& m=missions[g.settings.mission];
    g.evaluateGoals();
    ensure(!s.medals,"New mission awarded unearned medals");
    s.eliminations=2;s.outlaws=3;s.regions=m.regions;s.commanders=((1u<<m.seats)-1)^(1u<<g.hero);
    s.broken=2;s.bounties=1;s.received=2;s.bases=1;s.hits=10;s.towers=1;s.maxSpent=20;
    s.districts=12;s.built=2;s.spent=6;s.forts=4;s.maxCapture=10;s.facilities=5;
    g.evaluateGoals();
    const unsigned beforeWin[]={30,14,30,30,6,14,14,14,30,14,14,14};
    ensure(s.medals==beforeWin[g.settings.mission],"Medals awarded outside their win conditions");
    g.round=17;g.winner=g.hero;s.failed=1;s.spent=1;s.built=1;g.evaluateGoals();
    ensure(s.medals==(beforeWin[g.settings.mission]|1),"An exclusion medal ignored its disqualifier");
    g.round=12;s.broken=s.failed=s.spent=s.built=0;g.evaluateGoals();
    ensure(s.medals==31,"Campaign objective fixture did not earn all five medals");
    s.eliminations=s.towers=s.facilities=0;g.evaluateGoals();
    ensure(s.medals==31,"Completed objectives were lost");
}
void negotiations(const Board& b,const GameRules& rules) {
    Settings s{};s.diplomacy=true;s.seats=2;
    Match g(b,rules,s);
    g.phase=Phase::Fortify;g.pendingRegion=-1;g.players[0].stars=3;
    ensure(!g.apply({Order::Offer,0,1,2}) && !g.apply({Order::Offer,1,0,1}) && !g.apply({Order::Offer,2,1,4}),"Invalid treaty accepted");
    ensure(g.apply({Order::Offer,1,1,2}) && !g.canOffer(1) && g.players[0].stars==1,"Treaty deposit or offer limit failed");
    auto breach=g;
    ensure(g.apply({Order::EndPhase}) && g.current==1 && g.treaties.size()==1,"Pact expired early");
    g.phase=Phase::Fortify;g.pendingRegion=-1;
    ensure(g.apply({Order::EndPhase}) && g.treaties.empty() && g.players[1].stars==2,"Treaty payout failed");
    int to=-1;
    for (auto e:b.districts[0].links) if (!e.ghost) {to=int(e.to);break;}
    ensure(to>0,"Test requires a connected district");
    breach.phase=Phase::Attack;breach.current=1;
    breach.cells[0].owner=1;breach.cells[0].troops=5;breach.cells[to].owner=0;
    breach.cells[to].shield=1;
    ensure(breach.apply({Order::Roll,0,to,3}) && breach.treaties.empty() && breach.players[0].stars==3,
           "Breaching a treaty did not return the pledge");
    s.finalRound=10;s.conquest=true;
    Match card(b,rules,s);card.round=10;card.phase=Phase::Fortify;card.current=1;card.pendingRegion=-1;
    for (auto& c:card.cells) c.troops=1;
    card.cells[0].owner=0;card.cells[1].owner=1;
    for (size_t i=2;i<card.cells.size();++i) card.cells[i].owner=int(i%2);
    auto tiebreak=card;
    ensure(card.apply({Order::EndPhase}),"Ceasefire card never resolved");
    if (card.cells.size()%2==0) {
        ensure(card.winner>=0 && card.cardWinners==3,"Exact tie did not award shared victory");
        tiebreak.cells[1].troops=2;
        ensure(tiebreak.apply({Order::EndPhase}) && tiebreak.winner==1 && tiebreak.cardWinners==2,"Troop tiebreak failed");
    }
    ensure(card.winner==0,"Ceasefire card did not resolve district and troop standings");
}
}
void verifyCampaign(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log) {
    Fixture f;
    int replays=0,offers=0,played=0;
    auto check=[&](const Match& game) {
        saveMatch(f.slot,game);
        auto loaded=loadMatch(f.slot,boards,rules);
        ensure(game.fingerprint()==loaded->fingerprint(),"Extended save failed to replay");
        ++replays;
    };
    auto run=[&](Match& game) {
        bool seen[int(Phase::CommandPost)+1]{},pact=false;
        for (int n=0;game.winner<0 && n<50000;++n) {
            ensure(game.current<game.settings.seats,"Neutral side took a turn");
            if (!seen[int(game.phase)]) {seen[int(game.phase)]=true;check(game);}
            auto cmd=game.decide();
            if (!game.apply(cmd)) throw std::runtime_error("Illegal variant AI order "+std::to_string(int(cmd.order))+
                " in "+winrt::to_string(game.board.name)+" at step "+std::to_string(n));
            if (cmd.order==Order::Offer) {++offers;if (!pact) {pact=true;check(game);}}
            if (cmd.order==Order::Build) ensure(game.facilityEnabled(cmd.amount),"AI bypassed mission locks");
        }
        ensure(game.winner>=0 && game.winner<game.settings.seats,"Variant did not produce an active winner");
        check(game);++played;
    };
    for(int card=0;card<15;card++) {
        auto s=weeklySettings(2800+card);
        s.chooseLocal(0,card);
        s.home=3;s.homeTroops=2;s.openingStars=4;s.fog=true;
        Match g(boards[card%boards.size()],rules,s);
        ensure(g.players[0].card()==card && g.players[0].commander==3 && g.visible(3),"Incorrect custom opening");
        for(int i=0;i<140 && g.winner<0;i++) ensure(g.apply(g.decide()),"Invalid expedition order");
        auto line=portableSave(g);
        auto decoded=portableLoad(line,boards,rules);
        ensure(g.fingerprint()==decoded->fingerprint() && portableSave(*decoded)==line,"Transfer replay diverged");
        check(g);
        bool rejected=false;
        try {portableLoad(line+"1",boards,rules);} catch(const std::exception&) {rejected=true;}
        ensure(rejected,"Damaged transfer accepted");
    }
    log<<"15 portable commander matches replayed with fog, custom starts and all three weekly objectives.\n";
    int counts[]={0,2,3,6,10,12,15,18,21,24,27,30};
    MedalMask combined=0;
    Fixture profile;
    int retries=0;
    for (int i=0;i<missionCount;++i) {
        const auto& m=missions[i];
        auto b=std::find_if(boards.begin(),boards.end(),[&](const Board& board){return board.name==m.city && board.art==m.key;});
        ensure(b!=boards.end() && m.threshold==counts[i],"Campaign board or threshold mismatch");
        ensure(medalCount(loadProgress(profile.slot))>=m.threshold,"Failed to reach the next city on a fresh profile");
        for (int j=0;j<m.choices;++j) {
            auto s=missionSettings(i,m.factions[j],(i+j)%4,8992u+unsigned(i*17+j));
            Match game(*b,rules,s);
            ensure((game.hero==0)==m.first && game.players[game.hero].human &&
                   game.players[game.hero].faction==m.factions[j],"Invalid campaign seating");
            unsigned roster=0;
            for (auto& player:game.players) {
                ensure(!player.alternate && !(roster&(1u<<player.faction)),"Duplicate or alternate mission leader");
                roster|=1u<<player.faction;
            }
            for (int type=1;type<=3;++type) ensure(game.facilityEnabled(type)==bool(m.features&(1u<<type)),"Facility lock mismatch");
            if (!j) goals(game);
            run(game);
            combined|=game.earnedMedals();
            ensure(bool(game.stats.medals&1)==(game.winner==game.hero),"Victory medal incorrectly tracked");
        }
        auto cleared=[&]() {return (combined&(1ull<<(5*i))) && (i==missionCount-1 || medalCount(combined)>=counts[i+1]);};
        for (int k=0;!cleared() && k<100;++k) {
            Match replay(*b,rules,missionSettings(i,m.factions[k%m.choices],1,910771u+unsigned(i*100+k)));
            run(replay);combined|=replay.earnedMedals();++retries;
        }
        ensure(cleared() && mergeProgress(profile.slot,combined)==combined,"Unable to win mission and unlock city");
        log<<winrt::to_string(m.city)<<" campaign: "<<m.choices<<" faction starts to completion, "<<m.threshold<<" medal threshold, "
           <<m.halls<<" halls. Five goal conditions passed.\n";
    }
    ensure(offers && combined,"Real mission orders did not exercise offers or medal awards");
    log<<"Fresh profile: twelve missions unlocked and won through normal orders, "<<medalCount(combined)
       <<" unique medals across "<<played<<" games including "<<retries<<" replays.\n";
    {
        Fixture upper;
        ensure(mergeProgress(upper.slot,1ull<<59)==(1ull<<59) &&
               loadProgress(upper.slot)==(1ull<<59),"High medal bit truncated");
        for (int mode=0;mode<4;++mode) {
            auto s=presetSettings(mode,20261221,1);
            Match game(boards[mode==3?dailyBoard(s.seed):0],rules,s);
            ensure(!game.achievements(),"Fresh preset awarded achievements");
            run(game);
        }
    }
    ensure(!loadProgress(f.slot) && mergeProgress(f.slot,3)==3 && mergeProgress(f.slot,6)==7,"Medals not cumulative");
    {
        auto path=progressPath(f.slot);
        winrt::handle locked{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
        ensure(locked && locked.get()!=INVALID_HANDLE_VALUE,"Could not lock test medal record");
        bool interrupted=false;
        try {mergeProgress(f.slot,8);} catch(const std::runtime_error&) {interrupted=true;}
        locked.close();
        ensure(interrupted && loadProgress(f.slot)==7,"Locked medal record lost data or bypassed save failure handling");
        log<<"A forced medal replacement failure preserved both progress records.\n";
    }
    std::ofstream(progressPath(f.slot),std::ios::trunc)<<"RISK-MEDALS-1 31 0";
    ensure(loadProgress(f.slot)==7 && mergeProgress(f.slot,0)==7,"Campaign recovery failed");
    fs::remove(progressPath(f.slot).wstring()+L".bak");
    ensure(loadProgress(f.slot)==7,"Campaign mirror did not repair the primary");
    // Independent of the threshold fixtures, earn all 25 medals through replayable matches.
    struct Route {int city;unsigned offset;bool scripted=false;};
    const Route routes[]={{0,1291},{0,10},{1,0,true},{1,426},{1,6},{2,7},{2,278},
                          {3,22},{3,72},{3,6,true},{4,18},{4,82,true},{4,291}};
    Fixture complete;
    MedalMask earned=0;
    size_t legal=0;
    for (auto row:routes) {
        auto& m=missions[row.city];
        ensure(medalCount(earned)>=m.threshold,"Medal route entered a locked city");
        auto board=std::find_if(boards.begin(),boards.end(),[&](const Board& b){return b.name==m.city && b.art==m.key;});
        auto g=opening(*board,rules,row.city,row.offset,91800+row.offset,1);
        for (int j=0;g.winner<0 && j<15000;++j)
            ensure(g.apply(row.scripted?pursueMedal(g):g.decide()),"Invalid campaign objective order");
        ensure(g.winner>=0,"Campaign objective game did not finish");
        check(g);verifyTimeline(g);legal+=g.orders().size();++played;
        for (auto c:g.orders()) if (c.order==Order::Offer) ++offers;
        earned=mergeProgress(complete.slot,g.earnedMedals());
        ensure(loadProgress(complete.slot)==earned,"Medals did not survive a fresh read");
    }
    log<<"Rewind, turn seeks, statistics, results and dice agree across all 13 medal timelines.\n";
    if (earned!=((1u<<25)-1)) throw std::runtime_error("Incomplete legal medal routes. Missing mask "+std::to_string(((1u<<25)-1)^earned));
    log<<"Earned all 25 medals through "<<std::size(routes)<<" complete seeded matches and "<<legal
       <<" legal orders. Replayed every result and reloaded cumulative progress after every match.\n";
    for (auto& b:boards) if (b.art==L"London") negotiations(b,rules);
    for (size_t i=0;i<boards.size();++i) {
        for (int mode=0;mode<2;++mode) {
            Settings s{};s.seed=unsigned(218+i*9+mode);s.manual=mode==0;
            s.seats=s.manual?3+int(i%3):2;s.humans=s.seats;
            s.neutrals=s.manual?0:1+int(i%3);s.diplomacy=true;s.finalRound=i<2?0:10+int(i%3)*5;
            s.conquest=i%2==0;s.difficulty=int(i%4);
            Match game(boards[i],rules,s);
            if (s.manual) {
                ensure(game.phase==Phase::Claim && game.apply({Order::Claim,-1,0}) &&
                       !game.apply({Order::Claim,-1,0}),"Manual claiming validation failed");
            } else {
                int at=-1;
                for (int j=0;j<int(game.cells.size());++j) if (game.mayAddNeutral(j)) {at=j;break;}
                ensure(at>=0 && !game.apply({Order::AddNeutral,-1,at,4}) && game.apply({Order::AddNeutral,-1,at,1}),"Neutral limit failed");
                for (int j=0;j<int(game.cells.size());++j) if (game.cells[j].owner!=game.cells[at].owner)
                    ensure(!game.mayAddNeutral(j),"Neutral placement changed side");
            }
            run(game);
        }
    }
    log<<"Campaign and custom variants: "<<played<<" matches, "<<offers<<" ceasefires, "<<replays
       <<" v3 state replays. All 35 goal fixtures, medal recovery, breach, expiry, card scoring, hot-seat, manual and neutral play passed.\n";
}

void runCampaignTrials(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log,
                       unsigned count,unsigned seed,int difficulty) {
    ensure(count && count<=10000 && seed<=UINT_MAX-count && difficulty>=0 && difficulty<=3,"Invalid campaign trial request");
    log<<"Campaign trials / "<<winrt::to_string(difficultyName(difficulty))<<" / "<<count
       <<" starts per mission / seeds "<<seed<<" to "<<seed+count-1<<".\n"
       <<"Every seat uses the native decision engine. London opens with Future Corp and three troops at its commander when eligible. Other cities rotate the allowed factions.\n";
    unsigned failures=0;
    size_t orders=0;
    for (int i=0;i<missionCount;++i) {
        auto& m=missions[i];
        auto board=std::find_if(boards.begin(),boards.end(),[&](const Board& b){return b.name==m.city && b.art==m.key;});
        ensure(board!=boards.end(),"Campaign city missing");
        int awards[5]{},rounds=0,completed=0;
        size_t longest=0;
        for (unsigned j=0;j<count;++j) {
            auto g=opening(*board,rules,i,j,seed+j,difficulty);
            for (int t=0;g.winner<0 && t<15000;++t) {
                if (!g.apply(g.decide())) throw std::runtime_error("Illegal order in "+winrt::to_string(m.city)+" seed "+std::to_string(seed+j));
            }
            if (g.winner<0) {
                log<<"Unresolved "<<winrt::to_string(m.city)<<" seed "<<seed+j<<" round "<<g.round<<".\n";
                ++failures;continue;
            }
            ++completed;rounds=std::max(rounds,g.round);orders+=g.orders().size();
            longest=std::max(longest,g.orders().size());
            for (int k=0;k<5;++k) if (g.stats.medals&(1u<<k)) ++awards[k];
        }
        log<<winrt::to_string(m.city)<<" / "<<winrt::to_string(m.title)<<": "<<completed<<" completed. Max rounds "<<rounds<<", max orders "<<longest
           <<". Medal counts in screen order";
        for (int n:awards) log<<" "<<n;
        log<<".\n"<<std::flush;
    }
    log<<count*missionCount-failures<<" finished, "<<orders<<" legal orders. "<<failures<<" unresolved after 15000 steps.\n";
    ensure(!failures,"Campaign trial limit reached");
}
