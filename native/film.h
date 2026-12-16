#pragma once
#include "graphics.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <map>
#include <memory>
#include <ostream>

class Film {
public:
    Film(const std::filesystem::path& folder);
    ~Film();
    bool open(const std::string& name);
    bool openSidebar(const std::string& name);
    bool advanceSidebar(ULONGLONG now,ULONGLONG& start);
    bool frame(unsigned number);
    void close();
    bool loaded() const {return sidebarActive || reader!=nullptr;}
    int currentFrame() const {return decoded;}
    bool ready() const {return initialized && !clips.empty();}
    void draw(ID2D1DeviceContext* ctx, D2D1_RECT_F area);
    void verify(std::ostream& log);
    struct Clip {unsigned count,num,den;std::string event;};
    Clip clip{};
    unsigned clockFrame(ULONGLONG elapsed) const {
        return unsigned(elapsed*clip.num/(1000ull*clip.den));
    }
    unsigned sidebarFrame(ULONGLONG now,ULONGLONG& start) const;
private:
    struct Sidebar;
    std::unique_ptr<Sidebar> sidebar;
    bool sidebarActive=false;
    bool initialized=false;
    std::filesystem::path path;
    std::map<std::string,Clip> clips;
    ComPtr<IMFSourceReader> reader;
    // A looping sidebar can upload its next image without overwriting the
    // image in a previous in-flight frame. Full-screen films use one slot.
    std::array<ComPtr<ID2D1Bitmap1>,3> bitmaps;
    size_t imageIndex=0;
    std::vector<BYTE> pixels;
    unsigned width=0,height=0;
    int decoded=-1;
    LONG defaultStride=0;
    bool usesPlane=false;
    bool dirty=false;
    void readImage(IMFSample* sample);
};
