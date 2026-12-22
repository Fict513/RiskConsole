#include "match.h"
#include "campaign_data.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <numeric>
#include <stdexcept>
#ifndef RISK_MOBILE
#include <winrt/base.h>
#endif

namespace fs=std::filesystem;
int medalCount(MedalMask mask) {
    int count=0;
    for (;mask;mask&=mask-1) ++count;
    return count;
}
Settings missionSettings(int mission,int faction,int difficulty,unsigned seed) {
    if (mission<0 || mission>=missionCount) throw std::runtime_error("Unknown campaign mission");
    auto& m=missions[mission];
    Settings s{};
    s.mission=mission;s.humanFaction=faction;s.difficulty=difficulty;s.seed=seed;
    s.seats=m.seats;s.hallsToWin=m.halls;s.newLeader=false;s.diplomacy=(m.features&1u)!=0;
    return s;
}

void Settings::resizeLocal(int count) {
    humans=std::clamp(count,1,5);
    seats=std::max(seats,humans);
    for (int i=humans;i<5;++i) guests[i-1]=-1;
}
std::array<int,5> Settings::lineup() const {
    // Reserve explicit choices before filling AI and unassigned local seats.
    std::array<int,5> cards{{humanFaction+(thirdLeader?10:5*int(newLeader)),-1,-1,-1,-1}};
    unsigned used=1u<<humanFaction;
    for (int i=1;i<5;++i) {
        int card=guests[i-1];
        if (card==-1) continue;
        if (i>=humans || card<0 || card>=15 || (used&(1u<<(card%5))))
            throw std::runtime_error("Invalid or duplicate local faction");
        cards[i]=card;used|=1u<<(card%5);
    }
    for (int i=1;i<5;++i) if (cards[i]<0) {
        int f=(humanFaction+i)%5;
        while (used&(1u<<f)) f=(f+1)%5;
        cards[i]=f+5*(i%2);used|=1u<<f;
    }
    return cards;
}
void Settings::chooseLocal(int seat,int card) {
    if (seat<0 || seat>=humans || card<0 || card>=15) return;
    auto cards=lineup();
    for (int i=0;i<humans;++i) if (i!=seat && cards[i]%5==card%5) {
        cards[i]=cards[seat];
        break;
    }
    cards[seat]=card;
    humanFaction=cards[0]%5;thirdLeader=cards[0]>=10;newLeader=cards[0]>=5 && !thirdLeader;
    for (int i=1;i<humans;++i) guests[i-1]=cards[i];
}

void Match::initializeModes() {
    if (isCampaign()) {
        auto& m=missions[settings.mission];
        if (board.name!=m.city || board.art!=m.key || settings.seats!=m.seats ||
            settings.hallsToWin!=m.halls || settings.humans!=1 || settings.spectator ||
            settings.manual || settings.neutrals || settings.conquest || settings.finalRound ||
            settings.forcedStyle!=-1 || settings.newLeader || settings.thirdLeader || settings.home!=-1 || settings.operation || settings.openingStars || settings.homeTroops || settings.connectedFortify ||
            settings.diplomacy!=bool(m.features&1u))
            throw std::runtime_error("Campaign rules do not match this mission");
        // Separate deterministic seating from the combat generator.
        std::mt19937 pick(settings.seed^0x9ab5d347u);
        hero=m.first?0:1+int(pick()%unsigned(m.seats-1));
        std::vector<int> roster;
        int chosen=-1;
        for (int i=0;i<m.choices;++i) {
            if (m.factions[i]==settings.humanFaction) chosen=i;
            else roster.push_back(i);
        }
        if (chosen<0) throw std::runtime_error("Unavailable campaign faction");
        if(settings.portable) dealPortable(roster,pick);
        else std::shuffle(roster.begin(),roster.end(),pick);
        for (int p=0;p<m.seats;++p) {
            auto& who=players[p];
            int entry=chosen;
            if (p!=hero) {entry=roster.back();roster.pop_back();}
            who.human=p==hero;who.faction=m.factions[entry];who.alternate=false;
            who.style=Style(m.styles[entry]<0?int(pick()%3u):m.styles[entry]);
        }
    }
    if (settings.manual) {
        for (auto& tile:cells) {tile.owner=-1;tile.troops=0;}
        for (auto& p:players) p.commander=-1;
        current=0;phase=Phase::Claim;
        message=L"Choose a free district.";
    } else startTurn(0);
}

