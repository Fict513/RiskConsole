#pragma once
#include "film.h"
#include <charconv>
#include <fstream>
#include <sstream>

// Two bounded background queues keep the last selection frame on screen until
// the first idle frame is ready. This player never owns the cinematic channel.
class PortraitMotion {
public:
    // Stable picker order, independent of localized commander names.
    inline static constexpr std::array<const char*,15> keys{
        "brin","chen","ross","brook","weller","vale","rojas","venn","okoro","kade",
        "solberg","mori","noor","hale","voss"
    };
    static constexpr int vale=5;
    static Film::Catalog readClips(const std::filesystem::path& folder) {
        Film::Catalog clips;
        std::ifstream input(folder/L"clips.txt");
        std::string line;
        while (std::getline(input,line)) {
            for (unsigned char c:line) if (c!='\t' && (c<32 || c>126)) return {};
            std::istringstream row(line);
            std::string name,extra;
            if (!(row>>name)) continue;
            auto positive=[&](unsigned& value) {
                std::string token;
                if (!(row>>token)) return false;
                const auto end=token.data()+token.size();
                auto parsed=std::from_chars(token.data(),end,value);
                return parsed.ec==std::errc{} && parsed.ptr==end && value>0;
            };
            Film::Clip clip;
            if ((name!="selection" && name!="idle" && name!="full") ||
                !positive(clip.count) || clip.count>=10000 || !positive(clip.num) ||
                !positive(clip.den) || !(row>>clip.event) || row>>extra) return {};
            clip.file=folder/L"clips"/(name+".mp4");
            if (!clips.emplace(name,clip).second) return {};
        }
        if (!clips.count("selection") || !clips.count("idle")) return {};
        return clips;
    }
    explicit PortraitMotion(const std::filesystem::path& root):PortraitMotion(catalog(root)) {}
    bool illustrated() const {return illustration;}
    // The built-in illustrated set is optional so tests and external video
    // catalogs can still exercise the explicit decode-failure fallback.
    void select(int card,ULONGLONG now,bool animateInk=false) {
        if (card==selected) return;
        stop();
        if (card<0 || card>=int(keys.size())) return;
        selected=card;
        start=now;
        if (animateInk && card!=vale && !(declared&(1u<<card))) {illustration=true;return;}
        const std::string prefix=std::string(keys[card])+"/";
        if (!selection.openSidebar(prefix+"selection") || !idle.openSidebar(prefix+"idle")) fail();
    }
    void stop() {
        selection.close();idle.close();
        illustration=false;inkFrame=-1;selected=-1;failed=false;idling=false;paused=false;start=pausedAt=0;
    }
    void visible(bool value,ULONGLONG now) {
        if (selected<0 || failed || paused==!value) return;
        if (value) start+=now-pausedAt;
        else pausedAt=now;
        paused=!value;
    }
    bool active() const {return selected>=0 && !failed;}
    bool running() const {return active() && !paused;}
    bool isIdle() const {return idling;}
    int currentFrame() const {return illustration?inkFrame:idling?idle.currentFrame():selection.currentFrame();}
    bool advance(ULONGLONG now) {
        if (!running()) return false;
        if (illustration) {
            auto frame=(now-start)*30/1000;
            idling=frame>=36;
            const int next=idling?36+int((frame-36)%180):int(frame);
            const bool changed=next!=inkFrame;
            inkFrame=next;
            return changed;
        }
        bool changed=false;
        if (!idling && selection.currentFrame()==int(selection.clip.count)-1 &&
            selection.clockFrame(now-start)>=selection.clip.count) {
            auto origin=now;
            if (idle.advanceSidebar(now,origin)) {
                idling=true;start=origin;selection.close();changed=true;
            }
            if (!idle.loaded()) {fail();return true;}
        } else {
            auto& film=idling?idle:selection;
            changed=film.advanceSidebar(now,start);
            if (!film.loaded()) {fail();return true;}
        }
        return changed;
    }
    bool draw(ID2D1DeviceContext* ctx,D2D1_RECT_F area) {
        if (illustration || currentFrame()<0) return false;
        auto& film=idling?idle:selection;
        const float ratio=film.aspect();
        if (!(ratio>0)) return false;
        const float w=area.right-area.left,h=area.bottom-area.top;
        if (w>h*ratio) {
            const float pad=(w-h*ratio)/2;
            area.left+=pad;area.right-=pad;
        } else {
            const float pad=(h-w/ratio)/2;
            area.top+=pad;area.bottom-=pad;
        }
        film.draw(ctx,area);
        return true;
    }
private:
    // Index once. Each worker reuses its generation-checked queue on a switch.
    static Film::Catalog catalog(const std::filesystem::path& root) {
        Film::Catalog result;
        for (const auto* key:keys) {
            auto clips=readClips(root/key);
            if (clips.empty()) continue;
            for (const auto* phase:{"selection","idle"})
                result.emplace(std::string(key)+"/"+phase,clips.at(phase));
        }
        return result;
    }
    explicit PortraitMotion(const Film::Catalog& clips):selection(clips),idle(clips) {
        for (int i=0;i<int(keys.size());++i)
            if (clips.count(std::string(keys[i])+"/selection")) declared|=1u<<i;
    }
    unsigned declared=0;
    int inkFrame=-1;
    bool illustration=false;
    Film selection,idle;
    int selected=-1;
    bool failed=false,idling=false,paused=false;
    ULONGLONG start=0,pausedAt=0;
    void fail() {selection.close();idle.close();idling=false;failed=true;}
};
