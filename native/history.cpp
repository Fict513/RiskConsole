#include "play.h"
#include "seat.h"
#include <algorithm>
#include <winrt/base.h>
namespace fs=std::filesystem;
namespace {constexpr UINT historyTimer=18;}
void Play::showChoices(UINT action) {
    // Build the enabled command list directly. Disabled facility rows are
    // informational only and cannot be reached by Tab, controller or click.
    choices.clear();
    const auto& g=*game;
    const int stars=g.players[g.current].stars;
    if (action==occupation) {
        const int here=g.cells[g.lastTo].troops,total=g.cells[g.lastFrom].troops+here;
        const int amounts[]={g.occupationMinimum,here-1,total/2,here+1,total-1};
        const wchar_t* labels[]={L"Minimum",L"One fewer",L"Half",L"One more",L"All available"};
        for (int j=0;j<5;++j) {
            if (amounts[j]<g.occupationMinimum || amounts[j]>=total || amounts[j]==here) continue;
            occupationAmounts[j]=amounts[j];
            choices.emplace_back(765+j,std::wstring(labels[j])+L"  ·  "+std::to_wstring(amounts[j]));
        }
    } else if (action==chooseFacility) {
        for (int i=1;i<=3;++i)
            if (g.facilityEnabled(i) && stars>=rules.facilityCosts[i])
                choices.emplace_back(buildMilitary+i-1,facilityName(Facility(i)));
    } else {
        for (int i=1;i<=std::min(10,stars);++i)
            choices.emplace_back(tradeMenu+i,std::to_wstring(rules.starTrades[i])+(rules.starTrades[i]==1?L" troop":L" troops"));
    }
    if (choices.empty()) {notice=L"No available options.";return;}
    optionPage=0;focus=0;buttons.clear();
    const UINT suggested=recommendation().option;
    for (int i=0;i<int(choices.size());++i) if (choices[i].first==suggested) {
        optionPage=i/5;focus=i%5;break;
    }
}
bool Play::navigate(int delta,bool activate) {
    if (buttons.empty()) return false;
    if (!choices.empty() && delta) pointer={-1,-1};
    if (focus<0 || focus>=int(buttons.size())) focus=(!game && !picking() && buttons.size()>1)?1:0;
    else if (delta) focus=(focus+int(buttons.size())+delta)%int(buttons.size());
    if (activate) {
        auto id=buttons[focus].action;
        focus=-1;
        SendMessageW(window,WM_COMMAND,id,0);
    }
    InvalidateRect(window,nullptr,FALSE);
    return true;
}
void Play::loadPreview() {
    if (historyIndex==previewIndex || historyFiles.empty()) return;
    previewIndex=historyIndex;
    archived.reset();
    try {
        archived=loadMatch(historyFiles.at(historyIndex),*catalog,rules);
        if (archived->winner<0) archived.reset();
    } catch (const std::exception&) {}
}
void Play::scrubTo(size_t position) {
    if (!tape || !game) return;
    KillTimer(window,historyTimer);playing=false;
    clipPlaying=false;
    tape->seek(game,position);
    fieldBattle={};
    InvalidateRect(window,nullptr,FALSE);
}
void Play::watch(const Match& saved,std::vector<std::wstring> reasons) {
    auto fresh=std::make_unique<ReplayTape>(saved);
    fresh->untrustedReasons=std::move(reasons);
    if (!fresh->untrustedReasons.empty()) pace=0;
    std::unique_ptr<Match> start;
    fresh->seek(start,0);
    selectCity(size_t(&saved.board-catalog->data()));
    resetMedia();tape=std::move(fresh);game=std::move(start);
    clipIn=0;clipOut=tape->log.size();clipPlaying=false;
    library=false;playing=false;source=-1;targetMode=0;recapRound=0;motionDuration=0;
}
bool Play::timelineKey(UINT key) {
    if (!library && !tape) return key=='J' && timeline(historyOpen);
    if (key==VK_ESCAPE || key=='J') return timeline(historyBack);
    if (library) {
        if (key==VK_HOME) return timeline(historyExample);
        if (key==VK_INSERT) return timeline(historyJournal);
        if (key==VK_UP || key==VK_LEFT) return timeline(historyPrev);
        if (key==VK_DOWN || key==VK_RIGHT) return timeline(historyNext);
        if (key==VK_RETURN) return timeline(historyWatch);
        return false;
    }
    if (key==VK_PRIOR || key==VK_NEXT) {
        size_t at=game->orders().size(),step=std::max<size_t>(1,tape->log.size()/10);
        scrubTo(key==VK_PRIOR?at-std::min(step,at):at+step);
        return true;
    }
    switch(key) {
        case VK_SPACE:case VK_RETURN:return timeline(replayToggle);
        case VK_LEFT:return timeline(replayBack);
        case VK_RIGHT:return timeline(replayNext);
        case VK_UP:return timeline(turnBack);
        case VK_DOWN:return timeline(turnNext);
        case VK_HOME:return timeline(replayStart);
        case VK_END:return timeline(replayEnd);
        case 'F':return timeline(replaySpeed);
        case VK_OEM_4:return timeline(markIn);
        case VK_OEM_6:return timeline(markOut);
        case 'E':return timeline(saveHighlight);
    }
    return false;
}
void Play::replayTick() {
    if (!playing || !tape || !game) return;
    if (pace<=1 && (fieldBattle.following || fieldBattle.requestCamera) &&
        fieldBattle.time(FieldPlayback::nowMs())<2.12f) return;
    const auto side=game->current;
    tape->seek(game,game->orders().size()+1);
    if (side!=game->current) turnOverview=true;
    if (game->lastClash.active()) presentClash();
    else fieldBattle.finish();
    if (game->orders().size()>=(clipPlaying?clipOut:tape->log.size())) {
        playing=clipPlaying=false;KillTimer(window,historyTimer);buttons.clear();
    }
    InvalidateRect(window,nullptr,FALSE);
}
std::wstring Play::highlightCaption() const {
    if (!game || !tape || game->orders().empty()) return {};
    auto n=game->orders().size()-1;
    const int actor=tape->actors.at(n);
    if (game->winner>=0) return game->sideName(game->winner)+L"   /   Victory";
    return game->leaderName(actor)+L"   /   "+describeOrder(tape->log.at(n),actor);
}
bool Play::timeline(UINT id) {
    if (overlay() || (game && !tape)) return true;
    notice.clear();scrub={};
    if (id>=markIn && id<=resetHighlight) {
        if (!game || !tape || tape->log.empty()) return true;
        KillTimer(window,historyTimer);playing=clipPlaying=false;
        const auto n=tape->log.size(),at=game->orders().size();
        // Boundary N denotes the frame after order N. Always retain at
        // least one order between marks, including at either endpoint.
        if (id==markIn) {
            clipIn=std::min(at,n-1);
            if (clipOut<=clipIn) clipOut=clipIn+1;
        } else if (id==markOut) {
            clipOut=std::max<size_t>(at,1);
            if (clipIn>=clipOut) clipIn=clipOut-1;
        } else if (id==resetHighlight) {
            clipIn=0;clipOut=n;
        } else if (id==previewHighlight) {
            scrubTo(clipIn);
            playing=clipPlaying=true;turnOverview=true;
            SetTimer(window,historyTimer,700u>>pace,nullptr);
        } else if (id==saveHighlight && writeVideo) {
            wchar_t file[32768]=L"RiskConsole highlight.mp4";
            OPENFILENAMEW dlg{};
            dlg.lStructSize=sizeof(dlg);dlg.hwndOwner=window;
            dlg.lpstrFile=file;dlg.nMaxFile=DWORD(std::size(file));
            dlg.lpstrTitle=L"Export clip   ·   1280 × 720   ·   24 fps   ·   silent";
            dlg.lpstrDefExt=L"mp4";
            dlg.lpstrFilter=L"MPEG-4 video (*.mp4)\0*.mp4\0";
            dlg.Flags=OFN_NOCHANGEDIR|OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_EXPLORER;
            const bool chosen=fileChoice?fileChoice(dlg,true):GetSaveFileNameW(&dlg)!=FALSE;
            if (chosen) {
                try {
                    if (_wcsicmp(fs::path(file).extension().c_str(),L".mp4")!=0)
                        throw std::runtime_error("Choose a file ending in .mp4.");
                    writeVideo(file,clipIn,clipOut);
                } catch (const winrt::hresult_error& e) {
                    if (fileChoice) throw;
                    dialog(e.message().c_str(),L"Video export failed",MB_OK|MB_ICONERROR);
                } catch (const std::exception& e) {
                    if (fileChoice) throw;
                    dialog(winrt::to_hstring(e.what()).c_str(),L"Video export failed",MB_OK|MB_ICONERROR);
                }
            }
        }
        focus=-1;buttons.clear();refresh();return true;
    }
    if (id==historyBack || (id==historyOpen && (library || tape))) {
        if (tape) {
            KillTimer(window,historyTimer);playing=false;game.reset();tape.reset();library=true;fieldBattle={};turnOverview=false;
            resetMedia();source=-1;targetMode=0;
        } else {library=false;archived.reset();previewIndex=-1;}
    } else if (id==historyOpen) {
        historyFiles.clear();historyIndex=0;previewIndex=-1;library=true;rosterChoice=-1;stopLanding();
        std::error_code ec;
        for (fs::directory_iterator it(historyPath(slot),ec),end;it!=end && !ec;it.increment(ec))
            if (it->is_regular_file(ec) && it->path().extension()==L".sav") historyFiles.push_back(it->path());
        std::sort(historyFiles.rbegin(),historyFiles.rend());
        if (ec && ec!=std::errc::no_such_file_or_directory) notice=L"Could not read match history.";
    } else if(library && (id==historyJournal || id==historyExample)){
        try{
            auto path=id==historyExample?art.parent_path()/L"London-example.jsonl":pickSave(false,true);
            if(!path.empty()){
                auto recording=seat::readRecording(path,*catalog,rules);
                if(recording.match->orders().empty())notice=L"No orders in this journal yet.";
                else {
                    watch(*recording.match,std::move(recording.untrustedReasons));
                    if (id==historyExample) scrubTo(1);
                }
            }
        }catch(const std::exception&){
            notice=id==historyExample?L"Restore London-example.jsonl beside the game to watch this example.":
                L"Could not verify this journal. Choose a complete .jsonl recording.";
        }
    } else if (library && !historyFiles.empty()) {
        int count=int(historyFiles.size());
        if (id==historyNext || id==historyPrev) historyIndex=(historyIndex+count+(id==historyNext?1:-1))%count;
        if (id>=historyRow && id<historyRow+5) {
            historyIndex=std::min(count-1,(historyIndex/5)*5+int(id-historyRow));
            id=historyWatch;
        }
        loadPreview();
        if (id==historyWatch && archived) {
            try {
                watch(*archived);
            } catch (const std::exception&) {notice=L"This entry failed verification. Other matches are still available.";}
        }
    } else if (tape) {
        if (id!=replaySpeed) clipPlaying=false;
        size_t pos=game->orders().size(),end=tape->log.size();
        if (id==replayToggle) {
            playing=!playing;
            if (playing && pos==end) pos=0;
        } else if (id==replaySpeed) pace=(pace+1)%4;
        else {
            playing=false;
            if (id==replayStart) pos=0;
            if (id==replayEnd) pos=end;
            if (id==replayBack && pos) --pos;
            if (id==replayNext && pos<end) ++pos;
            if (id==turnBack || id==turnNext) pos=tape->turn(pos,id==turnNext);
        }
        auto old=game->orders().size();
        const auto side=game->current;
        tape->seek(game,pos);
        if (side!=game->current) turnOverview=true;
        if (pos!=old+1 && pos!=old) fieldBattle={};
        if (pos==old+1 && game->lastClash.active()) presentClash();
        else if (pos!=old) fieldBattle.finish();
        KillTimer(window,historyTimer);
        if (playing) SetTimer(window,historyTimer,(tape->untrustedReasons.empty()?700u:3200u)>>pace,nullptr);
    }
    if (library) loadPreview();
    focus=-1;buttons.clear();refresh();return true;
}