unsigned Match::color(int side) const {
    static const unsigned shades[]={0x84929e,0x988a7e,0x637885};
    return side<0?0x586d78:neutral(side)?shades[side-settings.seats]:factions[players[side].faction].color;
}
bool Match::facilityEnabled(int type) const {
    return type>=1 && type<=3 && (!isCampaign() || (missions[settings.mission].features&(1u<<type)));
}
bool Match::mayAddNeutral(int district) const {
    if (phase!=Phase::Neutral || !draft || !valid(district)) return false;
    auto& tile=cells[district];
    return neutral(tile.owner) && tile.troops<8 && (neutralSide<0 || neutralSide==tile.owner);
}
void Match::placement(Command c) {
    if (phase==Phase::Neutral) {
        if (c.order==Order::AddNeutral) {
            neutralSide=cells[c.to].owner;cells[c.to].troops+=c.amount;draft-=c.amount;
            message=L"Neutral garrison reinforced.";
            for (int i=0;i<int(cells.size());++i) if (mayAddNeutral(i)) return;
        }
        neutralSide=-1;phase=Phase::Draft;draft=reinforcements(current);findHall();
        message=sideName(current)+L" receives "+std::to_wstring(draft)+L" troops.";
        return;
    }
    static constexpr int forces[]={0,0,40,35,30,25};
    if (phase==Phase::Claim) {
        cells[c.to].owner=current;cells[c.to].troops=1;
        current=(current+1)%settings.seats;
        if (owned(-1)) {message=L"Choose a free district.";return;}
        current=0;phase=Phase::Placement;
    } else if (phase==Phase::Placement) {
        cells[c.to].troops+=c.amount;draft-=c.amount;
        if (!draft) {phase=Phase::CommandPost;message=L"Choose a friendly district for your commander.";}
        return;
    } else {
        players[current].commander=c.to;
        if (++current==settings.seats) {startTurn(0);return;}
        phase=Phase::Placement;
    }
    draft=forces[settings.seats]-owned(current);
    message=L"Place your starting force, then choose your commander's position.";
}
Command Match::decidePlacement() const {
    int at=-1;
    double best=-1e9;
    for (int i=0;i<int(cells.size());++i) {
        const auto& tile=cells[i];
        const auto& d=board.districts[i];
        double value=0;
        if (phase==Phase::Claim) {
            if (tile.owner>=0) continue;
            value=4.*regionOwned(d.region,current)+double(board.regions[d.region].bonus)/regionCount(d.region);
            for (auto edge:d.links) if (!edge.ghost)
                value+=cells[edge.to].owner==current?2.:cells[edge.to].owner==-1?.35:0.;
        } else if (phase==Phase::CommandPost) {
            if (tile.owner!=current) continue;
            value=tile.troops+(pressure(i,current)?2.:0.);
        } else if (phase==Phase::Placement) {
            if (tile.owner!=current) continue;
            value=2.*pressure(i,current)+d.links.size()-.85*tile.troops;
        } else {
            if (!mayAddNeutral(i)) continue;
            for (auto edge:d.links) if (!edge.ghost && !neutral(cells[edge.to].owner))
                value+=cells[edge.to].owner==current?-1.:1.;
            value-=tile.troops*.22;
        }
        if (value>best) {at=i;best=value;}
    }
    if (phase==Phase::Claim) return {Order::Claim,-1,at};
    if (phase==Phase::Placement) return {Order::Deploy,-1,at,std::min(3,draft)};
    if (phase==Phase::CommandPost) return {Order::PlaceCommander,-1,at};
    return at<0 || best<0?Command{Order::EndPhase}:Command{Order::AddNeutral,-1,at,1};
}

