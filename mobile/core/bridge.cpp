// The WebView owns the display and storage. Only Match accepts orders or rolls dice.
#include "game_data.h"
#include "transfer.h"
#include "seat_json.h"
#include <climits>
#include <iterator>
#include <memory>

namespace {
using mobile_data::boards;
using mobile_data::rules;
using seat::Array;
using seat::Object;
std::unique_ptr<Match> active;

// The caller copies the UTF-8 result before the next bridge call.
template<class Function> const char* respond(Function function) {
    static std::string result;
    try {
        result=function();
    } catch(const std::exception& e) {
        result=Object{}.text("error",e.what()).str();
    }
    return result.c_str();
}

Match& game() {
    if(!active)throw std::runtime_error("Start or resume a match first.");
    return *active;
}

int missionBoard(const Mission& mission) {
    for(int i=0;i<int(std::size(boards));++i)
        if(boards[i].art==mission.key && boards[i].name==mission.city)return i;
    throw std::runtime_error("Missing campaign city.");
}

template<class List> std::string numbers(const List& values) {
    Array out;
    for(int n:values)out.push(std::to_string(n));
    return out.str();
}

std::string catalog() {
    Array cards,chapters,badges;
    for (const auto* label:achievementNames) badges.push(seat::quotedText(label));
    for(int card=0;card<15;++card) {
        const auto& faction=factions[card%5];

        cards.push(Object{}.text("name",faction.name).num("color",faction.color)
            .text("leader",cardName(card))
            .text("ability",cardAbility(card))
            .text("help",cardHelp(card)).str());
    }
    for(const auto& mission:missions) {
        Array choices,goals;
        for(int i=0;i<mission.choices;++i)choices.push(std::to_string(mission.factions[i]));
        for(auto text:mission.goals)goals.push(seat::quotedText(text));
        chapters.push(Object{}.num("board",missionBoard(mission)).text("title",mission.title)
            .text("summary",mission.summary).num("seats",mission.seats).num("threshold",mission.threshold)
            .num("halls",mission.halls).num("features",mission.features)
            .raw("factions",choices.str()).raw("goals",goals.str()).str());
    }
    return Object{}.raw("achievements",badges.str()).raw("missions",chapters.str()).raw("cards",cards.str())
        .raw("starTrades",numbers(rules.starTrades)).raw("facilityCosts",numbers(rules.facilityCosts)).str();
}

Object commandInfo(Command c) {
    Object item;
    item.num("order",int(c.order)).num("from",c.from).num("to",c.to).num("amount",c.amount);
    return item;
}

std::string playerInfo(const Match& g,int seat) {
    const auto& p=g.players[seat];
    bool neutral=g.neutral(seat);
    int troops=0;
    for(const auto& cell:g.cells)if(cell.owner==seat)troops+=cell.troops;
    return Object{}.num("faction",neutral?-1:p.faction).flag("alternate",p.alternate).num("card",p.card())
        .flag("human",p.human).flag("neutral",neutral).num("style",neutral?-1:int(p.style))
        .text("name",g.sideName(seat)).text("leader",neutral?L"":g.leaderName(seat))
        .text("ability",neutral?L"":g.abilityName(seat)).text("help",neutral?L"":cardHelp(p.card()))
        .num("color",g.color(seat)).num("stars",p.stars).num("commander",g.visible(p.commander)?p.commander:-1)
        .num("owned",g.owned(seat)).num("halls",g.halls(seat)).num("troops",g.settings.fog && seat!=g.current && g.winner<0?-1:troops)
        .num("income",neutral || !troops?0:g.reinforcements(seat)).num("bounty",g.bounty(seat)).str();
}

std::string state(const Match& g) {
    Array players,cells,legal,treaties;
    for(int i=0;i<int(g.players.size());++i)players.push(playerInfo(g,i));
    for(int i=0;i<int(g.cells.size());++i) {
        const auto& cell=g.cells[i];
        bool seen=g.visible(i);
        cells.push(Object{}.num("owner",cell.owner).num("troops",seen?cell.troops:0)
            .flag("hidden",!seen).num("damage",seen?g.ruin.sites[i].strikes:0)
            .num("wrecks",seen?g.ruin.sites[i].wrecks:0)
            .num("shield",seen?cell.shield:0).flag("hall",cell.hall)
            .num("facility",seen?int(cell.facility):0).flag("fired",seen&&cell.fired).str());
    }
    for(const auto& choice:g.legalOrders(g.current))
        legal.push(commandInfo(choice.command).num("maximum",choice.maximum).num("except",choice.except).str());
    for(const auto& pact:g.treaties)
        treaties.push(Object{}.num("from",pact.from).num("to",pact.to)
            .num("stars",pact.stars).num("ends",pact.ends).str());
    const auto& s=g.settings;
    const auto& battle=g.lastClash;
    auto clash=Object{}.raw("district",numbers(battle.district)).raw("lost",numbers(battle.lost))
        .flag("missile",battle.base).flag("orbital",battle.orbital)
        .flag("critical",battle.critical).flag("blocked",battle.blocked).str();
    return Object{}.num("board",&g.board-boards).num("seed",s.seed).num("mission",s.mission)
        .num("seats",s.seats).num("difficulty",s.difficulty).num("hallsToWin",s.hallsToWin)
        .num("finalRound",s.finalRound).flag("conquest",s.conquest).flag("diplomacy",s.diplomacy)
        .flag("connectedFortify",s.connectedFortify).flag("manual",s.manual).flag("spectator",s.spectator)
        .num("tick",g.orders().size()).text("history",std::to_string(g.history)).raw("clash",clash)
        .flag("portable",s.portable).flag("fog",s.fog).num("operation",s.operation)
        .num("hero",g.hero).num("current",g.current).num("phase",int(g.phase)).text("phaseName",phaseName(g.phase))
        .num("round",g.round).num("draft",g.draft).num("winner",g.winner).num("cardWinners",g.cardWinners)
        .num("achievements",g.achievements()).flag("humanWon",g.humanWon()).num("medals",g.stats.medals).text("earnedMedals",std::to_string(g.earnedMedals()))
        .num("pendingRegion",g.pendingRegion).num("mayor",g.mayor).num("outlaw",g.outlaw)
        .num("powerCharges",g.powerCharges).flag("armed",g.armed).flag("captured",g.captured)
        .flag("fortified",g.fortified).flag("airlifted",g.airlifted).flag("offered",g.offered)
        .num("coverTarget",g.coverTarget()).num("coverRemaining",g.coverRemaining())
        .num("lastFrom",g.lastFrom).num("lastTo",g.lastTo).raw("rolledAttack",numbers(g.rolledAttack))
        .raw("rolledDefense",numbers(g.rolledDefense)).text("message",g.message)
        .raw("players",players.str()).raw("cells",cells.str()).raw("legal",legal.str()).raw("treaties",treaties.str()).str();
}

struct Setup {
    int board;
    unsigned seed;
    int seats,humans,card,difficulty,halls,mission,flags,neutrals,finalRound,style;
};

std::unique_ptr<Match> create(Setup start,bool portable=false,int home=-1,int troops=0,int stars=0,bool fog=false) {
    if(start.card<0 || start.card>=15 || start.mission< -1 || (start.flags&~31))
        throw std::invalid_argument("Invalid match options.");
    Settings s;
    if(start.mission>=0) {
        s=missionSettings(start.mission,start.card%5,start.difficulty,start.seed);
        start.board=missionBoard(missions[start.mission]);
    } else {
        s.seed=start.seed;
        s.seats=start.seats;
        s.humans=start.humans;
        s.humanFaction=start.card%5;
        s.chooseLocal(0,start.card);
        s.home=home;s.homeTroops=troops;s.openingStars=stars;
        s.difficulty=start.difficulty;
        s.hallsToWin=start.halls;
        s.connectedFortify=(start.flags&1)!=0;
        s.manual=(start.flags&2)!=0;
        s.diplomacy=(start.flags&4)!=0;
        s.conquest=(start.flags&8)!=0;
        s.spectator=(start.flags&16)!=0;
        s.neutrals=start.neutrals;
        s.finalRound=start.finalRound;
        s.forcedStyle=start.style;
    }
    s.portable=portable;s.fog=fog;
    if(start.board<0 || start.board>=int(std::size(boards)))throw std::invalid_argument("Unknown city.");
    return std::make_unique<Match>(boards[start.board],rules,s);
}

// Only replace the live match after a complete, successful replay.
std::string install(std::unique_ptr<Match> next) {
    auto snapshot=state(*next);
    active=std::move(next);
    return snapshot;
}

struct Journal {
    std::string_view input;
    bool empty() {
        input.remove_prefix(std::min(input.size(),input.find_first_not_of(" \t\n\r")));
        return input.empty();
    }
    int number(bool seed=false) {
        if(empty())throw std::invalid_argument("Incomplete saved match.");
        long long value;
        const char* end=input.data()+std::min(input.size(),input.find_first_of(" \t\n\r"));
        auto token=std::from_chars(input.data(),end,value);
        if(token.ec!=std::errc{} || token.ptr!=end || value<INT_MIN || value>(seed?1LL*UINT_MAX:INT_MAX))
            throw std::invalid_argument("Invalid saved match number.");
        input.remove_prefix(end-input.data());
        return int(value);
    }
};

std::string restore(const char* text) {
    if(text && std::string_view(text).substr(0,5)=="RC17 ") return install(portableLoad(text,boards,rules));
    Journal j{text?text:""};
    Setup start{j.number(),unsigned(j.number(true)),j.number(),j.number(),j.number(),j.number(),
                j.number(),j.number(),j.number(),j.number(),j.number(),j.number()};
    auto next=create(start);
    while(!j.empty()) {
        Command c{Order(j.number()),j.number(),j.number(),j.number()};
        if(!next->apply(c))throw std::invalid_argument("Invalid saved order "+std::to_string(next->orders().size()+1)+".");
    }
    return install(std::move(next));
}

std::string rejected(OrderCheck check) {
    return Object{}.text("error",check.explanation()).text("code",check.code()).str();
}
}

