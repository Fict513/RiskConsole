#pragma once
#include "city_scene.h"
#include "match.h"
#include <map>

constexpr UINT cityTimer=11;
enum ViewCommand : UINT {
    toggle3D=520, fitCity, topDown, zoomIn, zoomOut, focusSite, previewSites, loadLayout, clearLayout, nextPreview, borderless
};
struct Placement {
    UINT model=0;
    float yaw=0,scale=1,dx=0,dz=0;
    bool clear=true;
};
class CityView {
public:
    void install(HWND window,HMENU root,const std::filesystem::path& ini,bool testing);
    void choose(const Board& board,const CityScene& scene);
    void reset();
    bool command(UINT id,int selected,bool inGame);
    void load(const std::filesystem::path& path);
    void layout(float left,float top,float right,float bottom,const Match* game);
    CityFrame frame(const std::vector<D2D1_COLOR_F>& colors,const Match* game);
    D2D1_POINT_2F project(D2D1_POINT_2F p) const;
    D2D1_POINT_2F unproject(D2D1_POINT_2F p) const;
    bool zoomAt(float x,float y,float amount,bool ease=false);
    void drag(float x,float y,bool orbit);
    bool overMap(float x,float y) const;
    int modelHit(float x,float y) const;
    D2D1::Matrix3x2F transform=D2D1::Matrix3x2F::Identity();
    std::vector<D2D1_POINT_2F> markers;
    std::vector<float> radii;
    bool enabled=false;
    float bearing() const {return visibleHeading;}
    bool overview() const {return !enabled || (zoom==1 && !hasLayout());}
    float scale=1;
    bool animated=false;
    bool hasLayout() const {return board && layouts.count(board->name)!=0;}
    int nextSite(int selected,int direction=1) const;
    std::wstring previewInfo(int district) const;
    UINT previewModel(int district) const;
    int forcedKey=-1;
    std::uint64_t captureClock=0;
    static constexpr unsigned focusMs=1480,returnMs=1380;
    float speed=1;
    unsigned travel(unsigned ms) const {return unsigned(ms/speed+.5f);}
    void delayMotion(std::uint64_t ms) {if (moving()) move.start+=ms;}
    void photoMode(bool enter);
    bool reducedMotion=false,weatherMoving=false,tour=false;
    bool previewing() const {return preview.active;}
    bool tracking() const {return shot.active;}
    bool moving() const {return move.duration!=0;}
    bool wideMap() const {return enabled && !moving() && !preview.active && zoom==1 && tilt<=.3f && heading==0;}
    void turnMap(bool glide=false);
    void districtView(int district,bool instant);
    void frameClash(int from,int to,bool follow=false);
    void followTime(float time) {shot.time=time;}
    void endPreview(bool restore,bool ease=false);
    void beginPreview(bool blast) {
        if (!preview.active) preview={true,enabled,heading,tilt,zoom,center};
        else {tilt=preview.tilt;heading=preview.heading;}
        move={};shot={};
        clashWidth=0;
        if (blast) tilt=1.06f;
        frameBlast=blast;
    }
private:
    std::uint64_t motionTime() const {return captureClock?captureClock:FieldPlayback::nowMs();}
    struct Preview {bool active,enabled;float heading,tilt,zoom;D2D1_POINT_2F center;} preview{},photoOrigin{};
    struct Flight {Preview origin,destination;std::uint64_t start;unsigned duration;bool wheel=false;} move{};
    struct Shot {bool active;float heading,width,time;D2D1_POINT_2F a,b;Preview origin;} shot{};
    void interpolate(const Preview& from,const Preview& to,float weight);
    void transition(Preview to,unsigned duration);
    bool frameBlast=false;
    float clashWidth=0;
    using Layout=std::vector<Placement>;
    std::map<std::wstring,Layout> layouts;
    const Board* board=nullptr;
    const CityScene* city=nullptr;
    float heading=0, tilt=.59f, zoom=1;
    float visibleHeading=0;
    ULONGLONG tourStart=0;
    D2D1_POINT_2F center{};
    D2D1_RECT_F area{};
    HWND window{};
    HMENU menu{};
    bool testing=false;
    std::filesystem::path ini;
    struct Hit {int district;float x,base,top,radius;};
    std::vector<Hit> hits;
    void adjustCenter();
    Placement fit(size_t index,UINT model) const;
    void openLayout();
};
