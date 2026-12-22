#pragma once
#include "boards.h"
#include "campaign.h"
#include "field_battle.h"
#include <array>
#include <cstdint>
#include <random>

enum class Style { Defensive, Balanced, Aggressive, Opportunistic, Strategic };
enum class Phase { Draft, Attack, Fortify, Council, Finished, Claim, Placement, Neutral, CommandPost };
enum class Order { Deploy, Trade, Recruit, Roll, ArmPower, Move, EndPhase, PlaceHall, CouncilFunds, Outlaw,
                   Build, Fire, Airlift, Occupy, Claim, AddNeutral, Offer, PlaceCommander };
enum class Facility { None, Military, Broadcast, Missile };
const wchar_t* facilityName(Facility facility);

struct Command {
    Order order;
    int from = -1, to = -1, amount = 0;
    // The save format reuses the district slots for an offer's duration and
    // for an opponent's seat. Never draw those values on the map.
    int sourceDistrict() const {return order==Order::Offer?-1:from;}
    int targetDistrict() const {return order==Order::Offer || order==Order::Outlaw?-1:to;}
};
// Command is the compact v1-v3 replay format. The wire adapter maps these slots
// to named fields and district IDs before calling the same validator as the UI.
struct OrderSpec {
    const char* type;
    const char* from;
    const char* to;
    const char* amount;
};
const OrderSpec* orderSpec(Order kind);
enum class Rejection {
    None, Finished, WrongSeat, UnknownOrder, UnexpectedField, HallRequired, WrongPhase,
    BadDistrict, WrongOwner, WrongRegion, BadAmount, NeedsTroops, UnspentDraft, NeedsStars, CommanderPresent,
    PowerUnavailable, FacilityLocked, SiteOccupied, NoRoute, CannotFire, CannotAirlift,
    AlreadyFortified, NoCapture, BadOpponent, CannotOffer, BadTerm, CannotAddNeutral
};
struct OrderCheck {
    Rejection error=Rejection::None;
    int low=0, high=0, except=-1;
    explicit operator bool() const {return error==Rejection::None;}
    const char* code() const;
    std::wstring explanation() const;
};
struct OrderChoice {
    Command command;
    int maximum, except;
};
struct Profile {
    int pathLength;
    double expansion, hallSafety, income, reserve;
};
struct GameRules {
    std::array<int, 11> starTrades{};
    std::array<int, 4> facilityCosts{};
    std::array<Profile, 3> profiles{};
    int actionDelayMs = 400;
};
GameRules loadRules(const std::filesystem::path& path);
struct Faction {
    const wchar_t* name;
    unsigned color;
    const wchar_t* leader;
    const wchar_t* leaderAbility;
    const wchar_t* recruit;
    const wchar_t* recruitAbility;
    const wchar_t* portrait;
};
extern const std::array<Faction, 5> factions;
const wchar_t* styleName(Style style);
const wchar_t* difficultyName(int level);
const wchar_t* phaseName(Phase phase);
const wchar_t* powerHelp(int faction, bool alternate);

const wchar_t* cardName(int card);
const wchar_t* cardAbility(int card);
const wchar_t* cardHelp(int card);

// Keep the random stream identical across MSVC and libc++ for new journals.
inline unsigned sampleBounded(std::mt19937& rng,unsigned bound) {
    unsigned n, minimum=(0u-bound)%bound;
    do {n=rng();} while(n<minimum);
    return n%bound;
}
inline void dealPortable(std::vector<int>& values,std::mt19937& rng) {
    for(unsigned i=unsigned(values.size());i>1;--i) std::swap(values[i-1],values[sampleBounded(rng,i)]);
}
struct Settings {
    int seats = 3, humanFaction = 0, hallsToWin = 3;
    int forcedStyle = -1;  // -1 cycles through the three opponent profiles.
    bool newLeader = true, spectator = false, connectedFortify = false;
    unsigned seed = 1;
    int difficulty = 1;
    int mission=-1, humans=1, neutrals=0, finalRound=0;
    bool manual=false, diplomacy=false, conquest=false;
    std::array<int,4> guests{{-1,-1,-1,-1}};
    bool portable=false, thirdLeader=false, fog=false;
    int home=-1, homeTroops=0, openingStars=0, operation=0;
    std::array<int,5> lineup() const;
    void chooseLocal(int seat,int card);
    void resizeLocal(int count);
    bool extended() const {return mission>=0 || humans!=1 || neutrals || finalRound || manual || diplomacy || conquest;}
};
// Presets expand into normal settings, so journals need no new order types.
Settings presetSettings(int preset,unsigned seed,int card=5);
int dailyBoard(unsigned date);
inline constexpr const wchar_t* achievementNames[]={
    L"Breakthrough · Capture a district", L"Stronghold · Hold two halls",
    L"Engineer · Build a facility", L"Commander · Arm a power",
    L"Victory · Win a match", L"Lightning · Win by round five",
    L"Harbour master · Win in Port Meridian", L"Veteran · Win on Expert",
    L"Last standing · Win a conquest match", L"Campaign · Win a mission"
};
inline constexpr int achievementCount=sizeof(achievementNames)/sizeof(*achievementNames);
Settings missionSettings(int mission,int faction,int difficulty,unsigned seed);
struct Player {
    int faction = 0, stars = 0, commander = -1;
    bool alternate = false, human = false;
    Style style = Style::Balanced;
    bool third=false;
    int card() const {return faction+(third?10:alternate?5:0);}
};
struct DistrictState {
    int owner = -1, troops = 1, shield = 0;
    bool hall = false;
    Facility facility = Facility::None;
    bool fired = false;
};
struct Odds { double win = 0, survivingAttackers = 0; };
struct Forecast {
    double capture=0,hit=0,lost=0,dealt=0;
    int bonus=0;
    bool full=false,blocked=false,protectedAttack=false;
};

