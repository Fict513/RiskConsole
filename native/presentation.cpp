#include "play.h"
#include "field_ui.h"
#include <winrt/base.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {
std::string city(const Match& match) {
    return winrt::to_string(match.board.art);
}
std::string factionVoice(const Player& player) {
    constexpr const char* names[]={"Blue","Red","Yellow","Green","Black"};
    return std::string("FactionName_")+names[player.faction];
}
char letter(const Player& player) {
    // Video database order is Obsidian, Arkadia, Gaia, Future Corp, Cressian.
    return "DEBCA"[player.faction];
}
std::string phaseNameKey(Phase phase) {
    switch (phase) {
    case Phase::Draft:return "Draft";
    case Phase::Attack:return "Attack";
    case Phase::Fortify:return "Fortify";
    default:return {};
    }
}
}

void Play::mediaChecks() {
    for (UINT i=0;i<mixMenus.size();++i) {
        UINT base=volumeMenu+i*5;
        CheckMenuRadioItem(mixMenus[i],base,base+4,base+sound.volumeSteps[i],MF_BYCOMMAND);
    }
    auto check=[&](UINT id,bool on){CheckMenuItem(mediaMenu,id,MF_BYCOMMAND|(on?MF_CHECKED:MF_UNCHECKED));};
    check(soundToggle,sound.effects);check(movieToggle,movies);check(feedToggle,feeds);check(diceToggle,diceEnabled);
    check(captionToggle,sound.captions);
    CheckMenuRadioItem(voicesMenu,voiceMenu,voiceMenu+6,voiceMenu+sound.language,MF_BYCOMMAND);
    EnableMenuItem(mediaMenu,replayIntro,MF_BYCOMMAND|(game && game->winner<0 && !fast ? MF_ENABLED:MF_GRAYED));
    EnableMenuItem(mediaMenu,briefing,MF_BYCOMMAND|(game && game->winner<0 && !fast ? MF_ENABLED:MF_GRAYED));
    EnableMenuItem(mediaMenu,irisHelp,MF_BYCOMMAND|((sound.language || sound.captions) && !showing && !fast &&
                   (!game || game->winner<0) ? MF_ENABLED:MF_GRAYED));
    EnableMenuItem(mediaMenu,cityAdvice,MF_BYCOMMAND|((sound.language || sound.captions) && game && !game->board.art.empty() &&
                   game->winner<0 && !fast ? MF_ENABLED:MF_GRAYED));
}
void Play::mediaSettings(UINT id,const Board& board) {
    if (id==replayIntro) {
        if (game && game->winner<0 && !fast) welcome();
        return;
    }
    if (id==briefing || id==cityAdvice) {
        if (!game || game->winner>=0 || fast) return;
        if (id==briefing) {
            if (game->settings.conquest) {
                dialog(L"Eliminate every other active faction to win. Neutral districts do not count. If a ceasefire card is enabled, districts and then troops decide the result.",
                       L"Last faction standing",MB_OK);
                return;
            }
            auto target=std::to_string(game->settings.hallsToWin);
            if (movies) show(board.name+L"   /   Mission briefing",{"objective_"+target});
            sound.say("Objective_DominationC"+target+"_01",showing,true);
        } else if (!board.art.empty()) {
            skipFilm();
            auto name=city(*game);
            sound.say("Welcome"+(name=="NewYork" ? std::string("NY"):name)+"_B_01",false,true);
        }
        return;
    }
    if (id==soundToggle) {
        if (sound.effects) sound.muteEffects();
        else {sound.effects=true;sound.effect("UI_Button");}
    }
    if (id==captionToggle) sound.showCaptions(!sound.captions);
    if (id==movieToggle) {movies=!movies;if (!movies) skipFilm();}
    if (id==feedToggle) {feeds=!feeds;if (!feeds && !showing) {film.close();feed.clear();}}
    if (id==diceToggle) {diceEnabled=!diceEnabled;diceStart=0;}
    if (id>=voiceMenu && id<=voiceMenu+6) {
        sound.changeLanguage(int(id-voiceMenu));
        if (sound.language && !showing && !fast) sound.say("Welcome_01",false,true);
    }
    std::error_code ec;
    std::filesystem::create_directories(settings.parent_path(),ec);
    auto write=[&](const wchar_t* key, int value) {
        WritePrivateProfileStringW(L"Presentation",key,std::to_wstring(value).c_str(),settings.c_str());
    };
    write(L"Language",sound.language);write(L"Effects",int(sound.effects));write(L"Movies",int(movies));
    write(L"Captions",int(sound.captions));
    write(L"Feeds",int(feeds));write(L"Dice",int(diceEnabled));
}
void Play::pollAudio() {
    if (!sound.pollOutput()) return;
    EnableMenuItem(mediaMenu,0,MF_BYPOSITION|(hasMusic()?MF_ENABLED:MF_GRAYED));
    if (hasMusic() && sound.volumeSteps[0]) SetTimer(window,scoreTimer,32,nullptr);
    else KillTimer(window,scoreTimer);
    scoreTick();
}
void Play::scoreTick() {
    std::string cue=picking() || campaignPage?"PlayerSetup":"MainMenu";
    auto now=FieldPlayback::nowMs();
    if (fieldBattle.action.active() && !fast) combatUntil=now+1250;
    UINT variant=menuVisits;
    if (game) {
        auto& g=*game;
        variant=UINT(g.round-1);
        if (g.winner>=0)
            cue=(g.settings.spectator || g.humanWon())?"PhaseVictory":"PhaseDefeat";
        else if (showing && cinematicName.rfind("welcome_",0)==0) cue="Intro_Domination";
        else if (now<combatUntil && !g.placing()) cue="PhaseAttack";
        else if (g.phase==Phase::Council) cue="PhaseCouncil";
        else if (g.placing()) cue="PhaseSetup";
        else cue="Phase"+phaseNameKey(g.phase);
    } else if (fieldBattle.demo) cue="PhaseAttack";
    sound.music(cue,variant,showing || photoAt || reportOpen || IsIconic(window),fast && game && game->winner<0);
}
void Play::resetMedia() {
    combatUntil=0;
    stopLanding();
    fieldBattle.finish();
    if (!game || game->orders().empty()) fieldBattle={};
    // A short movement ring can still be scheduled when a preview is skipped
    // or a second match opens. Its district belongs to the old presentation.
    motionDuration=0;
    tip.clear();prediction={};guidanceCache={};
    showing=false;sequence.clear();feed.clear();film.close();sound.stop();diceStart=0;
    feedPausedAt=0;feedDrawn=false;
    scheduleMotion();
}
bool Play::skipFilm() {
    if (!showing) return false;
    auto pending=fieldBattle;
    resetMedia();
    if (pending.action.active() && !pending.demo) {
        fieldBattle=pending;
        fieldBattle.began=FieldPlayback::nowMs();
        scheduleMotion();
    }
    refresh();
    return true;
}
void Play::welcome() {
    auto name=city(*game);
    if (name.empty()) {
        if (game->placing() || game->settings.finalRound) setupSpeech();
        else sound.say("Welcome_01",false,true);
        return;
    }
    if (movies) show(game->board.name+L"   /   IRIS",{"welcome_"+name});
    if (showing && game->isCampaign()) sequence.push_back("objective_"+std::to_string(game->settings.hallsToWin));
    if (!showing && (game->placing() || game->settings.finalRound)) setupSpeech();
    else sound.say("Welcome"+(name=="NewYork" ? std::string("NY"):name)+"_01",showing,true);
}
void Play::setupSpeech() {
    if (!game || aiTurn() || showing || handoff) return;
    if (game->phase==Phase::Claim) sound.say("SetupCity_StartClaim_01",false,true);
    else if (game->phase==Phase::CommandPost) sound.say(factionVoice(game->players[game->current]),false,true,"Setup_PlaceCommander_01");
    else if (game->phase==Phase::Placement) sound.say("Setup_StartDeploy_01",false,true);
    else if (game->phase==Phase::Neutral && game->draft==3) sound.say("TwoPlayer_NeutralPlacement",false,true);
    else if (game->settings.finalRound && game->round==1 && !game->placing()) sound.say("CeasefireCard_Start",false,true);
}
void Play::pactSpeech(const char* key,int other) {
    sound.say(key,false,true,factionVoice(game->players[other]));
}
void Play::announceDistrict(const Board& board,int district) {
    if (!board.art.empty() && district>=0)
        sound.say(winrt::to_string(board.art)+"_districts_"+std::to_string(district),false,true);
}
std::wstring Play::describeOrder(Command c,int actor) const {
    const auto& g=*game;
    auto name=[&](int at)->const std::wstring& {return g.board.districts.at(at).name;};
    auto stars=[](int n){return std::to_wstring(n)+(n==1?L" star":L" stars");};
    auto path=[&]{return name(c.from)+L" → "+name(c.to);};
    auto n=std::to_wstring(c.amount);
    switch(c.order) {
    case Order::Claim: return L"Claim "+name(c.to);
    case Order::Deploy: return L"Deploy "+n+L" to "+name(c.to);
    case Order::PlaceCommander: return L"Station your commander in "+name(c.to);
    case Order::AddNeutral: return L"Add "+n+L" to neutral "+name(c.to);
    case Order::PlaceHall: return L"Place a town hall in "+name(c.to);
    case Order::Trade: return L"Trade "+stars(c.amount)+L" for "+std::to_wstring(g.rules.starTrades[c.amount])+L" troops";
    case Order::Recruit: return L"Recruit in "+name(c.to)+L"  ·  2 stars";
    case Order::Build: return std::wstring(facilityName(Facility(c.amount)))+L" in "+name(c.to)+L"  ·  "+stars(g.rules.facilityCosts[c.amount]);
    case Order::Roll: return path()+L"  ·  Up to "+n+(c.amount==1?L" die":L" dice");
    case Order::ArmPower: return L"Arm "+g.abilityName(actor)+(g.players[actor].alternate && g.players[actor].faction==0?L"  ·  1 star on use":L"");
    case Order::Fire: return L"Base action   "+path();
    case Order::Airlift: return L"Airlift "+n+L"   "+path();
    case Order::Move: return L"Move "+n+L"   "+path();
    case Order::Occupy: return L"Redistribute to leave "+n+L" in "+name(c.to);
    case Order::Offer: return L"Offer P"+std::to_wstring(c.to+1)+L" "+stars(c.amount)+L" for "+std::to_wstring(c.from)+(c.from==1?L" round":L" rounds");
    case Order::Outlaw: return L"Declare "+g.sideName(c.to)+L" an outlaw";
    case Order::CouncilFunds: return L"Take 2 stars from city funds";
    case Order::EndPhase: return L"End phase";
    }
    return {};
}

