#include "match.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <queue>
#include <sstream>
#include <stdexcept>

const std::array<Faction, 5> factions{{
    {L"Future Corp", 0x518dd6, L"Brin", L"Orbital strike", L"Anika Vale", L"Field reserve", L"vale.png"},
    {L"Cressian Cartel", 0xc25c65, L"Chen", L"Gunships", L"Mateo Rojas", L"Street relay", L"rojas.png"},
    {L"Arkadia", 0xc49442, L"Ross", L"Forcefield", L"Mara Venn", L"Vigil", L"venn.png"},
    {L"Confederation of Gaia", 0x529678, L"Brook", L"Anti-air cover", L"Nia Okoro", L"Triage", L"okoro.png"},
    {L"Obsidian Order", 0x9976bb, L"Weller", L"Mech support", L"Jun Kade", L"Dual telemetry", L"kade.png"}
}};
const wchar_t* cardName(int card) {
    static constexpr const wchar_t* names[]={L"Liv Solberg",L"Ren Mori",L"Imani Noor",L"Tariq Hale",L"Elin Voss"};
    return card>=10?names[card-10]:card>=5?factions[card-5].recruit:factions[card].leader;
}
const wchar_t* cardAbility(int card) {
    static constexpr const wchar_t* names[]={L"Polar shield",L"First light",L"Supply cache",L"Breakwater",L"Airlift reserve"};
    return card>=10?names[card-10]:card>=5?factions[card-5].recruitAbility:factions[card].leaderAbility;
}
const wchar_t* cardHelp(int card) {
    static constexpr const wchar_t* help[]={
        L"Add one troop and shield the launch district against two rolls.",
        L"Add two more points to your highest attack die.",
        L"Earn two stars if this roll defeats a defending troop.",
        L"Strip shields and limit the defender to one die for this roll.",
        L"Land three extra troops at your commander's position before rolling."};
    return card>=10?help[card-10]:powerHelp(card%5,card>=5);
}
const wchar_t* styleName(Style s) {
    static const wchar_t* names[] = {L"Defensive", L"Balanced", L"Aggressive", L"Opportunistic", L"Strategic"};
    return names[static_cast<int>(s)];
}
const wchar_t* phaseName(Phase p) {
    static const wchar_t* names[] = {L"Draft", L"Attack", L"Fortify", L"Council", L"Victory",L"Claim",L"Placement",L"Neutral",L"Commander"};
    return names[static_cast<int>(p)];
}
const wchar_t* facilityName(Facility f) {
    static const wchar_t* names[]={L"No facility",L"Military base",L"Broadcast tower",L"Missile base"};
    return names[static_cast<int>(f)];
}
const wchar_t* difficultyName(int level) {
    static const wchar_t* names[]={L"Easy",L"Normal",L"Hard",L"Expert"};
    return names[level];
}
const wchar_t* powerHelp(int faction, bool alternate) {
    static const wchar_t* leaders[] = {
        L"Before a roll, remove up to three defenders. At least one remains to contest the district.",
        L"Double the defender's losses on a roll, up to four troops.",
        L"Protect the attacking district against the next three incoming attack rolls.",
        L"Prevent two double-loss rolls against this target while Brook leads the attack.",
        L"Roll a support die. A 1 costs a friendly troop, 2–3 costs the enemy one, and 4–6 costs the enemy two. Two charges per turn."
    };
    static const wchar_t* newcomers[] = {
        L"Spend one star to bring two extra troops to Vale's district before a roll.",
        L"Draw one troop from each of up to two neighboring friendly districts before a roll. Each donor keeps a garrison.",
        L"Shield the district Venn captures on this roll against one incoming attack. If she stays, the shield protects her starting district.",
        L"Prevent one attacking casualty on Okoro's next roll.",
        L"Add one to Kade's second-highest attacking die on a roll with at least two dice."
    };
    return alternate ? newcomers[faction] : leaders[faction];
}
std::wstring Match::sideName(int side) const {
    if (side<0) return L"Unclaimed";
    if (neutral(side)) return L"Neutral "+std::to_wstring(side-settings.seats+1);
    return factions[players[side].faction].name;
}
std::wstring Match::leaderName(int side) const {
    return cardName(players[side].card());
}
std::wstring Match::abilityName(int side) const {
    return cardAbility(players[side].card());
}

