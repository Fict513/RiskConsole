#pragma once
#include "match.h"
#include <memory>
#include <sstream>
#include <stdexcept>

// An ASCII single line survives clipboard and text-file transfers. Commit to
// settings and orders as well as the simulated position, even at turn zero.
inline std::string portableSave(const Match& g) {
    const auto& s=g.settings;
    if(!s.portable) throw std::runtime_error("Start a new match to use save transfer.");
    std::ostringstream out;
    auto city=g.board.cityKey();
    out<<"RC17 ";
    for(wchar_t c:city) out<<static_cast<char>(c);
    out<<' '<<s.seed;
    for(int n:std::initializer_list<int>{s.seats,s.humanFaction,s.hallsToWin,s.forcedStyle,s.newLeader,
        s.spectator,s.connectedFortify,s.difficulty,s.mission,s.humans,s.neutrals,s.finalRound,s.manual,
        s.diplomacy,s.conquest,s.thirdLeader,s.fog,s.home,s.homeTroops,s.openingStars,s.operation})
        out<<' '<<n;
    for(auto c:s.guests) out<<' '<<c;
    out<<' '<<g.orders().size();
    for(auto c:g.orders()) out<<' '<<int(c.order)<<' '<<c.from<<' '<<c.to<<' '<<c.amount;
    out<<' '<<g.history;
    auto line=out.str();
    unsigned check=2166136261u;
    for(unsigned char c:line) check=(check^c)*16777619u;
    return line+" "+std::to_string(check);
}

template<class Boards>
std::unique_ptr<Match> portableLoad(const std::string& line,const Boards& boards,const GameRules& rules) {
    auto invalid=[] {throw std::runtime_error("Invalid or incomplete transfer. Check the city, version and entire save code.");};
    if(line.size()>800000) invalid();
    std::istringstream in(line);
    Settings s{};
    s.portable=true;
    std::string magic,city;
    if(!(in>>magic>>city>>s.seed>>s.seats>>s.humanFaction>>s.hallsToWin>>s.forcedStyle>>s.newLeader
          >>s.spectator>>s.connectedFortify>>s.difficulty>>s.mission>>s.humans>>s.neutrals>>s.finalRound
          >>s.manual>>s.diplomacy>>s.conquest>>s.thirdLeader>>s.fog>>s.home>>s.homeTroops>>s.openingStars
          >>s.operation) || magic!="RC17") invalid();
    for(auto& c:s.guests) if(!(in>>c)) invalid();
    unsigned count;
    if(!(in>>count) || count>50000 || count>line.size()/8) invalid();
    const Board* board=nullptr;
    for(const auto& b:boards) if(b.cityKey()==std::wstring(city.begin(),city.end())) board=&b;
    if(!board) invalid();
    auto match=std::make_unique<Match>(*board,rules,s);
    for(unsigned i=0;i<count;++i) {
        int order;
        Command c{};
        if(!(in>>order>>c.from>>c.to>>c.amount) || order<0 || order>int(Order::PlaceCommander)) invalid();
        c.order=Order(order);
        if(!match->apply(c)) invalid();
    }
    if(portableSave(*match)!=line) invalid();
    return match;
}
inline Settings weeklySettings(unsigned week) {
    auto s=presetSettings(3,week*1664525u+1013904223u,int(week%15));
    s.chooseLocal(0,int(week%15));
    s.operation=1+int(week%3);
    s.portable=true;
    s.seats=4;
    s.finalRound=15;
    return s;
}
