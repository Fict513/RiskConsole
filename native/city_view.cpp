#include "city_view.h"
#include <windows.h>
#include <commdlg.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace {
constexpr float radians=.01745329252f;
float readNumber(const winrt::Windows::Data::Json::JsonObject& obj,const wchar_t* field,float fallback) {
    if (!obj.HasKey(field)) return fallback;
    float n=float(obj.GetNamedNumber(field));
    if (!std::isfinite(n)) throw std::runtime_error("Nonfinite structure transform");
    return n;
}
}

void CityView::install(HWND hwnd,HMENU root,const std::filesystem::path& settings,bool tests) {
    window=hwnd;ini=settings;testing=tests;
    enabled=!testing && GetPrivateProfileIntW(L"Display",L"City3D",1,ini.c_str())!=0;
    menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,toggle3D,L"3D city buildings\tV");
    AppendMenuW(menu,MF_STRING,fitCity,L"Fit city\tHome");
    AppendMenuW(menu,MF_STRING,topDown,L"Overhead view\tT");
    AppendMenuW(menu,MF_STRING,zoomIn,L"Zoom in\t+");
    AppendMenuW(menu,MF_STRING,zoomOut,L"Zoom out\t−");
    AppendMenuW(menu,MF_STRING,focusSite,L"Focus district\tZ");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,previewSites,L"Preview four structures");
    AppendMenuW(menu,MF_STRING,loadLayout,L"Open Map Studio layout…");
    AppendMenuW(menu,MF_STRING,nextPreview,L"Next preview structure\tTab");
    AppendMenuW(menu,MF_STRING,clearLayout,L"Clear city layout");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,borderless,L"Borderless fullscreen\tF11");
    AppendMenuW(root,MF_POPUP,reinterpret_cast<UINT_PTR>(menu),L"&View");
}
void CityView::choose(const Board& selected,const CityScene& scene) {
    board=&selected;
    city=&scene;
    if (city->count()!=board->districts.size()) throw std::runtime_error("Wrong map for the selected city");
    for (size_t i=0;i<city->count();++i) {
        auto a=scene.anchor(i);
        auto c=board->districts[i].center;
        if (!(std::hypot(a.x-c.x,a.z-c.y)<.001f)) throw std::runtime_error("Map Kit and game anchors disagree");
    }
    markers.clear();hits.clear();
    reset();
}
void CityView::reset() {
    move={};endPreview(false);
    const auto& b=board->bounds;
    center={(b.left+b.right)*.5f,(b.top+b.bottom)*.5f};
    zoom=1;tilt=.59f;heading=0;
}
Placement CityView::fit(size_t index,UINT model) const {
    Placement p;
    p.model=model;
    p.scale=city->fitScale(index,model);
    return p;
}
int CityView::nextSite(int selected,int direction) const {
    if (!hasLayout()) return -1;
    const auto& sites=layouts.at(board->name);
    const int count=int(sites.size());
    const int step=direction<0?-1:1;
    int index=selected<0?(step<0?0:count-1):selected;
    for (int i=0;i<count;++i) {
        index=(index+step+count)%count;
        if (sites[index].model) return index;
    }
    return -1;
}
UINT CityView::previewModel(int district) const {
    if (!enabled || !hasLayout() || district<0) return 0;
    const auto& sites=layouts.at(board->name);
    return size_t(district)<sites.size()?sites[district].model:0;
}
std::wstring CityView::previewInfo(int district) const {
    if (!enabled || !hasLayout()) return {};
    const auto& sites=layouts.at(board->name);
    if (previewModel(district)) {
        const auto& p=sites[district];
        const wchar_t* labels[]={L"",L"Military base",L"Broadcast tower",L"Missile base",L"Town hall"};
        wchar_t info[96]{};
        std::swprintf(info,std::size(info),L"%ls   ·   %.1f°   ·   %.2f×",labels[p.model],p.yaw/radians,p.scale);
        return info;
    }
    auto n=std::count_if(sites.begin(),sites.end(),[](auto& p){return p.model!=0;});
    if (!n) return L"No preview structures";
    return std::to_wstring(n)+(n==1?L" structure":L" structures")+L"   ·   Tab to inspect";
}
void CityView::load(const std::filesystem::path& path) {
    if (std::filesystem::file_size(path)>1024*1024) throw std::runtime_error("Choose a saved Map Studio JSON layout");
    std::ifstream input(path,std::ios::binary);
    std::string source{std::istreambuf_iterator<char>(input),{}};
    if (source.compare(0,3,"\xef\xbb\xbf")==0) source.erase(0,3);
    auto root=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(source));
    std::wstring name=root.GetNamedString(L"city").c_str();
    if (name!=(board->cityKey()))
        throw std::runtime_error("Choose the matching city before opening this layout.");
    const std::wstring names[]={L"MilitaryBase",L"BroadcastTower",L"MissileBase",L"TownHall"};
    Layout result(city->count());
    for (const auto& entry:root.GetNamedArray(L"placements")) {
        auto row=entry.GetObject();
        std::wstring district=row.GetNamedString(L"district").c_str();
        auto it=std::find_if(board->districts.begin(),board->districts.end(),[&](auto& d){return d.id==district;});
        if (it==board->districts.end()) throw std::runtime_error("Unknown district in layout");
        auto index=size_t(it-board->districts.begin());
        if (result[index].model) throw std::runtime_error("More than one building in the same district");
        std::wstring type=row.GetNamedString(L"structure").c_str();
        auto kind=std::find(std::begin(names),std::end(names),type);
        if (kind==std::end(names)) throw std::runtime_error("Unknown structure in layout");
        auto& p=result[index];
        p.model=UINT(kind-std::begin(names))+1;
        p.dx=readNumber(row,L"dx",0);p.dz=readNumber(row,L"dz",0);
        float clearance=city->anchor(index).radius-std::hypot(p.dx,p.dz);
        float radius=city->dimensions(p.model).radius;
        p.scale=readNumber(row,L"scale",std::min(1.f,.80f*clearance/radius));
        p.yaw=std::remainder(readNumber(row,L"yaw",0),360.f)*radians;
        p.clear=row.GetNamedBoolean(L"clearBlocks",true);
        if (!(p.scale>0 && radius*p.scale<=.95f*clearance+.00001f))
            throw std::runtime_error("A structure crosses its district clearance. Center and fit it in Map Studio.");
    }
    layouts[board->name]=std::move(result);
    enabled=true;
    reset();
}
void CityView::openLayout() {
    wchar_t path[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=window;
    dialog.lpstrFilter=L"Map Studio layouts (*.json)\0*.json\0\0";
    dialog.lpstrFile=path;dialog.nMaxFile=DWORD(std::size(path));
    dialog.lpstrTitle=L"Choose a layout for the current city";
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return;
    try {load(path);}
    catch (const winrt::hresult_error&) {
        MessageBoxW(window,L"Select a JSON layout created by Save layout in Map Studio.",L"Cannot load layout",MB_ICONWARNING);
    } catch (const std::exception& ex) {
        MessageBoxW(window,winrt::to_hstring(ex.what()).c_str(),L"Cannot load layout",MB_ICONWARNING);
    }
}
bool CityView::command(UINT id,int selected,bool inGame) {
    if (id<toggle3D || id>clearLayout) return false;
    if (id>=previewSites && inGame) return true;
    move={};
    auto mid=D2D1::Point2F((area.left+area.right)/2,(area.top+area.bottom)/2);
    switch(id) {
    case toggle3D:{
        enabled=!enabled;
        if (!testing) {
            std::error_code ec;
            std::filesystem::create_directories(ini.parent_path(),ec);
            WritePrivateProfileStringW(L"Display",L"City3D",enabled?L"1":L"0",ini.c_str());
        }
        reset();break;
    }
    case topDown:enabled=true;tilt=0;heading=0;break;
    case fitCity:reset();break;
    case zoomIn:case zoomOut:enabled=true;zoomAt(mid.x,mid.y,id==zoomIn?1.f:-1.f);break;
    case focusSite:
        if (selected>=0 && size_t(selected)<board->districts.size()) {
            enabled=true;center=board->districts[selected].center;zoom=3.5f;
        }
        break;
    case previewSites:{
        enabled=true;reset();
        Layout set(city->count());
        // Spread examples across the board instead of packing them into one borough.
        for (size_t j=0;j<4;++j) {
            size_t index=j*set.size()/4;
            set[index]=fit(index,UINT((j+3)%4+1));
        }
        layouts[board->name]=std::move(set);
        break;
    }
    case clearLayout:layouts.erase(board->name);break;
    case loadLayout:openLayout();break;
    }
    InvalidateRect(window,nullptr,FALSE);
    return true;
}
bool CityView::overMap(float x,float y) const {
    return x>=area.left && x<area.right && y>=area.top && y<area.bottom;
}
D2D1_POINT_2F CityView::project(D2D1_POINT_2F p) const {
    return transform.TransformPoint(p);
}
D2D1_POINT_2F CityView::unproject(D2D1_POINT_2F p) const {
    auto inverse=transform;
    if (!inverse.Invert()) throw std::runtime_error("Invalid map transform");
    return inverse.TransformPoint(p);
}
void CityView::adjustCenter() {
    auto b=board->bounds;
    center.x=std::clamp(center.x,b.left,b.right);
    center.y=std::clamp(center.y,b.top,b.bottom);
    InvalidateRect(window,nullptr,FALSE);
}
bool CityView::zoomAt(float x,float y,float amount,bool ease) {
    if (!enabled || !overMap(x,y)) return false;
    // Accumulate wheel detents against the destination while anchoring
    // each new movement to the cursor in the currently displayed frame.
    float base=ease && move.wheel?move.destination.zoom:zoom;
    float next=std::clamp(base*std::pow(1.19f,amount),1.f,8.f);
    if (base==next) return true;
    auto pin=unproject({x,y});
    const auto b=board->bounds;
    D2D1_POINT_2F target{
        std::clamp(pin.x+(center.x-pin.x)*zoom/next,b.left,b.right),
        std::clamp(pin.y+(center.y-pin.y)*zoom/next,b.top,b.bottom)
    };
    if (next==1) target={(b.left+b.right)*.5f,(b.top+b.bottom)*.5f};
    transition({true,true,heading,tilt,next,target},ease && !reducedMotion?travel(320):0);
    move.wheel=move.duration!=0;
    InvalidateRect(window,nullptr,FALSE);
    return true;
}
void CityView::drag(float x,float y,bool orbit) {
    if (!enabled) return;
    move={};
    if (orbit) {
        heading=std::remainder(heading+.0027f*x,360*radians);
        tilt=std::clamp(tilt+.00245f*y,0.f,1.08f);
    } else {
        auto a=unproject({0,0}),b=unproject({x,y});
        center.x+=a.x-b.x;center.y+=a.y-b.y;
    }
    adjustCenter();
}
void CityView::photoMode(bool enter) {
    move={};
    if (enter) {
        photoOrigin=preview.active?preview:Preview{true,enabled,heading,tilt,zoom,center};
        endPreview(false);
        enabled=true;
    } else if (photoOrigin.active) {
        enabled=photoOrigin.enabled;
        interpolate(photoOrigin,photoOrigin,1);
        photoOrigin={};
    }
}
void CityView::turnMap(bool glide) {
    const auto& b=board->bounds;
    const D2D1_POINT_2F target{(b.left+b.right)*.5f,(b.top+b.bottom)*.5f};
    endPreview(false);
    const bool travelBack=glide && enabled && !reducedMotion &&
        (zoom!=1 || heading!=0 || tilt!=.24f || center.x!=target.x || center.y!=target.y);
    enabled=true;
    transition({true,true,0,.24f,1,target},travelBack?travel(returnMs):0);
}
void CityView::districtView(int district,bool instant) {
    if (!board || size_t(district)>=board->districts.size()) return;
    endPreview(false);
    const auto target=board->districts[district].center;
    // Keep the player's bearing and allow a manually chosen closer view.
    const float distance=std::hypot(center.x-target.x,center.y-target.y);
    if (move.duration && move.destination.center.x==target.x && move.destination.center.y==target.y) return;
    if (!enabled) {heading=0;tilt=0;zoom=1;}
    enabled=true;
    const float pitch=std::max(.69f,tilt);
    const float level=std::max(3.5f,zoom);
    if (distance<.001f && pitch==tilt && level==zoom) return;
    transition({true,true,heading,pitch,level,target},instant?0:travel(focusMs));
}
void CityView::interpolate(const Preview& from,const Preview& to,float weight) {
    const float f=std::clamp(weight,0.f,1.f);
    // Zero velocity and acceleration at both ends. Magnification changes
    // at a consistent relative rate on the way into and out of a district.
    const float s=f*f*f*(10.f+f*(6.f*f-15.f));
    auto mix=[&](float a,float b){return f>=1?b:a+(b-a)*s;};
    heading=f>=1?to.heading:from.heading+std::remainder(to.heading-from.heading,360*radians)*s;
    tilt=mix(from.tilt,to.tilt);
    zoom=f>=1?to.zoom:from.zoom*std::pow(to.zoom/from.zoom,s);
    // Pull back slightly for a long lateral move at street scale.
    if (from.zoom>2 && to.zoom>2 && f<1) {
        const float distance=std::hypot(to.center.x-from.center.x,to.center.y-from.center.y);
        zoom/=1+std::min(.85f,distance*.008f)*4*s*(1-s);
    }
    center={mix(from.center.x,to.center.x),mix(from.center.y,to.center.y)};
}
void CityView::transition(Preview to,unsigned duration) {
    move={{true,enabled,heading,tilt,zoom,center},to,motionTime(),duration};
    if (!duration) interpolate(move.origin,to,1);
}
void CityView::endPreview(bool restore,bool ease) {
    if (restore && preview.active) {
        enabled=preview.enabled;
        transition(preview,ease && enabled && shot.active && !reducedMotion?travel(returnMs):0);
    }
    shot={};
    preview.active=false;
    frameBlast=false;
    clashWidth=0;
}
void CityView::frameClash(int from,int to,bool follow) {
    Preview origin{true,enabled,heading,tilt,zoom,center};
    beginPreview(false);
    enabled=true;
    auto a=board->districts.at(from).center,b=board->districts.at(to).center;
    float dx=b.x-a.x,dz=b.y-a.y;
    if (follow) {
        // The same axis can face either direction. Choose the shorter orbit
        // and preserve the original return pose across back-to-back attacks.
        const float angle=origin.heading+std::remainder(std::atan2(-dz,dx)+.12f-origin.heading,180*radians);
        shot={true,angle,std::hypot(dx,dz)+14.f,0,a,b,origin};
        return;
    }
    heading=std::atan2(-dz,dx)+.12f;
    tilt=.91f;
    center={(a.x+b.x)*.5f,(a.y+b.y)*.5f};
    clashWidth=std::hypot(dx,dz)+14.f;
}
void CityView::layout(float left,float top,float right,float bottom,const Match* game) {
    area={left,top,right,bottom};
    const auto& b=board->bounds;
    const float w=b.right-b.left,h=b.bottom-b.top;
    auto fitView=[&](float cs,float sn,float ct,float margin) {
        float mapW=std::abs(cs)*w+std::abs(sn)*h;
        float mapH=(std::abs(cs)*h+std::abs(sn)*w)*ct;
        return std::max(.01f,std::min((right-left-60)/mapW,(bottom-top)/(mapH+margin)));
    };
    if (move.duration) {
        const auto age=motionTime()-move.start;
        if (move.wheel && !reducedMotion && age<move.duration) {
            // Interpolate inverse scale and center with identical weights so
            // the point under the cursor does not skate during a close-up.
            const float remain=1.f-float(age)/move.duration;
            const float r=remain*remain*remain;
            auto& a=move.origin;
            auto& d=move.destination;
            zoom=1/(r/a.zoom+(1-r)/d.zoom);
            center={d.center.x+(a.center.x-d.center.x)*r,d.center.y+(a.center.y-d.center.y)*r};
        } else interpolate(move.origin,move.destination,reducedMotion?1:float(age)/move.duration);
        if (reducedMotion || age>=move.duration) move={};
    }
    if (shot.active) {
        // Track the push toward the destination on the same slowed clock as
        // the figures. Limit the shift so both formations remain on screen.
        const float t=std::clamp((shot.time-.58f)/1.2f,0.f,1.f);
        const float lead=.5f+std::min(.065f,1.35f/shot.width)*t*t*(3-2*t);
        auto track=[&](float x,float y){return x+(y-x)*lead;};
        const float drift=t*t*t*(10.f+t*(6.f*t-15.f));
        // A steady dolly leads the charge. Ease the focus from the
        // advancing formation to the defenders with no cut on impact.
        const float angle=shot.heading+.077f*drift,pitch=.82f+.106f*drift;
        const float fit=fitView(std::cos(angle),std::sin(angle),std::cos(pitch),10*std::sin(pitch));
        const float width=shot.width*(1.13f-.13f*drift);
        const float level=std::clamp(std::min((right-left)/width,(bottom-top)/15.f)/fit,1.f,10.f);
        Preview action{true,true,angle,pitch,level,{track(shot.a.x,shot.b.x),track(shot.a.y,shot.b.y)}};
        interpolate(shot.origin,action,shot.time/.94f);
    }
    float headingNow=enabled?heading:0;
    if (enabled && tour && !reducedMotion && zoom==1) {
        ULONGLONG now=GetTickCount64();
        if (!tourStart) tourStart=now;
        headingNow+=.14f*std::sin(float(now-tourStart)*.000145f*speed);
    } else tourStart=0;
    visibleHeading=headingNow;
    float cs=std::cos(headingNow),sn=std::sin(headingNow),ct=enabled?std::cos(tilt):1;
    float margin=enabled?10.f*std::sin(tilt):0;
    float fitted=fitView(cs,sn,ct,margin);
    if (clashWidth>0) {
        zoom=std::clamp(std::min((right-left)/clashWidth,(bottom-top)/15.f)/fitted,1.f,10.f);
        clashWidth=0;
    }
    if (frameBlast) {
        // Resolve the preview to an ordinary camera pose once. Pan, orbit
        // and wheel movement can then take over without a framing jump.
        zoom=std::clamp(std::min((bottom-top)/50.f,(right-left)/57.f)/fitted,1.f,8.f);
        center.x-=sn*11.f/ct;
        center.y-=cs*11.f/ct;
        frameBlast=false;
    }
    scale=fitted*(enabled?zoom:1);
    auto c=enabled ? center : D2D1::Point2F((b.left+b.right)*.5f,(b.top+b.bottom)*.5f);
    float tx=(left+right)*.5f-scale*(cs*c.x-sn*c.y);
    float ty=(top+bottom+fitted*margin)*.5f-scale*ct*(sn*c.x+cs*c.y);
    transform={cs*scale,sn*ct*scale,-sn*scale,cs*ct*scale,tx,ty};
    CheckMenuItem(menu,toggle3D,MF_BYCOMMAND|(enabled?MF_CHECKED:MF_UNCHECKED));
    for (UINT id:{previewSites,loadLayout,clearLayout})
        EnableMenuItem(menu,id,MF_BYCOMMAND|((game || (id==clearLayout && !layouts.count(board->name)))?MF_GRAYED:MF_ENABLED));
    EnableMenuItem(menu,nextPreview,MF_BYCOMMAND|((game || nextSite(-1)<0)?MF_GRAYED:MF_ENABLED));
}
CityFrame CityView::frame(const std::vector<D2D1_COLOR_F>& colors,const Match* game) {
    CityFrame result{};
    hits.clear();
    markers.clear();
    bool rotate=false;
    auto layout=layouts.find(board->name);
    if (enabled && game) result.field.ruin=game->ruin;
    for (size_t i=0;i<board->districts.size();++i) {
        markers.push_back(project(board->districts[i].center));
        if (!enabled) continue;
        auto& site=result.sites[i];
        site.tint=colors[i];
        Placement p{};
        if (layout!=layouts.end()) p=layout->second[i];
        bool automatic=false;
        if (game) {
            if (!game->visible(int(i))) {result.field.ruin.sites[i]={};continue;}
            auto& state=game->cells[i];
            if (state.owner>=0) result.field.troops[i]=state.troops;
            UINT model=state.hall?4:UINT(state.facility);
            if (!model) continue;
            if (p.model!=model) {p=fit(i,model);automatic=true;}
        }
        if (!p.model) continue;
        auto anchor=city->anchor(i);
        site.model=p.model;site.x=anchor.x+p.dx;site.z=anchor.z+p.dz;
        site.scale=p.scale;site.yaw=p.yaw;
        site.blocks=automatic?CitySite::Fit:p.clear?CitySite::Clear:CitySite::Keep;
        rotate|=p.model==2;
        auto size=city->dimensions(p.model);
        auto pos=project({site.x,site.z});
        auto radius=size.radius*p.scale*scale;
        float top=pos.y-size.height*p.scale*scale*std::sin(tilt);
        hits.push_back({int(i),pos.x,pos.y,top,radius});
        if (game) {
            float offset=std::min(46.f,radius*.56f*std::cos(tilt)+9);
            auto& marker=markers.back();
            marker.y=pos.y+offset;
            marker.x=pos.x;
            if (marker.y>area.bottom-14 && pos.y<area.bottom) marker.y=std::max(area.top+16,top-12);
        }
    }
    radii.clear();
    if (game) {
        const float desired=12.f+(enabled?std::min(4.f,2.f*std::log2(zoom)):0.f);
        // A pair constrains both radii equally. Reject distant pairs in
        // squared screen units before paying for a square root.
        radii.resize(markers.size(),desired);
        const float cutoff=desired*desired/(.44f*.44f);
        for (size_t i=0;i<markers.size();++i) {
            if (enabled) for (size_t j=i+1;j<markers.size();++j) {
                float dx=markers[i].x-markers[j].x,dy=markers[i].y-markers[j].y;
                float d2=dx*dx+dy*dy;
                if (d2>=cutoff) continue;
                float limit=std::sqrt(d2)*.44f;
                radii[i]=std::min(radii[i],limit);
                radii[j]=std::min(radii[j],limit);
            }
            int troops=game->visible(int(i))?game->cells[i].troops:0;
            float minWidth=troops>=1000?20.f:troops>=100?16.f:troops>=10?12.f:10.f;
            radii[i]=std::max(minWidth,radii[i]);
        }
    }
    if (enabled) {
        result.count=UINT(city->count());result.tilt=tilt;result.heading=visibleHeading;
        if (rotate && !reducedMotion) result.key=forcedKey>=0?UINT(forcedKey):UINT((GetTickCount64()%10000)*30/1000);
    }
    if (game && enabled && scale>9.f) {
        auto& sites=result.field.ruin.sites;
        rotate|=std::any_of(sites.begin(),sites.end(),[](auto& site){return site.strikes!=0;});
    }
    rotate=enabled && !reducedMotion && (rotate || moving() || weatherMoving || tourStart!=0);
    if (photoOrigin.active) rotate=moving();
    if (animated!=rotate) {
        if (rotate) SetTimer(window,cityTimer,33,nullptr);
        else KillTimer(window,cityTimer);
        animated=rotate;
    }
    return result;
}
int CityView::modelHit(float x,float y) const {
    for (auto& h:hits) {
        float z=std::clamp(y,h.top,h.base);
        if (std::hypot(x-h.x,y-z)<h.radius*.73f) return h.district;
    }
    return -1;
}