#include "guidance.inl"

int Play::suggestMove() {
    if (showing || tape || !game || aiTurn() || handoff || overlay() || choosingAction() || game->winner>=0) return -1;
    const Match& g=*game;
    const auto& hint=recommendation();
    if (hint.text.empty()) return -1;
    const auto move=hint.order;
    int district=hint.district;
    if (hint.action) focusAction(hint.action);
    if (hint.action==cancelTarget) {
        tip=L"No legal destination. Cancel to select again.";tipWarning=true;
        InvalidateRect(window,nullptr,FALSE);return -1;
    }
    tipWarning=false;
    tip=L"IRIS   /   "+describeOrder(move,g.current);
    std::string line;
    if (move.order==Order::Deploy && !g.placing()) {
        line=g.pressure(district,g.current)>=g.cells[district].troops+1?"TacticalSupportCriticalReinforce1":"TacticalSupportReinforce1";
    } else if (move.order==Order::Roll) {
        line=district==move.from?"TacticalSupportAttackFrom2":"TacticalSupportCapture1";
    } else if (move.order==Order::Move) {
        line="TacticalSupportFortify1";
    } else if (move.order==Order::ArmPower) {
        auto& leader=g.players[g.current];
        line=leader.faction==2 && !leader.alternate?"Attack_AbilityForcefield_01":"Attack_AbilityGeneric_01";
    } else if (move.order==Order::Fire) {
        line="Attack_MissileAvailable_01";
    } else if (move.order==Order::EndPhase) {
        tip=g.phase==Phase::Attack?L"IRIS   /   Finish attacks":g.phase==Phase::Fortify?L"IRIS   /   End turn":
            g.phase==Phase::Neutral?L"IRIS   /   Skip to draft":L"IRIS   /   Begin attack";
        if (g.phase==Phase::Attack || g.phase==Phase::Fortify) {
            const auto legal=g.legalOrders(g.current);
            if (std::none_of(legal.begin(),legal.end(),[](auto& choice){
                return choice.command.order==Order::Roll || choice.command.order==Order::Move;
            })) line=g.phase==Phase::Attack?"TacticalSupportCannotAttack":"TacticalSupportCannotFortify";
        }
    }
    if (!line.empty()) {
        if (district>=0 && !g.board.art.empty() && (move.order==Order::Deploy || move.order==Order::Roll || move.order==Order::Move))
            sound.say(line,false,true,city(g)+"_districts_"+std::to_string(district));
        else sound.say(line,false,true);
    }
    InvalidateRect(window,nullptr,FALSE);
    return district;
}
void Play::guidance(UINT model) {
    if (showing || fast || (game && game->winner>=0)) return;
    if (game && targetMode>=buildMilitary && targetMode<=buildMissile) model=targetMode-buildMilitary+1;
    const char* line="Tut_DraftCity_Start_01";
    if (model==1) line="Tut_Draft_MilitaryBase_01";
    else if (model==2) line="Tut_Draft_BroadcastTower_01";
    else if (model==3) line="Tut_Draft_Missiles_01";
    else if (game) {
        if (game->placing()) {setupSpeech();InvalidateRect(window,nullptr,FALSE);return;}
        if (game->pendingRegion>=0) line="Attack_PlaceTownHall_01";
        else if (game->isCampaign() && game->phase==Phase::Draft && game->round==1) line="Objective_DominationD_01";
        else if (game->phase==Phase::Attack) line="Tut_AttackCity_Start_01";
        else if (game->phase==Phase::Fortify)
            line=game->settings.connectedFortify?"Tut_FortifyCity_Start_01":"Tut_FortifyCity_StartAdjacent_01";
        else if (game->phase==Phase::Council) line="Tut_Council_SelectAction_01";
    }
    sound.say(line,false,true);
    InvalidateRect(window,nullptr,FALSE);
}
const std::wstring& Play::subtitle() const {
    UINT wake=0;
    auto& line=sound.subtitle(GetTickCount64(),wake);
    if (wake) SetTimer(window,subtitleTimer,wake,nullptr);
    else KillTimer(window,subtitleTimer);
    return line;
}
void Play::show(std::wstring title,std::deque<std::string> names) {
    if (!movies || !film.ready() || fast) return;
    resetMedia();
    caption=std::move(title);
    sequence=std::move(names);
    advanceFilm();
}
bool Play::advanceFilm() {
    bool campaignBriefing=showing && game && game->isCampaign() && cinematicName.rfind("welcome_",0)==0;
    film.close();
    sound.film("-");
    while (!sequence.empty()) {
        std::string name=sequence.front();sequence.pop_front();
        if (!film.open(name)) continue;
        cinematicName=name;
        videoStart=GetTickCount64();
        showing=true;
        sound.film(film.clip.event);
        if (campaignBriefing && name.rfind("objective_",0)==0) {
            caption=game->board.name+L"   /   Mission briefing";
            sound.say("Objective_DominationC"+std::to_string(game->settings.hallsToWin)+"_01",true,true);
        }
        scheduleMotion();
        return true;
    }
    bool introEnded=showing && cinematicName.rfind("welcome_",0)==0;
    showing=false;
    if (introEnded) setupSpeech();
    return false;
}
void Play::feedPanel(ID2D1DeviceContext* ctx,float left,float top,float right,float bottom) {
    if (showing) return;
    auto phase=phaseNameKey(game->phase);
    float size=std::min({right-left,bottom-top,222.f});
    if (!feeds || !film.ready() || aiTurn() || fast || phase.empty()) {
        if (!feed.empty()) {film.close();feed.clear();}
        return;
    }
    if (size<100) return;
    auto name=phase+"_"+letter(game->players[game->current]);
    if (feed!=name) {
        feed=name;
        if (!film.openSidebar(name)) return;
        videoStart=FieldPlayback::nowMs();feedPausedAt=0;
    }
    feedDrawn=film.loaded();
    float x=(left+right-size)*.5f;
    film.draw(ctx,{x,top,x+size,top+size});
}

