#include "play.h"
#include "field_ui.h"
#include "save.h"
#include <commdlg.h>
#include "graphics.h"
#include <winrt/base.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

static constexpr const wchar_t* mixKeys[]={L"MusicLevel",L"EffectsLevel",L"VoiceLevel"};
static constexpr const wchar_t* speeds[]={L"1×",L"2×",L"4×",L"8×",L"Instant"};

Play::Play(HWND w, GameRules r, std::filesystem::path assets, std::filesystem::path saveSlot,
           const std::filesystem::path& ini, bool testing)
    : window(w), rules(r), art(std::move(assets)), slot(std::move(saveSlot)),settings(ini),
      sound(art.parent_path()/L"media",testing),film(art.parent_path()/L"media"),portraitMotion(art) {
    options.seed=0;testSession=testing;
    director=std::min(2u,GetPrivateProfileIntW(L"Display",L"DirectorSpeed",1,settings.c_str()));
    medals=loadProgress(slot);
    badges=GetPrivateProfileIntW(L"Progress",L"Achievements",0,settings.c_str())&((1u<<achievementCount)-1);
    slowMotion=GetPrivateProfileIntW(L"Display",L"SlowBattles",0,settings.c_str())!=0;
    options.difficulty=int(GetPrivateProfileIntW(L"Match",L"Difficulty",1,settings.c_str()));
    if (options.difficulty<0 || options.difficulty>3) options.difficulty=1;
    reducedMotion=GetPrivateProfileIntW(L"Display",L"ReducedMotion",0,settings.c_str())!=0;
    battleCamera=GetPrivateProfileIntW(L"Display",L"BattleCamera",1,settings.c_str())!=0;
    auto read=[&](const wchar_t* key) {return GetPrivateProfileIntW(L"Presentation",key,1,settings.c_str());};
    sound.effects=read(L"Effects")!=0;
    speedSetting=GetPrivateProfileIntW(L"Presentation",L"AISpeed",0,settings.c_str());
    if (speedSetting>=std::size(speeds)) speedSetting=0;
    autoEnabled=GetPrivateProfileIntW(L"Match",L"Autosave",1,settings.c_str())!=0;
    for (const auto& file:autoSlots(slot)) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(file,ec)) hasAuto=true;
    }
    for (UINT i=0;i<sound.volumeSteps.size();++i)
        sound.setVolume(i,GetPrivateProfileIntW(L"Presentation",mixKeys[i],sound.volumeSteps[i],settings.c_str()));
    sound.language=int(std::min(6u,read(L"Language")));
    sound.showCaptions(GetPrivateProfileIntW(L"Presentation",L"Captions",0,settings.c_str())!=0);
    movies=read(L"Movies")!=0;feeds=read(L"Feeds")!=0;diceEnabled=read(L"Dice")!=0;
    std::ifstream poses(art.parent_path()/L"media"/L"dice.bin",std::ios::binary);
    tracksLoaded=bool(poses.read(reinterpret_cast<char*>(tracks.data()),sizeof(tracks)));
}