const Treaty* Match::agreement(int a,int b) const {
    for (const auto& t:treaties) if ((t.from==a && t.to==b) || (t.from==b && t.to==a)) return &t;
    return nullptr;
}
bool Match::canOffer(int side) const {
    return settings.diplomacy && !offered && phase==Phase::Fortify && pendingRegion<0 &&
           side>=0 && side<settings.seats && side!=current && owned(side)>0 &&
           players[current].stars>0 && !agreement(current,side);
}
void Match::finishOffer(int victim) {
    for (auto i=treaties.begin();i!=treaties.end();++i) {
        const auto& t=*i;
        if (!((t.from==current && t.to==victim) || (t.to==current && t.from==victim))) continue;
        // A broken agreement pays the party that did not breach it.
        players[victim].stars+=t.stars;
        if (isCampaign()) {
            if (current==hero) {++stats.broken;if (t.to==hero) ++stats.failed;}
            else if (t.to==hero) ++stats.honored;
        }
        treaties.erase(i);
        return;
    }
}
void Match::settleOffers(int side) {
    for (auto i=treaties.begin();i!=treaties.end();) {
        bool eliminated=!owned(i->from) || !owned(i->to);
        if (eliminated || (i->from==side && round>=i->ends)) {
            if (owned(i->to)) {
                players[i->to].stars+=i->stars;
                if (isCampaign() && i->to==hero) ++stats.honored;
            } else if (owned(i->from)) players[i->from].stars+=i->stars;
            i=treaties.erase(i);
        } else ++i;
    }
}
bool Match::cardVictory() {
    if (!settings.finalRound || round<settings.finalRound) return false;
    std::pair<int,int> best{-1,-1};
    int leader=-1;
    for (int p=0;p<settings.seats;++p) {
        int troops=0;
        for (const auto& tile:cells) if (tile.owner==p) troops+=tile.troops;
        std::pair<int,int> score{owned(p),troops};
        if (score>best) {best=score;leader=p;cardWinners=1u<<p;}
        else if (score==best) cardWinners|=1u<<p;
    }
    winner=leader;current=winner;phase=Phase::Finished;armed=false;pendingRegion=-1;
    message=L"Ceasefire. "+std::to_wstring(best.first)+L" districts and "+std::to_wstring(best.second)+L" troops.";
    return true;
}

void Match::trackMission(int side,Command c,DistrictState old,bool commander) {
    if (side==hero) {
        if (c.order==Order::Roll && old.owner!=hero && cells[c.to].owner==hero) {
            ++stats.districts;++stats.capturedTurn;
            stats.maxCapture=std::max(stats.maxCapture,stats.capturedTurn);
            if (!owned(old.owner)) ++stats.eliminations;
            if (commander) stats.commanders|=1u<<old.owner;
            if (old.facility!=Facility::None) ++stats.facilities;
            if (old.facility==Facility::Broadcast) ++stats.towers;
            if (old.facility==Facility::Military || old.facility==Facility::Missile) ++stats.bases;
        }
        if (c.order==Order::PlaceHall) {
            ++stats.built;stats.regions|=1u<<board.districts[c.to].region;
        }
        if (c.order==Order::Trade) {
            stats.spent+=c.amount;stats.spentTurn+=c.amount;
            stats.maxSpent=std::max(stats.maxSpent,stats.spentTurn);
        }
        if (c.order==Order::Build && c.amount==int(Facility::Broadcast)) ++stats.forts;
        if (c.order==Order::Fire) stats.hits+=old.troops-cells[c.to].troops;
        if (c.order==Order::Outlaw) stats.outlaws|=1u<<c.to;
    }
    evaluateGoals();
}
void Match::evaluateGoals() {
    if (!isCampaign()) return;
    const auto& mission=missions[settings.mission];
    const bool won=winner==hero;
    const bool regions=mission.regions && (stats.regions&mission.regions)==mission.regions;
    auto award=[&](bool a,bool b,bool c,bool d) {
        stats.medals|=unsigned(won)|(unsigned(a)<<1)|(unsigned(b)<<2)|(unsigned(c)<<3)|(unsigned(d)<<4);
    };
    switch (settings.mission) {
    case 0:award(stats.eliminations>=1,medalCount(stats.outlaws)>=2,regions,stats.commanders!=0);break;
    case 1:award(stats.broken>=2,stats.bounties>=1,regions,won && stats.received>0 && !stats.failed);break;
    case 2:award(stats.eliminations>=2,stats.bases>=1,stats.hits>=10,medalCount(stats.commanders)==mission.seats-1);break;
    case 3:award(stats.towers>=1,stats.maxSpent>=20,stats.forts>=4,regions);break;
    case 5:award(stats.districts>=5,stats.commanders!=0,regions,won && !stats.spent);break;
    case 6:award(stats.maxCapture>=4,stats.eliminations>=1,stats.forts>=2,won && round<=12);break;
    case 7:award(stats.built>=2,stats.maxCapture>=3,stats.commanders!=0,won && round<=14);break;
    case 8:award(stats.spent>=5,stats.forts>=1,stats.hits>=3,stats.eliminations>=1);break;
    case 9:award(stats.districts>=8,stats.bounties>=1,stats.facilities>=1,won && !stats.broken);break;
    case 10:award(stats.maxCapture>=5,medalCount(stats.commanders)>=2,stats.built>=2,won && !stats.spent);break;
    case 11:award(stats.eliminations>=2,stats.maxSpent>=6,stats.districts>=12,won && round<=16);break;
    case 4:award(stats.maxCapture>=10,stats.facilities>=5,won && !stats.spent,won && !stats.built);break;
    }
}
void MissionStats::append(std::ostream& stream) const {
    for (auto n:{districts,bases,towers,facilities,commanders,eliminations,hits,outlaws,regions,built,medals,
                 broken,honored,bounties,capturedTurn,spentTurn,spent,maxCapture,maxSpent,forts,received,failed}) stream<<' '<<n;
}

