#include "match.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr int limit = 48;
struct Outcome { int lostA, lostD; double probability; };
using Transitions = std::vector<Outcome>;

Transitions rollOutcomes(int a, int d, bool leaderA, bool leaderD, bool hall,bool second=false,bool first=false) {
    int combos = 1;
    for (int i = 0; i < a + d; ++i) combos *= 6;
    int losses[3][3]{};
    for (int code = 0; code < combos; ++code) {
        int n = code;
        std::array<int, 3> aa{}, dd{};
        for (int i = 0; i < a; ++i) { aa[i] = n % 6 + 1; n /= 6; }
        for (int i = 0; i < d; ++i) { dd[i] = n % 6 + 1; n /= 6; }
        std::sort(aa.rbegin(), aa.rend()); std::sort(dd.rbegin(), dd.rend());
        aa[0] += leaderA+2*int(first); dd[0] += leaderD;
        if (second && a>=2) ++aa[1];
        int lost = 0, pairs = std::min(a, d);
        for (int i = 0; i < pairs; ++i) lost += aa[i] <= dd[i] + int(hall);
        ++losses[lost][pairs - lost];
    }
    Transitions out;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j)
        if (losses[i][j]) out.push_back({i, j, double(losses[i][j]) / combos});
    return out;
}

struct BattleTable {
    Odds values[8][limit + 1][limit + 1]{};
    Transitions distributions[24][4][3];
    BattleTable() {
        for (int flags = 0; flags < 24; ++flags) {
            auto& rolls=distributions[flags];
            for (int a = 1; a <= 3; ++a) for (int d = 1; d <= 2; ++d)
                rolls[a][d] = rollOutcomes(a, d, flags & 1, flags & 2, flags & 4,flags & 8,flags & 16);
            if (flags>=8) continue;
            for (int a = 1; a <= limit; ++a) {
                values[flags][a][0] = {1, double(a)};
                for (int d = 1; d <= limit; ++d) {
                    auto& result = values[flags][a][d];
                    for (auto o : rolls[std::min(3, a)][std::min(2, d)]) {
                        auto after = values[flags][a - o.lostA][d - o.lostD];
                        result.win += o.probability * after.win;
                        result.survivingAttackers += o.probability * after.survivingAttackers;
                    }
                }
            }
        }
    }
};
const BattleTable& battleTable() {
    static const BattleTable table;
    return table;
}
}

static Odds estimateBattle(int a,int d,int flags) {
    const auto& table=battleTable();
    if (a <= 0) return {};
    if (std::max(a, d) <= limit) return table.values[flags][a][d];
    double scale = double(std::max(a, d)) / limit;
    auto value = table.values[flags][std::max(1, int(std::round(a / scale)))][std::max(1, int(std::round(d / scale)))];
    value.survivingAttackers *= scale;
    return value;
}
Odds Match::battleOdds(int from, int to, int extra) const {
    int flags = int(players[cells[from].owner].commander == from) |
                (int(players[cells[to].owner].commander == to) << 1) |
                (int(cells[to].hall || cells[to].facility==Facility::Military) << 2);
    return estimateBattle(cells[from].troops+extra-1,cells[to].troops,flags);
}

