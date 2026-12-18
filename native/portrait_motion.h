#pragma once
#include "film.h"

// Two bounded background queues keep the last selection frame on screen until
// the first idle frame is ready. This player never owns the cinematic channel.
class PortraitMotion {
public:
    explicit PortraitMotion(const std::filesystem::path& folder):selection(folder),idle(folder) {}
    void select(bool wanted,ULONGLONG now) {
        if (wanted==selected) return;
        stop();
        selected=wanted;
        if (!wanted) return;
        start=now;
        if (!selection.openSidebar("selection") || !idle.openSidebar("idle")) fail();
    }
    void stop() {
        selection.close();idle.close();
        selected=false;failed=false;idling=false;paused=false;start=pausedAt=0;
    }
    void visible(bool value,ULONGLONG now) {
        if (!selected || failed || paused==!value) return;
        if (value) start+=now-pausedAt;
        else pausedAt=now;
        paused=!value;
    }
    bool running() const {return selected && !failed && !paused;}
    bool isIdle() const {return idling;}
    int currentFrame() const {return idling?idle.currentFrame():selection.currentFrame();}
    bool advance(ULONGLONG now) {
        if (!running()) return false;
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
        if (!selected || failed || currentFrame()<0) return false;
        (idling?idle:selection).draw(ctx,area);
        return true;
    }
private:
    Film selection,idle;
    bool selected=false,failed=false,idling=false,paused=false;
    ULONGLONG start=0,pausedAt=0;
    void fail() {selection.close();idle.close();failed=true;}
};