int dailyBoard(unsigned date) {
    // Date is YYYYMMDD in UTC. Indices follow the canonical six-board catalog.
    return int((date ^ (date >> 7)) % 6u);
}

Settings presetSettings(int preset,unsigned seed,int card) {
    if (preset<0 || preset>3 || card<0 || card>=15) throw std::invalid_argument("Unknown preset or commander");
    Settings s{};
    s.seed=seed;
    if (preset==3) card=int((seed/3u)%10u);
    s.humanFaction=card%5;
    s.chooseLocal(0,card);
    switch (preset) {
    case 0: s.seats=2; s.hallsToWin=2; s.finalRound=10; break;
    case 1: s.seats=5; s.conquest=true; s.forcedStyle=2; s.finalRound=10; break;
    case 2: s.seats=4; s.conquest=true; s.connectedFortify=true; break;
    case 3: s.seats=3+int(seed%3); s.difficulty=2; s.finalRound=15;
            s.forcedStyle=int((seed/7)%5); s.diplomacy=true; break;
    }
    return s;
}

unsigned Match::achievements() const {
    if (settings.spectator || orders().empty()) return 0;
    unsigned result=0;
    if (players[current].human) {
        if (captured) result|=1u;
        if (halls(current)>=2) result|=2u;
        if (orders().back().order==Order::Build) result|=4u;
        if (orders().back().order==Order::ArmPower) result|=8u;
    }
    if (humanWon()) {
        result|=16u;
        if (round<=5) result|=32u;
        if (board.name==L"Port Meridian") result|=64u;
        if (settings.difficulty==3) result|=128u;
        if (settings.conquest) result|=256u;
        if (isCampaign()) result|=512u;
    }
    return result;
}

Match::Match(const Board& b, const GameRules& r, Settings s) : board(b), rules(r), settings(s), random(s.seed) {
    if (s.seats < 2 || s.seats > 5 || s.hallsToWin < 2 || s.hallsToWin > 5 ||
        s.humanFaction < 0 || s.humanFaction > 4 || s.forcedStyle < -1 || s.forcedStyle > 4 ||
        s.difficulty<0 || s.difficulty>3 ||
        s.mission< -1 || s.mission>=missionCount || s.humans<1 || s.humans>s.seats ||
        s.neutrals<0 || s.neutrals>3 || (s.neutrals && s.seats!=2) || (s.manual && s.seats<3) ||
        (s.finalRound!=0 && s.finalRound!=10 && s.finalRound!=15 && s.finalRound!=20) ||
        b.districts.size()<size_t(s.seats+s.neutrals) ||
        b.districts.size() < size_t(s.seats) || b.regions.size() < size_t(s.hallsToWin))
        throw std::runtime_error("Unsupported custom match settings");
    if(s.home< -1 || s.home>=int(b.districts.size()) || s.homeTroops<0 || s.homeTroops>12 ||
       s.openingStars<0 || s.openingStars>10 || s.operation<0 || s.operation>3 ||
       (s.manual && (s.home!=-1 || s.homeTroops)) || (s.newLeader && s.thirdLeader))
        throw std::runtime_error("Invalid starting position or variant");
    auto cards=s.lineup();
    players.resize(s.seats+s.neutrals);
    cells.resize(b.districts.size());
    bountyCaptures.resize(players.size());
    std::vector<int> deal(cells.size());
    std::iota(deal.begin(), deal.end(), 0);
    if(s.portable) dealPortable(deal,random);
    else std::shuffle(deal.begin(), deal.end(), random);
    if(s.home>=0) std::iter_swap(deal.begin(),std::find(deal.begin(),deal.end(),s.home));
    for (size_t i = 0; i < deal.size(); ++i) cells[deal[i]].owner = static_cast<int>(i % players.size());
    const int initialArmies[] = {0, 0, 40, 35, 30, 25};
    for (int p = 0; p < s.seats; ++p) {
        Player& player = players[p];
        player.faction = cards[p]%5;
        player.human = p<s.humans && !s.spectator;
        player.third = cards[p]>=10;
        player.alternate = !player.third && cards[p]>=5;
        player.stars=s.openingStars;
        player.style = s.forcedStyle < 0 ? static_cast<Style>((p + 1) % 3) : static_cast<Style>(s.forcedStyle);
        std::vector<int> tiles;
        for (int j : deal) if (cells[j].owner == p) tiles.push_back(j);
        std::uniform_int_distribution<size_t> location(0, tiles.size() - 1);
        for (int n = static_cast<int>(tiles.size()); n < initialArmies[s.seats]; ++n) ++cells[tiles[s.portable?sampleBounded(random,unsigned(tiles.size())):location(random)]].troops;
        player.commander = *std::max_element(tiles.begin(), tiles.end(), [&](int a, int t) {return cells[a].troops < cells[t].troops;});
    }
    if(s.home>=0) players[0].commander=s.home;
    for(int p=0;p<s.seats;++p) cells[players[p].commander].troops+=s.homeTroops;
    initializeModes();
}

