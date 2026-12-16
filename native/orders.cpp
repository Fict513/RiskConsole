#include "match.h"
#include <algorithm>
#include <iterator>

namespace {
// Keep the original numeric order identifiers stable for all saved games.
constexpr OrderSpec specs[]={
    {"deploy",nullptr,"to","amount"}, {"trade",nullptr,nullptr,"stars"},
    {"recruit",nullptr,"to",nullptr}, {"roll","from","to","dice_cap"},
    {"arm_power",nullptr,nullptr,nullptr}, {"move","from","to","amount"},
    {"end_phase",nullptr,nullptr,nullptr}, {"place_hall",nullptr,"to",nullptr},
    {"council_funds",nullptr,nullptr,nullptr}, {"outlaw",nullptr,"opponent",nullptr},
    {"build",nullptr,"to","facility"}, {"fire","from","to",nullptr},
    {"airlift","from","to","amount"}, {"occupy","from","to","amount"},
    {"claim",nullptr,"to",nullptr}, {"add_neutral",nullptr,"to","amount"},
    {"offer","rounds","opponent","stars"}, {"place_commander",nullptr,"to",nullptr}
};
static_assert(std::size(specs)==size_t(Order::PlaceCommander)+1);
struct Feedback {const char* code;const wchar_t* text;};
constexpr Feedback feedback[]={
    {"OK",L"Order ready."},
    {"FINISHED",L"This match has ended."},
    {"WRONG_SEAT",L"Wait for your turn."},
    {"UNKNOWN_ORDER",L"Choose a listed action."},
    {"UNEXPECTED_FIELD",L"Supply only the fields used by this action."},
    {"HALL_REQUIRED",L"Place the town hall in the completed borough first."},
    {"WRONG_PHASE",L"Choose an action from the current phase."},
    {"BAD_DISTRICT",L"Choose a district on this map."},
    {"WRONG_OWNER",L"Choose a highlighted district with the required owner."},
    {"WRONG_REGION",L"Choose a district in the completed borough."},
    {"BAD_AMOUNT",L"Choose a legal amount."},
    {"NEEDS_TROOPS",L"Use available troops and leave one behind when moving or attacking."},
    {"UNSPENT_DRAFT",L"Deploy the remaining troops before starting the attack phase."},
    {"NEEDS_STARS",L"You need more stars for this order."},
    {"COMMANDER_PRESENT",L"Your commander is already on the board."},
    {"POWER_UNAVAILABLE",L"Check the commander, charges and activation cost."},
    {"FACILITY_LOCKED",L"Choose a facility available in this match."},
    {"SITE_OCCUPIED",L"Choose a district without a facility or town hall."},
    {"NO_ROUTE",L"Choose another district on a legal route from your stack."},
    {"CANNOT_FIRE",L"Choose an unused base and a rival within two links."},
    {"CANNOT_AIRLIFT",L"The mayor can airlift once during Attack."},
    {"ALREADY_FORTIFIED",L"You already transferred troops this turn."},
    {"NO_CAPTURE",L"Redistribute only between the two districts of the latest capture."},
    {"BAD_OPPONENT",L"Choose a different active faction that still holds territory."},
    {"CANNOT_OFFER",L"Check negotiations, existing agreements and your offer this turn."},
    {"BAD_TERM",L"Choose a duration of one to three rounds."},
    {"CANNOT_ADD_NEUTRAL",L"Choose one neutral faction and a district with fewer than eight troops."}
};
static_assert(std::size(feedback)==size_t(Rejection::CannotAddNeutral)+1);
}

const OrderSpec* orderSpec(Order kind) {
    return size_t(kind)<std::size(specs)?&specs[size_t(kind)]:nullptr;
}
const char* OrderCheck::code() const {return feedback[size_t(error)].code;}
std::wstring OrderCheck::explanation() const {
    if(error==Rejection::BadAmount){
        auto text=L"Choose "+std::to_wstring(low);
        if(high!=low)text+=L" to "+std::to_wstring(high);
        if(except>=low && except<=high)text+=L", excluding "+std::to_wstring(except);
        return text+L".";
    }
    return feedback[size_t(error)].text;
}