extern "C" {
const char* rc_preset(int mode,unsigned seed,int card,int board) {
    return respond([&]{
        auto s=presetSettings(mode,seed,card);
        std::array<long long,12> args{{mode==3?dailyBoard(seed):board,seed,s.seats,s.humans,
            s.lineup()[0],s.difficulty,s.hallsToWin,-1,
            s.connectedFortify+4*s.diplomacy+8*s.conquest,0,s.finalRound,s.forcedStyle}};
        return numbers(args);
    });
}
const char* rc_catalog() {return respond(catalog);}
const char* rc_state() {return respond([]{return state(game());});}

const char* rc_start(int board,int seed,int seats,int humans,int factionCard,int difficulty,
                     int halls,int mission,int flags,int neutrals,int finalRound,int style) {
    return respond([&]{
        return install(create({board,unsigned(seed),seats,humans,factionCard,difficulty,
                               halls,mission,flags,neutrals,finalRound,style}));
    });
}

const char* rc_begin(int board,int seed,int seats,int humans,int card,int difficulty,
                     int halls,int mission,int flags,int neutrals,int finalRound,int style,
                     int home,int troops,int stars,int fog) {
    return respond([&]{
        return install(create({board,unsigned(seed),seats,humans,card,difficulty,
            halls,mission,flags,neutrals,finalRound,style},true,home,troops,stars,fog!=0));
    });
}
const char* rc_week(unsigned week) {
    return respond([&]{return install(std::make_unique<Match>(boards[week%std::size(boards)],rules,weeklySettings(week)));});
}
const char* rc_portable() {
    return respond([]{return Object{}.text("text",portableSave(game())).str();});
}
const char* rc_restore(const char* journal) {
    return respond([&]{return restore(journal);});
}

const char* rc_play(int order,int from,int to,int amount) {
    return respond([&]{
        auto& g=game();
        auto check=g.submit(g.current,{Order(order),from,to,amount});
        return check?state(g):rejected(check);
    });
}

const char* rc_hint() {
    return respond([]{
        const auto& g=game();
        if(g.winner>=0)return rejected({Rejection::Finished});
        auto command=g.decide();
        auto check=g.validate(g.current,command);
        return check?commandInfo(command).str():rejected(check);
    });
}

const char* rc_forecast(int from,int to,int dice,int repeat,int armIfReady) {
    return respond([&]{
        const auto& g=game();
        auto check=g.validate(g.current,{Order::Roll,from,to,dice});
        if(!check)return rejected(check);
        auto f=g.forecast(from,to,dice,repeat!=0,armIfReady!=0);
        return Object{}.num("capture",f.capture).num("hit",f.hit).num("lost",f.lost).num("dealt",f.dealt)
            .num("bonus",f.bonus).flag("full",f.full).flag("blocked",f.blocked)
            .flag("protectedAttack",f.protectedAttack).str();
    });
}
}
