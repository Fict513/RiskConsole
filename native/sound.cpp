#include "sound.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <winrt/base.h>

SoundBank::SoundBank(const std::filesystem::path& directory, bool silent) {
    commanderFolder=directory.parent_path()/L"commanders"/L"voice";
    score.load(directory);
    std::ifstream labels(directory/L"captions.tsv");
    for (std::string line;std::getline(labels,line);) {
        auto tab=line.find('\t');
        if (tab==std::string::npos || !tab || tab+1>=line.size()) continue;
        english[line.substr(0,tab)]=winrt::to_hstring(line.substr(tab+1)).c_str();
    }
    data.open(directory/L"sound.pcm",std::ios::binary|std::ios::ate);
    if (!data) return;
    auto bytes=static_cast<std::uint64_t>(data.tellg());
    std::ifstream index(directory/L"sound.txt");
    std::string key;
    unsigned layer;
    Sample s;
    while (index>>key>>layer>>s.delay>>s.language>>s.offset>>s.size>>s.rate>>s.channels>>s.peak) {
        if (!s.channels || s.channels>2 || s.rate<8000 || s.rate>96000 || s.delay>30000 ||
            !s.size || s.size>24000000 || s.size%(2*s.channels) || !s.peak || s.peak>32768 ||
            std::uint64_t(s.offset)+s.size>bytes) {
            events.clear();
            return;
        }
        events[key][layer].push_back(s);
    }
    muted=silent;
    if (!events.empty()) connectOutput();
}
std::wstring SoundBank::defaultEndpoint() const {
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> devices;
    Microsoft::WRL::ComPtr<IMMDevice> output;
    LPWSTR id=nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices))) ||
        FAILED(devices->GetDefaultAudioEndpoint(eRender,eConsole,&output)) || FAILED(output->GetId(&id))) return {};
    std::wstring value=id;
    CoTaskMemFree(id);
    return value;
}
void SoundBank::releaseOutput() {
    score.stop();
    for (auto& channel:voices) channel.clear();
    if (master) {master->DestroyVoice();master=nullptr;}
    if (engine) {engine->UnregisterForCallbacks(&deviceEvents);engine.Reset();}
    outputs=0;
}
bool SoundBank::pollOutput() {
    if (events.empty()) return false;
    if (master && !deviceEvents.lost.load() && endpoint==defaultEndpoint()) return false;
    bool existed=master!=nullptr;
    releaseOutput();
    connectOutput();
    return existed || master!=nullptr;
}
void SoundBank::connectOutput() {
    endpoint=defaultEndpoint();
    deviceEvents.lost.store(false);
    if (FAILED(XAudio2Create(&engine,0,XAUDIO2_DEFAULT_PROCESSOR))) return;
    if (FAILED(engine->RegisterForCallbacks(&deviceEvents))) {engine.Reset();return;}
    if (FAILED(engine->CreateMasteringVoice(&master))) {master=nullptr;releaseOutput();return;}
    // Testing always mutes the application's mastering voice before any sources are created.
    if (muted && FAILED(master->SetVolume(0))) {releaseOutput();return;}
    if (master) {
        XAUDIO2_VOICE_DETAILS info{};
        master->GetVoiceDetails(&info);
        outputs=info.InputChannels;
    }
}
SoundBank::~SoundBank() { releaseOutput(); }
void SoundBank::Channel::clear() {
    if (voice) {voice->DestroyVoice();voice=nullptr;}
    pcm.clear();
}
bool SoundBank::Channel::active() const {
    if (!voice) return false;
    XAUDIO2_VOICE_STATE state{};
    voice->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
    return state.BuffersQueued!=0;
}
void SoundBank::halt(Bus bus) {
    for (auto& c:voices) if (c.bus==bus) c.clear();
}
void SoundBank::stop() {
    for (auto& c:voices) c.clear();
    spoken=0;
    currentText.clear();
}
void SoundBank::muteEffects() {
    effects=false;
    halt(Action);halt(Cinema);halt(Intro);halt(Transport);
}
void SoundBank::changeLanguage(int lang) {
    halt(Speech);halt(Intro);
    currentText.clear();
    language=lang;
    spoken=0;
}
void SoundBank::showCaptions(bool enabled) {
    captions=enabled;
}
void SoundBank::prepareSubtitle(const std::string& event,const std::string& place,bool timed) {
    currentText.clear();
    if (!english.count(event)) return;
    // Use the selected language's voice samples, ignoring any timed sound effects.
    // English supplies the timing if the user turns voices off.
    auto prefix=std::to_string(language?language:1)+"/";
    unsigned lastStart=0;
    auto timing=[&](const std::string& key,unsigned take) {
        unsigned first=UINT_MAX,last=0;
        auto found=events.find(prefix+key);
        if (found!=events.end()) for (const auto& entry:found->second) {
            const auto& s=entry.second[take%entry.second.size()];
            if (!s.language) continue;
            first=std::min(first,s.delay);
            if (key==event) lastStart=std::max(lastStart,s.delay);
            last=std::max(last,s.delay+unsigned(1000ull*s.size/(s.rate*s.channels*2)));
        }
        return std::make_pair(last?first:0u,last?last-first:0u);
    };
    auto [delay,duration]=timing(event,variation);
    currentText=english.at(event);
    if (!place.empty() && english.count(place)) {
        currentText+=std::wstring(place=="Setup_PlaceCommander_01"?L", ":L" ")+english.at(place);
        if (currentText.find_last_of(L".?!")!=currentText.size()-1) currentText+=L".";
        duration+=timing(place,variation+1).second;
    }
    textStart=spoken+(timed?delay:0);
    textEnd=textStart+std::max(duration+200u,1500u);
    // The welcome and objective each have two separately timed voice recordings.
    textSwitch=textEnd;
    auto split=currentText.find(L". ");
    if (lastStart>delay && lastStart-delay<duration && split!=std::wstring::npos &&
        (event.find("Welcome")==0 || event.find("Objective_")==0)) {
        textSwitch=textStart+lastStart-delay;
        followingText=currentText.substr(split+2);
        currentText.resize(split+1);
    }
}
const std::wstring& SoundBank::subtitle(ULONGLONG now,UINT& wake) const {
    static const std::wstring none;
    wake=0;
    if (!captions || currentText.empty() || now>=textEnd) return none;
    if (now<textStart) {wake=UINT(textStart-now);return none;}
    if (now<textSwitch) {wake=UINT(textSwitch-now);return currentText;}
    wake=UINT(textEnd-now);
    return followingText;
}
void SoundBank::listen(const std::vector<D2D1_POINT_2F>& markers,D2D1_RECT_F viewport,bool spatial) {
    const float width=viewport.right-viewport.left,height=viewport.bottom-viewport.top;
    locations.resize(spatial && width>0 && height>0?markers.size():0);
    for (size_t i=0;i<locations.size();++i) {
        const float x=2*(markers[i].x-viewport.left)/width-1;
        const float y=2*(markers[i].y-viewport.top)/height-1;
        locations[i]={std::max(.16f,1.f/(1+.32f*(x*x+y*y))),std::clamp(x*.80f,-.88f,.88f)};
    }
    for (auto& c:voices) if (c.district>=0 && c.active()) place(c);
}
void SoundBank::place(Channel& c) {
    Location at=size_t(c.district)<locations.size()?locations[c.district]:Location{};
    if (std::abs(c.distanceGain-at.gain)>.0005f) {
        c.distanceGain=at.gain;
        c.voice->SetVolume(c.nominal*c.distanceGain*volumeSteps[1]*.25f);
    }
    // Preserve stereo source width at center. Leave multichannel speaker
    // routing to the endpoint while still attenuating off-screen sources.
    if (outputs!=2 || std::abs(c.pan-at.pan)<.0005f) return;
    float p=at.pan;
    float mono[]={std::sqrt(.5f*(1-p)),std::sqrt(.5f*(1+p))};
    float stereo[]={1-std::max(0.f,p),0,0,1+std::min(0.f,p)};
    if (SUCCEEDED(c.voice->SetOutputMatrix(master,c.channels,2,c.channels==1?mono:stereo))) c.pan=p;
}
// Commanders are small, independently packaged PCM clips. Validate each
// RIFF chunk before reusing the same mixer, mute and endpoint hot-swap path.
bool SoundBank::voiceSample(std::ifstream& file,Sample& sample) {
    auto bytes=file.tellg();
    if (bytes<44 || bytes>8000000) return false;
    file.seekg(0);
    auto read=[&](auto& value){return bool(file.read(reinterpret_cast<char*>(&value),sizeof(value)));};
    unsigned riff=0,size=0,wave=0,chunk=0;
    if (!read(riff) || !read(size) || !read(wave) || riff!=0x46464952 || wave!=0x45564157 ||
        uint64_t(size)+8!=uint64_t(bytes)) return false;
    while (read(chunk) && read(size)) {
        const unsigned offset=unsigned(file.tellg());
        if (uint64_t(size)+offset>uint64_t(bytes)) return false;
        if (chunk==0x20746d66) {
            WAVEFORMATEX fmt{};
            if (size<16 || !file.read(reinterpret_cast<char*>(&fmt),16) || fmt.wFormatTag!=WAVE_FORMAT_PCM ||
                fmt.wBitsPerSample!=16 || !fmt.nChannels || fmt.nChannels>2 ||
                fmt.nSamplesPerSec<8000 || fmt.nSamplesPerSec>96000) return false;
            sample.rate=fmt.nSamplesPerSec;sample.channels=fmt.nChannels;
        } else if (chunk==0x61746164 && sample.channels) {
            sample.offset=offset;sample.size=size;
            return size>0 && size%(sample.channels*2)==0;
        }
        file.seekg(offset+size+(size&1u));
    }
    return false;
}
bool SoundBank::commander(int card,const char* cue) {
    if (!language || !master || !volumeSteps[2] || card<0 || card>=15) return false;
    std::ifstream file(commanderFolder/(std::to_string(card)+"_"+cue+".wav"),std::ios::binary|std::ios::ate);
    Sample s;
    if (!voiceSample(file,s)) return false;
    halt(Speech);currentText.clear();spoken=GetTickCount64();
    return start(s,Speech,0,.84f,-1,&file);
}
bool SoundBank::start(const Sample& s, Bus bus, unsigned delay, float volume,int district,std::ifstream* external) {
    if (!master) return false;
    auto it=std::find_if(voices.begin(),voices.end(),[](const Channel& c){return !c.active();});
    if (it==voices.end() && bus!=Action)
        it=std::find_if(voices.begin(),voices.end(),[](const Channel& c){return c.bus==Action;});
    if (it==voices.end()) return false;
    auto& c=*it;
    c.clear();
    c.bus=bus;
    c.nominal=volume;
    c.district=district;c.channels=s.channels;c.distanceGain=1;c.pan=0;
    volume*=volumeSteps[bus==Speech?2:1]*.25f;
    WAVEFORMATEX format{};
    format.wFormatTag=WAVE_FORMAT_PCM;
    format.nChannels=WORD(s.channels);
    format.nSamplesPerSec=s.rate;
    format.wBitsPerSample=16;
    format.nBlockAlign=WORD(2*s.channels);
    format.nAvgBytesPerSec=s.rate*format.nBlockAlign;
    // Keep delayed layers on the same audio clock, even if the UI thread skips a frame.
    size_t pad=size_t(delay)*s.rate/1000*format.nBlockAlign;
    c.pcm.resize(pad+s.size,0);
    auto& stream=external?*external:data;
    stream.clear();
    stream.seekg(s.offset);
    if (!stream.read(reinterpret_cast<char*>(c.pcm.data()+pad),s.size)) return false;
    if (FAILED(engine->CreateSourceVoice(&c.voice,&format,XAUDIO2_VOICE_NOPITCH))) return false;
    XAUDIO2_BUFFER buffer{};
    buffer.Flags=XAUDIO2_END_OF_STREAM;
    buffer.AudioBytes=UINT32(c.pcm.size());
    buffer.pAudioData=c.pcm.data();
    if (FAILED(c.voice->SetVolume(volume))) {c.clear();return false;}
    if (district>=0) {
        c.pan=2.f;
        place(c);
    }
    if (FAILED(c.voice->SubmitSourceBuffer(&buffer)) ||
        FAILED(c.voice->Start())) {
        c.clear();return false;
    }
    return true;
}
unsigned SoundBank::play(const std::string& key, Bus bus, float volume, bool timed, unsigned lead,int district) {
    auto event=events.find(key);
    if (!master || event==events.end()) return 0;
    unsigned trim=0,duration=0;
    if (bus==Speech && !timed) {
        trim=30000;
        for (const auto& layer:event->second)
            if (layer.second.front().language) trim=std::min(trim,layer.second.front().delay);
    }
    // Rotate alternates independently of the match RNG. An event may have several simultaneous layers.
    for (const auto& layer:event->second) {
        const auto& s=layer.second[variation%layer.second.size()];
        if (bus==Speech && !s.language) {
            if (effects && timed) start(s,Intro,s.delay,.38f);
        } else {
            unsigned offset=lead+s.delay-trim;
            if (start(s,bus,offset,volume,district)) duration=std::max(duration,offset+unsigned(1000ull*s.size/(s.rate*s.channels*2)));
        }
    }
    ++variation;
    return duration;
}
void SoundBank::transport(int district) {
    halt(Transport);
    if (effects && district>=0) play("0/Battle_Abilities_Dropship_Start",Transport,.26f,true,0,district);
}
void SoundBank::walker(int district) {
    halt(Transport);
    if (!effects || district<0) return;
    play("0/Battle_Abilities_Mech_WalkOn",Transport,.32f,true,0,district);
    // The source action contributes its own 400 ms delay. Align the second
    // recording to the first visible flash at frame 203 of the exported clip.
    play("0/Battle_Abilities_Mech_FireSequence",Transport,.32f,true,(203*1000+15)/30-400,district);
}
void SoundBank::effect(const std::string& event, float volume,int district) {
    if (effects) play("0/"+event,Action,volume,false,0,district);
}
void SoundBank::say(const std::string& event, bool synchronized, bool priority, const std::string& place) {
    auto now=GetTickCount64();
    if (!language && !synchronized && !captions) return;
    if (!priority && (now-spoken<3800 || (captions && !currentText.empty() && now<textEnd) || std::any_of(voices.begin(),voices.end(),
            [](const Channel& c){return c.bus==Speech && c.active();}))) return;
    halt(Speech);halt(Intro);
    spoken=now;
    prepareSubtitle(event,place,synchronized);
    if (language) {
        auto prefix=std::to_string(language)+"/";
        if (!place.empty() && !events.count(prefix+place)) return;
        unsigned length=play(prefix+event,Speech,1.35f,synchronized);
        if (length && !place.empty()) play(prefix+place,Speech,1.35f,false,length);
    }
    else if (effects && synchronized) {
        auto found=events.find("1/"+event);
        if (found!=events.end()) for (auto& layer:found->second) {
            auto& s=layer.second.front();
            if (!s.language) start(s,Intro,s.delay,.38f);
        }
    }
}
void SoundBank::film(const std::string& event) {
    halt(Cinema);
    if (event!="-" && effects) play("0/"+event,Cinema,.45f);
}
void SoundBank::setVolume(UINT bus,UINT step) {
    volumeSteps.at(bus)=std::min(step,4u);
    if (!bus) {
        if (!step) score.stop();
        return;
    }
    for (auto& c:voices) if (c.voice && (c.bus==Speech?2u:1u)==bus)
        c.voice->SetVolume(c.nominal*c.distanceGain*volumeSteps[bus]*.25f);
}
void SoundBank::music(const std::string& cue,UINT variant,bool quiet,bool hold) {
    bool speaking=volumeSteps[2] && std::any_of(voices.begin(),voices.end(),
        [](const Channel& c){return c.bus==Speech && c.active();});
    score.mix(master?engine.Get():nullptr,cue,variant,volumeSteps[0]*.25f,speaking||quiet,hold);
}
void SoundBank::verify(std::ostream& log) {
    pollOutput();
    score.verify(master?engine.Get():nullptr,log);
    int priorLanguage=language;
    language=1;
    for (int card=0;card<15;card++) for (auto cue:{"select","battle","win","loss"}) {
        std::ifstream file(commanderFolder/(std::to_string(card)+"_"+cue+".wav"),std::ios::binary|std::ios::ate);
        Sample sample;
        if (!voiceSample(file,sample) || (master && muted && volumeSteps[2] && !commander(card,cue)))
            throw std::runtime_error("Invalid commander voice "+std::to_string(card)+" "+cue);
    }
    stop();language=priorLanguage;
    log<<"Validated all 60 commander WAVs"<<(master && muted && volumeSteps[2]?" and muted XAudio2 submissions":"")<<".\n";
    std::map<unsigned,Sample> unique;
    for (auto& e:events) for (auto& layer:e.second)
        for (auto& s:layer.second) unique[s.offset]=s;
    if (events.size()!=1944 || unique.size()!=2020 || english.size()!=317) throw std::runtime_error("Incomplete audio bank");
    for (auto name:{"0/Toast_MedalEarned","0/Toast_CeasefireOffered","0/Toast_CeasefireBroken"})
        if (!events.count(name)) throw std::runtime_error("Missing campaign sound");
    for (int lang=1;lang<=6;++lang) {
        for (const auto& line:english) if (line.second.empty() || !events.count(std::to_string(lang)+"/"+line.first))
            throw std::runtime_error("Unmapped voice caption");
        for (const auto& city:std::map<std::string,int>{{"Hamburg",42},{"London",36},{"NewYork",38},{"Paris",38},{"Shanghai",34}}) {
            auto prefix=std::to_string(lang)+"/"+city.first;
            for (int i=0;i<city.second;++i)
                if (!events.count(prefix+"_districts_"+std::to_string(i))) throw std::runtime_error("Missing district line");
            for (int i=0;i<6;++i)
                if (!events.count(prefix+"_regions_"+std::to_string(i))) throw std::runtime_error("Missing borough line");
        }
    }
    for (auto& pair:unique) {
        const auto& s=pair.second;
        std::vector<short> pcm(s.size/2);
        data.clear();data.seekg(s.offset);
        unsigned peak=0;
        if (!data.read(reinterpret_cast<char*>(pcm.data()),s.size)) throw std::runtime_error("Truncated audio");
        for (int value:pcm) peak=std::max(peak,unsigned(std::abs(value)));
        if (peak!=s.peak) throw std::runtime_error("Incorrect PCM waveform");
    }
    stop();
    auto oldLanguage=language;
    if (!muted) throw std::runtime_error("Verification requires a muted output");
    bool oldCaptions=captions;
    showCaptions(true);
    changeLanguage(0);
    say("Fortify_Done_01",false,true,"London_districts_0");
    UINT wait=0;
    if (subtitle(spoken,wait)!=L"We reinforced Paddington." || !wait || !subtitle(textEnd,wait).empty() || wait)
        throw std::runtime_error("Composed subtitle timing failed");
    say("Attack_WarnTreatyBreachA_01",false,true,"FactionName_Blue");
    if (subtitle(spoken,wait)!=L"Attacking here will breach our ceasefire with Future Corp." || !wait)
        throw std::runtime_error("Ceasefire caption did not include the correct faction");
    say("FactionName_Blue",false,true,"PlayerEliminated_01");
    if (subtitle(spoken,wait)!=L"Future Corp has been defeated.") throw std::runtime_error("Faction line failed");
    say("TacticalSupportReinforce1",false,true,"London_districts_0");
    say("Attack_Won_02");
    if (subtitle(spoken,wait)!=L"We should reinforce Paddington.") throw std::runtime_error("Speech priority or district name failed");
    say("WelcomeLondon_01",true,true);
    if (textStart!=spoken+5000 || textSwitch!=spoken+7505 || subtitle(textStart,wait)!=L"Welcome to London, general." ||
        wait!=2505 || !subtitle(textStart-1,wait).empty() || subtitle(textSwitch,wait).find(L"I am IRIS")!=0 ||
        !subtitle(textEnd,wait).empty()) throw std::runtime_error("Intro caption timing failed");
    stop();
    changeLanguage(oldLanguage);
    showCaptions(oldCaptions);
    log << english.size() << " English captions mapped across all six voice languages. Timed intros and voice-off place names passed.\n";
    if (master) {
        auto savedVariation=variation;
        auto savedLevel=volumeSteps[1];
        for (auto name:{"Battle_Jet_By","Battle_Tank_Explode"}) {
            constexpr D2D1_RECT_F viewport{0,0,800,600};
            listen({{0,300}},viewport,true);
            effect(name,.4f,0);
            auto& c=voices.front();
            if (!c.voice || c.district!=0 || c.distanceGain>=1) throw std::runtime_error("Missing positional sound");
            auto verifyPan=[&](bool left) {
                if (outputs!=2) return;
                float matrix[4]{};
                c.voice->GetOutputMatrix(master,c.channels,2,matrix);
                if (left?(matrix[0]<=matrix[2*c.channels-1]):(matrix[0]>=matrix[2*c.channels-1]))
                    throw std::runtime_error("Camera audio panning failed");
            };
            verifyPan(true);
            listen({{800,300}},viewport,true);verifyPan(false);
            listen({{1600,300}},viewport,true);
            setVolume(1,2);
            float gain=0;
            c.voice->GetVolume(&gain);
            if (gain>=.1f || gain<=0) throw std::runtime_error("Offscreen sound did not attenuate");
            listen({},viewport,false);
            c.voice->GetVolume(&gain);
            if (std::abs(gain-.2f)>.0001f) throw std::runtime_error("2D mix did not reset");
            stop();setVolume(1,savedLevel);
        }
        variation=savedVariation;
        log<<"Camera-relative mono and stereo effects, offscreen falloff and 2D reset passed on "<<outputs<<" output channels.\n";
        effect("UI_Button_EndPhase");
        say("Attack_StartPhase_01",false,true);
        const auto began=GetTickCount64();
        int played=0;
        do {
            Sleep(10);
            played=0;
            for (auto& c:voices) if (c.voice) {
                XAUDIO2_VOICE_STATE state{};
                c.voice->GetState(&state);
                if (state.SamplesPlayed || !state.BuffersQueued) ++played;
            }
        } while (played<2 && GetTickCount64()-began<2500);
        if (played<2) throw std::runtime_error("XAudio2 playback did not advance");
        log << "XAudio2 advanced " << played << " muted source voices. ";
        stop();
    } else log << "No audio endpoint, verified PCM offline only. ";
    log << unique.size() << " recordings, " << events.size() << " events, six voice languages checked.\n";
    bool connected=master!=nullptr;
    auto settings=volumeSteps;
    auto languageBefore=language;
    if (connected) {
        transport(0);
        if (std::count_if(voices.begin(),voices.end(),[](const auto& c){return c.bus==Transport && c.voice;})!=8)
            throw std::runtime_error("Timed dropship layers failed");
        transport(-1);
        walker(0);
        if (std::count_if(voices.begin(),voices.end(),[](const auto& c){return c.bus==Transport && c.voice;})!=2)
            throw std::runtime_error("Timed walker layers failed");
        transport(-1);
        if (std::any_of(voices.begin(),voices.end(),[](const auto& c){return c.bus==Transport && c.voice;}))
            throw std::runtime_error("Sequence sound lingered after cancellation");
    }
    deviceEvents.OnCriticalError(XAUDIO2_E_DEVICE_INVALIDATED);
    releaseOutput();
    showCaptions(true);
    say("TacticalSupportReinforce1",false,true,"London_districts_0");
    if (master || subtitle(spoken,wait)!=L"We should reinforce Paddington.") throw std::runtime_error("Offline captions failed");
    pollOutput();
    if (connected) {
        if (!master || volumeSteps!=settings || language!=languageBefore) throw std::runtime_error("Output reconnect failed");
        float volume=1;
        master->GetVolume(&volume);
        if (volume!=0) throw std::runtime_error("Master mute lost on reconnect");
        music("PhaseSetup",0,false,false);
        if (volumeSteps[0] && score.current()!="PhaseSetup") throw std::runtime_error("Setup score did not resume");
        score.stop();
        log<<"Eight original transport layers, stop, simulated endpoint loss, offline captions, muted engine recreation and setup score passed.\n";
    }
    stop();showCaptions(oldCaptions);
}