OrderCheck Match::validate(int seat,Command c) const {
    using R=Rejection;
    if(winner>=0)return {R::Finished};
    if(seat!=current)return {R::WrongSeat};
    auto spec=orderSpec(c.order);
    if(!spec)return {R::UnknownOrder};
    if((!spec->from && c.from!=-1) || (!spec->to && c.to!=-1) || (!spec->amount && c.amount))
        return {R::UnexpectedField};
    if(pendingRegion>=0 && c.order!=Order::PlaceHall)return {R::HallRequired};
    const bool opponent=c.order==Order::Offer || c.order==Order::Outlaw;
    if((spec->from && c.order!=Order::Offer && !valid(c.from)) ||
       (spec->to && !opponent && !valid(c.to)))return {R::BadDistrict};
    const auto& p=players[current];
    auto owns=[&](int tile){return cells[tile].owner==current;};
    auto range=[&](int lo,int hi,int except=-1)->OrderCheck{
        if(hi<lo)return {R::NeedsTroops};
        bool ok=c.amount>=lo && c.amount<=hi && c.amount!=except;
        return {ok?R::None:R::BadAmount,lo,hi,except};
    };
    switch(c.order){
    case Order::Claim:
        if(phase!=Phase::Claim)return {R::WrongPhase};
        if(cells[c.to].owner!=-1)return {R::WrongOwner};
        break;
    case Order::PlaceCommander:
        if(phase!=Phase::CommandPost)return {R::WrongPhase};
        if(!owns(c.to))return {R::WrongOwner};
        break;
    case Order::AddNeutral:
        if(phase!=Phase::Neutral)return {R::WrongPhase};
        if(!mayAddNeutral(c.to))return {R::CannotAddNeutral};
        return range(1,std::min(draft,8-cells[c.to].troops));
    case Order::PlaceHall:
        if(pendingRegion<0)return {R::WrongPhase};
        if(!owns(c.to))return {R::WrongOwner};
        if(int(board.districts[c.to].region)!=pendingRegion)return {R::WrongRegion};
        break;
    case Order::Deploy:
        if(phase!=Phase::Draft && phase!=Phase::Placement)return {R::WrongPhase};
        if(!owns(c.to))return {R::WrongOwner};
        return range(1,draft);
    case Order::Trade:
        if(phase!=Phase::Draft)return {R::WrongPhase};
        if(!p.stars)return {R::NeedsStars,1,p.stars};
        return range(1,std::min(p.stars,10));
    case Order::Build:
        if(phase!=Phase::Draft)return {R::WrongPhase};
        if(!owns(c.to))return {R::WrongOwner};
        if(!facilityEnabled(c.amount))return {R::FacilityLocked};
        if(cells[c.to].hall || cells[c.to].facility!=Facility::None)return {R::SiteOccupied};
        if(p.stars<rules.facilityCosts[c.amount])return {R::NeedsStars,rules.facilityCosts[c.amount],p.stars};
        break;
    case Order::Recruit:
        if(phase!=Phase::Draft)return {R::WrongPhase};
        if(!owns(c.to))return {R::WrongOwner};
        if(p.commander>=0)return {R::CommanderPresent};
        if(p.stars<2)return {R::NeedsStars,2,p.stars};
        break;
    case Order::ArmPower:
        if(phase!=Phase::Attack)return {R::WrongPhase};
        if(!canArm())return {R::PowerUnavailable};
        break;
    case Order::Roll:
        if(phase!=Phase::Attack)return {R::WrongPhase};
        if(!owns(c.from) || owns(c.to))return {R::WrongOwner};
        if(!linked(c.from,c.to))return {R::NoRoute};
        if(cells[c.from].troops<2)return {R::NeedsTroops};
        // The saved value is the player's chosen dice limit. Abilities can
        // change the available attackers immediately before the actual roll.
        return range(1,3);
    case Order::Fire:
        if(phase!=Phase::Attack)return {R::WrongPhase};
        if(!mayFire(c.from,c.to))return {R::CannotFire};
        break;
    case Order::Airlift:
    case Order::Move:
        if(c.order==Order::Airlift){
            if(phase!=Phase::Attack)return {R::WrongPhase};
            if(mayor!=current || airlifted)return {R::CannotAirlift};
        }else{
            if(phase!=Phase::Fortify)return {R::WrongPhase};
            if(fortified)return {R::AlreadyFortified};
        }
        if(!owns(c.from) || !owns(c.to))return {R::WrongOwner};
        if(c.from==c.to || (c.order==Order::Move && !mayFortify(c.from,c.to)))return {R::NoRoute};
        return range(1,cells[c.from].troops-1);
    case Order::Occupy:
        if(phase!=Phase::Attack)return {R::WrongPhase};
        if(!occupationMinimum || c.from!=lastFrom || c.to!=lastTo)return {R::NoCapture};
        return range(occupationMinimum,cells[c.from].troops+cells[c.to].troops-1,cells[c.to].troops);
    case Order::EndPhase:
        if(phase==Phase::Draft && draft)return {R::UnspentDraft};
        if(phase!=Phase::Neutral && phase!=Phase::Draft && phase!=Phase::Attack && phase!=Phase::Fortify)
            return {R::WrongPhase};
        break;
    case Order::CouncilFunds:
        if(phase!=Phase::Council)return {R::WrongPhase};
        break;
    case Order::Outlaw:
    case Order::Offer:
        if(phase!=(c.order==Order::Offer?Phase::Fortify:Phase::Council))return {R::WrongPhase};
        if(c.to<0 || c.to>=settings.seats || c.to==current || !owned(c.to))return {R::BadOpponent};
        if(c.order==Order::Outlaw)break;
        if(c.from<1 || c.from>3)return {R::BadTerm,1,3};
        if(!p.stars)return {R::NeedsStars,1,p.stars};
        if(!canOffer(c.to))return {R::CannotOffer};
        return range(1,std::min(3,p.stars));
    }
    return {};
}