Forecast Match::forecast(int from,int to,int dice,bool repeat,bool armIfReady) const {
    // Enumerate possible rolls without touching the match RNG. The AI's base
    // table remains separate because it estimates a full push with three dice.
    if (!valid(from) || !valid(to) || dice<1 || dice>3 || phase!=Phase::Attack ||
        !linked(from,to) || cells[from].owner!=current || cells[to].owner==current ||
        cells[from].troops<2 || pendingRegion>=0) return {};
    const auto& player=players[current];
    const auto& target=cells[to];
    const bool leading=player.commander==from;
    const bool leaderD=players[target.owner].commander==to;
    const bool fort=target.hall || target.facility==Facility::Military;
    const int power=leading && (armed || (armIfReady && canArm())) ? player.card() : -1;
    const int protection=power==3 ? 2 : (leading && antiAirTarget==to ? antiAirUses : 0);
    const int initial=cells[from].troops-1;
    const int defenders=target.troops;
    Forecast result;
    result.full=repeat && initial<=96 && defenders<=96;
    result.blocked=target.shield>0 && power!=13 && !result.full;
    result.protectedAttack=protection>0;
    if (result.blocked) return result;
    int bonus=power==5 ? 2 : power==10 ? 1 : power==14 ? 3 : 0;
    if (power==6) for (auto link:board.districts[from].links) {
        if (!link.ghost && cells[link.to].owner==current && cells[link.to].troops>1 && ++bonus==2) break;
    }
    result.bonus=bonus;
    const auto& table=battleTable();
    int flags=int(leading)+2*int(leaderD)+4*int(fort);
    auto outcomes=[&](int a,int d,int effect)->const Transitions& {
        int ad=std::min(a,dice),dd=effect==13?1:std::min(d,2);
        return table.distributions[flags+8*int(effect==9)+16*int(effect==11)][ad][dd];
    };
    // Continuation states have already spent the active ability. Each step
    // reduces one stack or consumes one protection charge, so no cycles exist.
    std::vector<Forecast> tail;
    const int width=defenders+1;
    const int height=initial+bonus+1;
    auto at=[&](int a,int d,int shield)->Forecast& {return tail[(shield*height+a)*width+d];};
    auto advance=[&](int a,int d,int shield,int effect) {
        Forecast f;
        if (!a) return f;
        for (auto roll:outcomes(a,d,effect)) {
            int lost=roll.lostA,used=0;
            if (lost==2 && shield>0) {lost=0;used=1;}
            if (effect==8) lost=std::max(0,lost-1);
            int dealt=std::min(d,roll.lostD*(effect==1 ? 2:1));
            Forecast next;
            if (result.full && a>lost && d>dealt) next=at(a-lost,d-dealt,shield-used);
            f.capture+=roll.probability*(dealt==d ? 1:next.capture);
            f.hit+=roll.probability*(dealt>0 ? 1:next.hit);
            f.lost+=roll.probability*(lost+next.lost);
            f.dealt+=roll.probability*(dealt+next.dealt);
        }
        return f;
    };
    if (result.full) {
        tail.resize((protection+1)*height*width);
        for (int q=0;q<=protection;++q)
            for (int a=1;a<height;++a) for (int d=1;d<width;++d) at(a,d,q)=advance(a,d,q,-1);
    }
    int faces=power==4 ? 6:1;
    for (int face=1;face<=faces;++face) {
        int cost=power==4 && face==1 ? 1:0;
        int hit=power==0 ? 3 : power==4 && face!=1 ? (face>3 ? 2:1) : 0;
        hit=std::min(hit,defenders-1);
        auto branch=advance(initial+bonus-cost,defenders-hit,protection,power);
        result.capture+=branch.capture/faces;
        result.hit+=(hit ? 1:branch.hit)/faces;
        result.lost+=(cost+branch.lost)/faces;
        result.dealt+=(hit+branch.dealt)/faces;
    }
    return result;
}

namespace {
// Price short routes using the visible garrisons. A continuation gets the
// estimated survivors conditional on a win and must leave a garrison behind.
// Neither the live match nor a copy of its dice generator is advanced.
struct Plan {
    const Match& g;
    int tier;
    int us;
    std::vector<int> missing;
    int held[5]{},territory[5]{};
    Plan(const Match& match,int level):g(match),tier(level),us(g.current) {
        if (tier<2) return;
        missing.resize(g.board.regions.size());
        for (size_t i=0;i<g.cells.size();++i) {
            const auto& c=g.cells[i];
            ++territory[c.owner];
            if (c.hall) ++held[c.owner];
            if (c.owner!=us) ++missing[g.board.districts[i].region];
        }
    }
    bool aboutToWin(int p) const {return !g.settings.conquest && held[p]+1>=g.settings.hallsToWin;}
    // Planning can discount an inactive border. The actual post-capture split
    // remains in Match::reserveAt so recorded v1–v3 orders still reproduce it.
    int pressure(int tile,int side,int ignore=-1) const {
        if (!g.settings.neutrals && (tier<2 || g.treaties.empty())) return g.pressure(tile,side,ignore);
        int danger=0;
        for (auto e:g.board.districts[tile].links) {
            auto& c=g.cells[e.to];
            if (e.ghost || int(e.to)==ignore || c.owner==side || g.neutral(c.owner)) continue;
            int force=std::max(1,c.troops-1);
            if (tier>=2 && g.agreement(side,c.owner) && !aboutToWin(c.owner)) force=std::max(1,force/3);
            danger=std::max(danger,force);
        }
        return danger;
    }
    int reserve(int tile,int side,int ignore=-1) const {
        int original=g.reserveAt(tile,side,ignore);
        if (!g.settings.neutrals && (tier<2 || g.treaties.empty())) return original;
        int active=pressure(tile,side,ignore);
        if (!active) return 1;
        int all=g.pressure(tile,side,ignore);
        return std::max(2,(original*active+all-1)/all);
    }
    double route(int start,int troops,bool leading,int depth,int previous=-1) const {
        if (depth<=0 || troops<=1) return 0;
        double best=0;
        for (auto e:g.board.districts[start].links) {
            int next=int(e.to);
            const auto& c=g.cells[next];
            if (e.ghost || next==previous || c.owner==us || g.agreement(us,c.owner)) continue;
            int flags=int(leading)+2*int(g.players[c.owner].commander==next)+4*int(c.hall || c.facility==Facility::Military);
            auto odds=estimateBattle(troops-1,c.troops,flags);
            if (odds.win<.32) continue;
            size_t r=g.board.districts[next].region;
            int left=missing[r]-int(g.board.districts[start].region==r)-
                     int(previous>=0 && g.board.districts[previous].region==r);
            bool completes=left==1;
            bool hall=c.hall || (completes && !g.regionHasHall(r));
            double value=1.2+1.2/std::max(1,left)+1.1*(c.facility==Facility::Broadcast);
            if (completes) value+=g.board.regions[r].bonus;
            if (hall) value+=aboutToWin(us)?16.:5.;
            if (c.hall && aboutToWin(c.owner)) value+=4.;
            int standing=int(std::round(odds.survivingAttackers/odds.win));
            int leave=std::min(reserve(start,us,next),std::max(1,troops-3));
            value+=.56*route(next,standing+1-leave,leading,depth-1,start);
            best=std::max(best,odds.win*value-.45*(troops-1-odds.survivingAttackers));
        }
        return best;
    }
    // Consider the most dangerous eligible reply, including commander and fort modifiers.
    double counter(int district,int ignore,int defenders,bool commander,bool futureHall=false) const {
        double risk=0;
        auto& tile=g.cells[district];
        bool fortified=tile.hall || futureHall || tile.facility==Facility::Military;
        for (auto e:g.board.districts[district].links) {
            int from=int(e.to);
            const auto& c=g.cells[from];
            if (e.ghost || from==ignore || c.owner==us || c.troops<=1 || g.neutral(c.owner)) continue;
            int flags=int(g.players[c.owner].commander==from)+2*int(commander)+4*int(fortified);
            auto odds=estimateBattle(c.troops-1,defenders,flags);
            double cost=(tile.hall || futureHall)?(aboutToWin(c.owner)?14.:4.):1.;
            if (g.agreement(us,c.owner) && !aboutToWin(c.owner)) cost*=.28;
            risk=std::max(risk,cost*odds.win);
        }
        return risk;
    }
};
}