class Match {
public:
    Match(const Board& board, const GameRules& rules, Settings settings);
    OrderCheck validate(int seat,Command command) const;
    std::vector<OrderChoice> legalOrders(int seat) const;
    OrderCheck submit(int seat,Command command);
    bool apply(Command command) {return bool(submit(current,command));}
    static int strikeLoss(int face,int troops) {
        constexpr int damage[]={0,0,1,2,2,3,4};
        return troops>damage[face]?damage[face]:troops-1;
    }
    int coverTarget() const {return antiAirUses?antiAirTarget:-1;}
    int coverRemaining() const {return antiAirUses;}
    int bounty(int seat) const {return bountyCaptures.at(seat);}
    Command decide() const {return decideFor(settings.difficulty);}
    Command decideFor(int level) const;
    bool linked(int from, int to) const;
    bool mayFortify(int from, int to) const;
    int owned(int side) const;
    int halls(int side) const;
    int regionOwned(size_t region, int side) const;
    int regionCount(size_t region) const;
    bool regionHasHall(size_t region) const;
    int pressure(int tile, int side, int ignore = -1) const;
    int reserveAt(int tile, int side, int ignore = -1) const;
    int reinforcements(int side) const;
    Odds battleOdds(int from, int to, int extra = 0) const;
    Forecast forecast(int from,int to,int dice,bool repeat,bool armIfReady=false) const;
    bool canArm() const;
    bool isCampaign() const {return settings.mission>=0;}
    bool neutral(int side) const {return side>=settings.seats && side<int(players.size());}
    unsigned color(int side) const;
    bool facilityEnabled(int type) const;
    bool canOffer(int side) const;
    const Treaty* agreement(int first,int second) const;
    bool mayAddNeutral(int district) const;
    unsigned achievements() const;
    MedalMask earnedMedals() const {return isCampaign()?MedalMask(stats.medals)<<(5*settings.mission):0;}
    void evaluateGoals();
    MissionStats stats;
    int hero=0,neutralSide=-1;
    bool offered=false;
    unsigned cardWinners=0;
    bool placing() const {return phase==Phase::Claim || phase==Phase::Placement || phase==Phase::Neutral || phase==Phase::CommandPost;}
    bool humanWon() const {
        if (winner<0) return false;
        if (players[winner].human) return true;
        for (int p=0;p<settings.seats;++p) if ((cardWinners&(1u<<p)) && players[p].human) return true;
        return false;
    }
    std::vector<Treaty> treaties;
    bool mayBuild(int where, Facility what) const;
    bool mayFire(int from, int to) const;
    std::wstring leaderName(int side) const;
    std::wstring sideName(int side) const;
    std::wstring abilityName(int side) const;
    std::string fingerprint() const;
    const std::vector<Command>& orders() const { return acceptedOrders; }

    const Board& board;
    const GameRules& rules;
    Settings settings;
    std::vector<Player> players;
    std::vector<DistrictState> cells;
    Phase phase = Phase::Draft;
    int current = 0, round = 1, draft = 0, winner = -1, pendingRegion = -1;
    int mayor = -1, outlaw = -1, powerCharges = 0, attackRolls = 0;
    bool armed = false, captured = false, fortified = false, airlifted = false;
    int lastFrom = -1, lastTo = -1;
    int occupationMinimum = 0;
    // Presentation only. Capture unmodified faces without drawing any additional random numbers.
    std::array<int,3> rolledAttack{}, rolledDefense{};
    Clash lastClash{};
    Ruins ruin{};
    bool visible(int district,int side=-1) const;
    std::array<std::array<int,5>,5> grudges{};
    int die() {return settings.portable ? 1+int(sampleBounded(random,6)) : std::uniform_int_distribution<int>(1,6)(random);}
    std::wstring message;
    std::uint64_t history = 1469598103934665603ull;
private:
    void initializeModes();
    void trackMission(int side,Command c,DistrictState old,bool commander);
    void placement(Command c);
    Command decidePlacement() const;
    void finishOffer(int victim);
    void settleOffers(int side);
    bool cardVictory();
    void startTurn(int side);
    void endTurn();
    void startNextRound();
    void findHall();
    void victory();
    void battle(int from, int to, int dice);
    void inheritDistrict(int from, int to, int dice);
    bool valid(int tile) const;
    int openingSeat = 0, antiAirTarget = -1, antiAirUses = 0;
    std::vector<int> bountyCaptures;
    std::vector<Command> acceptedOrders;
    std::mt19937 random;
};
