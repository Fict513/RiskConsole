#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <iosfwd>

struct Mission {
    const wchar_t *key,*city,*title,*summary;
    int seats,threshold,halls;
    bool first;
    unsigned features,regions;
    int choices;
    int factions[5],styles[5];
    const wchar_t* goals[5];
};
using MedalMask = std::uint64_t;
inline constexpr int missionCount=12;
extern const Mission missions[missionCount];
struct MissionStats {
    unsigned districts=0,bases=0,towers=0,facilities=0,commanders=0,eliminations=0;
    unsigned hits=0,outlaws=0,regions=0,built=0,medals=0;
    unsigned broken=0,honored=0,bounties=0,capturedTurn=0,spentTurn=0,spent=0;
    unsigned maxCapture=0,maxSpent=0,forts=0,received=0,failed=0;
    void append(std::ostream& stream) const;
};
struct Treaty {int from,to,stars,ends;};
int medalCount(MedalMask mask);
std::filesystem::path progressPath(const std::filesystem::path& slot);
std::filesystem::path missionPath(const std::filesystem::path& slot,int mission);
MedalMask loadProgress(const std::filesystem::path& slot);
MedalMask mergeProgress(const std::filesystem::path& slot,MedalMask medals);
