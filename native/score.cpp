#include "score.h"
#include <algorithm>
#include <fstream>
#include <set>
#include <stdexcept>
#include <cmath>

void Score::load(const std::filesystem::path& directory) {
    if (data) return;
    std::ifstream table(directory/L"score.txt");
    if (!table) return;
    std::string cue;
    UINT take;
    Track item{};
    std::map<UINT,Track> sources;
    UINT64 length=0;
    while (table>>cue>>take>>item.id>>item.offset>>item.frames) {
        if (take>1 || tracks[cue].size()!=take || item.frames<48000 || item.frames>48000*600 ||
            item.offset%4 || !item.id) return;
        if (sources.count(item.id)) {
            auto& copy=sources.at(item.id);
            if (item.offset!=copy.offset || item.frames!=copy.frames) return;
        } else {
            if (item.offset!=length) return;
            sources.emplace(item.id,item);
            length+=4ull*item.frames;
        }
        tracks[cue].push_back(item);
    }
    if (!table.eof() || sources.size()!=10 || tracks.size()!=10) return;
    HANDLE file=CreateFileW((directory/L"score.pcm").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
                            OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER size{};
    HANDLE mapping=nullptr;
    if (GetFileSizeEx(file,&size) && UINT64(size.QuadPart)==length)
        mapping=CreateFileMappingW(file,nullptr,PAGE_READONLY,0,0,nullptr);
    CloseHandle(file);
    if (!mapping) return;
    data=static_cast<const BYTE*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,0));
    CloseHandle(mapping);
}
Score::~Score() {
    stop();
    if (data) UnmapViewOfFile(data);
}
void Score::Deck::clear() {
    if (voice) voice->DestroyVoice();
    *this={};
}
UINT Score::Deck::position() const {
    if (!voice) return 0;
    XAUDIO2_VOICE_STATE status{};
    voice->GetState(&status);
    return UINT((begin+status.SamplesPlayed)%track.frames);
}
bool Score::Deck::start(IXAudio2* audio,const BYTE* pcm,Track next,UINT sample) {
    clear();
    WAVEFORMATEX format{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
    if (FAILED(audio->CreateSourceVoice(&voice,&format,XAUDIO2_VOICE_NOPITCH))) return false;
    track=next;begin=sample%track.frames;
    // A short leading section followed by full loops keeps equal-length
    // phase tracks aligned even when a transition occurs mid-phrase.
    XAUDIO2_BUFFER song{};
    song.AudioBytes=track.frames*4;
    song.pAudioData=pcm+track.offset;
    song.LoopCount=XAUDIO2_LOOP_INFINITE;
    if (begin) {
        XAUDIO2_BUFFER lead{};
        lead.AudioBytes=(track.frames-begin)*4;
        lead.pAudioData=song.pAudioData+begin*4;
        if (FAILED(voice->SubmitSourceBuffer(&lead))) {clear();return false;}
    }
    if (FAILED(voice->SetVolume(0)) || FAILED(voice->SubmitSourceBuffer(&song)) || FAILED(voice->Start())) {
        clear();return false;
    }
    return true;
}
void Score::stop() {
    for (auto& deck:decks) deck.clear();
    selected.clear();last=0;envelope=1;fadeSeconds=.78f;
}
void Score::update(float seconds,float level,bool duck) {
    const float target=duck?.27f:1.f;
    const float tau=duck?.072f:.48f;
    envelope+=(target-envelope)*(1-std::exp(-seconds/tau));
    for (int i=0;i<2;++i) {
        Deck& d=decks[i];
        if (!d.voice) continue;
        d.fade=std::clamp(d.fade+(active==i?seconds:-seconds)/fadeSeconds,0.f,1.f);
        if (i!=active && d.fade==0) {d.clear();continue;}
        d.voice->SetVolume(.42f*level*envelope*std::sin(d.fade*1.57079633f));
    }
}
void Score::mix(IXAudio2* audio,const std::string& cue,UINT take,float level,bool duck,bool hold) {
    if (!data || !audio) return;
    if (!level) {stop();return;}
    auto now=GetTickCount64();
    float seconds=last?std::min(.16f,float(now-last)/1000.f):.025f;
    last=now;
    auto it=tracks.find(cue);
    if (it!=tracks.end() && (!hold || selected.empty())) {
        Track track=it->second[take%it->second.size()];
        auto& old=decks[active];
        if (old.track.id!=track.id) {
            // Adjacent game phases were authored to the same sample count.
            bool sync=selected.rfind("Phase",0)==0 && cue.rfind("Phase",0)==0 &&
                cue!="PhaseVictory" && cue!="PhaseDefeat" && old.track.frames==track.frames;
            auto& fresh=decks[1-active];
            if (fresh.track.id==track.id || fresh.start(audio,data,track,sync?old.position():0)) active=1-active;
        }
        if (decks[active].track.id==track.id && selected!=cue) {
            // Cut into the battle on its downbeat, leave space for the
            // ending fanfare, then release slowly into a planning track.
            fadeSeconds=cue=="PhaseAttack"?.51f:
                        (cue=="PhaseVictory" || cue=="PhaseDefeat")?.63f:
                        selected=="PhaseAttack"?1.22f:.78f;
            selected=cue;
        }
    }
    update(seconds,level,duck);
}
void Score::verify(IXAudio2* audio,std::ostream& log) {
    if (!data) throw std::runtime_error("Missing or invalid score bank");
    std::set<UINT> ids;
    UINT64 samples=0;
    for (auto name:{"MainMenu","Intro_Domination","PlayerSetup","PhaseSetup","PhaseDraft","PhaseAttack",
                    "PhaseFortify","PhaseCouncil","PhaseVictory","PhaseDefeat"}) {
        auto& group=tracks.at(name);
        size_t expected=std::string(name)=="MainMenu" || std::string(name)=="PhaseDraft"?2:1;
        if (group.size()!=expected) throw std::runtime_error("Incomplete score state");
        for (auto t:group) if (ids.insert(t.id).second) samples+=t.frames;
    }
    if (ids.size()!=10 || samples!=78133321) throw std::runtime_error("Unexpected score sample count");
    log << ids.size() << " original stereo music recordings, " << samples << " frames at 48 kHz, 10 Wwise states.\n";
    if (!audio) return;
    stop();
    mix(audio,"PhaseDraft",1,1,false,false);
    update(1,1,false);
    // The endpoint may be coming out of idle after the map checks. Test
    // actual progress with a deadline, independently of the first callback.
    const auto start=GetTickCount64();
    UINT pos=0;
    while (!(pos=decks[active].position()) && GetTickCount64()-start<2500) Sleep(10);
    if (!pos) throw std::runtime_error("The muted score did not advance");
    mix(audio,"PhaseAttack",0,1,true,false);
    if (selected!="PhaseAttack" || !decks[1-active].voice || decks[active].begin<pos)
        throw std::runtime_error("Phase crossfade was not sample aligned");
    update(.35f,1,true);
    if (envelope>.4f || !decks[1-active].voice) throw std::runtime_error("Music ducking failed");
    mix(audio,"PhaseFortify",0,1,false,true);
    if (selected!="PhaseAttack") throw std::runtime_error("Fast-forward restarted music");
    update(2,1,false);
    if (decks[1-active].voice || envelope<.9f) throw std::runtime_error("Crossfade release failed");
    for (auto& group:tracks) for (UINT i=0;i<group.second.size();++i) {
        mix(audio,group.first,i,1,false,false);
        if (selected!=group.first || decks[active].track.id!=group.second[i].id)
            throw std::runtime_error("Failed to play a score cue");
        update(1,1,false);
    }
    auto end=tracks.at("PhaseFortify").front();
    if (!decks[active].start(audio,data,end,end.frames-240)) throw std::runtime_error("Music loop test failed");
    const auto loopStart=GetTickCount64();
    XAUDIO2_VOICE_STATE playing{};
    do {
        Sleep(10);
        decks[active].voice->GetState(&playing);
    } while ((playing.SamplesPlayed<=240 || playing.BuffersQueued!=1) && GetTickCount64()-loopStart<2500);
    if (playing.SamplesPlayed<=240 || playing.BuffersQueued!=1) throw std::runtime_error("Music loop stalled");
    mix(audio,"MainMenu",0,0,false,false);
    if (decks[0].voice || decks[1].voice) throw std::runtime_error("Score mute failed");
    log << "Muted playback, all cue variants, loop boundary, synchronized phase changes, ducking and mute passed.\n";
}