Command Match::decideFor(int level) const {
    if (placing()) return decidePlacement();
    const auto& player = players[current];
    const bool opportunist=player.style==Style::Opportunistic;
    const bool strategist=player.style==Style::Strategic;
    // Reuse the established economic tuning. The two new policies evaluate
    // districts independently without changing the three original AI profiles.
    const int style = opportunist?2:strategist?0:int(player.style);
    const Profile& profile = rules.profiles[style];
    const Plan plan(*this,level);
    const bool advanced=level>=2,expert=level==3;
    const bool finalTurn=settings.finalRound && round==settings.finalRound;
    const bool lastToAct=finalTurn && std::none_of(cells.begin(),cells.end(),[&](const auto& c){
        return c.owner>current && !neutral(c.owner);
    });
    // When several fronts have grown into large opposing stacks, absolute
    // exposure can dwarf every objective. Concentrate on a viable crossing.
    // Include Normal custom matches. A saved game replays its recorded orders,
    // so new decisions can use the same endgame logic for all rule sets.
    const bool late=round>=20;
    // A few inconclusive rolls can hide a long stalemate. If an army is
    // pinned opposite another large garrison, price a different crossing
    // before committing another draft to the same fortifications.
    bool pinned=false;
    if (late && (phase==Phase::Draft || phase==Phase::Attack)) {
        for (int i=0;i<int(cells.size());++i)
            if (cells[i].owner==current && cells[i].troops>=32 && plan.pressure(i,current)>=24) {
                pinned=true;break;
            }
    }
    // After two full rotations with no engagement, look across the board
    // for an alternative front. Only past public actions enter this check.
    bool stalled=false;
    if (round>=8 && (phase==Phase::Draft || phase==Phase::Attack)) {
        int idle=0;
        for (auto it=orders().rbegin();it!=orders().rend();++it) {
            if (it->order==Order::Roll) break;
            if (it->order==Order::EndPhase && ++idle>=settings.seats*6) {stalled=true;break;}
        }
    }
    int bestFrom = -1, bestTo = -1, bestAmount = 0;
    double best = -std::numeric_limits<double>::infinity();
    if (pendingRegion >= 0) {
        for (int i = 0; i < int(cells.size()); ++i) if (int(board.districts[i].region) == pendingRegion) {
            double score = cells[i].troops - 1.7 * plan.pressure(i, current) + 0.15 * board.districts[i].links.size();
            if (advanced) score-=plan.counter(i,-1,cells[i].troops,i==player.commander,true)*1.5;
            if (score > best) {best = score; bestTo = i;}
        }
        return {Order::PlaceHall, -1, bestTo};
    }
    if (phase == Phase::Council) {
        for (int p = 0; p < settings.seats; ++p) if (p != current && owned(p)) {
            double score = 4 * halls(p) + 0.3 * owned(p) + 0.1 * players[p].stars;
            if (score > best) {best = score; bestTo = p;}
        }
        if (player.stars < (style == 2 ? 2 : 4) || bestTo < 0) return {Order::CouncilFunds};
        return {Order::Outlaw, -1, bestTo};
    }
    if (phase == Phase::Draft) {
        // There is no income after the ceasefire. Troop count breaks tied district totals.
        if (finalTurn && player.stars) return {Order::Trade,-1,-1,std::min(10,player.stars)};
        // A commander can wait when losing a town hall would give a rival victory.
        if (player.stars) for (int i=0;i<int(cells.size());++i) {
            if (cells[i].owner!=current || !cells[i].hall) continue;
            for (auto e:board.districts[i].links) {
                int rival=cells[e.to].owner;
                if (e.ghost || rival==current || settings.conquest || halls(rival)+1<settings.hallsToWin) continue;
                if (cells[e.to].troops>cells[i].troops+draft+1)
                    return {Order::Trade,-1,-1,std::min(player.stars,10)};
            }
        }
        if (player.commander < 0 && player.stars >= 2) {
            for (int i = 0; i < int(cells.size()); ++i) if (cells[i].owner == current) {
                double score = cells[i].troops + (plan.pressure(i, current) ? 5. : 0.);
                if (advanced && plan.pressure(i,current))
                    score+=.75*plan.route(i,cells[i].troops+draft,true,level-1);
                if (score > best) {best = score; bestTo = i;}
            }
            return {Order::Recruit, -1, bestTo};
        }
        bool urgent = false;
        int leadingEnemy=0;
        for(int p=0;p<int(players.size());++p) if(p!=current) leadingEnemy=std::max(leadingEnemy,owned(p));
        bool losingGround=owned(current)*4<leadingEnemy*3;
        for (int i = 0; i < int(cells.size()); ++i)
            if (cells[i].owner == current && cells[i].hall && plan.pressure(i, current) > cells[i].troops) urgent = true;
        if (settings.conquest && pinned) urgent=false;
        // Price the purchase against an immediate troop trade and against losing the building.
        if (player.stars>0 && !urgent && !(expert && (losingGround || plan.aboutToWin(current)))) {
            std::array<int,4> counts{};
            for (const auto& c:cells) if(c.owner==current) ++counts[int(c.facility)];
            double bestBuild=0;
            int site=-1, type=0;
            for(int i=0;i<int(cells.size());++i) {
                if(cells[i].owner!=current || cells[i].hall || cells[i].facility!=Facility::None) continue;
                int threat=plan.pressure(i,current);
                bool safe=threat<cells[i].troops || !threat;
                auto consider=[&](Facility facility,double value) {
                    if(value>bestBuild && mayBuild(i,facility)) {bestBuild=value;site=i;type=int(facility);}
                };
                if (safe && counts[int(Facility::Broadcast)] < 1+owned(current)/14 && (!losingGround || !threat))
                    consider(Facility::Broadcast,4.-.7*style-.6*threat+.08*cells[i].troops);
                if (losingGround && style==0) continue;
                if (threat>=3 && cells[i].troops>=2 && counts[int(Facility::Military)]<1+owned(current)/9)
                    consider(Facility::Military,2.8-.85*style+.2*std::min(6,threat)-.45*std::max(0,threat-cells[i].troops));
                if (safe && threat>=2 && counts[int(Facility::Missile)]<1+owned(current)/18)
                    consider(Facility::Missile,.55+style*.7+.26*std::min(9,threat));
            }
            if(bestBuild>2.1) return {Order::Build,-1,site,type};
        }
        const int tradeAt[] = {5, 4, 3};
        if (player.stars >= tradeAt[style] || (urgent && player.stars >= 1) || (losingGround && player.stars>=3))
            return {Order::Trade, -1, -1, std::min(10, player.stars)};
        if (!draft) return {Order::EndPhase};
        int amount = (late || stalled) && !urgent ? draft : std::min(draft, std::max(2, (draft + 1) / 2));
        const bool oneHallLeft=!settings.conquest && halls(current)+1>=settings.hallsToWin;
        for (int i = 0; i < int(cells.size()); ++i) if (cells[i].owner == current) {
            int danger = plan.pressure(i, current);
            double deficit = std::max(0, plan.reserve(i, current) - cells[i].troops);
            double opportunity = 0,opening=0;
            for (auto e : board.districts[i].links) if (!e.ghost && cells[e.to].owner != current) {
                if (advanced && agreement(current,cells[e.to].owner) && !(oneHallLeft && cells[e.to].hall)) continue;
                auto odds = battleOdds(i, int(e.to), amount);
                auto before = battleOdds(i, int(e.to));
                if (stalled || pinned) {
                    double flank=odds.win*(1.+(odds.win-before.win)+.35*cells[e.to].hall);
                    if (pinned && cells[e.to].troops<8 && odds.win>.7) flank+=.4;
                    opening=std::max(opening,flank);
                }
                size_t reg = board.districts[e.to].region;
                int missing=regionCount(reg)-regionOwned(reg,current);
                double gain=1. + 3.0*cells[e.to].hall + 2.2/missing;
                if(missing==1 || regionOwned(reg,cells[e.to].owner)==regionCount(reg)) gain+=board.regions[reg].bonus;
                if (oneHallLeft && (cells[e.to].hall || (missing==1 && !regionHasHall(reg))) && before.win<.94)
                    gain+=14;
                // Reward a route to a new hall while the district is still two captures away.
                if (missing==2 && !regionHasHall(reg) && !urgent)
                    gain+=.45*board.regions[reg].bonus;
                if (level==0) gain=1.+2.*cells[e.to].hall+1./missing;
                if (advanced && odds.win>.3) {
                    int survivors=int(std::round(odds.survivingAttackers/odds.win));
                    int reserved=std::min(plan.reserve(i,current,int(e.to)),std::max(1,survivors-2));
                    gain+=.55*plan.route(int(e.to),survivors+1-reserved,i==player.commander,level-1);
                    if (player.commander==i) gain+=.95;
                    if (plan.aboutToWin(cells[e.to].owner) && cells[e.to].hall) gain+=4.;
                }
                opportunity = std::max(opportunity, gain * (odds.win + 2.0 * (odds.win - before.win)));
            }
            size_t region=board.districts[i].region;
            bool protectsIncome=regionOwned(region,current)==regionCount(region);
            double strategic=cells[i].hall?3.1:protectsIncome?1.75:.58;
            if(!cells[i].hall && deficit>draft+2) strategic*=.3;
            double value = std::min(deficit,double(amount)) * (1.5-.35*style) * strategic
                         + opportunity*(1.+.13*profile.expansion);
            // A single defender on an exposed frontier has no margin. Reinforce
            // vulnerable approaches, especially when they protect an income district.
            if (cells[i].troops==1 && danger>=2 && danger<=draft+2)
                value+=(style==0?2.2:style==1?1.25:.6)*(protectsIncome?1.6:1.);
            if (danger) value += .5;
            if (strategist && danger && (cells[i].hall || protectsIncome)) value+=2.4;
            if (opportunist && opportunity>0) value+=std::min(3.,opportunity*.6);
            if (player.commander == i && danger) value += style==0 ? 1.15 : .65;
            if (advanced && danger && (cells[i].hall || protectsIncome)) {
                double saved=plan.counter(i,-1,cells[i].troops,player.commander==i)
                            -plan.counter(i,-1,cells[i].troops+amount,player.commander==i);
                value+=saved*(expert?2.4:1.5);
            }
            if (level==0) value=.65*value+.8*std::min(7,danger);
            if (late && !urgent && danger && cells[i].troops>=16)
                value+=std::min(24.,.4*cells[i].troops)+2.*(i==player.commander);
            if ((stalled || pinned) && (settings.conquest || !(cells[i].hall && danger>cells[i].troops)))
                value=.12*value+42.*opening;
            if (cells[i].hall && danger>cells[i].troops) {
                for (auto e:board.districts[i].links) if (!e.ghost && cells[e.to].owner!=current &&
                    !settings.conquest && halls(cells[e.to].owner)+1>=settings.hallsToWin) {value+=16;break;}
            }
            if (value > best) {best = value; bestTo = i;}
        }
        return {Order::Deploy, -1, bestTo, amount};
    }
    if (phase == Phase::Attack) {
        int mostDistricts=0;
        if (finalTurn) {
            for (int side=0;side<settings.seats;++side) if (side!=current) mostDistricts=std::max(mostDistricts,owned(side));
            if (lastToAct && owned(current)>mostDistricts) return {Order::EndPhase};
        }
        // Revisit the automatic occupation only once, using the same legal
        // minimum as the player's redistribution control.
        if (advanced && occupationMinimum>0 && !orders().empty() && orders().back().order!=Order::Occupy &&
            lastFrom>=0 && lastTo>=0 && cells[lastFrom].owner==current && cells[lastTo].owner==current) {
            int total=cells[lastFrom].troops+cells[lastTo].troops;
            bool front=plan.pressure(lastTo,current)>0;
            bool rear=plan.pressure(lastFrom,current)>0;
            auto cost=[&](int move) {
                int keep=total-move;
                double risk=plan.counter(lastFrom,lastTo,keep,player.commander==lastFrom)+
                            plan.counter(lastTo,lastFrom,move,player.commander==lastTo);
                if (rear && keep==1) risk+=.55;
                if (front && move==1) risk+=.55;
                if (front && move<4) risk+=.12*(4-move);
                if (!rear && keep>1) risk+=.4;
                return risk;
            };
            const int existing=cells[lastTo].troops;
            double bestCost=cost(existing)-.24;
            int chosen=existing;
            for (int move:{occupationMinimum,existing-1,existing+1,total/2,total-2,total-1}) {
                if (move<occupationMinimum || move>=total || move==existing) continue;
                double risk=cost(move);
                if (risk<bestCost) {bestCost=risk;chosen=move;}
            }
            if (chosen!=existing) return {Order::Occupy,lastFrom,lastTo,chosen};
        }
        int launcher=-1,target=-1;
        double strikeValue=0;
        for(int i=0;i<int(cells.size());++i) {
            if(cells[i].owner!=current || cells[i].facility!=Facility::Missile || cells[i].fired) continue;
            for(int j=0;j<int(cells.size());++j) {
                if(cells[j].troops<2 || !mayFire(i,j) || agreement(current,cells[j].owner)) continue;
                double value=std::min(4,cells[j].troops-1)+int(cells[j].hall)+.3*int(linked(i,j));
                if(value>strikeValue) {strikeValue=value;launcher=i;target=j;}
            }
        }
        if (launcher>=0 && strikeValue>=1.6-.15*style) return {Order::Fire,launcher,target};
        if (mayor==current && !airlifted) {
            int donor=-1,front=-1,available=0; double need=0;
            for(int i=0;i<int(cells.size());++i) {
                if(cells[i].owner!=current) continue;
                int danger=plan.pressure(i,current);
                if (!danger && cells[i].troops-1>available) {donor=i;available=cells[i].troops-1;}
                double score=plan.reserve(i,current)-cells[i].troops+2.*cells[i].hall+.25*danger;
                if (danger && score>need) {front=i;need=score;}
            }
            if(donor>=0 && front>=0) return {Order::Airlift,donor,front,available};
        }
        const double thresholds[] = {.78, .66, .53};
        int ourHalls=halls(current);
        for (int i = 0; i < int(cells.size()); ++i) if (cells[i].owner == current && cells[i].troops > 1) {
            for (auto e : board.districts[i].links) {
                int j = int(e.to);
                if (e.ghost || cells[j].owner == current) continue;
                size_t r = board.districts[j].region;
                int group = regionCount(r);
                int missing = group - regionOwned(r, current);
                bool newHall = missing == 1 && !regionHasHall(r);
                bool decisive = (!settings.conquest && (cells[j].hall || newHall) && ourHalls + 1 >= settings.hallsToWin) ||
                                owned(current) + 1 == int(cells.size());
                const int rivalHeat=settings.portable && !neutral(cells[j].owner)?grudges[current][cells[j].owner]:0;
                const bool betray=settings.portable && (opportunist || rivalHeat>=6) &&
                    (cells[j].hall || plan.aboutToWin(cells[j].owner));
                if (!decisive && agreement(current,cells[j].owner) && !betray) continue;
                auto odds = battleOdds(i, j);
                int bonus=0;
                if (level>0 && i==player.commander && (armed || canArm() || (antiAirUses && antiAirTarget==j))) {
                    auto f=forecast(i,j,3,true,true);
                    if (f.full) {
                        bonus=f.bonus;
                        odds={f.capture,std::max(0.,cells[i].troops-1.+bonus-f.lost)};
                    }
                }
                bool denyIncome=regionOwned(r,cells[j].owner)==group;
                bool denyLeader=!settings.conquest && cells[j].hall && halls(cells[j].owner)+1>=settings.hallsToWin;
                double threshold=thresholds[style]-(decisive?.25:denyLeader?.16:newHall?.12:denyIncome?.07:0.);
                if (!decisive && !denyLeader && !newHall && !captured && !plan.pressure(i,current,j) && plan.pressure(j,current,i)<=1) {
                    threshold-=style==0?.055:.025;
                    if (style==0) threshold=std::max(.70,threshold);
                }
                if (advanced) {
                    if (decisive) threshold=expert?.20:.32;
                    else if (missing<=2 || denyIncome || !captured) threshold-=expert?.12:.075;
                }
                const bool breakthrough=stalled || (late && (cells[i].troops>=24 || pinned) && !captured);
                if (breakthrough) threshold=std::min(threshold,.62-.045*style);
                bool leaderDistrict=finalTurn && !neutral(cells[j].owner) && owned(cells[j].owner)==mostDistricts;
                if (finalTurn && owned(current)<=mostDistricts) threshold=std::min(threshold,lastToAct?.11:.41);
                if (advanced && agreement(current,cells[j].owner) && !lastToAct) threshold=std::max(threshold,.69);
                if (odds.win < threshold) continue;
                double losses = std::max(0., cells[i].troops - 1. + bonus - odds.survivingAttackers);
                double survivors = odds.survivingAttackers / std::max(.01, odds.win);
                double value = 2.6 + .38 * profile.expansion + (captured ? 0. : 1.05)
                             + 3. / missing + (missing == 1 ? board.regions[r].bonus + 4. : 0.);
                if (cells[j].hall) value += 7. + (decisive ? 12. : 0.);
                if (cells[j].facility==Facility::Broadcast) value+=profile.income;
                if (cells[j].facility==Facility::Missile) value+=1.4;
                if (denyIncome) value += board.regions[r].bonus + profile.income;
                if (denyLeader) value+=6.;
                if (cells[j].owner == outlaw) value += 1.2;
                // Estimate both exposed positions after the occupation and price a plausible reply.
                int reserve = plan.reserve(i, current, j);
                double safeSource = std::min(double(reserve), std::max(1., survivors - 1.));
                double occupants = std::max(1., survivors + 1. - safeSource);
                double exposure = std::max(0., plan.pressure(j, current, i) - occupants)
                                + std::max(0., plan.pressure(i, current, j) - safeSource) * (cells[i].hall ? 1.8 : .6);
                // Avoid narrow occupations when a surviving neighbor can immediately take them back.
                if (!decisive && !newHall && !denyLeader && !cells[j].hall) {
                    if (occupants<1.8 && plan.pressure(j,current,i)>=2) exposure+=2.5;
                    if (safeSource<1.8 && plan.pressure(i,current,j)>=2) exposure+=2.;
                }
                // A stack can absorb losses, and eliminating an opposing stack changes the balance.
                double netLoss = std::max(0., losses - odds.win * .60 * cells[j].troops);
                double scale = 1. + .035 * std::max(0, cells[i].troops - 10);
                double score = odds.win * value - netLoss * (1.45 - .24 * style) / scale
                             - exposure * (.43 + .06 * profile.hallSafety) / scale - .18 * cells[j].shield;
                if (denyLeader) score+=odds.win*3.;
                if (level==0) {
                    // Easy evaluates only the immediate exchange and local objective.
                    score=odds.win*(3.+.4*style+2.*cells[j].hall+1./missing)-.73*losses/scale;
                } else if (advanced && !decisive) {
                    int hold=std::max(1,int(std::round(safeSource)));
                    int after=std::max(1,int(std::round(occupants)));
                    bool leading=player.commander==i;
                    double route=plan.route(j,after,leading,level-1);
                    double risk=plan.counter(i,j,hold,false)+plan.counter(j,i,after,leading,newHall);
                    score+=odds.win*(.65*route-risk*(style==0?1.05:style==1?.82:.59));
                    if (!newHall && !cells[j].hall && !denyIncome && !denyLeader && missing>1) {
                        // Leaving a newly captured district isolated is particularly
                        // expensive after this turn's capture star is already secured.
                        int thin=(hold<2 && plan.pressure(i,current,j)>0)+(after<2 && plan.pressure(j,current,i)>0);
                        double exposed=std::max(0.,risk-.32)+.6*thin;
                        score-=std::max(0.,exposed*(captured?2.8:1.65)-.32*route);
                    }
                    if (expert) {
                        int rival=cells[j].owner;
                        if (plan.territory[rival]==1) score+=odds.win*(4.+players[rival].stars);
                        if (plan.aboutToWin(rival) && (denyIncome || cells[j].hall)) score+=2.5*odds.win;
                        if (players[rival].commander==j) score+=1.7*odds.win;
                    }
                }
                if (!decisive && opportunist) {
                    // Seek exposed targets and eliminate weak rivals before they regroup.
                    score+=odds.win*((cells[j].troops==1?2.2:0.)+(players[cells[j].owner].commander==j?2.8:0.)
                        +(plan.territory[cells[j].owner]==1?4.:0.))-.55*losses;
                } else if (!decisive && strategist) {
                    score+=odds.win*(3./missing+(denyIncome?2.:0.)+(newHall||denyLeader?3.:0.))
                          -.28*exposure/scale;
                }
                if (finalTurn && !decisive) {
                    // A capture against the leader also removes a district from the opposing score.
                    score+=(leaderDistrict?7.:2.)*odds.win;
                    if (lastToAct && owned(current)<=mostDistricts)
                        score=odds.win*(leaderDistrict?2.:1.);
                }
                if (level>0) score+=odds.win*.29*rivalHeat;
                if (decisive) score = 80. * odds.win;
                if (attackRolls > profile.pathLength * 2 && !decisive) score -= 1.2;
                if (breakthrough) score=std::max(score,odds.win*(1.+.3*cells[j].hall)-.45*losses/cells[i].troops);
                if (score > best) {best = score; bestFrom = i; bestTo = j;}
            }
        }
        if (bestFrom < 0 || best <= 0) return {Order::EndPhase};
        if (bestFrom == player.commander && canArm()) {
            // Save single-use powers for a roll where the effect can matter.
            bool wasted=advanced && !player.third && !player.alternate && (player.faction==0 || player.faction==1) && cells[bestTo].troops==1;
            if (!wasted) return {Order::ArmPower};
        }
        return {Order::Roll, bestFrom, bestTo, 3};
    }
    if (phase==Phase::Fortify && settings.diplomacy && !offered && player.stars && !finalTurn) {
        int alive=0, partner=-1, priority=-1;
        bool firstOffer=settings.mission==1 && !stats.received;
        for (int p=0;p<settings.seats;++p) {
            if (owned(p)) ++alive;
            if (!canOffer(p)) continue;
            int score=owned(p)+4*halls(p)+(p==hero && firstOffer?100:0);
            if (advanced && !firstOffer) {
                // Buy breathing room along a contested border, never subsidize
                // a near winner or pay a distant player for an irrelevant pact.
                if (plan.aboutToWin(p)) continue;
                int risk=0;
                for (size_t i=0;i<cells.size();++i) if (cells[i].owner==current)
                    for (auto edge:board.districts[i].links) if (!edge.ghost && cells[edge.to].owner==p)
                        risk+=std::max(0,cells[edge.to].troops-cells[i].troops)+3*int(cells[i].hall);
                if (risk<2+style) continue;
                score=3*risk-owned(p)-halls(p)*3;
            }
            if(settings.portable && !firstOffer) {
                if(grudges[current][p]>=6) continue;
                for(int opponent=0;opponent<settings.seats;++opponent)
                    score+=std::min(grudges[current][opponent],grudges[p][opponent]);
                score-=grudges[current][p]*2;
            }
            if (partner<0 || score>priority) {partner=p;priority=score;}
        }
        if (partner>=0 && ((alive>2 && (round+current)%4==1) || (firstOffer && partner==hero)))
            return {Order::Offer,1+(round+current)%2,partner,1};
    }
    if (phase == Phase::Fortify && !fortified) {
        // Under adjacent fortification, move rear reserves toward a front over successive turns.
        std::vector<int> distance(cells.size(),int(cells.size()));
        std::vector<int> queue;
        for(int i=0;i<int(cells.size());++i) if(cells[i].owner==current && plan.pressure(i,current)) {
            queue.push_back(i);distance[i]=0;
        }
        for(size_t p=0;p<queue.size();++p) for(auto e:board.districts[queue[p]].links)
            if(!e.ghost && cells[e.to].owner==current && distance[e.to]>distance[queue[p]]+1) {
                distance[e.to]=distance[queue[p]]+1;queue.push_back(int(e.to));
            }
        for (int i = 0; i < int(cells.size()); ++i) if (cells[i].owner == current) {
            int available = cells[i].troops - plan.reserve(i, current);
            if (available <= 0) continue;
            for (int j = 0; j < int(cells.size()); ++j) {
                if (cells[j].owner != current || !mayFortify(i, j)) continue;
                if(distance[j]>0) {
                    if(distance[j]<distance[i]) {
                        double score=.75*available/distance[j];
                        if(score>best) {best=score;bestFrom=i;bestTo=j;bestAmount=available;}
                    }
                    continue;
                }
                int gap = plan.reserve(j, current) - cells[j].troops;
                int amount = std::min(available, std::max(1, gap + (style == 2 ? 3 : 1)));
                double score = (gap + .5 * plan.pressure(j, current) + (cells[j].hall ? 2.5 : 0.)) * amount
                             - (plan.pressure(i, current) ? 1.2 : 0.);
                if (cells[j].troops==1 && plan.pressure(j,current)>=2) score+=4;
                if (advanced) {
                    score+=1.25*plan.route(j,cells[j].troops+amount,j==player.commander,level-1);
                    if (expert) score+=2.*(plan.counter(j,-1,cells[j].troops,j==player.commander)-
                                            plan.counter(j,-1,cells[j].troops+amount,j==player.commander));
                }
                if (cells[j].hall && gap>0) {
                    for (auto e:board.districts[j].links) if (!e.ghost && cells[e.to].owner!=current &&
                        !neutral(cells[e.to].owner) && battleOdds(int(e.to),j).win>=.55) {score+=60;break;}
                }
                if (score > best) {best = score; bestFrom = i; bestTo = j; bestAmount = amount;}
            }
        }
        if (best > 0) return {Order::Move, bestFrom, bestTo, bestAmount};
    }
    return {Order::EndPhase};
}
