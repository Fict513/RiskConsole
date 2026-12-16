// Standalone checks for the in-memory presentation state. Compile with
// cl /std:c++17 /EHsc /W4 tools\check_field_playback.cpp
#include "../native/field_battle.h"
#include <cmath>
#include <deque>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

int main() try {
    FieldPlayback event;
    std::deque<Casualties> recent;
    auto verify=[&] {
        for (size_t i=0;i<recent.size();++i) {
            auto actual=event.stains[(event.cursor+event.stains.size()-recent.size()+i)%event.stains.size()];
            auto expected=recent[i];
            check(actual.district==expected.district && actual.first==expected.first &&
                  actual.count==expected.count,"Incorrect casualty group in history");
        }
    };
    for (int i=0;i<10000;++i) {
        int count=2+i%40;
        Clash action{{i%36,(i+1)%36},{count,3},{i%2,(i/3)%4}};
        action.base=i%7==0;
        action.blocked=i%11==0;
        if (action.blocked) action.lost[0]=action.lost[1]=0;
        bool preview=i%13==0;
        auto now=100000ull+i*100ull;
        // Deliberately interrupt most battles by starting the following one.
        event.start(action,now,1,preview);
        verify();
        check(event.action.runners()==(count>=5 && !action.base && !action.blocked?1:0),"Wrong charge size");
        FieldFrame frame;
        event.sample(frame,now+50);
        check(frame.demo==unsigned(preview) && frame.action.active() && frame.time>.049f && frame.time<.051f,
              "Incorrect frame after an interruption");
        if (!preview) for(int side=0;side<2;++side) if (action.lost[side]) {
            recent.push_back({action.district[side],action.strength[side]-action.lost[side],action.lost[side]});
            if (recent.size()>32) recent.pop_front();
        }
        event.requestCamera=event.following=true;
        if (i%4==0) {
            event.finish();
            const auto cursor=event.cursor;
            event.finish();
            check(cursor==event.cursor && !event.action.active() && !event.following && !event.requestCamera,
                  "Double finish retained camera or duplicated casualties");
            verify();
        }
    }
    event.finish();
    verify();
    std::cout<<"10,000 engagements passed with repeated interruptions, charge thresholds, preview isolation, "
                "camera cleanup, double finish and a rolling 32-group history.\n";
    Clash action{{2,3},{5,3},{1,2}};
    for (float speed:{.62f,1.f,1.8f,2.7f,4.8f}) for (unsigned orbital:{0u,1u}) for (unsigned critical:{0u,1u}) {
        action.critical=critical;
        action.orbital=orbital;
        event.start(action,500,speed,true);
        float last=0;
        for (int ms=-1;ms<=6000;ms++) {
            float actual=event.time(500+ms);
            float t=std::max(0.f,speed*float(ms)/1000.f-(orbital?.58f:0.f));
            float expected=!critical || t<=.90f?t:t<1.82f?.9f+.65f*(t-.90f):t-.322f;
            check(actual>=last && std::abs(actual-expected)<.00001f,"Critical hit clock drifted or reversed");
            last=actual;
        }
        check(last>=2.12f,"Playback did not complete");
        FieldFrame frame;
        event.sample(frame,6500);
        check(frame.time==FieldFrame::settled,"Final hold still moving");
    }
    std::cout<<"20 playback clocks passed for normal and critical hits, orbital delay, demo, live, replay and AI speeds.\n";
    return 0;
} catch (const std::exception& err) {
    std::cerr<<err.what()<<"\n";
    return 1;
}
