#pragma once
#include "match.h"
#include "expedition.h"
#include "replay.h"
#include <commdlg.h>
#include "graphics.h"
#include "film.h"
#include "portrait_motion.h"
#include "field_ui.h"
#include "sound.h"
#include <deque>
#include <dwrite.h>
#include <memory>
#include <functional>

constexpr UINT playTimer = 8, motionTimer = 9, subtitleTimer=12, scoreTimer=13;
enum PlayCommand : UINT {
    startMatch = 300, watchMatch, leaveMatch, nextPhase, fastForward, commanderPower, tradeStars,
    amountChoice, rollChoice, recruitCommander, takeFunds, autoAttack, commanderInfo, writeSave, resumeSave,
    chooseFacility, buildMilitary, buildTower, buildMissile, fireMissile, useAirlift, cancelTarget, occupation,
    soundToggle=324, movieToggle, diceToggle, feedToggle, replayIntro, captionToggle, voiceMenu=330, briefing=337, cityAdvice, irisHelp,
    factionMenu = 340, commanderMenu = 350, countMenu = 360, styleMenu = 370, goalMenu = 380,
    fortifyMenu = 390, outlawMenu = 400, tradeMenu = 410, volumeMenu=430, speedMenu=450, aiRecap=455,
    previewLanding=456, writeNamed, openNamed, resumeAuto, autoToggle, previewRelay, reduceMotion, previewFlyover, tacticalAdvice,
    previewWalker,previewCover,previewOrbital,previewNuclear,previewClash,
    rosterOpen=470, rosterAccept, rosterCancel, setupPlayers, followClashes, rosterSlot=475,rosterSeatMenu=495, difficultyMenu=490,
    setupFewer=580, setupMore, setupAccept, setupCancel, setupRole=585, setupEdit=590,
    campaignOpen=600,campaignStart,campaignResume,campaignBack,campaignFaction,
    campaignSlot=606,seatsLocal=620,allocation=630,neutralCount=640,diplomacyChoice=650,
    victoryChoice=660,finalChoice=670,offerDialog=680,handoffConfirm,autoPlace,
    recipient=690,offerLength=700,offerStars=710,sendOffer=720,
    historyOpen=730,historyBack,historyNext,historyPrev,historyWatch,replayToggle,replayBack,replayNext,
    turnBack,turnNext,replaySpeed,replayStart,replayEnd,historyJournal,historyExample,historyRow=750,
    skirmish=860, dailyChallenge=863, statistics=864, slowBattles, photoCamera, capturePhoto, vibration,
    directorSpeed=870, markIn=874,markOut,saveHighlight,previewHighlight,resetHighlight
};