void Play::addSetting(HMENU parent, const wchar_t* label, UINT first, const std::vector<std::wstring>& entries) {
    auto menu = CreatePopupMenu();
    for (size_t i = 0; i < entries.size(); ++i) AppendMenuW(menu, MF_STRING, first + i, entries[i].c_str());
    AppendMenuW(parent, MF_POPUP, reinterpret_cast<UINT_PTR>(menu), label);
    submenus.emplace_back(first, menu);
}
void Play::install(HMENU menu) {
    gameMenu = CreatePopupMenu(); setupMenu = CreatePopupMenu();
    AppendMenuW(gameMenu, MF_STRING, startMatch, L"&Play match");
    AppendMenuW(gameMenu, MF_STRING,campaignOpen,L"Campaign / Objectives\tP");
    AppendMenuW(gameMenu,MF_STRING,historyOpen,L"Match history and replays\tJ");
    AppendMenuW(gameMenu, MF_STRING, watchMatch, L"&Watch AI match");
    presets=CreatePopupMenu();
    AppendMenuW(presets,MF_STRING,skirmish,L"Quick    /    Duel for two halls");
    AppendMenuW(presets,MF_STRING,skirmish+1,L"Survival    /    Five factions, ten rounds");
    AppendMenuW(presets,MF_STRING,skirmish+2,L"Domination    /    Last faction standing");
    AppendMenuW(gameMenu,MF_POPUP,UINT_PTR(presets),L"Skirmish presets");
    AppendMenuW(gameMenu,MF_STRING,dailyChallenge,L"Daily challenge    /    Offline, UTC");
    AppendMenuW(gameMenu,MF_STRING,statistics,L"Statistics and achievements\tF4");
    AppendMenuW(gameMenu, MF_STRING, writeSave, L"Quick &save\tCtrl+S");
    AppendMenuW(gameMenu, MF_STRING, resumeSave, L"&Resume quick save\tCtrl+O");
    AppendMenuW(gameMenu, MF_STRING, writeNamed, L"Save match as…\tCtrl+Shift+S");
    AppendMenuW(gameMenu, MF_STRING, openNamed, L"Open match…\tCtrl+Shift+O");
    AppendMenuW(gameMenu, MF_STRING, resumeAuto, L"Resume latest autosave");
    AppendMenuW(gameMenu, MF_STRING, autoToggle, L"Autosave at the start of your turn");
    AppendMenuW(gameMenu, MF_STRING, leaveMatch, L"&Return to city boards");
    AppendMenuW(gameMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(gameMenu, MF_STRING, nextPhase, L"Advance phase\tEnter");
    AppendMenuW(gameMenu, MF_STRING, fastForward, L"Fast-forward AI\tF");
    speedPopup=CreatePopupMenu();
    for (UINT i=0;i<std::size(speeds);++i) AppendMenuW(speedPopup,MF_STRING,speedMenu+i,speeds[i]);
    AppendMenuW(gameMenu,MF_POPUP,reinterpret_cast<UINT_PTR>(speedPopup),L"AI playback speed");
    AppendMenuW(gameMenu,MF_STRING,aiRecap,L"AI turn recap\tR");
    AppendMenuW(gameMenu, MF_STRING, commanderPower, L"Commander ability\tA");
    AppendMenuW(gameMenu, MF_STRING, autoAttack, L"Auto-attack selected target");
    AppendMenuW(gameMenu, MF_STRING, occupation, L"Redistribute after capture…");
    AppendMenuW(gameMenu, MF_STRING, chooseFacility, L"Build facility…");
    AppendMenuW(gameMenu, MF_STRING,offerDialog,L"Ceasefires…\tN");
    AppendMenuW(gameMenu, MF_STRING, tradeStars, L"Trade stars…");
    AppendMenuW(gameMenu, MF_STRING, fireMissile, L"Fire a missile base");
    AppendMenuW(gameMenu, MF_STRING, useAirlift, L"Mayor's airlift");
    AppendMenuW(gameMenu, MF_STRING, cancelTarget, L"Cancel selection\tEsc");
    AppendMenuW(gameMenu, MF_STRING, commanderInfo, L"Commander details\tI");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(gameMenu), L"&Match");
    std::vector<std::wstring> names;
    for (auto& f : factions) names.emplace_back(f.name);
    AppendMenuW(setupMenu,MF_STRING,rosterOpen,L"Choose commander…\tC");
    AppendMenuW(setupMenu,MF_STRING,setupPlayers,L"Player setup…");
    AppendMenuW(setupMenu,MF_SEPARATOR,0,nullptr);
    addSetting(setupMenu, L"Your faction", factionMenu, names);
    addSetting(setupMenu, L"Your commander", commanderMenu, {L"Faction leader", L"Field team", L"Vanguard"});
    addSetting(setupMenu, L"Players", countMenu, {L"2", L"3", L"4", L"5"});
    addSetting(setupMenu, L"Opponent presets", styleMenu, {L"Mixed", L"Defensive", L"Balanced", L"Aggressive", L"Opportunistic", L"Strategic"});
    addSetting(setupMenu, L"Town halls to win", goalMenu, {L"2", L"3", L"4", L"5"});
    addSetting(setupMenu, L"Fortification", fortifyMenu, {L"Adjacent", L"Connected friendly path"});
    addSetting(setupMenu,L"AI difficulty",difficultyMenu,{L"Easy",L"Normal",L"Hard",L"Expert"});
    AppendMenuW(setupMenu,MF_SEPARATOR,0,nullptr);
    addSetting(setupMenu,L"Local players",seatsLocal,{L"Solo",L"2 on this PC",L"3 on this PC",L"4 on this PC",L"5 on this PC"});
    addSetting(setupMenu,L"Starting districts",allocation,{L"Automatic",L"Manual selection (3+ players)"});
    addSetting(setupMenu,L"Neutral factions (2 players)",neutralCount,{L"None",L"1",L"2",L"3"});
    addSetting(setupMenu,L"Negotiations",diplomacyChoice,{L"Off",L"Ceasefire offers"});
    addSetting(setupMenu,L"Victory",victoryChoice,{L"Town halls",L"Last faction standing"});
    addSetting(setupMenu,L"Ceasefire card (PC)",finalChoice,{L"Off",L"Round 10",L"Round 15",L"Round 20"});
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(setupMenu), L"&Setup");
    mediaMenu=CreatePopupMenu();voicesMenu=CreatePopupMenu();
    const wchar_t* mixers[]={L"Music volume",L"Effects volume",L"Voice volume"};
    const wchar_t* steps[]={L"Off",L"25%",L"50%",L"75%",L"100%"};
    for (UINT bus=0;bus<mixMenus.size();++bus) {
        auto submenu=mixMenus[bus]=CreatePopupMenu();
        for (UINT step=0;step<5;++step) AppendMenuW(submenu,MF_STRING,volumeMenu+5*bus+step,steps[step]);
        AppendMenuW(mediaMenu,MF_POPUP|((!bus && !hasMusic())?MF_GRAYED:0),reinterpret_cast<UINT_PTR>(submenu),mixers[bus]);
    }
    AppendMenuW(mediaMenu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(mediaMenu,MF_STRING,soundToggle,L"Sound effects");
    const wchar_t* languages[]={L"Off",L"English",L"Deutsch",L"Français",L"Português (Brasil)",L"Русский",L"Español"};
    for (UINT i=0;i<std::size(languages);++i) AppendMenuW(voicesMenu,MF_STRING,voiceMenu+i,languages[i]);
    AppendMenuW(mediaMenu,MF_POPUP,reinterpret_cast<UINT_PTR>(voicesMenu),L"Voice language");
    AppendMenuW(mediaMenu,MF_STRING,captionToggle,L"English captions");
    AppendMenuW(mediaMenu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(mediaMenu,MF_STRING,movieToggle,L"City and battle cinematics");
    AppendMenuW(mediaMenu,MF_STRING,feedToggle,L"Faction videos in sidebar");
    AppendMenuW(mediaMenu,MF_STRING,diceToggle,L"Animated dice");
    AppendMenuW(mediaMenu,MF_STRING,replayIntro,L"Replay city welcome");
    AppendMenuW(mediaMenu,MF_STRING,previewLanding,L"Preview or stop dropship landing\tD");
    AppendMenuW(mediaMenu,MF_STRING,previewRelay,L"Preview or stop satellite relay\tY");
    AppendMenuW(mediaMenu,MF_STRING,previewFlyover,L"Preview or stop flyover\tU");
    AppendMenuW(mediaMenu,MF_STRING,previewClash,L"Street battle    ·    5 vs 3");
    AppendMenuW(mediaMenu,MF_STRING,followClashes,L"Auto-follow battles\tF3");
    AppendMenuW(mediaMenu,MF_STRING,slowBattles,L"Slow motion in battles");
    directorMenu=CreatePopupMenu();
    AppendMenuW(directorMenu,MF_STRING,directorSpeed,L"Slow   ·   0.44×");
    AppendMenuW(directorMenu,MF_STRING,directorSpeed+1,L"Cinematic   ·   0.64×");
    AppendMenuW(directorMenu,MF_STRING,directorSpeed+2,L"Brisk   ·   0.91×");
    AppendMenuW(mediaMenu,MF_POPUP,UINT_PTR(directorMenu),L"Camera speed");
    HMENU support=CreatePopupMenu();
    AppendMenuW(support,MF_STRING,previewWalker,L"Weller    ·    Mech support");
    AppendMenuW(support,MF_STRING,previewCover,L"Brook    ·    Anti-air cover");
    AppendMenuW(support,MF_STRING,previewOrbital,L"Brin    ·    Orbital strike");
    AppendMenuW(support,MF_STRING,previewNuclear,L"DomCommander    ·    Nuclear explosion");
    AppendMenuW(mediaMenu,MF_POPUP,reinterpret_cast<UINT_PTR>(support),L"Commander scenes");
    AppendMenuW(mediaMenu,MF_STRING,tacticalAdvice,L"IRIS tactical advice\tG");
    AppendMenuW(mediaMenu,MF_STRING,reduceMotion,L"Reduced motion");
    AppendMenuW(mediaMenu,MF_STRING,briefing,L"Mission briefing");
    AppendMenuW(mediaMenu,MF_STRING,cityAdvice,L"City strategy advice");
    AppendMenuW(mediaMenu,MF_STRING,irisHelp,L"IRIS phase or facility help\tH");
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(mediaMenu),L"&Presentation");
    if (hasMusic() && sound.volumeSteps[0]) SetTimer(window,scoreTimer,32,nullptr);
    SetTimer(window,21,2500,nullptr);
    SetTimer(window,22,250,nullptr);
    extrasInstall(menu);
    menuChecks();
}
void Play::menuChecks() {
    CheckMenuRadioItem(directorMenu,directorSpeed,directorSpeed+2,directorSpeed+director,MF_BYCOMMAND);
    extrasChecks();
    EnableMenuItem(mediaMenu,previewClash,MF_BYCOMMAND|(!game && !library && !showing && !overlay() && !picking()?MF_ENABLED:MF_GRAYED));
    mediaChecks();
    for (UINT id:{previewLanding,previewRelay,previewFlyover,previewWalker,previewCover,previewOrbital,previewNuclear})
        EnableMenuItem(mediaMenu,id,MF_BYCOMMAND|(!fast && !showing && !aiTurn() && !tape && !library && !handoff?MF_ENABLED:MF_GRAYED));
    EnableMenuItem(mediaMenu,tacticalAdvice,MF_BYCOMMAND|(game && !tape && !handoff && !overlay() &&
                   game->winner<0 && !aiTurn() && !showing?MF_ENABLED:MF_GRAYED));
    CheckMenuItem(mediaMenu,reduceMotion,MF_BYCOMMAND|(reducedMotion?MF_CHECKED:MF_UNCHECKED));
    CheckMenuItem(mediaMenu,slowBattles,MF_BYCOMMAND|(slowMotion?MF_CHECKED:MF_UNCHECKED));
    CheckMenuItem(mediaMenu,followClashes,MF_BYCOMMAND|(battleCamera?MF_CHECKED:MF_UNCHECKED));
    int selectedOptions[] = {options.humanFaction, options.lineup()[0]/5, options.seats - 2,
                     options.forcedStyle + 1, options.hallsToWin - 2, int(options.connectedFortify),options.difficulty,
                     options.humans-1,int(options.manual),options.neutrals,int(options.diplomacy),int(options.conquest),
                     options.finalRound?options.finalRound/5-1:0};
    for (size_t i = 0; i < submenus.size(); ++i) {
        auto [first, menu] = submenus[i];
        if (first == commanderMenu) {
            for (int row=0;row<3;++row)
                ModifyMenuW(menu,first+row,MF_BYCOMMAND|MF_STRING,first+row,cardName(options.humanFaction+5*row));
        }
        CheckMenuRadioItem(menu, first, first + GetMenuItemCount(menu) - 1, first + selectedOptions[i], MF_BYCOMMAND);
    }
    auto enable = [&](UINT id, bool on){EnableMenuItem(gameMenu, id, MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED));};
    enable(startMatch, !game && !campaignPage); enable(watchMatch, !game && !campaignPage); enable(leaveMatch, !!game);
    const bool available=!game && !library && !overlay() && !picking() && !showing;
    EnableMenuItem(gameMenu,4,MF_BYPOSITION|(available?MF_ENABLED:MF_GRAYED));
    enable(dailyChallenge,available);
    enable(statistics,reportOpen || (!library && !overlay() && !picking() && !showing && !handoff && choices.empty()));
    enable(historyOpen,!overlay() && (!game || tape));
    enable(campaignOpen,!showing && !pactsOpen && (!game || game->isCampaign()));
    enable(offerDialog,game && game->settings.diplomacy && !aiTurn() && !handoff && !campaignPage && game->winner<0);
    std::error_code ec;
    enable(writeSave, !!game); enable(resumeSave, !game && std::filesystem::is_regular_file(slot,ec));
    enable(writeNamed,!!game);enable(openNamed,!game);enable(resumeAuto,!game && hasAuto);
    CheckMenuItem(gameMenu,autoToggle,MF_BYCOMMAND|(autoEnabled?MF_CHECKED:MF_UNCHECKED));
    enable(nextPhase, handoff || (game && !aiTurn() && !campaignPage && game->winner < 0 && game->pendingRegion < 0 &&
           (game->phase==Phase::Attack || game->phase==Phase::Neutral || game->phase==Phase::Fortify ||
           (game->phase==Phase::Draft && !game->draft))));
    enable(fastForward, aiTurn()); enable(commanderPower, game && !aiTurn() && game->canArm());
    enable(autoAttack, game && !aiTurn() && game->phase == Phase::Attack);
    bool human=game && !aiTurn() && !campaignPage && !handoff && game->winner<0 && game->pendingRegion<0;
    bool draft=human && game->phase==Phase::Draft && game->players[game->current].stars>0;
    bool attack=human && game->phase==Phase::Attack;
    enable(chooseFacility,draft && (game->facilityEnabled(1)||game->facilityEnabled(2)||game->facilityEnabled(3))); enable(tradeStars,draft);
    bool hasMissile=attack && std::any_of(game->cells.begin(),game->cells.end(),[&](auto& c){
        return c.owner==game->current && c.facility==Facility::Missile && !c.fired;});
    enable(fireMissile,hasMissile); enable(useAirlift,attack && game->current==game->mayor && !game->airlifted);
    enable(occupation,attack && game->occupationMinimum>0);
    enable(cancelTarget,human && (source>=0 || targetMode));
    CheckMenuItem(gameMenu, fastForward, MF_BYCOMMAND | (fast ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuRadioItem(speedPopup,speedMenu,speedMenu+4,speedMenu+speedSetting,MF_BYCOMMAND);
    enable(aiRecap,game && recapRound>0);
    CheckMenuItem(gameMenu, autoAttack, MF_BYCOMMAND | (blitz ? MF_CHECKED : MF_UNCHECKED));
    if (tape || library || remoteTurn()) {
        for (auto id:{startMatch,watchMatch,writeSave,writeNamed,resumeSave,openNamed,resumeAuto,autoToggle,nextPhase,
                      fastForward,aiRecap,commanderPower,autoAttack,occupation,chooseFacility,offerDialog,tradeStars,
                      fireMissile,useAirlift,cancelTarget,commanderInfo,campaignOpen}) enable(id,false);
    }
    auto top = GetMenu(window);
    if (top) {
        EnableMenuItem(top, 0, MF_BYPOSITION | (game || library || campaignPage ? MF_GRAYED : MF_ENABLED));
        // The picker stages its own setup. Do not edit live settings underneath it.
        EnableMenuItem(top, 2, MF_BYPOSITION | (game || library || campaignPage || picking() ? MF_GRAYED : MF_ENABLED));
    }
}
bool Play::aiTurn() const { return !tape && game && game->winner < 0 && !game->players[game->current].human; }
int Play::dialog(const wchar_t* body, const wchar_t* title, UINT flags) {
    KillTimer(window,playTimer);
    timerDelay = 0;
    hasDialog=true;
    int choice = MessageBoxW(window,body,title,flags);
    hasDialog=false;
    refresh();
    return choice;
}
bool Play::save() {
    if (!game || tape || library || remoteTurn()) return false;
    try {
        syncMedals();
        saveMatch(game->isCampaign()?missionPath(slot,game->settings.mission):slot,*game);
    }
    catch (const std::exception& e) {
        dialog(winrt::to_hstring(e.what()).c_str(),L"Could not save the match",MB_OK | MB_ICONERROR);
        return false;
    }
    notice = L"Match saved.";
    refresh();
    return true;
}
std::filesystem::path Play::pickSave(bool writing,bool journal) {
    auto dir=slot.parent_path()/(fileChoice?slot.stem().wstring()+L"-Saves":L"Saves");
    if(!journal)std::filesystem::create_directories(dir);
    std::vector<wchar_t> filename(32768);
    if (writing && game) {
        auto label=game->board.name+L" - round "+std::to_wstring(game->round)+L".sav";
        if (label.size()<filename.size()) std::copy(label.begin(),label.end(),filename.begin());
    }
    OPENFILENAMEW dlg{};
    dlg.lStructSize=sizeof(dlg);dlg.hwndOwner=window;
    dlg.lpstrTitle=journal?L"Review an agent journal":writing?L"Save match as":L"Open saved match";
    dlg.lpstrFilter=journal?L"Agent journals (*.jsonl)\0*.jsonl\0":L"Risk Console matches (*.sav)\0*.sav\0";
    dlg.lpstrInitialDir=journal?nullptr:dir.c_str();dlg.lpstrDefExt=journal?L"jsonl":L"sav";
    dlg.lpstrFile=filename.data();dlg.nMaxFile=DWORD(filename.size());
    dlg.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_HIDEREADONLY|OFN_DONTADDTORECENT|
              (writing ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    KillTimer(window,playTimer);timerDelay=0;
    BOOL chosen=fileChoice?fileChoice(dlg,writing):(writing?GetSaveFileNameW(&dlg):GetOpenFileNameW(&dlg));
    DWORD error=chosen || fileChoice ? 0 : CommDlgExtendedError();
    refresh();
    if (error) throw std::runtime_error("Could not open the file chooser.");
    return chosen ? std::filesystem::path(filename.data()) : std::filesystem::path{};
}
bool Play::saveAs() {
    if (!game || tape || library || remoteTurn()) return false;
    try {
        auto name=pickSave(true);
        if (name.empty()) return false;
        saveMatch(name,*game);
        notice=L"Saved "+name.filename().wstring();
        refresh();return true;
    } catch (const std::exception& e) {
        dialog(winrt::to_hstring(e.what()).c_str(),L"Could not save the match",MB_OK|MB_ICONERROR);
        return false;
    }
}
void Play::checkpoint() {
    if (tape || library) return;
    if (game && game->isCampaign()) {
        try {
            syncMedals();
            saveMatch(missionPath(slot,game->settings.mission),*game);
        } catch (const std::exception&) {notice=L"Campaign save failed. Use Save match as to keep a copy.";}
        return;
    }
    if (!autoEnabled || !game || game->winner>=0 || !game->players[game->current].human) return;
    try {writeCheckpoint(slot,*game);hasAuto=true;}
    catch (const std::exception&) {notice=L"Autosave failed. Use Save match as to keep a copy.";}
}
bool Play::resume(const std::vector<Board>& boards,UINT kind) {
    if (game || library || tape) return false;
    std::error_code ec;
    if (kind==resumeSave && !std::filesystem::is_regular_file(slot,ec)) return false;
    int skipped=0;
    try {
        if (kind==resumeAuto) {
            if (!hasAuto) return false;
            game=recoverCheckpoint(slot,boards,rules,skipped);
        } else {
            auto name=kind==openNamed ? pickSave(false) : kind==campaignResume?missionPath(slot,missionPick):slot;
            if (name.empty()) return false;
            auto loaded=loadMatch(name,boards,rules);
            if (kind==campaignResume && loaded->settings.mission!=missionPick)
                throw std::runtime_error("Checkpoint belongs to a different mission.");
            game=std::move(loaded);
        }
    }
    catch (const std::exception& e) {
        dialog(winrt::to_hstring(e.what()).c_str(),L"Could not resume the match",MB_OK | MB_ICONERROR);
        return false;
    }
    return finishResume(skipped,kind);
}
bool Play::adopt(std::unique_ptr<Match> loaded) {
    if (!loaded || game || library || tape || !catalog || !selectCity) return false;
    auto board=std::find_if(catalog->begin(),catalog->end(),[&](const Board& b){return &b==&loaded->board;});
    if (board==catalog->end()) return false;
    selectCity(size_t(board-catalog->begin()));
    game=std::move(loaded);
    return finishResume(0,resumeSave);
}
bool Play::finishResume(int skipped,UINT kind) {
    source=-1; targetMode=0; blitz=fast=inAiRun=false; recapRound=0;tip.clear();prediction={};guidanceCache={};
    stopLanding();landingRound=0;rosterChoice=-1;
    fieldBattle={};
    turnOverview=true;
    campaignPage=false;
    handoff=!extrasHosting() && game->settings.humans>1 && game->winner<0 && !aiTurn();
    if (game->isCampaign()) {
        missionPick=game->settings.mission;
        try {syncMedals();} catch (const std::exception&) {notice=L"Could not save medals.";refresh();return true;}
    }
    notice=skipped ? L"Newer autosave failed verification. An earlier turn was restored." :
           kind==resumeAuto ? L"Autosave restored." : L"Saved match resumed.";
    refresh(); return true;
}
bool Play::confirmLeave() {
    if (!game || tape) return true;
    if (remoteTurn()) return dialog(L"Disconnect and leave the network match?",L"Leave match",MB_YESNO|MB_ICONQUESTION)==IDYES;
    if (game->isCampaign() && save()) return true;
    if (game->winner >= 0 && !game->isCampaign()) return true;
    int choice=dialog(L"Save this match before leaving?",L"Leave match",MB_YESNOCANCEL | MB_ICONQUESTION);
    return choice==IDNO || (choice==IDYES && save());
}
void Play::refresh() {
    syncPortrait();
    scheduleMotion();
    if (!game) {guidanceCache={};turnOverview=false;}
    if (!game || reducedMotion || tape || handoff) reaction={};
    bool cpu=aiTurn();
    if (cpu && !inAiRun) {
        fast=speedSetting!=0;
        stopLanding();
        recapRound=0;
        if (fast && !showing) resetMedia();
    }
    inAiRun=cpu;
    if (!cpu) fast=false;
    auto speed=playbackSpeed();
    UINT delay=cpu && !showing && !campaignPage ? (speed==4 ? 10u : UINT(std::max(20,rules.actionDelayMs/(1<<speed)))) : 0;
    if (timerDelay != delay) {
        KillTimer(window, playTimer);
        if (delay && !SetTimer(window, playTimer, delay, nullptr)) winrt::throw_last_error();
        timerDelay = delay;
    }
    menuChecks();
    InvalidateRect(window, nullptr, FALSE);
}
bool Play::rosterKey(UINT key,const Board& board) {
    if (!picking()) return false;
    if (playerSetup()) {
        const int n=pendingSetup.seats;
        if (key==VK_ESCAPE || key=='C') return command(setupCancel,board);
        if (key>='1' && key<'1'+UINT(pendingSetup.humans)) return command(setupEdit+key-'1',board);
        if (key==VK_SPACE) return command(setupAccept,board);
        if (key==VK_UP || key==VK_DOWN || key==VK_TAB) {
            setupFocus=(setupFocus+(key==VK_UP?n+1:1))%(n+2);
            pointer={-1,-1};
            InvalidateRect(window,nullptr,FALSE);
            return true;
        }
        if (key==VK_ADD || key==VK_OEM_PLUS) return command(setupMore,board);
        if (key==VK_SUBTRACT || key==VK_OEM_MINUS) return command(setupFewer,board);
        if (key==VK_RETURN) {
            if (setupFocus==n) return command(setupAccept,board);
            if (setupFocus==n+1) return command(n==5?setupFewer:setupMore,board);
            return command((setupFocus<pendingSetup.humans?setupEdit:setupRole)+setupFocus,board);
        }
        if (key==VK_LEFT || key==VK_RIGHT) {
            if (setupFocus>0 && setupFocus<n) return command(setupRole+setupFocus,board);
            return command(key==VK_LEFT?setupFewer:setupMore,board);
        }
        return key!=VK_F11;
    }
    if (key>='1' && key<'1'+UINT(rosterSeats())) return command(rosterSeatMenu+key-'1',board);
    if (key==VK_RETURN) return command(rosterAccept,board);
    if (key==VK_ESCAPE || key=='C') return command(rosterCancel,board);
    int choice=rosterChoice;
    if (key==VK_UP || key==VK_DOWN)
        choice=choice/5*5+(choice%5+(key==VK_DOWN?1:4))%5;
    else if (key==VK_LEFT || key==VK_RIGHT || key==VK_TAB) choice=(choice+(key==VK_LEFT?10:5))%15;
    else return key!=VK_F11;
    return command(rosterSlot+choice,board);
}
void Play::beginMatch(const Board& board,Settings setup) {
    if(setup.manual || board.name!=homeCity) setup.home=-1;
    if(setup.manual) setup.homeTroops=0;
    if (!testSession) setup.portable=true;
    if (!setup.seed) setup.seed=std::random_device{}();
    game=std::make_unique<Match>(board,rules,setup);
    fieldBattle={};
    turnOverview=inCity3D;
    source=-1;targetMode=0;fast=inAiRun=false;recapRound=0;blitz=false;notice.clear();
    landingRound=0;
    resetMedia();
    checkpoint();
    if (!setup.spectator) welcome();
}
bool Play::command(UINT id, const Board& board) {
    if (extrasCommand(id,board)) return true;
    if (remoteTurn() && ((id>=nextPhase && id<=occupation) || (id>=offerDialog && id<=sendOffer))) return true;
    if (id>=directorSpeed && id<directorSpeed+3) {
        director=id-directorSpeed;
        std::error_code ec;
        std::filesystem::create_directories(settings.parent_path(),ec);
        WritePrivateProfileStringW(L"Display",L"DirectorSpeed",std::to_wstring(director).c_str(),settings.c_str());
        refresh();return true;
    }
    if (id==statistics || reportOpen) {
        if (id==statistics && (reportOpen || (!library && !overlay() && !picking() && !showing && !handoff && choices.empty()))) {
            if (!reportOpen) compileReport();
            reportOpen=!reportOpen;focus=-1;buttons.clear();refresh();
        }
        return true;
    }
    if (id>=skirmish && id<=dailyChallenge) {
        if (game || picking() || overlay() || library || !catalog || !selectCity) return true;
        SYSTEMTIME utc{};GetSystemTime(&utc);
        const unsigned date=10000u*utc.wYear+100u*utc.wMonth+utc.wDay;
        const bool daily=id==dailyChallenge;
        auto setup=presetSettings(int(id-skirmish),daily?date:options.seed,options.lineup()[0]);
        if (!daily) setup.difficulty=options.difficulty;
        const auto index=daily?size_t(dailyBoard(date)):size_t(&board-catalog->data());
        if (index>=catalog->size()) return true;
        if (daily) selectCity(index);
        beginMatch(catalog->at(index),setup);
        if (daily) notice=L"Daily challenge   /   "+std::to_wstring(date)+L" UTC";
        refresh();return true;
    }
    if (!choices.empty()) {
        if ((id==760 || id==761) && choices.size()>5) {
            optionPage=id==760 ? 0:1;focus=0;pointer={-1,-1};buttons.clear();refresh();return true;
        }
        const bool switching=(id==tradeStars || id==chooseFacility || id==recruitCommander) && game && game->phase==Phase::Draft;
        bool picked=std::any_of(choices.begin(),choices.end(),[id](const auto& choice){return choice.first==id;});
        choices.clear();buttons.clear();focus=-1;
        if (picked && id>=765 && id<770) {
            act({Order::Occupy,game->lastFrom,game->lastTo,occupationAmounts[id-765]});refresh();return true;
        }
        if (!picked && !switching && id!=leaveMatch && id!=writeSave && id!=writeNamed) {refresh();return true;}
        // A confirmed exchange replaces any unplaced facility. Re-selecting the
        // same facility should keep placement active, while Cancel preserves it.
        if (picked || id==recruitCommander) {targetMode=0;source=-1;tip.clear();}
    }
    if ((id>=historyOpen && id<historyRow+5) || (id>=markIn && id<=resetHighlight)) return timeline(id);
    if ((tape || library) && id>=startMatch && id<historyOpen && id!=reduceMotion && id!=followClashes &&
        !(id>=soundToggle && id<=feedToggle) && !(id>=captionToggle && id<briefing) &&
        !(id>=volumeMenu && id<volumeMenu+15)) {
        if (id==leaveMatch || id==cancelTarget) timeline(historyBack);
        return true;
    }
    if (id>=campaignOpen && id<=sendOffer) return campaignCommand(id);
    if (handoff && id==nextPhase) return campaignCommand(handoffConfirm);
    if ((overlay() || handoff) && id>=startMatch && id<campaignOpen && id!=leaveMatch && id!=writeSave && id!=writeNamed)
        return true;
    if (id>=difficultyMenu && id<difficultyMenu+4) {
        if (!game) {
            options.difficulty=int(id-difficultyMenu);
            std::error_code ec;
            std::filesystem::create_directories(settings.parent_path(),ec);
            WritePrivateProfileStringW(L"Match",L"Difficulty",std::to_wstring(options.difficulty).c_str(),settings.c_str());
            refresh();
        }
        return true;
    }
    if (!game && ((id>=rosterOpen && id<=setupPlayers) || (id>=rosterSlot && id<rosterSeatMenu+5) ||
                  (id>=setupFewer && id<setupEdit+5))) {
        const int before=rosterChoice;
        rosterCommand(id);
        if (picking() && !playerSetup() && (before!=rosterChoice || id==rosterOpen || id>=setupEdit))
            sound.commander(rosterChoice,"select");
        sound.effect(id==rosterCancel || id==setupCancel?"UI_ButtonBack":"UI_Button");
        refresh();return true;
    }
    if (id==slowBattles) {
        slowMotion=!slowMotion;
        std::error_code ec;
        std::filesystem::create_directories(settings.parent_path(),ec);
        WritePrivateProfileStringW(L"Display",L"SlowBattles",slowMotion?L"1":L"0",settings.c_str());
        refresh();return true;
    }
    if (id==followClashes) {
        battleCamera=!battleCamera;
        if (!battleCamera) fieldBattle.requestCamera=fieldBattle.following=false;
        else if (fieldBattle.action.active() && !fieldBattle.demo) fieldBattle.requestCamera=true;
        std::error_code ec;
        std::filesystem::create_directories(settings.parent_path(),ec);
        WritePrivateProfileStringW(L"Display",L"BattleCamera",battleCamera?L"1":L"0",settings.c_str());
        refresh();return true;
    }
    if (id==reduceMotion) {
        reducedMotion=!reducedMotion;
        if (reducedMotion) {diceStart=0;motionDuration=0;stopLanding();fieldBattle.finish();}
        std::error_code ec;
        std::filesystem::create_directories(settings.parent_path(),ec);
        WritePrivateProfileStringW(L"Display",L"ReducedMotion",reducedMotion?L"1":L"0",settings.c_str());
        refresh();return true;
    }
    if (id==writeNamed) {saveAs();return true;}
    if (id==autoToggle) {
        autoEnabled=!autoEnabled;
        std::error_code ec;
        std::filesystem::create_directories(settings.parent_path(),ec);
        WritePrivateProfileStringW(L"Match",L"Autosave",autoEnabled?L"1":L"0",settings.c_str());
        refresh();return true;
    }
    if (id>=speedMenu && id<speedMenu+std::size(speeds)) {
        speedSetting=id-speedMenu;
        std::error_code ec;
        std::filesystem::create_directories(settings.parent_path(),ec);
        WritePrivateProfileStringW(L"Presentation",L"AISpeed",std::to_wstring(speedSetting).c_str(),settings.c_str());
        fast=aiTurn() && speedSetting!=0;
        if (fast) resetMedia();
        refresh();return true;
    }
    if (id==aiRecap) {
        auto body=turnSummary();
        if (!body.empty()) dialog(body.c_str(),L"AI turn recap",MB_OK);
        return true;
    }
    if (id>=volumeMenu && id<volumeMenu+15) {
        UINT bus=(id-volumeMenu)/5,step=(id-volumeMenu)%5;
        sound.setVolume(bus,step);
        std::error_code ec;
        std::filesystem::create_directories(settings.parent_path(),ec);
        WritePrivateProfileStringW(L"Presentation",mixKeys[bus],std::to_wstring(step).c_str(),settings.c_str());
        if (bus==0) {
            if (hasMusic() && step) SetTimer(window,scoreTimer,32,nullptr);
            else KillTimer(window,scoreTimer);
        }
        scoreTick();refresh();return true;
    }
    if (id < startMatch || id > tradeMenu + 10) return false;
    if (id>=soundToggle && id<=cityAdvice) {mediaSettings(id,board);refresh();return true;}
    if (showing && id!=leaveMatch && id!=writeSave) {
        if (id==cancelTarget || id==fastForward || id==nextPhase) skipFilm();
        if (id!=fastForward || !aiTurn()) return true;
    }
    if (!fast && (id==amountChoice || id==rollChoice || id==autoAttack || id==commanderInfo ||
        id==chooseFacility || id==commanderPower || id==tradeStars ||
        (id>=factionMenu && id<outlawMenu))) sound.effect("UI_Button");
    if (id==cancelTarget) {stopLanding();sound.effect("UI_ButtonBack");}
    if (id == commanderInfo) {
        int idCard=game?game->players[game->current].card():options.lineup()[0];
        std::wstring title=cardName(idCard);
        std::wstring information=std::wstring(cardAbility(idCard))+L"\n\n"+cardHelp(idCard) +
            L"\n\nArm during the attack phase. Attack from the commander's district to activate.";
        dialog(information.c_str(),title.c_str(),MB_OK);
        return true;
    }
    if (id == writeSave) {save(); return true;}
    if (!game) {
        if (id==startMatch || id==watchMatch || (id>=factionMenu && id<commanderMenu+3)) rosterChoice=-1;
        if (id == startMatch || id == watchMatch) {
            auto setup=options;
            setup.spectator=id==watchMatch;
            beginMatch(board,setup);
        } else if (id >= factionMenu && id < factionMenu + 5) {
            options.chooseLocal(0,int(id-factionMenu)+5*(options.lineup()[0]/5));
            sound.commander(options.lineup()[0],"select");
        } else if (id >= commanderMenu && id < commanderMenu + 3) {
            options.chooseLocal(0,options.humanFaction+5*int(id-commanderMenu));
            sound.commander(options.lineup()[0],"select");
        }
        else if (id >= countMenu && id < countMenu + 4) {
            options.seats = 2 + id - countMenu;
            rosterChoice=-1;
            options.resizeLocal(std::min(options.seats,options.humans));
            if (options.seats>2) options.neutrals=0;else options.manual=false;
        }
        else if (id >= styleMenu && id < styleMenu + 6) options.forcedStyle = int(id - styleMenu) - 1;
        else if (id >= goalMenu && id < goalMenu + 4) options.hallsToWin = 2 + id - goalMenu;
        else if (id >= fortifyMenu && id < fortifyMenu + 2) options.connectedFortify = id != fortifyMenu;
    } else if (id == leaveMatch) {
        if (confirmLeave()) {
            resetMedia();
            stopLanding();handoff=pactsOpen=false;campaignPage=game->isCampaign();
            game.reset();fieldBattle={};turnOverview=false;
            ++menuVisits; source = -1; targetMode=0; motionDuration=0; scheduleMotion();
        }
    } else if (id == fastForward && aiTurn()) {fast = !fast;if (fast) {fieldBattle.finish();resetMedia();}}
    else if (!aiTurn() && game->winner < 0) {
        if (id == nextPhase) act({Order::EndPhase});
        else if (id == commanderPower) act({Order::ArmPower});
        else if (game->pendingRegion<0 && ((id==occupation && game->occupationMinimum) ||
                 ((id==chooseFacility || id==tradeStars) && game->phase==Phase::Draft))) showChoices(id);
        else if (id>tradeMenu && id<=tradeMenu+10) act({Order::Trade,-1,-1,int(id-tradeMenu)});
        else if (id == takeFunds) act({Order::CouncilFunds});
        else if (id >= outlawMenu && id < outlawMenu + 5) act({Order::Outlaw,-1,int(id - outlawMenu)});
        else if (id == cancelTarget) {targetMode=0;source=-1;tip.clear();}
        else if (id == recruitCommander || (id>=buildMilitary && id<=useAirlift)) {
            targetMode=targetMode==id?0:id; source=-1;tip.clear();
            if (id>=buildMilitary && id<=buildMissile && targetMode) sound.say("Draft_PlaceFacility_01");
        }
        else if (id == amountChoice) {amountMode = (amountMode + 1) % 3;tip.clear();}
        else if (id == rollChoice) {dice = dice % 3 + 1;tip.clear();}
        else if (id == autoAttack) blitz = !blitz;
    }
    refresh(); return true;
}
bool Play::act(Command c,bool remote) {
    if (!game || tape || (remote!=remoteTurn())) return false;
    int oldSide = game->current; auto oldPhase = game->phase;
    // Reject invalid clicks before looking up sites or asking about a treaty.
    if (auto check=game->validate(oldSide,c);!check) {
        tip=check.explanation();tipWarning=true;
        return false;
    }
    auto previous=c.targetDistrict()>=0 ? game->cells[c.to] : DistrictState{};
    int troops=c.sourceDistrict()>=0 ? game->cells[c.from].troops : 0;
    bool commander=previous.owner>=0 && game->players[previous.owner].commander==c.to;
    bool charged=game->armed;
    bool earnedStar=c.order==Order::EndPhase && oldPhase==Phase::Fortify && game->captured;
    const bool recording=!game->players[oldSide].human;
    const bool setup=game->placing();
    auto before=game->treaties;
    const auto* pact=(c.order==Order::Roll || c.order==Order::Fire)?game->agreement(oldSide,previous.owner):nullptr;
    const bool breach=pact!=nullptr;
    if (!recording && !remote && breach) {
            pactSpeech("Attack_WarnTreatyBreachA_01",previous.owner);
            auto warning=L"Break the ceasefire with "+game->sideName(previous.owner)+L"? They will collect "+
                         std::to_wstring(pact->stars)+L" pledged star(s).";
            if (dialog(warning.c_str(),L"Break ceasefire",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES) return false;
    }
    if (recording && (!recapRound || (game->settings.spectator && recapRound!=game->round))) {
        recap={};losses.clear();recapRound=game->round;previousCells=game->cells;
    }
    if (!game->apply(c)) return false;
    if (fieldBattle.action.active() && (c.order==Order::Occupy || c.order==Order::Move ||
             c.order==Order::Airlift || c.order==Order::Deploy)) fieldBattle.finish();
    tip.clear();prediction={};
    if (recording) recordOrder(oldSide,c);
    const auto& actor=game->players[oldSide];
    bool animateActor=!setup && !recording && inCity3D && movies && !showing && !reducedMotion;
    if (animateActor && c.order==Order::ArmPower && actor.faction==0 && actor.card()<5)
        startLanding(actor.commander,CityFrame::Relay);
    if (animateActor && c.order==Order::ArmPower && actor.faction==1 && actor.card()<5)
        startLanding(actor.commander,CityFrame::Flyover);
    if (animateActor && c.order==Order::ArmPower && actor.faction==3 && actor.card()<5)
        startLanding(actor.commander,CityFrame::Cover);
    if (animateActor && c.order==Order::ArmPower && actor.faction==4 && actor.card()<5)
        startLanding(actor.commander,CityFrame::Walker);
    if (animateActor && c.order==Order::Roll && charged && !game->armed && actor.faction==0 && actor.card()<5)
        startLanding(c.to,CityFrame::Orbital);
    if (c.order==Order::Roll && charged && !fast && actor.faction==1 && actor.card()<5 && !game->armed)
        sound.effect("Battle_Abilities_Gunship_Fire",.4f,c.to);
    if (animateActor &&
        ((c.order==Order::Deploy && landingRound!=game->round) || c.order==Order::Airlift)) {
        landingRound=game->round;
        startLanding(c.to);
    }
    if (!setup && c.order!=Order::Offer) motion(c);
    else {notice.clear();if (!recording) sound.effect("UI_Button");}
    bool repeat=c.order==Order::Roll && blitz && game->players[oldSide].human && game->winner<0 &&
                game->pendingRegion<0 && game->cells[c.to].owner!=oldSide && game->cells[c.from].troops>1;
    if (!setup && c.order!=Order::Offer && !repeat) presentAction(c,oldSide,oldPhase,previous,troops,commander,earnedStar);
    if (game->lastClash.active()) {
        presentClash();
        if (!fast && !showing && game->winner<0 && (oldPhase==Phase::Attack || c.order==Order::Fire)) {
            const bool lost=previous.owner>=0 && previous.owner<game->settings.seats &&
                            previous.owner!=game->cells[c.to].owner && game->players[previous.owner].human;
            if (lost) sound.commander(game->players[previous.owner].card(),"loss");
            else if (game->attackRolls==1 || c.order==Order::Fire || charged || game->lastClash.critical)
                sound.commander(actor.card(),"battle");
        }
    }
    if (oldSide!=game->current && game->winner<0) {
        fieldBattle.finish();
        if (landingSite>=0) stopLanding();
        turnOverview=true;
    }
    if (oldSide != game->current || oldPhase != game->phase || game->pendingRegion>=0) {source = -1; targetMode=0;focus=-1;buttons.clear();}
    if (source>=0 && game->cells[source].troops<2 && targetMode!=fireMissile) source=-1;
    bool humanNext=game->players[game->current].human;
    if (!extrasHosting() && game->settings.humans>1 && oldSide!=game->current && humanNext && game->winner<0) {
        handoff=true;resetMedia();stopLanding();blitz=false;motionDuration=0;
    }
    if (!handoff && !showing && game->winner<0) {
        if (humanNext && oldPhase!=game->phase && game->placing()) setupSpeech();
        if (humanNext && oldPhase==Phase::CommandPost && game->phase==Phase::Draft)
            sound.say("Setup_EndPhase_01",false,true);
        if (humanNext && oldPhase==Phase::Neutral && game->phase==Phase::Draft)
            sound.say("Draft_StartPhase_01",false,true);
        if (!fast && c.order==Order::Offer) sound.effect("Toast_CeasefireOffered");
        if (!fast && breach) {
            sound.effect("Toast_CeasefireBroken");
            if (!recording) pactSpeech("Attack_TreatyBreachedA_01",previous.owner);
        }
        if (before.size()>game->treaties.size() && !breach) {
            for (auto& t:before) if (!game->agreement(t.from,t.to) && game->players[t.to].human && game->owned(t.to)) {
                notice=game->sideName(t.to)+L" honored a ceasefire. "+std::to_wstring(t.stars)+L" star(s) received.";
                if (!fast) pactSpeech("Attack_TreatyCompletedA_01",t.from);
                break;
            }
        }
        if (humanNext && game->settings.finalRound && (oldSide!=game->current || oldPhase==Phase::Council) &&
            game->current==0 && game->phase==Phase::Draft && game->round+1==game->settings.finalRound)
            sound.say("CeasefireCard_Soon",false,true);
    }
    if (game->isCampaign()) {
        if (!repeat && (!recording || humanNext || game->winner>=0 || (game->earnedMedals()&~medals))) checkpoint();
    } else if (handoff || (recording && humanNext)) checkpoint();
    if (!reducedMotion && !handoff && (game->winner>=0 || !fast)) {
        const bool capture=c.order==Order::Roll && previous.owner>=0 && !game->neutral(previous.owner) &&
                           game->cells[c.to].owner==oldSide;
        if (game->winner>=0) {
            int loser=-1;
            for (int seat=0;seat<game->settings.seats;++seat) {
                if (seat==game->winner || (game->cardWinners&(1u<<seat))) continue;
                if (loser<0 || game->players[seat].human || seat==previous.owner) loser=seat;
                if (game->players[seat].human) break;
            }
            reaction={FieldPlayback::nowMs(),game->winner,loser,-1};
        } else if (capture) reaction={FieldPlayback::nowMs(),-1,previous.owner,c.to};
    }
    unlock();
    if (game->winner>=0) {
        sound.commander(game->players[game->winner].card(),"win");
        try {archiveMatch(slot,*game);}
        catch (const std::exception&) {notice=L"Could not archive this match. Save a named copy.";}
    }
    return true;
}
void Play::recordOrder(int side,Command c) {
    auto& t=recap[side];
    ++t.orders;
    t.acted=true;
    if (c.order==Order::Deploy) t.deployed+=c.amount;
    if (c.order==Order::Build) ++t.built;
    if (c.order==Order::PlaceHall) ++t.halls;
    for (size_t i=0;i<game->cells.size();++i) {
        int was=previousCells[i].owner,now=game->cells[i].owner;
        if (was==now) continue;
        if (was>=0) {
            ++recap[was].lost;
            if (game->players[was].human) losses.push_back(game->board.districts[i].name);
        }
        if (now>=0) ++recap[now].gained;
    }
    previousCells=game->cells;
}
std::wstring Play::turnSummary() const {
    if (!game || !recapRound) return {};
    std::wstring body=L"Round "+std::to_wstring(recapRound);
    if (game->round>recapRound && !game->settings.spectator) body+=L" – "+std::to_wstring(game->round);
    if (!losses.empty()) {
        body+=L"\n\nYou lost ";
        for (size_t i=0;i<losses.size() && i<4;++i) body+=(i ? L", " : L"")+losses[i];
        if (losses.size()>4) body+=L" and "+std::to_wstring(losses.size()-4)+L" more";
        body+=L".";
    }
    for (int i=0;i<int(game->players.size());++i) {
        auto& r=recap[i];
        if (game->players[i].human || (!r.acted && !r.lost && !r.gained)) continue;
        body+=L"\n\n"+game->sideName(i)+L"    +"+std::to_wstring(r.gained)+L" / −"+std::to_wstring(r.lost)+L" districts";
        if (r.acted) body+=L"\nOrders "+std::to_wstring(r.orders)+L"   ·   Troops deployed "+std::to_wstring(r.deployed);
        if (r.built) body+=L"   ·   Facilities built "+std::to_wstring(r.built);
        if (r.halls) body+=L"   ·   Town halls built "+std::to_wstring(r.halls);
    }
    return body;
}
void Play::tick() {
    if (!aiTurn() || showing || campaignPage || !timerDelay) return;
    if (!fast && (fieldBattle.following || fieldBattle.requestCamera) &&
        fieldBattle.time(FieldPlayback::nowMs())<2.12f) return;
    auto started=GetTickCount64();
    // Yield between small batches so the player can interrupt Instant playback.
    for (int n=0;n<32;++n) {
        Command c=game->decide();
        if (!act(c)) throw std::runtime_error("AI returned an illegal move");
        if (playbackSpeed()!=4 || !aiTurn() || showing || GetTickCount64()-started>=6) break;
    }
    source = -1; refresh();
}
void Play::motion(Command c) {
    notice.clear();
    if (reducedMotion || playbackSpeed()==4) {motionDuration=0;return;}
    if (c.order!=Order::Deploy && c.order!=Order::Move && c.order!=Order::Roll && c.order!=Order::PlaceHall &&
        c.order!=Order::Fire && c.order!=Order::Airlift && c.order!=Order::Build) return;
    motionFrom=c.from; motionTo=c.to; motionStart=GetTickCount64();
    motionDuration=330u>>playbackSpeed();
    scheduleMotion();
}
void Play::presentClash() {
    if (!game || !game->lastClash.active()) return;
    auto action=game->lastClash;
    if (!game->visible(action.district[0]) || !game->visible(action.district[1])) {
        fieldBattle.finish();return;
    }
    if (tape || !movies || aiTurn() || landingSite<0 || actionModel!=CityFrame::Orbital) action.orbital=0;
    const bool follow=battleCamera && (!tape || !playing || pace<=1);
    const float rate=follow?cameraRate():tape && playing?2.7f:aiTurn()?4.8f:1.f;
    fieldBattle.start(action,FieldPlayback::nowMs(),slowMotion && !tape?rate*.58f:rate);
    fieldBattle.requestCamera=follow;
    if (reducedMotion || fast || (!inCity3D && !follow)) fieldBattle.finish();
    scheduleMotion();
}
void Play::previewSkirmish(int from,int to) {
    stopLanding();
    fieldBattle={};
    Clash sample{{from,to},{5,3},{1,2},{0x3cc6ff,0xff5144},1};
    fieldBattle.start(sample,FieldPlayback::nowMs(),cameraRate()*(slowMotion?.58f:1.f),true);
    scheduleMotion();
    InvalidateRect(window,nullptr,FALSE);
}
void Play::startLanding(int district,CityFrame::Actor type) {
    if (district<0 || showing || aiTurn() || fast) return;
    if (fieldBattle.demo) fieldBattle.finish();
    landingSite=district;
    nuclearPreview=false;
    actionModel=type;
    if (type==CityFrame::Walker) sound.walker(district);
    else sound.transport(type==CityFrame::Dropship?district:-1);
    forcedLanding=-1;
    landingStart=FieldPlayback::nowMs();
    scheduleMotion();
    InvalidateRect(window,nullptr,FALSE);
}
void Play::stopLanding() {
    landingSite=-1;
    nuclearPreview=false;
    actionModel=CityFrame::Dropship;
    sound.transport(-1);
    forcedLanding=-1;
    InvalidateRect(window,nullptr,FALSE);
}
void Play::sampleLanding(CityFrame& frame) {
    inCity3D=frame.count!=0;
    if (landingSite<0) return;
    float key=forcedLanding>=0 ? forcedLanding : float((photoAt?photoAt:FieldPlayback::nowMs())-landingStart)*.03f;
    if (UINT(landingSite)>=frame.count || key>lastKey() || showing || fast) {stopLanding();return;}
    frame.actor=actionModel;
    frame.nuclearPreview=nuclearPreview;
    frame.landingKey=key;
    frame.landingSite=landingSite;
}
void Play::freezePhoto(bool freeze) {
    const auto now=FieldPlayback::nowMs();
    if (freeze && !photoAt) photoAt=now;
    else if (!freeze && photoAt) {
        const auto dt=now-photoAt;
        if (fieldBattle.action.active()) fieldBattle.began+=dt;
        if (landingSite>=0) landingStart+=dt;
        if (motionDuration) motionStart+=dt;
        if (diceStart) diceStart+=dt;
        if (reaction.start) reaction.start+=dt;
        photoAt=0;
    }
    scheduleMotion();
}
void Play::scheduleMotion() {
    const bool needed=!photoAt && !IsIconic(window) && (reaction.start || motionDuration || diceStart || landingSite>=0 || fieldBattle.action.active() ||
        portraitMotion.running() || (film.loaded() && (showing || (!feed.empty() && !feedPausedAt))));
    if (needed==motionScheduled) return;
    if (needed) motionScheduled=SetTimer(window,motionTimer,16,nullptr)!=0;
    else {KillTimer(window,motionTimer);motionScheduled=false;}
}
void Play::finishFrame(bool visible) {
    syncPortrait();
    portraitMotion.visible(visible && portraitDrawn,FieldPlayback::nowMs());
    // Returning early from the sidebar (odds, choices or campaign) leaves
    // the decoder intact. Resume at the same pose without a catch-up decode.
    if (showing || !film.loaded() || feed.empty()) feedPausedAt=0;
    else if (visible && feedDrawn) {
        if (feedPausedAt) videoStart+=FieldPlayback::nowMs()-feedPausedAt;
        feedPausedAt=0;
    } else if (!feedPausedAt) feedPausedAt=FieldPlayback::nowMs();
    scheduleMotion();
}
void Play::animate() {
    if (photoAt) return;
    if (IsIconic(window)) {finishFrame(false);return;}
    auto now=GetTickCount64();
    bool repaint=landingSite>=0 || motionDuration || diceStart || fieldBattle.action.active();
    syncPortrait();
    const auto sceneTime=FieldPlayback::nowMs();
    if (portraitMotion.advance(sceneTime)) repaint=true;
    if (reaction.start) {
        if (showing) reaction.start=sceneTime;
        if (!game || fast || handoff || reducedMotion ||
            sceneTime-reaction.start>=(reaction.winner>=0?3800u:2300u)) reaction={};
        repaint=true;
    }
    if (fieldBattle.action.active()) {
        if (showing) fieldBattle.began=sceneTime;
        else if (fieldBattle.time(sceneTime)>=2.12f) fieldBattle.finish();
    }
    if (landingSite>=0 && forcedLanding<0 && sceneTime-landingStart>ULONGLONG(lastKey()*1000.f/30.f)) stopLanding();
    if (now-motionStart>=motionDuration) motionDuration=0;
    if (diceStart && now-diceStart>=1650) diceStart=0;
    if (film.loaded() && showing) {
        auto number=film.clockFrame(now-videoStart);
        if (number!=unsigned(film.currentFrame())) {
            repaint=true;
            if (number>=film.clip.count || !film.frame(number)) {
                if (!advanceFilm()) refresh();
            }
        }
    } else if (!showing && !feed.empty() && !feedPausedAt && film.advanceSidebar(sceneTime,videoStart)) repaint=true;
    scheduleMotion();
    if (repaint) InvalidateRect(window,nullptr,FALSE);
}
void Play::districtClick(int i) {
    if (remoteTurn()) return;
    if (tape || library || choosingAction() || !game || showing || handoff || overlay() ||
        aiTurn() || game->winner>=0 || i<0 || i>=int(game->cells.size())) return;
    auto& g=*game;
    const int who=g.current,oldSource=source;
    const bool own=g.cells[i].owner==who;
    auto explain=[&](const wchar_t* message){tip=message;tipWarning=true;};
    tip.clear();
    if (g.pendingRegion>=0) act({Order::PlaceHall,-1,i});
    else if (g.phase==Phase::Claim) act({Order::Claim,-1,i});
    else if (g.phase==Phase::CommandPost) act({Order::PlaceCommander,-1,i});
    else if (g.phase==Phase::Placement) act({Order::Deploy,-1,i,pressAmount(g.draft)});
    else if (g.phase==Phase::Neutral)
        act({Order::AddNeutral,-1,i,pressAmount(std::min(g.draft,8-g.cells[i].troops))});
    else if (g.phase==Phase::Draft) {
        if (targetMode==recruitCommander) {
            if (act({Order::Recruit,-1,i})) targetMode=0;
        } else if (targetMode>=buildMilitary && targetMode<=buildMissile) {
            if (act({Order::Build,-1,i,int(targetMode-buildMilitary+1)})) targetMode=0;
        } else if (g.draft) act({Order::Deploy,-1,i,pressAmount(g.draft)});
    } else if (g.phase==Phase::Attack) {
        if (targetMode==fireMissile) {
            if (own && g.cells[i].facility==Facility::Missile && !g.cells[i].fired) source=source==i?-1:i;
            else if (source>=0) {
                if (act({Order::Fire,source,i})) {source=-1;targetMode=0;}
            } else explain(L"Select one of your unused missile bases first.");
        } else if (targetMode==useAirlift) {
            if (source==i) source=-1;
            else if (source>=0) {
                if (act({Order::Airlift,source,i,pressAmount(g.cells[source].troops-1)})) {source=-1;targetMode=0;}
            } else if (own && g.cells[i].troops>1) source=i;
            else explain(L"Choose a friendly stack with at least two troops.");
        } else if (own) {
            if (g.cells[i].troops>1) source=source==i?-1:i;
            else explain(L"Choose a friendly stack with at least two troops.");
        } else if (source>=0) {
            const int origin=source;
            do {
                if (!act({Order::Roll,origin,i,dice})) break;
            } while (blitz && g.winner<0 && g.pendingRegion<0 && g.cells[i].owner!=who && g.cells[origin].troops>1);
            if (g.cells[i].owner==who)
                source=g.winner<0 && g.pendingRegion<0 && g.cells[i].troops>1?i:-1;
        } else explain(L"Choose your attacking stack first.");
    } else if (g.phase==Phase::Fortify && !g.fortified) {
        if (source==i) source=-1;
        else if (source>=0) {
            if (act({Order::Move,source,i,pressAmount(g.cells[source].troops-1)})) source=-1;
        } else if (own && g.cells[i].troops>=2) source=i;
        else explain(L"Choose a friendly stack with at least two troops.");
    }
    if (own && source!=oldSource) sound.effect(source<0 ? "UI_Map_Deselect" : "UI_Button");
    refresh();
}

bool Play::targetHighlighted(int i) const {
    if (!game || tape || handoff || library || remoteTurn() || aiTurn() || showing || game->winner>=0 || i<0 || i>=int(game->cells.size())) return false;
    const auto& g=*game;
    auto legal=[&](Command c){return bool(g.validate(g.current,c));};
    if (g.pendingRegion>=0) return legal({Order::PlaceHall,-1,i});
    if (g.phase==Phase::Claim) return legal({Order::Claim,-1,i});
    if (g.phase==Phase::CommandPost) return legal({Order::PlaceCommander,-1,i});
    if (g.phase==Phase::Neutral) return legal({Order::AddNeutral,-1,i,1});
    if (g.phase==Phase::Placement) return legal({Order::Deploy,-1,i,1});
    if (g.phase==Phase::Draft) {
        if (targetMode==recruitCommander) return legal({Order::Recruit,-1,i});
        if (targetMode>=buildMilitary && targetMode<=buildMissile) return legal({Order::Build,-1,i,int(targetMode-buildMilitary+1)});
        return false;
    }
    if (targetMode==fireMissile) return source>=0?legal({Order::Fire,source,i}):
        g.cells[i].owner==g.current && g.cells[i].facility==Facility::Missile && !g.cells[i].fired;
    if (targetMode==useAirlift) return source>=0?legal({Order::Airlift,source,i,1}):
        g.cells[i].owner==g.current && g.cells[i].troops>1;
    if (source<0) return false;
    if (g.phase==Phase::Fortify) return legal({Order::Move,source,i,1});
    return g.phase==Phase::Attack && legal({Order::Roll,source,i,dice});
}

const Forecast& Play::previewOdds(int to,bool repeat) {
    // An order always changes history. Camera motion, redraws and animation
    // frames can reuse the same expensive full-battle probability table.
    auto& p=prediction;
    if (p.match!=game.get() || p.history!=game->history || p.from!=source || p.to!=to || p.dice!=dice)
        p={game.get(),game->history,source,to,dice};
    if (!p.ready[repeat]) {
        p.odds[repeat]=game->forecast(source,to,dice,repeat);
        p.ready[repeat]=true;
        ++previewCalculations;
    }
    return p.odds[repeat];
}
UINT Play::buttonAt(D2D1_POINT_2F point) const {
    for (const auto& button:buttons)
        if (field::inside(button.rect,point)) return button.action;
    return 0;
}
bool Play::panelClick(float x, float y, const Board& board) {
    if (!reportOpen && tape && scrub.right>scrub.left && x>=scrub.left && x<=scrub.right && y>=scrub.top && y<=scrub.bottom) {
        scrubTo(size_t(std::round((x-scrub.left)/(scrub.right-scrub.left)*double(tape->log.size()))));
        return true;
    }
    const auto action=buttonAt({x,y});
    if (!action && !choices.empty()) {
        // A click between rows must not strand directional input on the map.
        focus=0;
        InvalidateRect(window,nullptr,FALSE);
        return exchanging() || y>=83;
    }
    return action && command(action,board);
}
// Keep the same head-and-shoulders crop for the roster list, HUD and
// reaction badges. The picker can display the full 2:3 painting.
ID2D1Bitmap1* Play::cardArt(ID2D1DeviceContext* ctx,int card,bool tall) {
    if (card<10) return tall && card==PortraitMotion::vale?valePortrait(ctx):portrait(ctx,card%5,card>=5);
    auto& full=officerArt.at(card-10);
    auto& face=officerFaces.at(card-10);
    if (!full) {
        auto path=art/(L"card"+std::to_wstring(card)+L".png");
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path,ec)) return portrait(ctx,card%5,true);
        auto pixels=decodeBitmap(path);
        UINT w=0,h=0;
        winrt::check_hresult(pixels->GetSize(&w,&h));
        if (w<64 || w>2048 || h<w || h>3072) return portrait(ctx,card%5,true);
        std::vector<BYTE> head(size_t(w)*w*4);
        WICRect crop{0,int((h-w)*.52f),int(w),int(w)};
        winrt::check_hresult(pixels->CopyPixels(&crop,w*4,UINT(head.size()),head.data()));
        auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
        winrt::check_hresult(ctx->CreateBitmap({w,w},head.data(),w*4,props,&face));
        winrt::check_hresult(ctx->CreateBitmapFromWicBitmap(pixels.Get(),nullptr,&full));
    }
    return tall?full.Get():face.Get();
}
ID2D1Bitmap1* Play::portrait(ID2D1DeviceContext* ctx, int faction, bool alternate) {
    auto& result = portraits[faction + (alternate ? 5 : 0)];
    if (result) return result.Get();
    // Each executable owns its artwork. Older builds can share the same data folder.
    using winrt::check_hresult;
    auto pixels=decodeArtwork(101);
    UINT w=0,h=0;
    check_hresult(pixels->GetSize(&w,&h));
    const int side=int(std::min(w/5,h/2))-6;
    if (side<128) throw std::runtime_error("Invalid commander sheet");
    // Decode once, then isolate each square so cubic sampling cannot leak a neighbour.
    std::vector<BYTE> sheet(size_t(w)*h*4);
    check_hresult(pixels->CopyPixels(nullptr,w*4,UINT(sheet.size()),sheet.data()));
    auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    for (UINT i=0;i<portraits.size();++i) {
        const UINT x=((i%5*2+1)*w/5-side)/2,y=((i/5*2+1)*h/2-side)/2;
        check_hresult(ctx->CreateBitmap({UINT(side),UINT(side)},sheet.data()+size_t(y)*w*4+x*4,
                                        w*4,props,&portraits[i]));
    }
    return result.Get();
}

// Keep the sheet's close-up for small icons. Decode the tall portrait on demand.
ID2D1Bitmap1* Play::valePortrait(ID2D1DeviceContext* ctx) {
    if (!valeArt) {
        auto pixels=decodeArtwork(103);
        winrt::check_hresult(ctx->CreateBitmapFromWicBitmap(pixels.Get(),nullptr,&valeArt));
    }
    return valeArt.Get();
}

#include "glass.inl"
#include "ink_motion.inl"
#include "roster.inl"
#include "report.inl"
#include "exchange.inl"

void Play::drawPanel(ID2D1DeviceContext* ctx, IDWriteFactory* write, ID2D1SolidColorBrush* brush, IDWriteTextFormat* heading,
                     IDWriteTextFormat* body, float left, float right, float top, float bottom, bool browse,int hover) {
    buttons.clear();
    forecastVisible=false;
    auto ink = [&](unsigned c) {brush->SetColor(D2D1::ColorF(c)); return brush;};
    field::Panel ui(ctx,brush,&paint);
    const unsigned white=contrast?0xffffff:field::ivory,dim=contrast?0xe9f5ff:field::dim,amber=contrast?0xffea62:field::amber;
    float y = top;
    auto text = [&](const std::wstring& s, IDWriteTextFormat* f, float height, unsigned color) {
        paint.draw(ctx,s,f,{left,y,right,y+height},ink(color));
        y += height;
    };
    auto prompt=[&](const std::wstring& message,float height,unsigned color) {
        if (tip.empty()) {text(message,body,height,color);return;}
        unsigned accent=tipWarning?amber:contrast?0x9affd8:0x7be2c2;
        ctx->FillRectangle({left,y+2,left+3,y+height-9},ink(accent));
        left+=10;
        text(tip,body,height,accent);
        left-=10;
    };
    const auto& hint=recommendation();
    auto button = [&](const std::wstring& s, UINT action, bool primary = false) {
        if (y + 28 > bottom) return;
        D2D1_RECT_F rect{left,y,right,y+27};
        const bool recommended=action==hint.action;
        const bool selected=int(buttons.size())==focus;
        if (!hint.text.empty()) primary=recommended;
        ui.button(rect,primary,selected || field::inside(rect,pointer));
        if (recommended) ui.rank(left+15,y+13,6,field::black);
        if (selected) ui.frame({left-3,y-2,right+3,y+29},amber,8,2.5f);
        std::wstring label=s;
        if (padInput) {
            auto tail=label.rfind(L"  (");
            if (tail!=std::wstring::npos) label.erase(tail);
            if (action==nextPhase) {
                if (label==L"Skip to draft   ·   Enter") label=L"Skip to draft";
                label+=L"    ·    Y";
            } else if (action==handoffConfirm) label=L"Ready    ·    A";
            else if (action==commanderPower) label+=L"    ·    LB";
            else if (action==fastForward) label+=L"    ·    RB";
            else if (action==cancelTarget) label=L"Cancel    ·    B";
            else if (action==replayToggle) label=playing?L"Pause    ·    A":L"Play    ·    A";
            else if (action==replaySpeed) label=L"Speed    "+std::to_wstring(1u<<pace)+L"×    ·    RB";
            else if (action==historyExample) label=L"Watch London example    ·    LB";
            else if (action==historyJournal) label=L"Open agent journal    ·    X";
            else if (action==historyWatch) label=L"Watch replay    ·    A";
            else if (action==historyBack) label=tape?L"Back to history    ·    B":L"City boards    ·    B";
        } else if (action==rosterOpen || action==campaignOpen || action==historyOpen || action==aiRecap ||
            action==offerDialog || action==fastForward || action==replaySpeed) {
            size_t at=label.find_last_not_of(L" )");
            if (at!=std::wstring::npos) label[at]=keyLabel(label[at]);
        }
        ui.label(label,body,{left+(recommended?30.f:10.f),y+3,right-4,y+27},primary?field::black:white);
        buttons.push_back({rect,action}); y += 32;
    };
    auto card = [&](int index, const std::wstring& name, const std::wstring& ability) {
        const int f=index%5;
        const bool large=browse && bottom>=954;
        const float size=large?std::min(right-left,bottom-762):
                         browse?std::clamp(bottom-696.f,63.f,106.f):63.f;
        const float x=large?std::floor((left+right-size)*.5f):left;
        const float nameX=large?left+12:x+size+14;
        const float nameY=large?y+size+6:y+(size>=95?12:9);
        const bool expanded=!large && size>=95;
        D2D1_RECT_F rect{left,y,right,y+size+(large?60:0)};
        const bool hot=field::inside(rect,pointer) || int(buttons.size())==focus;
        ui.gradient(rect,0x27332d,0x151f1a);
        if (large) {
            ui.fill({left,y,right,y+size},field::black);
            for (float scan=y+2;scan<y+size;scan+=4)
                ui.line(left,scan,right,scan,field::mint,1,.13f);
            ui.fill({left,y+size,right,y+size+3},factions[f].color);
        } else ui.fill({x+size,y,x+size+3,y+size},factions[f].color);
        const bool showVale=large && (index==PortraitMotion::vale || index>=10);
        const float inset=showVale?size/6.f:0.f;
        const D2D1_RECT_F image{x+inset,y,x+size-inset,y+size};
        ctx->DrawBitmap(cardArt(ctx,index,showVale),image,1,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
        ui.frame(image,hot?amber:0xb6bfad,large?13.f:7.f);
        ui.label(field::upper(name),heading,{nameX,nameY,right-3,nameY+24},white);
        ui.label(ability,body,{nameX,nameY+24,right-3,nameY+48},field::mint);
        if (expanded) ui.label(factions[f].name,body,{nameX,nameY+47,right-3,rect.bottom},dim);
        if (right-nameX>=180) ui.rank(right-17,nameY+8,7,hot?amber:field::dim);
        if (hot) ctx->DrawRectangle(rect,ink(amber),2);
        buttons.push_back({rect,browse?rosterOpen:commanderInfo});
        y=rect.bottom+6;
    };
    if (!choices.empty() && game) {
        text(L"REDISTRIBUTE",heading,32,field::mint);
        text(L"Troops to keep in "+game->board.districts[game->lastTo].name,body,50,white);
        for (const auto& choice:choices) button(choice.second,choice.first);
        button(L"Cancel    Esc",cancelTarget);
        return;
    }
    if (library) {
        text(L"Match history",heading,32,white);
        button(L"Watch London example    Home",historyExample,historyFiles.empty());
        button(L"Open agent journal…    Ins",historyJournal);
        if(!notice.empty())text(notice,body,54,amber);
        if (historyFiles.empty()) text(L"Finish a match to add it to your local history.",body,66,dim);
        else {
            text(std::to_wstring(historyIndex+1)+L" of "+std::to_wstring(historyFiles.size())+L"    ·    Newest first",body,29,amber);
            for (int i=historyIndex/5*5;i<std::min(int(historyFiles.size()),historyIndex/5*5+5);++i) {
                auto name=historyFiles[i].stem().wstring();
                auto cut=name.find(L"  [");name=name.substr(0,cut);
                if (name.size()>21) name=name.substr(22)+L"    "+name.substr(0,10)+L"   "+name.substr(12,5);
                button(name,historyRow+i%5,i==historyIndex);
            }
            button(L"Previous match    ↑",historyPrev);button(L"Next match    ↓",historyNext);
            if (archived) {
                button(L"Watch replay    Enter",historyWatch,true);
                if (bottom-y>114) {
                    auto& a=*archived;
                    text(medalCount(a.cardWinners)>1?L"Joint victory":a.sideName(a.winner)+L" won",heading,29,white);
                    text(std::to_wstring(a.round)+L" rounds   ·   "+std::to_wstring(a.orders().size())+L" orders",body,24,dim);
                    text(std::wstring(difficultyName(a.settings.difficulty))+L"   ·   "+std::to_wstring(a.settings.seats)+L" factions",body,24,dim);
                }
            } else text(L"Invalid or incomplete entry. Select another match.",body,54,amber);
        }
        button(L"City boards    Esc",historyBack);
        return;
    }
    if (tape) {
        auto& g=*game;
        auto pos=g.orders().size();
        text((tape->untrustedReasons.empty()?L"Replay   /   Round ":L"Agent replay   /   Round ")+std::to_wstring(g.round),heading,29,white);
        text(L"P"+std::to_wstring(g.current+1)+L"   "+g.sideName(g.current)+L"   ·   "+phaseName(g.phase),body,25,amber);
        text(L"Order "+std::to_wstring(pos)+L" / "+std::to_wstring(tape->log.size())+
            L"   ·   Clip "+std::to_wstring(clipIn)+L"–"+std::to_wstring(clipOut),body,24,dim);
        scrub={left,y-6,right,y+11};
        ctx->FillRectangle({left,y,right,y+5},ink(0x385361));
        const float thumb=left+(right-left)*float(pos)/float(std::max<size_t>(1,tape->log.size()));
        ctx->FillRectangle({left,y,thumb,y+5},ink(0x67d4bc));
        auto marker=[&](size_t at){return left+(right-left)*float(at)/float(std::max<size_t>(1,tape->log.size()));};
        const float xIn=marker(clipIn),xOut=marker(clipOut);
        ctx->FillRectangle({xIn,y+6,xOut,y+8},ink(amber));
        for (float x:{xIn,xOut}) ctx->FillRectangle({x-1.5f,y-3,x+1.5f,y+8},ink(amber));
        ctx->FillEllipse({{thumb,y+2.5f},5,5},ink(white));
        y+=14;
        button(playing?L"Pause   ·   Space":L"Play   ·   Space",replayToggle,true);
        auto pair=[&](const wchar_t* previous,UINT back,const wchar_t* next,UINT forward) {
            float x0=left,x1=right,mid=(left+right)*.5f,topRow=y;
            right=mid-3;button(previous,back);
            right=x1;left=mid+3;y=topRow;button(next,forward);
            left=x0;
        };
        pair(L"←   Prev order",replayBack,L"Next order   →",replayNext);
        pair(L"↑   Prev turn",turnBack,L"Next turn   ↓",turnNext);
        button(L"Speed    "+std::to_wstring(1u<<pace)+L"×    ·    F",replaySpeed);
        pair(L"Start    Home",replayStart,L"Result    End",replayEnd);
        pair(L"Mark in   ·   [",markIn,L"Mark out   ·   ]",markOut);
        pair(L"Preview clip",previewHighlight,L"Reset range",resetHighlight);
        button(L"Export MP4   ·   720p   ·   E",saveHighlight);
        button(L"Back to history   ·   Esc",historyBack);
        if (pos && bottom-y>=60) {
            auto layout=[&](const std::wstring& line,float width,float limit,float& measured) {
                ComPtr<IDWriteTextLayout> formatted;
                winrt::check_hresult(write->CreateTextLayout(line.c_str(),UINT32(line.size()),body,width,limit,&formatted));
                DWRITE_TEXT_METRICS metrics{};
                winrt::check_hresult(formatted->GetMetrics(&metrics));
                measured=std::min(limit,std::ceil(metrics.height));
                return formatted;
            };
            auto order=tape->log[pos-1];
            int actor=tape->actors[pos-1];
            y+=4;
            std::wstring headingLine=L"P"+std::to_wstring(actor+1)+L"    "+describeOrder(order,actor);
            float measured=0;
            auto label=layout(headingLine,right-left-17,bottom-y-12,measured);
            const float height=measured+12;
            ctx->FillRectangle({left,y,right,y+height},ink(0x203c46));
            ctx->FillRectangle({left,y,left+4,y+height},ink(g.color(actor)));
            ctx->DrawTextLayout({left+12,y+5},label.Get(),ink(white),D2D1_DRAW_TEXT_OPTIONS_CLIP);
            y+=height+8;
            if (pos<=tape->untrustedReasons.size() && !tape->untrustedReasons[pos-1].empty() && bottom-y>=53) {
                const auto& reason=tape->untrustedReasons[pos-1];
                text(L"Agent comment   ·   Order "+std::to_wstring(pos),body,23,amber);
                auto comment=layout(reason,right-left,bottom-y-4,measured);
                ctx->DrawTextLayout({left,y},comment.Get(),ink(white),D2D1_DRAW_TEXT_OPTIONS_CLIP);
                y+=measured+9;
            }
        }
        const float row=bottom-y>260?32.f:25.f;
        if (bottom-y>52 && (g.winner>=0 || !pos || tape->log[pos-1].order==Order::Roll ||
            tape->log[pos-1].order==Order::Fire || tape->log[pos-1].order==Order::EndPhase)) {
            auto result=g.message;
            if (g.winner>=0) {
                result=g.sideName(g.winner)+L" wins.";
                if (medalCount(g.cardWinners)>1) {
                    result=L"Joint victory";
                    for (int side=0;side<g.settings.seats;++side)
                        if (g.cardWinners&(1u<<side)) result+=L"   P"+std::to_wstring(side+1);
                }
            }
            text(result,body,bottom-y>155?66.f:45.f,g.winner>=0?amber:dim);
        }
        if (bottom-y>=(1+g.settings.seats)*row) {
            const wchar_t* shortNames[]={L"Future",L"Cartel",L"Arkadia",L"Gaia",L"Order"};
            const float w=std::min(56.f,(right-left-93)/4),start=right-w*4;
            auto cell=[&](float x,float end,const std::wstring& name,unsigned color) {
                float topCell=y+(row-21)*.5f;
                ctx->DrawText(name.c_str(),UINT32(name.size()),body,{x,topCell,end,y+row},ink(color),D2D1_DRAW_TEXT_OPTIONS_CLIP);
            };
            cell(left,start,L"Side",amber);
            const wchar_t* labels[]={L"Taken",L"Rolls",L"Built",L"Draft"};
            for (int i=0;i<4;++i) cell(start+w*i,start+w*(i+1),labels[i],amber);
            y+=row;
            for (int i=0;i<g.settings.seats;++i) {
                if (i==g.current) ctx->FillRectangle({left,y,right,y+row},ink(0x29404c));
                ctx->FillRectangle({left,y+3,left+4,y+row-3},ink(g.color(i)));
                auto name=L"P"+std::to_wstring(i+1)+L"  "+shortNames[g.players[i].faction];
                cell(left+9,start,name,white);
                const auto& t=tape->stats[i];
                int c=0;
                for (auto n:{t.captures,t.rolls,t.builds,t.deployed}) {
                    cell(start+w*c,start+w*(c+1),std::to_wstring(n),i==g.current?white:dim);
                    ++c;
                }
                y+=row;
            }
        }
        return;
    }
    if (browse) {
        int chosen=options.lineup()[0];
        card(chosen,cardName(chosen),cardAbility(chosen));
        const float stride=bottom>=680?40.f:bottom>=600?35.f:31.f;
        auto select=[&](UINT id,const std::wstring& label,const std::wstring& extra=L"") {
            const bool main=id==startMatch;
            const float height=stride-5+(main && bottom>=600?9:0);
            D2D1_RECT_F rect{left,y,right,y+height};
            const bool hot=int(buttons.size())==focus || field::inside(rect,pointer);
            ui.button(rect,main,hot);
            const float x=left+20,cy=y+height*.5f;
            const unsigned accent=main?field::black:hot?amber:field::mint;
            ui.line(left+37,y+4,left+37,rect.bottom-4,field::black,1,.47f);
            if (id==startMatch) {
                ui.chevron(x-4,cy,1,6,accent,2.6f);
                ui.chevron(x+3,cy,1,6,accent,2.6f);
            } else if (id==watchMatch) {
                for (float off:{-5.f,5.f}) {
                    ui.ring(x+off,cy+2,4.4f,accent,1.6f);
                    ui.line(x+off,cy-3,x+off*.7f,cy-7,accent,3);
                }
                ui.line(x-2,cy-2,x+2,cy-2,accent,2);
            } else if (id==rosterOpen) ui.rank(x,cy-1,8,accent);
            else if (id==setupPlayers) {
                for (int j=-1;j<=1;++j) {
                    ui.line(x-8,cy+j*6,x+8,cy+j*6,accent,1.5f);
                    ui.disc(x+(j==0?4.f:-4.f),cy+j*6,2.5f,accent);
                }
            }
            else if (id==dailyChallenge) {
                ui.ring(x,cy,4,accent,1.6f);
                for (int i=0;i<8;++i) {
                    const float dx=std::cos(i*.785398f),dy=std::sin(i*.785398f);
                    ui.line(x+dx*6,cy+dy*6,x+dx*9,cy+dy*9,accent,1.6f);
                }
            } else if (id==statistics) {
                for (int i=-1;i<=1;++i) ui.line(x+i*5,cy+7,x+i*5,cy-4-i*3,accent,3);
            }
            else if (id==campaignOpen) {
                ui.ring(x,cy+3,4.7f,accent,2);
                ui.line(x-6,cy-8,x-2,cy-1,accent,3);
                ui.line(x+6,cy-8,x+2,cy-1,accent,3);
            } else {
                ui.ring(x,cy,7,accent,1.6f);
                ui.line(x,cy-5,x,cy,accent,1.5f);
                ui.line(x,cy,x+4,cy+2,accent,1.5f);
            }
            ui.label(label,main?heading:body,{left+49,cy-11,right-8,rect.bottom},main?field::black:white);
            if (!extra.empty()) ui.label(extra,body,{left+95,cy-11,right-11,rect.bottom},
                                         main?field::black:dim,DWRITE_TEXT_ALIGNMENT_TRAILING);
            buttons.push_back({rect,id});
            y+=height+5;
        };
        select(startMatch,L"PLAY MATCH",std::wstring(difficultyName(options.difficulty))+L" AI");
        select(watchMatch,L"Watch AI match");
        select(rosterOpen,options.humans>1?L"Local commanders":L"Choose commander",std::wstring(1,padInput?L'Y':keyLabel('C')));
        select(setupPlayers,L"Player setup",std::to_wstring(options.seats)+L" seats");
        select(campaignOpen,L"Campaign",std::to_wstring(medalCount(medals))+L" / "+std::to_wstring(missionCount*5)+(padInput?L"":L"      "+std::wstring(1,keyLabel('P'))));
        select(historyOpen,L"Match history",padInput?L"":std::wstring(1,keyLabel('J')));
        select(dailyChallenge,L"Daily challenge",L"UTC");
        select(statistics,L"Achievements",std::to_wstring(medalCount(badges))+L" / "+std::to_wstring(achievementCount));
        browseBottom=y;
        return;
    }
    if (!game) return;
    const auto& g = *game; const auto& p = g.players[g.current];
    if (remoteTurn()) {
        text(L"LAN   /   Waiting for orders",heading,38,amber);
        text(g.sideName(g.current)+L"   ·   "+phaseName(g.phase),body,40,white);
        text(L"The other player has control. You can inspect the city while you wait.",body,78,dim);
        button(L"Return to city boards",leaveMatch);
        return;
    }
    if (handoff) {
        text(L"Pass control",heading,34,amber);
        text(L"Player "+std::to_wstring(g.current+1)+L"   /   "+g.sideName(g.current),heading,53,white);
        card(p.card(),g.leaderName(g.current),g.abilityName(g.current));
        text(std::wstring(phaseName(g.phase))+L"   ·   Round "+std::to_wstring(g.round),body,34,dim);
        button(L"Ready   ·   Enter",handoffConfirm,true);
        return;
    }
    if (g.winner >= 0) {
        if (g.cardWinners) {
            text(medalCount(g.cardWinners)>1?L"Joint victory":L"Ceasefire victory",heading,34,amber);
            for (int side=0;side<g.settings.seats;++side) if (g.cardWinners&(1u<<side)) text(g.sideName(side),heading,30,white);
            text(g.message,body,66,dim);
            button(L"Statistics and achievements",statistics);
            button(L"Return to city boards",leaveMatch,true);return;
        }
        text(L"City secured",heading,33,amber);
        card(p.card(),g.leaderName(g.current),g.sideName(g.current));
        text(g.sideName(g.current) + L" wins in round " + std::to_wstring(g.round) + L".",body,52,white);
        if (!notice.empty()) text(notice,body,48,dim);
        if (recapRound && y+64<bottom) button(L"AI turn recap  (R)",aiRecap);
        button(L"Statistics and achievements",statistics);
        if (g.isCampaign()) button(L"Mission results   ·   P",campaignOpen,true);
        button(g.isCampaign()?L"Return to campaign":L"Return to city boards",leaveMatch,true); return;
    }
    ui.fill({left,y+2,left+5,y+20},g.color(g.current));
    left+=14;
    text(field::upper((symbols?L"P"+std::to_wstring(g.current+1)+L"   ":L"")+g.sideName(g.current)),heading,30,white);
    left-=14;
    card(p.card(),g.leaderName(g.current),g.abilityName(g.current));
    text(std::wstring(phaseName(g.phase)) + L"  ·  Round " + std::to_wstring(g.round) +
         L"  ·  " + (p.human ? L"Your turn" : styleName(p.style)),body,25,amber);
    text(L"Stars " + std::to_wstring(p.stars) + L"    Halls " + std::to_wstring(g.halls(g.current)) +
         (g.settings.conquest?L"   ·   Conquest":L"/" + std::to_wstring(g.settings.hallsToWin)),body,27,white);
    if (g.settings.finalRound) text(L"Ceasefire card   ·   Round "+std::to_wstring(g.settings.finalRound),body,23,dim);
    if (g.isCampaign()) button(L"Objectives   ·   "+std::to_wstring(medalCount(g.stats.medals))+L"/5   (P)",campaignOpen);
    if (aiTurn()) button(fast ? std::wstring(speeds[playbackSpeed()])+L"   ·   Slow to 1×  (F)" : L"Fast-forward AI  (F)",fastForward,true);
    else if (g.phase==Phase::Claim) {
        prompt(L"Choose a free district marked +. After all claims, place your starting troops.",78,dim);
        text(std::to_wstring(g.owned(-1))+L" districts available",body,26,amber);
        button(L"Suggest and claim",autoPlace);
    } else if (g.phase==Phase::CommandPost) {
        prompt(L"Select a friendly district to station your commander.",55,dim);
        button(L"Place automatically",autoPlace);
    } else if (g.phase==Phase::Placement || g.phase==Phase::Neutral) {
        prompt(g.phase==Phase::Neutral?L"Reinforce one neutral faction. Each district holds up to eight troops.":
             L"Deploy to your districts. Choose your commander's position afterward.",70,dim);
        text(std::to_wstring(g.draft)+(g.draft==1?L" troop available":L" troops available"),body,30,amber);
        button(amountMode==0?L"Deploy one at a time":amountMode==1?L"Deploy up to 3":L"Deploy all available",amountChoice);
        if (g.phase==Phase::Neutral) button(L"Skip to draft   ·   Enter",nextPhase,true);
        else button(L"Auto-deploy remaining troops",autoPlace);
    }
    else if (g.pendingRegion >= 0) prompt(L"Place a town hall in " + g.board.regions[g.pendingRegion].name + L".",58,amber);
    else if (g.phase == Phase::Draft) {
        prompt(targetMode==recruitCommander ? L"Choose a friendly district for your commander." :
             targetMode>=buildMilitary && targetMode<=buildMissile ? L"Place your facility in an empty friendly district." :
             g.draft==1?L"Select a district for your last troop.":
             g.draft?L"Select your districts to deploy " + std::to_wstring(g.draft) + L" remaining troops.":
            L"Deployment complete. Begin your attack when ready.",50,dim);
        if (g.draft) button(amountMode==0?L"Deploy one at a time":amountMode==1?L"Deploy up to 3":L"Deploy all available",amountChoice);
        if (p.stars) {
            button(L"Trade stars for troops…",tradeStars);
            if (g.facilityEnabled(1)||g.facilityEnabled(2)||g.facilityEnabled(3)) button(L"Build a facility…",chooseFacility);
        }
        if (p.commander < 0 && p.stars >= 2) button(L"Recruit commander  ·  2 stars",recruitCommander);
        if (!g.draft) button(L"Begin attack  (Enter)",nextPhase,true);
    } else if (g.phase == Phase::Attack) {
        prompt(targetMode==fireMissile ? L"Select a missile base, then an enemy within two districts." :
             targetMode==useAirlift ? L"Select a friendly source, then a friendly destination." :
             source < 0 ? L"Select your attacking stack, then an adjacent enemy district." :
             L"From " + g.board.districts[source].name + (padInput?L"   ·   Point at a target with the D-pad to see the odds.":
                L"   ·   Hover a highlighted district to preview your chances."),55,dim);
        button(L"Attack dice   " + std::to_wstring(dice),rollChoice);
        button(blitz ? L"Attack mode   Auto-attack" : L"Attack mode   One roll",autoAttack);
        if (g.occupationMinimum && g.cells[g.lastFrom].troops+g.cells[g.lastTo].troops>g.occupationMinimum+1)
            button(L"Redistribute after capture…",occupation);
        if (g.canArm()) button(L"Arm " + g.abilityName(g.current) + L"  ("+keyLabel('A')+L")",commanderPower);
        if (std::any_of(g.cells.begin(),g.cells.end(),[&](auto& c){return c.owner==g.current && c.facility==Facility::Missile && !c.fired;}))
            button(L"Fire missile base",fireMissile);
        if (g.mayor==g.current && !g.airlifted) button(L"Mayor's airlift",useAirlift);
        if (targetMode==useAirlift) button(std::wstring(L"Airlift amount   ")+(amountMode==0?L"1":amountMode==1?L"3":L"All available"),amountChoice);
        button(L"Finish attacks  (Enter)",nextPhase,true);
    } else if (g.phase == Phase::Fortify) {
        prompt(g.fortified ? L"Fortification complete." : L"Select a friendly source and a friendly destination for one transfer.",53,dim);
        if (!g.fortified) button(std::wstring(L"Transfer amount   ")+(amountMode==0?L"1":amountMode==1?L"3":L"All available"),amountChoice);
        if (g.settings.diplomacy) button(L"Ceasefires…   (N)",offerDialog);
        button(L"End turn  (Enter)",nextPhase,true);
    } else if (g.phase == Phase::Council) {
        prompt(L"The mayor can draw city funds or declare an outlaw.",47,dim);
        button(L"Take 2 stars",takeFunds,true);
        for (int i=0;i<g.settings.seats;++i) if(i!=g.current && g.owned(i)) button(L"Outlaw " + g.sideName(i),outlawMenu+i);
    }
    if (hint.action==cancelTarget) button(L"Cancel selection    Esc",cancelTarget);
    y += 8;
    if (p.human && g.phase==Phase::Attack && g.pendingRegion<0 && !targetMode &&
        source>=0 && g.visible(hover) && g.cells[hover].owner!=g.current) {
        if (auto check=g.validate(g.current,{Order::Roll,source,hover,dice});!check) {
            if (tip.empty()) text(check.explanation(),body,61,amber);
            return;
        }
        forecastVisible=true;
        const auto& target=g.cells[hover];
        const auto& f=previewOdds(hover,blitz);
        auto percent=[](double v)->std::wstring {
            if (v>0 && v<.005) return L"<1%";
            if (v>.995 && v<1.-1e-10) return L">99%";
            return std::to_wstring(std::clamp(int(std::round(v*100)),0,100))+L"%";
        };
        auto decimal=[](double v) {
            int tenths=int(std::round(v*10));
            return std::to_wstring(tenths/10)+L"."+std::to_wstring(tenths%10);
        };
        std::wstring label=f.full ? L"Auto-attack" : blitz ? L"First roll only" : L"One roll";
        if (f.blocked) {
            text(L"Shield active",heading,27,amber);
            text(L"The next attack removes one shield charge without rolling dice.",body,50,white);
            return;
        }
        text(label+L"   ·   "+percent(f.capture)+L" capture",heading,29,white);
        if (y+55>bottom) return;
        auto bar=D2D1::RectF(left,y,right,y+6);
        ctx->FillRoundedRectangle(D2D1::RoundedRect(bar,3,3),ink(0x314952));
        bar.right=left+float(std::clamp(f.capture,0.,1.))*(right-left);
        if (bar.right>left) ctx->FillRoundedRectangle(D2D1::RoundedRect(bar,3,3),ink(0x67d4bc));
        y+=15;
        text(L"Chance to inflict losses   "+percent(f.hit),body,25,dim);
        if (!blitz && y+105<=bottom) {
            const auto& all=previewOdds(hover,true);
            if (all.full) text(L"Auto-attack capture   "+percent(all.capture),body,26,0x8ae0cc);
        }
        text(L"Expected losses",body,23,white);
        text(L"You   "+decimal(f.lost)+L"      ·      Opponent   "+decimal(f.dealt),body,28,dim);
        auto modifier=[&](const std::wstring& line,unsigned color){
            if (y+22<=bottom) text(line,body,22,color);
        };
        if (p.commander==source) {
            modifier(L"Your commander   +1 on top die",0x8ae0cc);
            if (g.armed) modifier(g.abilityName(g.current)+L" armed",0x8ae0cc);
            if (f.protectedAttack) modifier(L"Double loss protection",0x8ae0cc);
        }
        if (g.players[target.owner].commander==hover) modifier(L"Rival commander   +1 on top die",amber);
        if (target.hall) modifier(L"Town hall   +1 on each defense die",amber);
        if (target.facility==Facility::Military) modifier(L"Base   +1 on each defense die",amber);
        if (target.shield && f.full) modifier(L"Auto-attack clears the shield first",amber);
        if (blitz && !f.full) modifier(L"Large stack. First roll shown.",amber);
        return;
    }
    if (!g.treaties.empty() && g.phase!=Phase::Fortify && !aiTurn()) button(L"Active ceasefires   ·   "+std::to_wstring(g.treaties.size())+L"   (N)",offerDialog);
    if (y + 48 <= bottom) text(notice.empty() ? g.message : notice,body,54,dim);
    if (recapRound && !aiTurn() && y+36<bottom) button(L"AI turn recap  (R)",aiRecap);
    if (y + 36 < bottom) {
        y+=4;
        ui.line(left,y-6,right,y-6,field::seam);
        ui.label(L"DISTRICTS  /  TOWN HALLS",heading,{left,y,right,y+27},white);
        y+=29;
        for (int i=0;i<int(g.players.size()) && y+23<bottom;++i) {
            const unsigned color=g.color(i);
            ui.fill({left,y,right,y+21},field::black,.66f);
            const float length=(right-left)*g.owned(i)/g.cells.size();
            ui.fill({left,y,left+length,y+21},color,.27f);
            ui.fill({left,y,left+5,y+21},color);
            ui.label((symbols?std::to_wstring(i+1)+L" ":L"")+g.sideName(i),body,
                     {left+12,y,right-54,y+22},i==g.current?white:dim);
            ui.label(std::to_wstring(g.owned(i))+L"  /  "+std::to_wstring(g.halls(i)),body,
                     {right-59,y,right-6,y+22},white,DWRITE_TEXT_ALIGNMENT_TRAILING);
            y+=23;
        }
    }
    feedPanel(ctx,left,y+8,right,bottom-8);
}
void Play::drawMarkers(ID2D1DeviceContext* ctx, ID2D1SolidColorBrush* brush, IDWriteTextFormat* font,
                       const std::vector<D2D1_POINT_2F>& positions,const std::vector<float>& radii,D2D1_RECT_F clip,
                       const FieldUnits::Metrics& figures) {
    if (!game) return;
    if (tape && !game->orders().empty()) {
        const auto& order=game->orders().back();
        const int from=order.sourceDistrict(),to=order.targetDistrict();
        if (size_t(to)<positions.size()) {
            auto end=positions[to];
            float radius=radii[to]+6;
            // Static route under the counters. It also works when paused,
            // seeking backwards or playing with reduced motion.
            for (int layer=0;layer<2;++layer) {
                brush->SetColor(layer?D2D1::ColorF(0xffdf86):D2D1::ColorF(0x021118,.85f));
                const float stroke=layer?2.5f:6.f;
                ctx->DrawEllipse(D2D1::Ellipse(end,radius,radius),brush,stroke);
                if (size_t(from)>=positions.size()) continue;
                auto start=positions[from];
                float dx=end.x-start.x,dy=end.y-start.y,len=std::hypot(dx,dy);
                if (len<radius+radii[from]+9) continue;
                dx/=len;dy/=len;
                D2D1_POINT_2F tipPoint{end.x-dx*(radius+1),end.y-dy*(radius+1)};
                ctx->DrawLine(start,tipPoint,brush,stroke);
                for (float side:{-1.f,1.f})
                    ctx->DrawLine(tipPoint,{tipPoint.x-8*dx+side*5*dy,tipPoint.y-8*dy-side*5*dx},brush,stroke);
            }
        }
    }
    if (motionDuration && motionTo>=0 && GetTickCount64()-motionStart<motionDuration) {
        float progress=float(GetTickCount64()-motionStart)/motionDuration;
        auto dest=positions[motionTo];
        brush->SetColor(D2D1::ColorF(0xffdf99,1.f-progress));
        float radius=12.f+15.f*progress;
        ctx->DrawEllipse(D2D1::Ellipse(dest,radius,radius),brush,2.f);
        if(motionFrom>=0) {
            auto start=positions[motionFrom];
            D2D1_POINT_2F head{start.x+(dest.x-start.x)*progress,start.y+(dest.y-start.y)*progress};
            ctx->DrawLine(start,head,brush,2.f);
        }
    }
    // Cache one chamfered unit badge. Its inscribed circle follows the same
    // camera scaling and nearest-neighbour spacing as the map hit radius.
    if (!counterPlate) {
        ComPtr<ID2D1Factory> factory;
        ctx->GetFactory(&factory);
        winrt::check_hresult(factory->CreatePathGeometry(&counterPlate));
        ComPtr<ID2D1GeometrySink> sink;
        winrt::check_hresult(counterPlate->Open(&sink));
        sink->BeginFigure({0,-1.13f},D2D1_FIGURE_BEGIN_FILLED);
        const D2D1_POINT_2F corners[]={{.98f,-.56f},{.98f,.56f},{0,1.13f},{-.98f,.56f},{-.98f,-.56f}};
        sink->AddLines(corners,UINT(std::size(corners)));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        winrt::check_hresult(sink->Close());
    }
    field::Panel ui(ctx,brush,&paint);
    auto alignment=font->GetTextAlignment();
    font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    // The match already knows the result. The close-up counters follow the
    // staged pose until the camera returns or the player leaves it.
    const bool follow=inCity3D && fieldBattle.following && fieldBattle.action.active();
    for(size_t i=0;i<positions.size();++i) {
        const auto& c=game->cells[i]; auto p=positions[i];
        float radius=radii[i];
        // Retain a generous border for stacked symbols and wrapped numerals.
        // The routes above can still cross the screen from outside this box.
        const float margin=radius+64;
        if (p.x+margin<clip.left || p.x-margin>clip.right ||
            p.y+margin<clip.top || p.y-margin>clip.bottom) continue;
        const bool known=game->visible(int(i));
        bool origin=int(i)==source,legal=!tape && targetHighlighted(int(i));
        const unsigned owner=!known?0x8499a1:follow && int(i)==figures.defending?fieldBattle.action.color[1]:game->color(c.owner);
        unsigned accent=origin?field::amber:legal?0xa1ffde:owner;
        ctx->SetTransform(D2D1::Matrix3x2F(radius,0,0,radius,p.x,p.y));
        ctx->DrawGeometry(counterPlate.Get(),ui.ink(0x060909,.92f),5.f/radius);
        ctx->FillGeometry(counterPlate.Get(),ui.ink(0x070e0d));
        ctx->FillGeometry(counterPlate.Get(),ui.ink(accent,contrast?0.f:.16f));
        ctx->DrawGeometry(counterPlate.Get(),ui.ink(accent),(origin||legal||contrast?2.8f:2.f)/radius);
        ctx->SetTransform(D2D1::Matrix3x2F::Identity());
        if (origin || legal) {
            const float r=radius+5;
            ui.frame({p.x-r,p.y-r,p.x+r,p.y+r},field::black,6,3);
            ui.frame({p.x-r,p.y-r,p.x+r,p.y+r},accent,6,1.5f);
        }
        if (known && game->neutral(c.owner)) {
            brush->SetColor(D2D1::ColorF(0xbfe5eb,.42f));
            for (int j=-2;j<=2;++j) {
                float offset=j*radius*.26f;
                float span=std::sqrt(std::max(0.f,radius*radius*.41f-offset*offset));
                ctx->DrawLine({p.x+offset-span,p.y+offset+span},{p.x+offset+span,p.y+offset-span},brush,1.2f);
            }
            brush->SetColor(D2D1::ColorF(0x10212c));
            ctx->FillEllipse(D2D1::Ellipse(p,radius*.53f,radius*.71f),brush);
        }
        brush->SetColor(D2D1::ColorF(origin?0xffda75:0xf2f8f9));
        auto number=!known?std::wstring(L"?"):c.owner<0?std::wstring(L"+"):std::to_wstring(follow?figures.standing[i]:c.troops);
        paint.draw(ctx,number,font,{p.x-26,p.y-10,p.x+26,p.y+13},brush);
        if (c.owner<0 || !known) continue;
        if (symbols && !game->neutral(c.owner)) {
            float x=p.x-radius*.85f,y=p.y+radius*.8f;
            brush->SetColor(D2D1::ColorF(0x000000));
            ctx->FillEllipse(D2D1::Ellipse({x,y},8,8),brush);
            brush->SetColor(D2D1::ColorF(0xffffff));
            wchar_t mark=wchar_t(L'1'+c.owner);
            ctx->DrawText(&mark,1,font,{x-9,y-10,x+9,y+11},brush);
        }
        if (known && game->neutral(c.owner)) {
            brush->SetColor(D2D1::ColorF(owner));
            for (int n=0;n<=c.owner-game->settings.seats;++n)
                ctx->FillRectangle({p.x-4+n*4,p.y+radius,p.x-2+n*4,p.y+radius+4},brush);
        }
        if(c.hall) {
            brush->SetColor(D2D1::ColorF(0xf4c974));
            ctx->FillRectangle({p.x-radius,p.y-radius-6,p.x-radius+9,p.y-radius+1},brush);
        }
        if(c.facility!=Facility::None) {
            float x=p.x+radius+2, y=p.y+7;
            ui.fill({x-8,y-9,x+8,y+10},field::black);
            ui.line(x-8,y+10,x+8,y+10,field::mint);
            brush->SetColor(D2D1::ColorF(0xb1ded7));
            const wchar_t* facilityLetters[]={L"",L"M",L"B",L"R"};
            ctx->DrawText(facilityLetters[int(c.facility)],1,font,{x-9,y-10,x+9,y+11},brush);
        }
        if(game->players[c.owner].commander==int(i)) {
            D2D1_POINT_2F dot{p.x+radius*.76f,p.y-radius*.86f};
            brush->SetColor(D2D1::ColorF(0x10212c));
            ctx->FillEllipse(D2D1::Ellipse(dot,5,5),brush);
            brush->SetColor(D2D1::ColorF(0xf0f7fa));
            ctx->FillEllipse(D2D1::Ellipse(dot,3.7f,3.7f),brush);
        }
    }
    font->SetTextAlignment(alignment);
}