// Enumerate discrete targets, then ask the validator for their numeric bounds.
// An occupancy adjustment excludes the current split, a no-op in older saves.
std::vector<OrderChoice> Match::legalOrders(int seat) const {
    std::vector<OrderChoice> choices;
    if(current!=seat || winner>=0)return choices;
    auto add=[&](Command command){
        auto check=validate(seat,command);
        if(check)choices.push_back({command,std::max(check.high,command.amount),check.except});
    };
    if(pendingRegion>=0){
        for(int i=0;i<int(cells.size());++i)add({Order::PlaceHall,-1,i});
        return choices;
    }
    const int n=int(cells.size());
    switch(phase){
    case Phase::Claim:case Phase::CommandPost:case Phase::Neutral:
        for(int i=0;i<n;++i){
            if(phase==Phase::Claim)add({Order::Claim,-1,i});
            if(phase==Phase::CommandPost)add({Order::PlaceCommander,-1,i});
            if(phase==Phase::Neutral)add({Order::AddNeutral,-1,i,1});
        }
        break;
    case Phase::Placement:case Phase::Draft:
        for(int i=0;i<n;++i)if(cells[i].owner==current){
            add({Order::Deploy,-1,i,1});
            if(phase==Phase::Draft && players[current].stars){
                add({Order::Recruit,-1,i});
                for(int k=1;k<=3;++k)add({Order::Build,-1,i,k});
            }
        }
        add({Order::Trade,-1,-1,1});
        break;
    case Phase::Attack:
        add({Order::ArmPower});
        if(occupationMinimum)add({Order::Occupy,lastFrom,lastTo,occupationMinimum+int(cells[lastTo].troops==occupationMinimum)});
        for(int i=0;i<n;++i)if(cells[i].owner==current){
            if(cells[i].troops>1)for(auto edge:board.districts[i].links)
                if(!edge.ghost)add({Order::Roll,i,int(edge.to),1});
            if(cells[i].facility==Facility::Missile && !cells[i].fired)
                for(int j=0;j<n;++j)add({Order::Fire,i,j});
            if(mayor==current && !airlifted && cells[i].troops>1)
                for(int j=0;j<n;++j)add({Order::Airlift,i,j,1});
        }
        break;
    case Phase::Fortify:
        if(!fortified)for(int i=0;i<n;++i)if(cells[i].owner==current && cells[i].troops>1)
            for(int j=0;j<n;++j)if(cells[j].owner==current)add({Order::Move,i,j,1});
        if(settings.diplomacy)for(int i=0;i<settings.seats;++i)
            for(int k=1;k<=3;++k)add({Order::Offer,k,i,1});
        break;
    case Phase::Council:
        add({Order::CouncilFunds});
        for(int i=0;i<settings.seats;++i)add({Order::Outlaw,-1,i});
        break;
    case Phase::Finished:break;
    }
    add({Order::EndPhase});
    return choices;
}