void Play::presentAction(Command c,int side,Phase phase,const DistrictState& prev,int sourceTroops,bool hadCommander,bool earnedStar) {
    auto& g=*game;
    const auto& player=g.players[side];
    auto location=city(g);
    bool human=player.human;
    auto phaseLine=[&](){
        if (!g.players[g.current].human) return;
        if (g.phase==Phase::Draft) {
            auto towers=std::count_if(g.cells.begin(),g.cells.end(),[&](auto& cell){
                return cell.owner==g.current && cell.facility==Facility::Broadcast;
            });
            if (towers) {
                sound.say(towers==1?"Draft_StarFromFacility_01":"Draft_StarsFromFacilities_01",false,true);
                return;
            }
        }
        auto name=phaseNameKey(g.phase);
        if (!name.empty()) sound.say(name+"_StartPhase_01",false,true);
    };
    if (g.winner>=0) {
        bool won=g.humanWon();
        bool spectator=g.settings.spectator;
        bool halls=!g.settings.conquest && g.halls(g.winner)>=g.settings.hallsToWin;
        auto take="0"+std::to_string(1+(g.round-1)%3);
        resetMedia();
        if (medalCount(g.cardWinners)>1) {
            if (!fast) sound.effect("Toast_Generic");
            return;
        }
        if (!fast) {
            if (won || spectator) {
                std::deque<std::string> clips;
                if (won && halls) clips.push_back("victory_"+take);
                if (!location.empty()) {
                    auto suffix="_"+location+"_"+letter(g.players[g.winner]);
                    for (auto prefix:{"win1","win2","win3","ending"}) clips.push_back(prefix+suffix);
                }
                show(g.sideName(g.winner)+L"   /   City secured",std::move(clips));
            } else {
                std::deque<std::string> clips={"defeat_"+take};
                auto suffix="_"+location+"_"+letter(g.players[g.hero]);
                if (!location.empty()) {clips.push_back("ground"+suffix);clips.push_back("drone"+suffix);}
                show(g.board.name+L"   /   Defeat",std::move(clips));
            }
        }
        if (won && !halls) sound.say("PlayerVictory_"+take,false,true);
        else if (!spectator) sound.say((won ? "PlayerVictory_Dom_" : "PlayerDefeat_")+take,showing,true);
        if (!showing && (won || spectator)) sound.effect("FX_Firework_Explode");
        return;
    }
    if (fast) {
        if (g.players[g.current].human) phaseLine();
        return;
    }
    if (phase!=g.phase || side!=g.current) {
        diceStart=0;
        if (!showing) {feed.clear();film.close();}
        if (human || g.players[g.current].human) sound.effect("UI_Button_EndPhase");
        if (g.phase==Phase::Council) sound.say(factionVoice(g.players[g.current]),false,true,"Council_MayorElected_01");
        else if (c.order==Order::Outlaw) sound.say(factionVoice(g.players[c.to]),false,true,"Council_OutlawSelected_01");
        else if (human && earnedStar && !g.players[g.current].human) sound.say("Attack_GotStars1_01",false,true);
        else phaseLine();
    }
    float volume=human?.42f:.15f;
    switch(c.order) {
    case Order::Deploy:sound.effect("UI_Map_SelectDeploy",volume,c.to);break;
    case Order::Build:case Order::Recruit:sound.effect("Toast_Generic",volume);break;
    case Order::PlaceHall:
        if (human) show(g.board.name+L"   /   Town hall",{"hall"});
        sound.effect("Toast_TownHall",volume);
        break;
    case Order::Move:
        sound.effect("Toast_Troops",volume);
        if (human) {
            if (location.empty()) sound.say(g.round%2 ? "Fortify_Done_02" : "Fortify_Done_03",false,true);
            else sound.say("Fortify_Done_01",false,true,location+"_districts_"+std::to_string(c.to));
        }
        break;
    case Order::Trade:case Order::Occupy:sound.effect("Toast_Troops",volume);break;
    case Order::Airlift:sound.effect("Battle_Jet_By",volume,c.to);break;
    case Order::Fire:{
        sound.effect("Battle_Tank_Explode",volume*.7f,c.to);
        int damage=prev.troops-g.cells[c.to].troops;
        if (human && g.cells[c.from].facility==Facility::None && sourceTroops>1)
            sound.say("Attack_MissileResultA_01",false,true);
        else if (human && damage>0 && damage<=4)
            sound.say(std::string("Attack_MissileResult")+char('A'+damage)+"_01",false,true);
        break;
    }
    case Order::Roll:{
        bool took=g.cells[c.to].owner==side;
        if (took && !g.neutral(prev.owner) && !location.empty() && (human || g.players[prev.owner].human)) {
            auto other="_"+location+"_"+letter(g.players[prev.owner]);
            if (g.owned(prev.owner)==0) {
                show(g.sideName(prev.owner)+L"   /   Eliminated",{"zoom_"+location,"ground"+other,"drone"+other});
                if (g.players[prev.owner].human) sound.say("PlayerDefeat_01",false,true);
                else sound.say(factionVoice(g.players[prev.owner]),false,true,"PlayerEliminated_01");
            } else if (g.pendingRegion>=0) {
                show(g.board.regions[g.pendingRegion].name+L"   /   Borough captured",
                     {"zoom_"+location,"attack_"+location+"_"+letter(player),"defend"+other});
            }
        }
        if (!showing) {
            sound.effect(took ? "Battle_Tank_Explode" : "Battle_Tank_Fire",volume*.7f,took?c.to:c.from);
            if (!reducedMotion && diceEnabled && tracksLoaded && g.rolledAttack[0]) {
                diceStart=GetTickCount64();
                scheduleMotion();
            }
        }
        if (took && !g.neutral(prev.owner) && !g.owned(prev.owner) && !g.players[prev.owner].human) {
            if (!showing) sound.say(factionVoice(g.players[prev.owner]),false,true,"PlayerEliminated_01");
            break;
        }
        if (!human) {
            if (took && prev.hall && g.players[prev.owner].human && g.halls(prev.owner)==0 &&
                g.owned(prev.owner)>0 && !showing) sound.say("Draft_LostLastTownHall_01",false,true);
            else if (took && !showing && (prev.hall || prev.facility!=Facility::None)) {
                const char* remote[]={"","Attack_CapturedBase_Remote_01","Attack_CapturedTower_Remote_01","Attack_CapturedMissile_Remote_01"};
                sound.say(factionVoice(player),false,true,prev.hall?"Attack_CapturedTownHall_Remote_01":remote[int(prev.facility)]);
            }
            break;
        }
        if (!took) {
            if (g.cells[c.from].troops==1) sound.say("Attack_Lost_0"+std::to_string(1+g.attackRolls%3));
        } else if (g.pendingRegion>=0) {
            if (!location.empty()) sound.say("Attack_TookContinent_01",false,true,location+"_regions_"+std::to_string(g.pendingRegion));
            else sound.say(g.halls(side)==0 ? "Attack_GotFirstTownHall_01" : "Attack_PlaceTownHall_01",false,true);
        } else if (prev.hall) {
            sound.effect("Toast_TownHall");sound.say("Attack_CapturedTownHall_01",false,true);
        } else if (prev.facility!=Facility::None) {
            const char* line[]={"","Attack_CapturedBase_01","Attack_CapturedTower_01","Attack_CapturedMissile_01"};
            sound.effect("Toast_CapturedFacility");sound.say(line[int(prev.facility)],false,true);
        } else if (hadCommander) sound.effect("Toast_CapturedCommander");
        else if (prev.owner==g.outlaw && !showing) sound.say("Attack_TookFromOutlaw_01",false,true);
        else if (!showing) {
            int loss=sourceTroops-g.cells[c.from].troops-g.cells[c.to].troops;
            if (loss>=2) sound.say("Attack_Won_CostHigh_01");
            else if (!location.empty()) sound.say("Attack_Won_01",false,false,location+"_districts_"+std::to_string(c.to));
            else if (loss==0) sound.say("Attack_Won_CostLow_01");
            else sound.say(g.round%2 ? "Attack_Won_02" : "Attack_Won_03");
        }
        break;
    }
    default:break;
    }
}
void Play::drawShow(ID2D1DeviceContext* ctx, ID2D1SolidColorBrush* brush, IDWriteTextFormat* font,
                    float width,float height) {
    if (!showing) {
        if (diceStart) drawDice(ctx,brush,width,height);
        drawReaction(ctx,brush,font,width);
        return;
    }
    float w=std::min({width-44,(height-116)*16/9,1920.f}),h=w*9/16;
    float x=(width-w)*.5f,y=(height-h)*.5f;
    field::Panel ui(ctx,brush);
    const unsigned paper=contrast?0xffffff:field::ivory,mint=contrast?0xbaffde:field::mint;
    const float right=x+w,bottom=y+h;
    ui.fill({0,0,width,height},field::black,.88f);
    D2D1_RECT_F housing{x-6,y-40,right+6,bottom+41};
    ui.fill(housing,field::base);
    ui.gradient({x-6,y-40,right+6,y-1},field::steel,field::base);
    ctx->DrawRectangle(housing,ui.ink(contrast?paper:field::seam),1);
    ui.frame(housing,mint,11);
    ui.rank(x+18,y-23,9,field::amber);
    ui.label(w<500?caption:field::upper(caption),font,{x+39,y-31,right-12,y-2},paper);
    film.draw(ctx,{x,y,x+w,y+h});
    // Keep the timeline below the image. Each part of a sequence has its own frame clock.
    auto frame=std::min(film.clockFrame(GetTickCount64()-videoStart),film.clip.count);
    ui.fill({x,bottom,right,bottom+3},field::seam);
    ui.fill({x,bottom,x+w*float(frame)/float(film.clip.count),bottom+3},mint);
    if (w>=340) {
        auto stamp=[&](unsigned n) {
            auto seconds=std::uint64_t(n)*film.clip.den/film.clip.num;
            return field::index(seconds/60)+L":"+field::index(seconds%60);
        };
        ui.label(stamp(frame)+L" / "+stamp(film.clip.count),font,{x+11,bottom+11,right-210,bottom+39},mint);
    }
    ui.label(padInput?L"A or B to skip":L"Click or press Esc to skip",font,{x+10,bottom+11,right-39,bottom+39},paper,DWRITE_TEXT_ALIGNMENT_TRAILING);
    ui.chevron(right-25,bottom+22,1,5,field::amber,2);
    ui.chevron(right-17,bottom+22,1,5,field::amber,2);
}
void Play::verifyMedia(std::ostream& log) {
    if (!tracksLoaded) throw std::runtime_error("Missing dice animation tracks");
    for (auto& track:tracks) for (size_t i=0;i<track.size();++i) {
        auto& a=track[i];
        if (std::abs(a.time-float(i)/30)>1e-4 || std::abs(a.qx*a.qx+a.qy*a.qy+a.qz*a.qz+a.qw*a.qw-1)>1e-3)
            throw std::runtime_error("Invalid animation keys");
    }
    log << "Six dice clips with 21 source poses per face.\n";
    sound.verify(log);
    film.verify(log);
}
void Play::previewFilm(unsigned number) {
    if ((!showing && feed.empty()) || !film.frame(number)) throw std::runtime_error("Missing in-game cinematic");
    videoStart=(showing?GetTickCount64():FieldPlayback::nowMs())-
               (1000ull*number*film.clip.den+film.clip.num-1)/film.clip.num;
}
void Play::previewDice(unsigned elapsed) {
    if (!diceStart) throw std::runtime_error("No animated roll");
    diceStart=GetTickCount64()-elapsed;
}