class Play {
public:
    Play(HWND window, GameRules rules, std::filesystem::path art, std::filesystem::path saveSlot,
         const std::filesystem::path& ini, bool testing);
    void install(HMENU menu);
    bool command(UINT id, const Board& board);
    void districtClick(int district);
    bool panelClick(float x, float y, const Board& board);
    void tick();
    void animate();
    field::PaintCache paint;
    void beginFrame(IDWriteFactory* write) {feedDrawn=false;portraitDrawn=false;paint.factory=write;}
    void finishFrame(bool visible);
    bool animationRunning() const {return motionScheduled;}
    int filmFrame() const {return film.currentFrame();}
    int portraitFrame() const {return portraitMotion.currentFrame();}
    bool portraitIdling() const {return portraitMotion.isIdle();}
    void scoreTick();
    void pollAudio();
    void startLanding(int district,CityFrame::Actor type=CityFrame::Dropship);
    CityFrame::Actor actionModel=CityFrame::Dropship;
    bool nuclearPreview=false;
    FieldPlayback fieldBattle;
    bool battleCamera=true,turnOverview=false,slowMotion=false;
    unsigned director=1;
    float cameraRate() const {return director==0?.44f:director==1?.64f:.91f;}
    void pollExtras() {if (!hasDialog && IsWindowEnabled(window)) extrasTick();}
    void presentClash();
    void previewSkirmish(int from,int to);
    float lastKey() const {return float(CityFrame::frames[actionModel]-1);}
    int suggestMove();
    // The next visible step may be a button before a district can be chosen.
    struct Hint {
        Command order{};
        int district=-1;
        UINT action=0,option=0;
        std::wstring text;
    };
    const Hint& recommendation();
    bool focusAction(UINT action);
    bool padInput=false;
    bool targeting() const {return source>=0 || targetMode!=0;}
    std::wstring confirmLabel(int district) const;
    const std::wstring& currentTip() const {return tip;}
    unsigned forecastCalculations() const {return previewCalculations;}
    bool reducedMotion=false;
    ULONGLONG photoAt=0;
    void freezePhoto(bool freeze);
    bool reportOpen=false;
    unsigned badges=0;
    void drawReport(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,IDWriteTextFormat* title,
                    IDWriteTextFormat* heading,IDWriteTextFormat* body,float w,float h);
    int rosterChoice=-1,rosterSeat=0;
    bool picking() const {return !game && rosterChoice>=0;}
    bool playerSetup() const {return picking() && setupPage;}
    int rosterSeats() const {return editingSetup?pendingSetup.humans:options.humans;}
    bool choosingAction() const {return !choices.empty();}
    bool exchanging() const {return game && !choices.empty() && choices.front().first<765;}
    bool rosterKey(UINT key,const Board& board);
    const std::vector<Board>* catalog=nullptr;
    std::function<void(size_t)> selectCity;
    bool campaignPage=false,handoff=false;
    static std::wstring goalProgress(const Match& game,int goal);
    bool overlay() const {return campaignPage || pactsOpen || reportOpen;}
    bool pactsOpen=false;
    int missionPick=0,chosenFaction=0;
    MedalMask medals=0;
    bool campaignKey(UINT key,const Board& board);
    void drawCampaign(ID2D1DeviceContext* ctx, ID2D1SolidColorBrush* brush,IDWriteTextFormat* title,
                      IDWriteTextFormat* heading,IDWriteTextFormat* body,float w,float h);
    void drawRoster(ID2D1DeviceContext* ctx, ID2D1SolidColorBrush* brush,IDWriteTextFormat* title,
                    IDWriteTextFormat* heading,IDWriteTextFormat* body,float w,float h);
    void drawExchange(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,IDWriteTextFormat* title,
                      IDWriteTextFormat* heading,IDWriteTextFormat* body,float w,float h,const CityScene& city);
    D2D1_POINT_2F pointer{-1,-1};
    float browseBottom=0;
    UINT buttonAt(D2D1_POINT_2F point) const;
    void stopLanding();
    void sampleLanding(CityFrame& frame);
    void positionAudio(const std::vector<D2D1_POINT_2F>& markers,D2D1_RECT_F viewport) {
        sound.listen(markers,viewport,inCity3D && game!=nullptr);
    }
    bool inCity3D=false;
    int landingSite=-1;
    float forcedLanding=-1;
    const std::string& playingScore() const {return sound.currentScore();}
    bool hasMusic() const {return sound.musicAvailable();}
    void drawPanel(ID2D1DeviceContext* ctx, IDWriteFactory* write, ID2D1SolidColorBrush* brush, IDWriteTextFormat* heading,
                   IDWriteTextFormat* body, float left, float right, float top, float bottom, bool browse,int hover);
    void drawMarkers(ID2D1DeviceContext* ctx, ID2D1SolidColorBrush* brush, IDWriteTextFormat* font,
                     const std::vector<D2D1_POINT_2F>& positions,const std::vector<float>& radii,D2D1_RECT_F clip,
                     const FieldUnits::Metrics& figures);
    bool aiTurn() const;
    bool library=false,playing=false;
    std::unique_ptr<ReplayTape> tape;
    bool timelineKey(UINT key);
    void replayTick();
    bool timeline(UINT id);
    size_t clipIn=0,clipOut=0;
    bool clipPlaying=false;
    std::function<void(const std::filesystem::path&,size_t,size_t)> writeVideo;
    std::wstring highlightCaption() const;
    int focus=-1;
    bool hasDialog=false;
    std::function<bool(OPENFILENAMEW&,bool)> fileChoice;
    std::function<wchar_t(wchar_t)> keyLabel=[](wchar_t key){return key;};
    bool navigate(int delta,bool activate);
    bool symbols=false,contrast=false;
    std::wstring turnSummary() const;
    UINT playbackSpeed() const {return fast ? (speedSetting ? speedSetting : 3u) : 0u;}
    bool targetHighlighted(int district) const;
    bool forecastVisible=false;
    void refresh();
    bool resume(const std::vector<Board>& boards,UINT kind=resumeSave);
    bool confirmLeave();
    bool skipFilm();
    bool watchingFilm() const {return showing;}
    void announceDistrict(const Board& board,int district);
    void guidance(UINT model);
    const std::wstring& subtitle() const;
    void drawShow(ID2D1DeviceContext* ctx, ID2D1SolidColorBrush* brush, IDWriteTextFormat* font,
                  float width, float height);
    void verifyMedia(std::ostream& log);
    void previewFilm(unsigned frame);
    void previewDice(unsigned elapsed);