// The mobile shell stores progress alongside its local match journal.
#ifndef RISK_MOBILE
fs::path progressPath(const fs::path& slot) {
    return slot.parent_path()/(slot.stem().wstring()+L"-campaign.medals");
}
fs::path missionPath(const fs::path& slot,int mission) {
    return slot.parent_path()/(slot.stem().wstring()+L"-campaign-"+std::to_wstring(mission+1)+L".sav");
}
namespace {
constexpr MedalMask allMedals=(1ull<<(missionCount*5))-1;
unsigned progressCheck(MedalMask mask) {
    // The upper bits are zero on all legacy records.
    unsigned n=unsigned(mask)^unsigned(mask>>32)*0x9e3779b9u;
    return (n^0xc1f95137u)*2654435761u;}
bool readProgress(const fs::path& path,MedalMask& flags) {
    std::ifstream in(path,std::ios::binary);
    std::string magic;
    MedalMask mask=0;
    unsigned check=0;
    if (!(in>>magic>>mask>>check) || magic!="RISK-MEDALS-1" || mask>allMedals || check!=progressCheck(mask)) return false;
    in>>std::ws;
    if (!in.eof()) return false;
    flags|=mask;
    return true;
}
}
MedalMask loadProgress(const fs::path& slot) {
    auto path=progressPath(slot);
    MedalMask flags=0;
    readProgress(path,flags);
    readProgress(path.wstring()+L".bak",flags);
    return flags;
}
MedalMask mergeProgress(const fs::path& slot,MedalMask medals) {
    auto path=progressPath(slot);
    if (!path.parent_path().empty()) fs::create_directories(path.parent_path());
    MedalMask combined=loadProgress(slot)|(medals&allMedals);
    for (auto target:{path,fs::path(path.wstring()+L".bak")}) {
        MedalMask old=0;
        if (readProgress(target,old) && old==combined) continue;
        auto tmp=target.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
        try {
            std::ofstream out(fs::path(tmp),std::ios::binary);
            out.exceptions(std::ios::badbit|std::ios::failbit);
            out<<"RISK-MEDALS-1 "<<combined<<" "<<progressCheck(combined)<<"\n";
            out.close();
            if (!MoveFileExW(tmp.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH|MOVEFILE_REPLACE_EXISTING))
                throw std::runtime_error("Windows could not replace the medal record. Close any program using it and retry. Error " + std::to_string(GetLastError()));
        } catch (...) {std::error_code ec;fs::remove(tmp,ec);throw;}
    }
    return combined;
}
#endif
