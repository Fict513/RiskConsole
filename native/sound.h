#pragma once
#include <windows.h>
#include <xaudio2.h>
#include <atomic>
#include <mmdeviceapi.h>
#include <d2d1.h>
#include <wrl/client.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include "score.h"

class SoundBank {
public:
    SoundBank(const std::filesystem::path& directory, bool silent);
    ~SoundBank();
    bool available() const { return master != nullptr; }
    void transport(int district);
    void walker(int district);
    bool pollOutput();
    void effect(const std::string& event,float volume=.42f,int district=-1);
    void listen(const std::vector<D2D1_POINT_2F>& markers,D2D1_RECT_F viewport,bool spatial);
    bool commander(int card,const char* cue);
    void say(const std::string& event, bool synchronized=false, bool priority=false, const std::string& place={});
    void film(const std::string& event);
    void stop();
    void muteEffects();
    void changeLanguage(int lang);
    void showCaptions(bool enabled);
    const std::wstring& subtitle(ULONGLONG now,UINT& wake) const;
    void verify(std::ostream& log);
    void music(const std::string& cue,UINT variant,bool quiet,bool hold);
    void setVolume(UINT bus,UINT step);
    std::array<UINT,3> volumeSteps{2,4,4};
    const std::string& currentScore() const {return score.current();}
    bool musicAvailable() const {return master && score.available();}
    bool effects=true;
    bool captions=false;
    int language=1;
private:
    enum Bus { Action, Speech, Cinema, Intro, Transport };
    struct EngineEvents final : IXAudio2EngineCallback {
        std::atomic<bool> lost{false};
        void STDMETHODCALLTYPE OnProcessingPassStart() override {}
        void STDMETHODCALLTYPE OnProcessingPassEnd() override {}
        void STDMETHODCALLTYPE OnCriticalError(HRESULT) override {lost.store(true);}
    } deviceEvents;
    bool muted=false;
    std::wstring endpoint;
    std::wstring defaultEndpoint() const;
    void releaseOutput();
    void connectOutput();
    struct Sample {
        unsigned delay=0, language=0, offset=0, size=0, rate=0, channels=0, peak=0;
    };
    struct Channel {
        IXAudio2SourceVoice* voice=nullptr;
        Bus bus=Action;
        float nominal=0;
        int district=-1;
        unsigned channels=0;
        float distanceGain=1,pan=0;
        std::vector<BYTE> pcm;
        void clear();
        bool active() const;
    };
    using Layers=std::map<unsigned,std::vector<Sample>>;
    std::map<std::string,Layers> events;
    std::map<std::string,std::wstring> english;
    std::wstring currentText,followingText;
    ULONGLONG textStart=0,textSwitch=0,textEnd=0;
    void prepareSubtitle(const std::string& event,const std::string& place,bool timed);
    std::filesystem::path commanderFolder;
    static bool voiceSample(std::ifstream& file,Sample& s);
    std::ifstream data;
    Microsoft::WRL::ComPtr<IXAudio2> engine;
    IXAudio2MasteringVoice* master=nullptr;
    UINT outputs=0;
    struct Location {float gain=1,pan=0;};
    std::vector<Location> locations;
    void place(Channel& channel);
    std::array<Channel,24> voices{};
    Score score;
    unsigned variation=0;
    ULONGLONG spoken=0;
    void halt(Bus bus);
    unsigned play(const std::string& key, Bus bus, float volume, bool timed=false, unsigned lead=0,int district=-1);
    bool start(const Sample& sample, Bus bus, unsigned delay, float volume,int district=-1,std::ifstream* external=nullptr);
};
