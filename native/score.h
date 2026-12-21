#pragma once
#include <windows.h>
#include <xaudio2.h>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include <iosfwd>

class Score {
public:
    Score()=default;
    Score(const Score&)=delete;
    Score& operator=(const Score&)=delete;
    ~Score();
    void load(const std::filesystem::path& directory);
    bool available() const {return data!=nullptr;}
    void mix(IXAudio2* audio,const std::string& cue,UINT take,float level,bool duck,bool hold);
    void stop();
    void verify(IXAudio2* audio,std::ostream& log);
    const std::string& current() const {return selected;}
private:
    struct Track {UINT id,offset,frames;};
    struct Deck {
        IXAudio2SourceVoice* voice=nullptr;
        Track track{};
        UINT begin=0;
        float fade=0;
        void clear();
        UINT position() const;
        bool start(IXAudio2* audio,const BYTE* pcm,Track next,UINT sample);
    };
    const BYTE* data=nullptr;
    std::map<std::string,std::vector<Track>> tracks;
    Deck decks[2];
    int active=0;
    float envelope=1,fadeSeconds=.78f;
    ULONGLONG last=0;
    std::string selected;
    void update(float seconds,float level,bool duck);
};