bool Match::visible(int district,int side) const {
    if(!valid(district)) return false;
    if(!settings.fog || settings.spectator || placing() || winner>=0) return true;
    if(side<0) side=players[current].human?current:hero;
    if(cells[district].owner==side) return true;
    for(auto edge:board.districts[district].links)
        if(!edge.ghost && cells[edge.to].owner==side) return true;
    return false;
}
bool Match::valid(int n) const { return n >= 0 && static_cast<size_t>(n) < cells.size(); }
int Match::owned(int side) const {
    return static_cast<int>(std::count_if(cells.begin(), cells.end(), [side](auto& c){return c.owner == side;}));
}
int Match::halls(int side) const {
    return static_cast<int>(std::count_if(cells.begin(), cells.end(), [side](auto& c){return c.owner == side && c.hall;}));
}
int Match::regionCount(size_t region) const {
    return static_cast<int>(std::count_if(board.districts.begin(), board.districts.end(), [region](auto& d){return d.region == region;}));
}
int Match::regionOwned(size_t region, int side) const {
    int count = 0;
    for (size_t i = 0; i < cells.size(); ++i) count += cells[i].owner == side && board.districts[i].region == region;
    return count;
}
bool Match::regionHasHall(size_t region) const {
    for (size_t i=0;i<cells.size();++i) if (board.districts[i].region==region && cells[i].hall) return true;
    return false;
}
int Match::reinforcements(int side) const {
    int troops = std::max(3, owned(side) / 3);
    for (size_t r = 0; r < board.regions.size(); ++r)
        if (regionOwned(r, side) == regionCount(r)) troops += board.regions[r].bonus;
    return troops;
}
bool Match::linked(int from, int to) const {
    if (!valid(from) || !valid(to) || from == to) return false;
    const auto& edges = board.districts[from].links;
    return std::any_of(edges.begin(), edges.end(), [to](auto e){return !e.ghost && e.to == size_t(to);});
}
bool Match::mayFortify(int from, int to) const {
    if (!valid(from) || !valid(to) || from == to || cells[from].owner != current || cells[to].owner != current) return false;
    if (!settings.connectedFortify || linked(from, to)) return linked(from, to);
    std::vector<bool> seen(cells.size());
    std::vector<int> todo{from};
    seen[from] = true;
    while (!todo.empty()) {
        int p = todo.back(); todo.pop_back();
        for (auto e : board.districts[p].links) {
            if (e.ghost || seen[e.to] || cells[e.to].owner != current) continue;
            if (e.to == size_t(to)) return true;
            seen[e.to] = true; todo.push_back(static_cast<int>(e.to));
        }
    }
    return false;
}
bool Match::mayBuild(int where, Facility what) const {
    return bool(validate(current,{Order::Build,-1,where,int(what)}));
}
bool Match::mayFire(int from, int to) const {
    if (phase!=Phase::Attack || pendingRegion>=0 || !valid(from) || !valid(to) || cells[from].owner!=current ||
        cells[from].facility!=Facility::Missile || cells[from].fired || cells[to].owner==current) return false;
    if (linked(from,to)) return true;
    for (auto e:board.districts[from].links) if (!e.ghost && linked(int(e.to),to)) return true;
    return false;
}
int Match::pressure(int tile, int side, int ignore) const {
    int danger = 0;
    for (auto e : board.districts[tile].links)
        if (!e.ghost && int(e.to) != ignore && cells[e.to].owner != side)
            danger = std::max(danger, std::max(1, cells[e.to].troops - 1));
    return danger;
}
int Match::reserveAt(int tile, int side, int ignore) const {
    int threat = pressure(tile, side, ignore);
    if (!threat) return 1;
    const double factors[] = {.95, .75, .55};
    int style = int(players[side].style);
    if (style>2) style=style==3?2:0;
    double weight = factors[style] + .025 * std::clamp(rules.profiles[style].reserve - 1., -1., 4.);
    return std::max(2, int(std::ceil(threat * weight)) + int(cells[tile].hall));
}
void Match::findHall() {
    pendingRegion = -1;
    for (size_t r = 0; r < board.regions.size(); ++r) {
        if (regionOwned(r, current) != regionCount(r)) continue;
        if (!regionHasHall(r)) { pendingRegion = int(r); break; }
    }
}
void Match::victory() {
    bool lastPlayer=settings.neutrals && !owned(1-current);
    bool success=halls(current)>=settings.hallsToWin;
    if(settings.operation==1) success=owned(current)*2>int(cells.size());
    if(settings.operation==2) success=halls(current)>=2 && players[current].stars>=5;
    if(settings.operation==3) success=owned(current)>=8 && halls(current)>=2;
    if ((!settings.conquest && success) || owned(current) == int(cells.size()) || lastPlayer) {
        winner = current; phase = Phase::Finished; pendingRegion = -1; armed = false;
        message = sideName(current) + L" controls the city.";
    }
}
void Match::startTurn(int side) {
    if(settings.portable) for(auto& anger:grudges[side]) anger=std::max(0,anger-1);
    current = side; phase = Phase::Draft; draft = reinforcements(side);
    offered=false;
    if (!treaties.empty()) settleOffers(side);
    if (isCampaign() && current==hero) stats.capturedTurn=stats.spentTurn=0;
    captured = fortified = armed = airlifted = false; attackRolls = 0;
    for(auto& cell:cells) {
        cell.fired=false;
        if(cell.owner==side && cell.facility==Facility::Broadcast) ++players[side].stars;
    }
    antiAirTarget = -1; antiAirUses = 0;
    powerCharges = players[side].card()==4 ? 2 : 1;
    players[side].stars += halls(side);
    lastFrom = lastTo = -1;
    message = sideName(side) + L" receives " + std::to_wstring(draft) + L" troops.";
    if (settings.neutrals) {
        for (const auto& tile:cells) if (neutral(tile.owner) && tile.troops<8) {
            phase=Phase::Neutral;draft=3;pendingRegion=-1;neutralSide=-1;
            message=L"Place up to three troops with one neutral faction, or skip.";
            return;
        }
    }
    findHall();
}
void Match::startNextRound() {
    ++round;
    openingSeat = 0;
    while (!owned(openingSeat)) ++openingSeat;
    startTurn(openingSeat);
}
void Match::endTurn() {
    if (captured) ++players[current].stars;
    for (int p = current + 1; p < settings.seats; ++p) if (owned(p)) { startTurn(p); return; }
    if (outlaw >= 0) {
        int best = *std::max_element(bountyCaptures.begin(), bountyCaptures.end());
        if (best > 0 && std::count(bountyCaptures.begin(), bountyCaptures.end(), best) == 1) {
            size_t p = std::max_element(bountyCaptures.begin(), bountyCaptures.end()) - bountyCaptures.begin();
            if (owned(int(p))) {
                players[p].stars += 3;
                if (isCampaign() && int(p)==hero) ++stats.bounties;
            }
        }
    }
    outlaw = -1;
    std::fill(bountyCaptures.begin(), bountyCaptures.end(), 0);
    if (cardVictory()) return;
    int hallCount = 0, best = 0, elected = -1;
    for (int p = 0; p < int(players.size()); ++p) {
        int held = halls(p); hallCount += held;
        if (!held) continue;
        int territories = owned(p);
        if (territories > best || (territories == best && p == mayor)) {best = territories; elected = p;}
    }
    mayor = hallCount >= 2 ? elected : -1;
    if (mayor < 0) { startNextRound(); return; }
    current = mayor; phase = Phase::Council; armed = false;
    message = sideName(mayor) + L" holds the mayor's seat.";
}
bool Match::canArm() const {
    const auto& p = players[current];
    return phase == Phase::Attack && pendingRegion < 0 && !armed && powerCharges > 0 && valid(p.commander) &&
           (!p.alternate || p.faction != 0 || p.stars > 0);
}
void Match::inheritDistrict(int from, int to, int dice) {
    auto& source = cells[from]; auto& target = cells[to];
    int defeated = target.owner;
    int minimumMove = std::min(dice, source.troops - 1);
    occupationMinimum=minimumMove;
    int desiredSource=reserveAt(from,current,to), desiredTarget=reserveAt(to,current,from);
    int keep=std::clamp(desiredSource,1,source.troops-minimumMove);
    if (desiredSource+desiredTarget>source.troops) {
        double sourceNeed=(desiredSource-1)*(source.hall?1.8:1.);
        double targetNeed=std::max(0,desiredTarget-minimumMove)*(target.hall?1.8:1.);
        if (sourceNeed+targetNeed>0) {
            int free=source.troops-minimumMove-1;
            keep=std::clamp(1+int(std::round(free*sourceNeed/(sourceNeed+targetNeed))),1,keep);
        }
    }
    target.troops = source.troops - keep; source.troops = keep;
    target.owner = current; target.shield = 0; captured = true;
    if (players[current].commander == from) players[current].commander = to;
    if (players[defeated].commander == to) players[defeated].commander = -1;
    if (defeated == outlaw) ++bountyCaptures[current];
    if (!owned(defeated)) { players[current].stars += players[defeated].stars; players[defeated].stars = 0; }
    if (neutral(defeated) && !owned(defeated)) players[current].stars+=2;
    if (!treaties.empty()) settleOffers(-1);
    message += L"  Captured " + board.districts[to].name + L".";
    findHall(); victory();
}
void Match::battle(int from, int to, int requestDice) {
    rolledAttack={};rolledDefense={};
    auto& source = cells[from]; auto& target = cells[to];
    auto& p = players[current];
    lastFrom = from; lastTo = to; ++attackRolls;
    if (armed && p.commander==from && p.card()==13) target.shield=0;
    if (target.shield > 0) {
        lastClash.blocked=1;
        --target.shield; message = board.districts[to].name + L" repelled the attack with its shield."; return;
    }
    const bool leading = p.commander == from;
    bool power = armed && leading;
    if (power) { armed = false; --powerCharges; }
    if(power && p.third) {
        if(p.faction==0) {++source.troops;source.shield=std::max(2,source.shield);}
        if(p.faction==4) source.troops+=3;
    } else if (power && !p.alternate) {
        if (p.faction == 0) target.troops = std::max(1, target.troops - 3);
        if (p.faction == 2) source.shield = 3;
        if (p.faction == 3) { antiAirTarget = to; antiAirUses = 2; }
        if (p.faction == 4) {
            int roll = die();
            if (roll == 1) source.troops = std::max(1, source.troops - 1);
            else target.troops = std::max(1, target.troops - (roll > 3 ? 2 : 1));
        }
    } else if (power) {
        if (p.faction == 0) { --p.stars; source.troops += 2; }
        if (p.faction == 1) {
            int brought = 0;
            for (auto e : board.districts[from].links) if (!e.ghost && cells[e.to].owner == current && cells[e.to].troops > 1) {
                --cells[e.to].troops; ++source.troops;
                if (++brought == 2) break;
            }
        }
    }
    int a = std::min(requestDice, source.troops - 1), d = std::min(2, target.troops);
    if(power && p.card()==13) d=1;
    lastClash.strength[0]=std::max(lastClash.strength[0],source.troops);
    lastClash.orbital=power && p.card()==0;
    lastClash.lost[0]=lastClash.strength[0]-source.troops;
    if (!a) { message = L"Mech support cost the last available attacking troop."; return; }
    std::array<int, 3> atk{}, def{};
    for (int i = 0; i < a; ++i) atk[i] = die();
    for (int i = 0; i < d; ++i) def[i] = die();
    std::sort(atk.rbegin(), atk.rend()); std::sort(def.rbegin(), def.rend());
    rolledAttack=atk;rolledDefense=def;
    if (leading) ++atk[0];
    if (power && p.card()==11) atk[0]+=2;
    if (players[target.owner].commander == to) ++def[0];
    if (target.hall || target.facility==Facility::Military) for (int i = 0; i < d; ++i) ++def[i];
    if (power && p.alternate && p.faction == 4 && a >= 2) ++atk[1];
    int attackerLoss = 0, defenderLoss = 0;
    for (int i = 0; i < std::min(a, d); ++i) {
        if (atk[i] > def[i]) ++defenderLoss; else ++attackerLoss;
    }
    if (leading && antiAirTarget == to && antiAirUses && attackerLoss == 2) {attackerLoss = 0; --antiAirUses;}
    if (power && p.card()==12 && defenderLoss) p.stars+=2;
    if (power && p.card()==1) defenderLoss = std::min(4, 2 * defenderLoss);
    if (power && p.alternate && p.faction == 3) attackerLoss = std::max(0, attackerLoss - 1);
    source.troops -= attackerLoss; target.troops = std::max(0, target.troops - defenderLoss);
    // Record losses before occupation transfers the surviving garrison.
    lastClash.lost[0]=lastClash.strength[0]-source.troops;
    lastClash.lost[1]=lastClash.strength[1]-target.troops;
    lastClash.critical=(lastClash.lost[1] && rolledAttack[0]==6) ||
                       (lastClash.lost[0] && rolledDefense[0]==6);
    auto diceText = [](const auto& v, int count) {
        std::wstring result;
        for (int i = 0; i < count; ++i) { if (i) result += L","; result += std::to_wstring(v[i]); }
        return result;
    };
    message = (power ? abilityName(current) + L". " : L"") + diceText(atk, a) + L" vs " + diceText(def, d)
        + L". Losses " + std::to_wstring(attackerLoss) + L" attacking, " + std::to_wstring(defenderLoss) + L" defending.";
    if (!target.troops) inheritDistrict(from, to, a);
    if (power && p.alternate && p.faction == 2) {
        auto& protectedDistrict = cells[cells[to].owner == current ? to : from];
        protectedDistrict.shield = std::max(1,protectedDistrict.shield);
    }
}

