#include "seat.h"
#include "seat_json.h"
#include <algorithm>

namespace seat {
namespace {
std::string id(const Board& board,int index) {
    if(index<0 || size_t(index)>=board.districts.size())return "null";
    return quotedText(board.districts[index].id);
}
std::string playerId(int index){return index<0?"null":std::to_string(index+1);}
std::string cellInfo(const Match& g,int i) {
    auto& c=g.cells[i];
    Object cell;
    cell.raw("id",id(g.board,i)).raw("owner",playerId(c.owner)).num("troops",c.troops);
    if(c.hall)cell.flag("hall",true);
    if(c.shield)cell.num("shield",c.shield);
    if(c.facility!=Facility::None)cell.num("facility",int(c.facility));
    if(c.fired)cell.flag("fired",true);
    return cell.str();
}
std::string playerInfo(const Match& g,int i) {
    auto& p=g.players[i];
    Object row;
    row.num("seat",i+1).text("side",g.sideName(i)).num("districts",g.owned(i)).num("halls",g.halls(i));
    if(g.neutral(i))row.flag("neutral",true);
    else row.text("leader",g.leaderName(i)).text("power",g.abilityName(i)).text("style",styleName(p.style))
        .raw("commander",id(g.board,p.commander)).num("stars",p.stars).num("bounty_captures",g.bounty(i));
    return row.str();
}
std::string agreements(const Match& g) {
    Array rows;
    for(auto& p:g.treaties)
        rows.push(Object{}.num("from",p.from+1).num("to",p.to+1).num("stars",p.stars).num("ends",p.ends).str());
    return rows.str();
}
std::string winners(const Match& g) {
    Array rows;
    for(int i=0;i<g.settings.seats;++i)
        if(i==g.winner || (g.cardWinners&(1u<<i)))rows.push(playerId(i));
    return rows.str();
}
void status(Object& out,const Match& g) {
    out.num("tick",g.orders().size()).num("round",g.round).text("phase",phaseName(g.phase))
       .raw("active",playerId(g.winner<0?g.current:-1)).num("draft",g.draft).raw("winners",winners(g));
    out.raw("pending_hall",g.pendingRegion<0?"null":quotedText(g.board.regions[g.pendingRegion].name))
       .raw("mayor",playerId(g.mayor)).raw("outlaw",playerId(g.outlaw))
       .flag("armed",g.armed).num("charges",g.powerCharges).flag("captured",g.captured)
       .flag("fortified",g.fortified).flag("airlifted",g.airlifted).flag("offered",g.offered)
       .raw("neutral",playerId(g.neutralSide)).raw("agreements",agreements(g));
    if(g.coverRemaining())out.raw("cover_target",id(g.board,g.coverTarget())).num("cover_remaining",g.coverRemaining());
    if(g.occupationMinimum && g.winner<0)
        out.raw("occupation",Object{}.raw("from",id(g.board,g.lastFrom)).raw("to",id(g.board,g.lastTo))
            .num("minimum",g.occupationMinimum).str());
    if(g.isCampaign())out.num("mission",g.settings.mission+1).num("hero",g.hero+1).num("medals",g.stats.medals);
}
struct Before {
    int side;
    std::vector<DistrictState> cells;
    std::vector<Player> players;
    explicit Before(const Match& g):side(g.current),cells(g.cells),players(g.players){}
};
std::string result(const Match& g,const Before& old,Command command) {
    // Include changed districts (including donors and fired flags), gains,
    // eliminations and the resulting turn, even across a council handoff.
    Object event;
    event.num("seat",old.side+1).raw("order",encodeOrder(g.board,command));
    status(event,g);
    Array changes,players;
    for(int i=0;i<int(g.cells.size());++i){
        auto& a=old.cells[i];auto& b=g.cells[i];
        if(a.troops!=b.troops || a.owner!=b.owner || a.shield!=b.shield || a.hall!=b.hall ||
           a.facility!=b.facility || a.fired!=b.fired)changes.push(cellInfo(g,i));
    }
    for(int i=0;i<int(g.players.size());++i){
        auto& p=old.players[i];
        if(p.stars!=g.players[i].stars || p.commander!=g.players[i].commander)
            players.push(Object{}.num("seat",i+1).num("stars",g.players[i].stars)
                .raw("commander",id(g.board,g.players[i].commander)).str());
    }
    event.raw("districts",changes.str()).raw("players",players.str())
        .num("star_delta",g.players[old.side].stars-old.players[old.side].stars).text("summary",g.message);
    if(command.order==Order::Roll){
        Array attack,defense;
        for(int n:g.rolledAttack)if(n)attack.push(std::to_string(n));
        for(int n:g.rolledDefense)if(n)defense.push(std::to_string(n));
        event.raw("attack_dice",attack.str()).raw("defense_dice",defense.str())
            .flag("captured_target",g.cells[command.to].owner==old.side);
    }
    return event.str();
}
}

std::string view(const Match& g,int seat) {
    Object out;
    out.num("seat",seat+1).text("city",g.board.name).num("difficulty",g.settings.difficulty)
        .num("halls_to_win",g.settings.hallsToWin).flag("conquest",g.settings.conquest)
        .num("final_round",g.settings.finalRound).flag("negotiations",g.settings.diplomacy)
        .flag("connected_fortify",g.settings.connectedFortify);
    status(out,g);
    Array players,cells;
    for(int i=0;i<int(g.players.size());++i)players.push(playerInfo(g,i));
    for(int i=0;i<int(g.cells.size());++i)cells.push(cellInfo(g,i));
    return out.raw("players",players.str()).raw("districts",cells.str()).str();
}

std::string mapInfo(const Match& g) {
    Array districts,regions,buildings,trades,commanders;
    for(auto& r:g.board.regions)regions.push(Object{}.text("name",r.name).num("bonus",r.bonus).str());
    for(const auto& d:g.board.districts){
        Array links;
        for(auto link:d.links)if(!link.ghost)links.push(id(g.board,int(link.to)));
        districts.push(Object{}.text("id",d.id).text("name",d.name).text("region",g.board.regions[d.region].name)
            .raw("links",links.str()).str());
    }
    for(int k=1;k<=3;++k)buildings.push(Object{}.num("facility",k).text("name",facilityName(Facility(k)))
        .flag("enabled",g.facilityEnabled(k)).num("stars",g.rules.facilityCosts[k]).str());
    for(int n:g.rules.starTrades)trades.push(std::to_string(n));
    for(int i=0;i<g.settings.seats;++i)commanders.push(Object{}.num("seat",i+1)
        .text("power",g.abilityName(i)).text("effect",powerHelp(g.players[i].faction,g.players[i].alternate)).str());
    Object out;
    if(g.isCampaign()){
        Array goals;
        for(auto text:missions[g.settings.mission].goals)goals.push(quotedText(text));
        out.raw("goals",goals.str());
    }
    return out.text("city",g.board.name).raw("regions",regions.str()).raw("districts",districts.str())
        .raw("facilities",buildings.str()).raw("troops_per_trade",trades.str()).raw("powers",commanders.str()).str();
}

std::string encodeOrder(const Board& board,Command c) {
    auto spec=orderSpec(c.order);
    if(!spec)throw std::invalid_argument("Unknown order");
    Object out;
    out.text("type",spec->type);
    if(spec->from){
        if(c.order==Order::Offer)out.num(spec->from,c.from);
        else out.raw(spec->from,id(board,c.from));
    }
    if(spec->to){
        if(c.order==Order::Offer || c.order==Order::Outlaw)out.num(spec->to,static_cast<long long>(c.to)+1);
        else out.raw(spec->to,id(board,c.to));
    }
    if(spec->amount)out.num(spec->amount,c.amount);
    return out.str();
}
std::string legal(const Match& g,int seat) {
    Array options;
    for(auto& choice:g.legalOrders(seat)){
        Command c=choice.command;
        Object item;
        item.raw("order",encodeOrder(g.board,c));
        if(choice.maximum>c.amount){
            item.text("field",orderSpec(c.order)->amount).num("min",c.amount).num("max",choice.maximum);
            if(choice.except>=c.amount && choice.except<=choice.maximum)item.num("except",choice.except);
        }
        options.push(item.str());
    }
    return options.str();
}

std::string rejection(const Match& g,int seat,Command c,OrderCheck check) {
    Object detail;
    detail.num("seat",seat+1).raw("active",playerId(g.winner<0?g.current:-1)).text("phase",phaseName(g.phase))
        .text("hint",check.explanation());
    if(orderSpec(c.order))detail.raw("order",encodeOrder(g.board,c));
    if(check.error==Rejection::NeedsStars)detail.num("need",check.low).num("have",check.high);
    if(check.error==Rejection::BadAmount || check.error==Rejection::BadTerm){
        detail.text("field",check.error==Rejection::BadTerm?"rounds":orderSpec(c.order)->amount)
            .num("min",check.low).num("max",check.high);
        if(check.except>=0)detail.num("except",check.except);
    }
    if(check.error==Rejection::UnspentDraft)detail.num("draft",g.draft);
    if(g.pendingRegion>=0)detail.text("region",g.board.regions[g.pendingRegion].name);
    return Object{}.text("code",check.code()).raw("detail",detail.str()).str();
}

std::string preview(const Match& g,int seat,Command c) {
    auto check=g.validate(seat,c);
    if(!check)return rejection(g,seat,c,check);
    if(c.order!=Order::Roll && c.order!=Order::Fire){
        Match copy(g);
        Before old(g);
        if(!copy.submit(seat,c))throw std::logic_error("Preview did not pass validation");
        return Object{}.text("kind","exact").raw("event",result(copy,old,c)).str();
    }
    // Never run a random action on a clone of the real dice stream.
    Object forecast;
    int victim=g.cells[c.to].owner;
    auto agreement=g.agreement(seat,victim);
    forecast.text("kind","distribution").raw("order",encodeOrder(g.board,c))
        .num("breach_stars",agreement?agreement->stars:0);
    if(c.order==Order::Fire){
        Array damage;
        for(int face=1;face<=6;++face)damage.push(std::to_string(Match::strikeLoss(face,g.cells[c.to].troops)));
        return forecast.num("malfunction",1./6).num("source_loss_on_malfunction",int(g.cells[c.from].troops>1))
            .raw("target_loss_by_face",damage.str()).num("star_cost",0).str();
    }
    auto f=g.forecast(c.from,c.to,c.amount,false);
    auto& actor=g.players[seat];
    bool powered=g.armed && actor.commander==c.from && !f.blocked;
    int available=f.blocked?0:g.cells[c.from].troops-1+f.bonus;
    int minAvailable=available-int(powered && !actor.alternate && actor.faction==4);
    return forecast.num("star_cost",int(powered && actor.alternate && actor.faction==0))
        .num("attack_dice_min",std::min(minAvailable,c.amount)).num("attack_dice_max",std::min(available,c.amount))
        .flag("blocked",f.blocked).flag("consumes_power",powered).num("reinforcements",f.bonus)
        .num("capture",f.capture).num("hit",f.hit).num("expected_lost",f.lost).num("expected_dealt",f.dealt).str();
}
std::string submit(Match& g,int seat,Command c) {
    Before old(g);
    auto check=g.submit(seat,c);
    return check?result(g,old,c):rejection(g,seat,c,check);
}
}
