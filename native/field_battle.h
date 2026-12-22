#pragma once
#include <array>
#include <cstdint>
#include <algorithm>
#include <chrono>

// These values are presentation data. A replay reconstructs them from the
// accepted order, without another dice roll or a change to the save format.
struct Clash {
    // One troop occupies one slot. A charge changes that soldier's pose only.
    int district[2]={-1,-1},strength[2]{},lost[2]{};
    unsigned color[2]{};
    unsigned critical=0,base=0,orbital=0,blocked=0;
    bool active() const {return district[0]>=0 && district[1]>=0;}
    int runners() const {return active() && !base && !blocked && strength[0]>4?1:0;}
};
// Reconstructed by applying the same accepted orders on load and seek.
// Capped district counters bound memory even in very long AI tournaments.
struct Ruins {
    struct Site {unsigned strikes=0,wrecks=0;};
    std::array<Site,64> sites{};
    void record(const Clash& clash) {
        if (!clash.active() || clash.blocked) return;
        for (int side=0;side<2;++side) {
            auto id=unsigned(clash.district[side]);
            if (id>=sites.size() || !clash.lost[side]) continue;
            auto& site=sites[id];
            site.strikes=std::min(6u,site.strikes+(side && (clash.base || clash.orbital)?2u:1u));
            if (clash.strength[side]>=2 && clash.strength[side]-clash.lost[side]<2)
                ++site.wrecks;
        }
    }
};
struct Casualties {
    int district=-1,first=0,count=0;
};
struct FieldFrame {
    static constexpr float settled=1.92f;
    std::array<int,64> troops{};
    Clash action;
    std::array<Casualties,32> stains{};
    Ruins ruin;
    float time=0,embers=0;
    unsigned demo=0;
};
struct FieldPlayback {
    static std::uint64_t nowMs() {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }
    Clash action;
    std::array<Casualties,32> stains{};
    unsigned cursor=0;
    std::uint64_t began=0;
    float rate=1,forced=-1;
    bool demo=false,requestCamera=false,following=false;
    // Impact occurs at 0.92 on the clip timeline. Only the fall and settling
    // interval stretch on a critical. Navigation and game clocks never slow.
    float time(std::uint64_t now) const {
        if (forced>=0) return forced;
        if (now<=began) return 0;
        float t=float(now-began)*.001f*rate;
        if (action.orbital) t=std::max(0.f,t-.58f);
        return action.critical?t-.35f*std::clamp(t-.90f,0.f,.92f):t;
    }
    void finish() {
        if (!demo && action.active()) for (int i=0;i<2;i++) if (action.lost[i]>0) {
            stains[cursor]={action.district[i],action.strength[i]-action.lost[i],action.lost[i]};
            cursor=(cursor+1)%unsigned(stains.size());
        }
        action={};demo=requestCamera=following=false;forced=-1;
    }
    void start(const Clash& next,std::uint64_t now,float speed=1,bool preview=false) {
        finish();
        action=next;began=now;rate=speed;demo=preview;
    }
    void sample(FieldFrame& out,std::uint64_t now) const {
        out.stains=stains;
        if (action.active()) {
            // No pose, flash or decal moves during the final hold. The
            // playback clock still runs and owns the actual end of the shot.
            out.action=action;out.time=std::min(time(now),FieldFrame::settled);out.demo=demo;
        }
    }
};