    std::unique_ptr<Match> game;
    Settings options;
    int source = -1;
    bool fast = false;
private:
    #include "desktop_extras.inl"
    std::vector<std::filesystem::path> historyFiles;
    int historyIndex=0,previewIndex=-1;
    std::unique_ptr<Match> archived;
    D2D1_RECT_F scrub{};
    void loadPreview();
    void watch(const Match& saved,std::vector<std::wstring> reasons={});
    void scrubTo(size_t order);
    unsigned pace=1;
    int optionPage=0;
    std::vector<std::pair<UINT,std::wstring>> choices;
    int occupationAmounts[5]{};
    void showChoices(UINT action);
    Settings pendingSetup;
    bool editingSetup=false,setupPage=false;
    int setupFocus=0;
    void rosterCommand(UINT id);
    std::array<ComPtr<ID2D1Bitmap1>,3> schematics;
    ID2D1Bitmap1* schematic(ID2D1DeviceContext* ctx,const CityScene& city,int type);
    bool campaignCommand(UINT id);
    int pactTarget=-1,pactLength=1,pactStars=1;
    void negotiationMenu(UINT id);
    void setupSpeech();
    void pactSpeech(const char* key,int other);
    void syncMedals();
    std::array<ComPtr<ID2D1Bitmap1>,missionCount*2> campaignPics;
    struct Results {
        unsigned lost=0,taken=0,powers=0,leaders=0,rolls=0,faces=0,sixes=0;
    };
    std::array<Results,5> results{};
    std::vector<std::array<int,5>> holdings;
    void compileReport();
    void unlock();
    bool testSession=false;
    bool finishResume(int skipped,UINT kind);
    bool adopt(std::unique_ptr<Match> loaded);
    void beginMatch(const Board& board,Settings setup);
    HMENU presets{};
    bool act(Command c,bool remote=false);
    void motion(Command c);
    bool save();
    bool saveAs();
    void checkpoint();
    std::filesystem::path pickSave(bool writing,bool journal=false);
    bool autoEnabled=true, hasAuto=false;
    int dialog(const wchar_t* body, const wchar_t* title, UINT flags);
    void menuChecks();
    void addSetting(HMENU parent, const wchar_t* label, UINT first, const std::vector<std::wstring>& choices);
    ID2D1Bitmap1* cardArt(ID2D1DeviceContext* ctx,int card,bool tall=false);
    std::array<ComPtr<ID2D1Bitmap1>,5> officerArt,officerFaces;
    ID2D1Bitmap1* portrait(ID2D1DeviceContext* ctx, int faction, bool alternate);
    ID2D1Bitmap1* valePortrait(ID2D1DeviceContext* ctx);
    HWND window;
    GameRules rules;
    std::filesystem::path art, slot;
    std::wstring notice;
    std::wstring tip;
    bool tipWarning=false;
    struct HintCache {
        const Match* match=nullptr;
        std::uint64_t history=0;
        int side=0,source=-1,dice=0,amount=0;
        UINT mode=0;
        Hint hint;
    } guidanceCache;
    std::wstring describeOrder(Command order,int actor) const;
    struct ForecastPreview {
        const Match* match=nullptr;
        std::uint64_t history=0;
        int from=-1,to=-1,dice=0;
        std::array<Forecast,2> odds{};
        bool ready[2]{};
    } prediction;
    unsigned previewCalculations=0;
    const Forecast& previewOdds(int to,bool repeat);
    HMENU gameMenu{}, setupMenu{};
    std::vector<std::pair<UINT, HMENU>> submenus;
    std::array<ComPtr<ID2D1Bitmap1>, 10> portraits;
    ComPtr<ID2D1Bitmap1> valeArt;
    ComPtr<ID2D1PathGeometry> counterPlate;
    struct Button {D2D1_RECT_F rect; UINT action;};
    std::vector<Button> buttons;
    UINT timerDelay = 0;
    HMENU speedPopup{};
    UINT speedSetting=0;
    bool inAiRun=false;
    struct TurnRecord {
        int orders=0,deployed=0,gained=0,lost=0,built=0,halls=0;
        bool acted=false;
    };
    std::array<TurnRecord,5> recap{};
    std::vector<DistrictState> previousCells;
    std::vector<std::wstring> losses;
    int recapRound=0;
    void recordOrder(int side,Command c);
    int amountMode = 1, dice = 3;
    int pressAmount(int available) const {
        return amountMode==2 ? available : std::min(available,amountMode==0 ? 1 : 3);
    }
    UINT targetMode = 0;
    bool blitz = false;
    ULONGLONG motionStart = 0;
    UINT motionDuration = 0;
    ULONGLONG landingStart=0;
    int landingRound=0;
    int motionFrom = -1, motionTo = -1;
    std::filesystem::path settings;
    SoundBank sound;
    Film film;
    PortraitMotion portraitMotion;
    bool portraitDrawn=false;
    struct Reaction {
        ULONGLONG start=0;
        int winner=-1,loser=-1,district=-1;
    } reaction;
    void drawReaction(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,IDWriteTextFormat* font,float width);
    void syncPortrait() {
        const bool enabled=picking() && !setupPage && !reducedMotion && !overlay() && !library && !showing;
        portraitMotion.select(enabled?rosterChoice:-1,FieldPlayback::nowMs(),true);
    }
    HMENU mediaMenu{},voicesMenu{},directorMenu{};
    std::array<HMENU,3> mixMenus{};
    UINT menuVisits=0;
    ULONGLONG combatUntil=0;
    std::string cinematicName;
    bool movies=true, diceEnabled=true, feeds=true, showing=false;
    bool feedDrawn=false,motionScheduled=false;
    ULONGLONG feedPausedAt=0;
    void scheduleMotion();
    std::deque<std::string> sequence;
    std::string feed;
    std::wstring caption;
    ULONGLONG videoStart=0, diceStart=0;
    struct DiceKey {float time, x,y,z, qx,qy,qz,qw, sx,sy,sz;};
    std::array<std::array<DiceKey,21>,6> tracks{};
    bool tracksLoaded=false;
    void mediaChecks();
    void mediaSettings(UINT id,const Board& board);
    void resetMedia();
    void welcome();
    void feedPanel(ID2D1DeviceContext* ctx,float left,float top,float right,float bottom);
    void show(std::wstring title, std::deque<std::string> names);
    bool advanceFilm();
    void presentAction(Command c,int side,Phase phase,const DistrictState& previous,int previousTroops,bool commander,bool earnedStar);
    void drawDice(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,float width,float height);
};
