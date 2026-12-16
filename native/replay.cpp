#include "replay.h"
#include <algorithm>
#include <stdexcept>
#include <windows.h>
#include <sstream>
#include <iomanip>

namespace fs=std::filesystem;
fs::path historyPath(const fs::path& slot) {
    return slot.parent_path()/(slot.stem().wstring()+L"-history");
}
void archiveMatch(const fs::path& slot,const Match& g) {
    if (g.winner<0) return;
    SYSTEMTIME time{};GetLocalTime(&time);
    wchar_t stamp[40]{};
    swprintf_s(stamp,L"%04u-%02u-%02u  %02u.%02u.%02u",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond);
    auto folder=historyPath(slot);
    fs::create_directories(folder);
    std::wostringstream name;
    name<<stamp<<L"  "<<g.board.name<<(g.isCampaign()?L"  Campaign":g.settings.spectator?L"  AI":L"")<<L"  ["<<std::hex<<g.history<<L"].sav";
    auto path=folder/name.str();
    if (!fs::exists(path)) saveMatch(path,g);
}
ReplayTape::ReplayTape(const Match& saved):log(saved.orders()) {
    Match g(saved.board,saved.rules,saved.settings);
    // Keep memory bounded even for long, imported games.
    size_t interval=std::max<size_t>(64,(log.size()+15)/16);
    for (size_t i=0;i<=log.size();++i) {
        if (i%interval==0) points.push_back({std::make_unique<Match>(g),stats});
        if (i==log.size()) break;
        int player=g.current,round=g.round;
        auto phase=g.phase;
        actors.push_back(std::uint8_t(player));
        step(g);
        if (player!=g.current || round!=g.round || (phase!=g.phase && g.phase==Phase::Council))
            turns.push_back(i+1);
    }
    if (g.fingerprint()!=saved.fingerprint()) throw std::runtime_error("Replay does not match the recorded state.");
    stats={};
}
void ReplayTape::step(Match& g) {
    auto c=log.at(g.orders().size());
    int side=g.current;
    auto& t=stats[side];
    if (!g.apply(c)) throw std::runtime_error("Invalid replay order");
    if (c.order==Order::Deploy) t.deployed+=c.amount;
    if (c.order==Order::Roll) {++t.rolls;if (g.cells[c.to].owner==side) ++t.captures;}
    if (c.order==Order::Build || c.order==Order::PlaceHall) ++t.builds;
}
void ReplayTape::seek(std::unique_ptr<Match>& view,size_t index) {
    index=std::min(index,log.size());
    const Point* point=&points.front();
    for (auto& p:points) if (p.state->orders().size()<=index) point=&p;
    if (!view || view->orders().size()>index || view->orders().size()<point->state->orders().size()) {
        view=std::make_unique<Match>(*point->state);
        stats=point->totals;
    }
    while (view->orders().size()<index) step(*view);
}
size_t ReplayTape::turn(size_t at,bool forward) const {
    if (forward) {
        auto it=std::upper_bound(turns.begin(),turns.end(),at);
        return it==turns.end()?log.size():*it;
    }
    auto it=std::lower_bound(turns.begin(),turns.end(),at);
    return it==turns.begin()?0:*--it;
}
void verifyTimeline(const Match& saved) {
    ReplayTape tape(saved);
    std::unique_ptr<Match> g;
    auto n=tape.log.size();
    tape.seek(g,n/2);
    auto middle=g->fingerprint();
    auto stats=tape.stats;
    tape.seek(g,n);tape.seek(g,0);
    for (auto at:tape.turns) tape.seek(g,at);
    tape.seek(g,n/2);
    if (middle!=g->fingerprint()) throw std::runtime_error("Rewind changed dice or orders");
    for (int i=0;i<5;++i) if (stats[i].captures!=tape.stats[i].captures || stats[i].deployed!=tape.stats[i].deployed ||
       stats[i].rolls!=tape.stats[i].rolls || stats[i].builds!=tape.stats[i].builds) throw std::runtime_error("Replay statistics diverged");
    tape.seek(g,n);
    if (saved.fingerprint()!=g->fingerprint()) throw std::runtime_error("Replay finish changed");
}