OrderCheck Match::submit(int seat,Command c) {
    const auto result=validate(seat,c);
    if(!result)return result;
    const int side=current;
    const auto old=valid(c.to)?cells[c.to]:DistrictState{};
    lastClash={};
    if (c.order==Order::Roll || c.order==Order::Fire) {
        if(settings.portable && old.owner>=0 && !neutral(old.owner)) {
            int& memory=grudges[old.owner][side];
            memory=std::min(12,memory+(agreement(side,old.owner)?7:old.hall?4:2));
        }
        const auto& src=cells[c.from];
        lastClash={{c.from,c.to},{src.troops,old.troops},{},{color(src.owner),color(old.owner)}};
    }
    bool commander=old.owner>=0 && players[old.owner].commander==c.to;
    auto& p = players[current];
    if (placing()) {
        placement(c);
    } else switch (c.order) {
    case Order::Offer:
        // For an offer, the first integer stores the term in rounds.
        treaties.push_back({current,c.to,c.amount,round+c.from});p.stars-=c.amount;offered=true;
        if (isCampaign() && c.to==hero) ++stats.received;
        message=sideName(current)+L" offered "+sideName(c.to)+L" a ceasefire for "+std::to_wstring(c.amount)+L" stars.";
        break;
    case Order::PlaceHall:
        cells[c.to].hall = true; cells[c.to].facility=Facility::None; cells[c.to].fired=false;
        message = L"Town hall built in " + board.districts[c.to].name + L".";
        findHall(); victory(); break;
    case Order::Deploy:
        cells[c.to].troops += c.amount; draft -= c.amount; lastTo = c.to;
        message = L"Deployed " + std::to_wstring(c.amount) + L" to " + board.districts[c.to].name + L"."; break;
    case Order::Trade:
        p.stars -= c.amount; draft += rules.starTrades[c.amount]; message = L"Traded stars for reinforcements."; break;
    case Order::Build: {
        auto facility=static_cast<Facility>(c.amount);
        cells[c.to].facility=facility; p.stars-=rules.facilityCosts[c.amount];
        message=std::wstring(facilityName(facility))+L" built in "+board.districts[c.to].name+L".";
        break;
    }
    case Order::Fire: {
        if (!treaties.empty()) finishOffer(old.owner);
        auto& base=cells[c.from]; auto& target=cells[c.to];
        base.fired=true; lastFrom=c.from; lastTo=c.to;
        int roll=die();
        lastClash.base=1;
        if (roll==1) {
            base.facility=Facility::None; base.troops=std::max(1,base.troops-1);
            message=L"The missile base in "+board.districts[c.from].name+L" malfunctioned and was lost.";
        } else {
            int spent=strikeLoss(roll,target.troops);
            target.troops-=spent;
            message=L"Missile strike removed "+std::to_wstring(spent)+L" troops in "+board.districts[c.to].name+L".";
        }
        lastClash.lost[0]=lastClash.strength[0]-base.troops;
        lastClash.lost[1]=old.troops-target.troops;
        lastClash.critical=roll==6 && lastClash.lost[1]>0;
        break;
    }
    case Order::Airlift:
        cells[c.from].troops-=c.amount;cells[c.to].troops+=c.amount;airlifted=true;
        lastFrom=c.from;lastTo=c.to;
        message=L"Airlifted "+std::to_wstring(c.amount)+L" troops to "+board.districts[c.to].name+L".";
        break;
    case Order::Recruit:
        p.stars -= 2; p.commander = c.to; message = leaderName(current) + L" rejoined the board."; break;
    case Order::ArmPower:
        armed = true; message = abilityName(current) + L" is ready for the commander's next attack."; break;
    case Order::Roll:
        occupationMinimum=0;
        if (!treaties.empty()) finishOffer(old.owner);
        battle(c.from, c.to, c.amount); break;
    case Order::Occupy: {
        int total=cells[lastFrom].troops+cells[lastTo].troops;
        cells[lastFrom].troops=total-c.amount;cells[lastTo].troops=c.amount;
        message=L"Left "+std::to_wstring(total-c.amount)+L" in "+board.districts[lastFrom].name+
                L" and moved "+std::to_wstring(c.amount)+L" into "+board.districts[lastTo].name+L".";
        break;
    }
    case Order::Move:
        cells[c.from].troops -= c.amount; cells[c.to].troops += c.amount; fortified = true;
        if (p.commander == c.from) p.commander = c.to;
        lastFrom = c.from; lastTo = c.to; message = L"Fortified " + board.districts[c.to].name + L"."; break;
    case Order::EndPhase:
        if (phase == Phase::Draft && draft == 0) { phase = Phase::Attack; message = L"Choose an attacking district."; }
        else if (phase == Phase::Attack) { phase = Phase::Fortify; armed = false; message = L"Transfer troops or end the turn."; }
        else if (phase == Phase::Fortify) endTurn();
        else throw std::logic_error("Unexpected phase after validation");
        break;
    case Order::CouncilFunds:
        p.stars += 2; startNextRound(); break;
    case Order::Outlaw:
        outlaw = c.to; startNextRound(); break;
    default: throw std::logic_error("Unexpected command after validation");
    }
    if(c.order!=Order::Roll && c.order!=Order::Occupy && c.order!=Order::PlaceHall) occupationMinimum=0;
    ruin.record(lastClash);
    if(settings.operation && winner<0 && !placing() && phase!=Phase::Council) victory();
    if (isCampaign()) trackMission(side,c,old,commander);
    for (int n : {int(c.order), c.from, c.to, c.amount, current, draft, lastFrom, lastTo}) {
        history ^= static_cast<std::uint32_t>(n); history *= 1099511628211ull;
    }
    for (auto& cell : cells) {
        history ^= (std::uint64_t(cell.troops) << 16) | (unsigned(cell.owner) << 10) | (int(cell.facility)<<6)
                 | (int(cell.fired)<<5) | (cell.shield << 1) | std::uint64_t(cell.hall);
        history *= 1099511628211ull;
    }
    acceptedOrders.push_back(c);
    return result;
}
std::string Match::fingerprint() const {
    std::ostringstream out;
    out << history << ' ' << random << ' ' << current << ' ' << winner << ' ' << round << ' ' << int(phase)
        << ' ' << draft << ' ' << pendingRegion << ' ' << mayor << ' ' << outlaw << ' ' << powerCharges
        << ' ' << armed << ' ' << captured << ' ' << fortified << ' ' << antiAirTarget << ' ' << antiAirUses
        << ' ' << airlifted << ' ' << openingSeat << ' ' << attackRolls << ' ' << lastFrom << ' ' << lastTo
        << ' ' << occupationMinimum
        << ' ' << settings.hallsToWin << ' ' << settings.connectedFortify;
    for (auto& p : players) out << ' ' << p.stars << ' ' << p.commander << ' ' << p.faction
                                << ' ' << p.alternate << ' ' << p.human << ' ' << int(p.style);
    for (auto& c : cells) out << ' ' << c.owner << ' ' << c.troops << ' ' << c.hall << ' ' << c.shield
                              << ' ' << int(c.facility) << ' ' << c.fired;
    for (int count : bountyCaptures) out << ' ' << count;
    // A normal game retains the v1 fingerprint so older order logs remain verifiable.
    if (settings.difficulty!=1) out << " tier " << settings.difficulty;
    if (settings.extended()) {
        out<<" options "<<settings.mission<<' '<<settings.humans<<' '<<settings.neutrals<<' '<<settings.finalRound
           <<' '<<settings.manual<<' '<<settings.diplomacy<<' '<<settings.conquest<<' '<<settings.spectator
           <<' '<<settings.humanFaction<<' '<<settings.forcedStyle<<' '<<settings.seed<<' '<<settings.newLeader
           <<' '<<hero<<' '<<neutralSide<<' '<<offered<<' '<<cardWinners;
        for (int card:settings.guests) out<<' '<<card;
        stats.append(out);
        for (auto t:treaties) out<<" pact "<<t.from<<' '<<t.to<<' '<<t.stars<<' '<<t.ends;
    }
    if(settings.portable) {
        out<<" expedition "<<settings.home<<' '<<settings.homeTroops<<' '<<settings.openingStars
           <<' '<<settings.operation<<' '<<settings.fog;
        for(const auto& p:players) out<<' '<<p.card();
        for(const auto& row:grudges) for(int score:row) out<<' '<<score;
    }
    return out.str();
}
