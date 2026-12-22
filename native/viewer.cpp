#include "boards.h"
#include "version.h"
#include "graphics.h"
#include "play.h"
#include "city_view.h"
#include "match_check.h"
#include "seat_host.h"
#include "save.h"
#include <windowsx.h>
#include <xinput.h>
#include <chrono>
#include <psapi.h>
#include <iomanip>
#include <sstream>
#include <shellapi.h>
#include <dwrite.h>
#include <winrt/base.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>
#include <set>
#include "field_ui.h"
#include "command_menu.h"

namespace fs = std::filesystem;
using winrt::check_hresult;
static void writeBitmap(const fs::path& path,const Capture& frame);
#include "highlight.inl"
static constexpr UINT firstCity = 101;
static constexpr UINT firstAA = 500;
static constexpr UINT lightingToggle=550, firstLight=551;
static constexpr UINT firstWeather=560,firstHour=566,firstPreset=570;
static constexpr std::array<UINT,4> sampleCounts{1,2,4,8};
static constexpr UINT lightCount=9;
static constexpr UINT lightMask=(1u<<lightCount)-1;
static_assert(firstLight+lightCount<=firstWeather && CinematicLight==(1u<<(lightCount-1)));
static UINT supportedLighting(const CityLighting& lighting) {
    if (!lighting.supported()) return lightMask&~(GlobalLight|SoftShadows);
    return lighting.shadowFailure.empty()?lightMask:lightMask&~SoftShadows;
}
// Reserve the extra frame budget for reflections and soft penumbrae at 1440p.
// 8x stays available separately on adapters that support it.
static constexpr std::array<UINT,3> presetSamples{2,4,4};
static UINT presetEffects(UINT preset,bool dxr) {
    UINT flags=Occlusion;
    if (preset) {
        flags|=Reflections|PostProcessing|BlastLight;
        if (dxr) flags|=GlobalLight|SoftShadows;
    }
    if (preset==2) flags|=WetStreets|CinematicLight;
    return flags;
}
static UINT availableSamples(const BoardRenderer& renderer,UINT requested) {
    while (requested>1 && !renderer.supports(requested)) requested/=2;
    return requested;
}
static UINT loadLighting(const fs::path& ini,UINT samples,bool automatic) {
    // Early builds stored five switches and no version. Recognize their stock
    // combinations, preserving custom masks, time of day, and independent AA.
    auto value=GetPrivateProfileIntW(L"Display",L"Lighting",-1,ini.c_str());
    if (value==UINT(-1)) return presetEffects(1,automatic);
    value&=lightMask;
    if (!GetPrivateProfileIntW(L"Display",L"LightingVersion",0,ini.c_str())) {
        if ((value&~(Dusk|GlobalLight))==(Occlusion|Reflections|PostProcessing)) {
            const bool rays=(value&GlobalLight)!=0;
            if (samples==8) return presetEffects(2,rays)|(value&Dusk);
            if (samples==4) return presetEffects(1,automatic || rays)|(value&Dusk);
        }
    }
    return value;
}
static constexpr unsigned background = 0x101d21, paper = field::ivory, muted = field::dim, selectedFill = field::amber;
static constexpr std::array<unsigned, 6> palette{0x428b86, 0xc0826a, 0x6589ad, 0x9c82a7, 0xa6a16e, 0x648f73};

class Viewer {
public:
    Viewer(HWND hwnd, std::vector<Board> data, GameRules rules, fs::path art, fs::path saveSlot, fs::path settings,
           bool testing,bool disableDxr)
        : window(hwnd), gpu(hwnd,disableDxr), boards(std::move(data)), play(hwnd,rules,art,std::move(saveSlot),settings,testing),
          mapArt(art.parent_path()/L"boards"/L"art"), graphicsIni(std::move(settings)), dpi(float(GetDpiForWindow(hwnd))) {
        check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                          reinterpret_cast<IUnknown**>(write.GetAddressOf())));
        auto font = [&](float size, DWRITE_FONT_WEIGHT weight, ComPtr<IDWriteTextFormat>& format,
                        const wchar_t* name=L"Segoe UI", DWRITE_FONT_STRETCH stretch=DWRITE_FONT_STRETCH_NORMAL) {
            check_hresult(write->CreateTextFormat(name, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                                 stretch, size, L"en-US", &format));
        };
        font(32, DWRITE_FONT_WEIGHT_BOLD, title,L"Bahnschrift",DWRITE_FONT_STRETCH_CONDENSED);
        font(18, DWRITE_FONT_WEIGHT_SEMI_BOLD, heading,L"Bahnschrift");
        font(15, DWRITE_FONT_WEIGHT_NORMAL, body);
        font(14, DWRITE_FONT_WEIGHT_BOLD, tag,L"Bahnschrift",DWRITE_FONT_STRETCH_SEMI_CONDENSED);
        font(13, DWRITE_FONT_WEIGHT_BOLD, mono,L"Consolas");
        font(37, DWRITE_FONT_WEIGHT_BOLD, cityTitle,L"Bahnschrift",DWRITE_FONT_STRETCH_CONDENSED);
        font(16, DWRITE_FONT_WEIGHT_BOLD, counter,L"Bahnschrift",DWRITE_FONT_STRETCH_SEMI_CONDENSED);
        for (auto face:{mono.Get(),tag.Get(),cityTitle.Get(),counter.Get()})
            face->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        font(17, DWRITE_FONT_WEIGHT_SEMI_BOLD, subtitleFont);
        check_hresult(subtitleFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER));
        cities = CreatePopupMenu();
        HMENU menu = CreateMenu();
        for (size_t i = 0; i < boards.size(); ++i) {
            auto name = boards[i].name + (boards[i].experimental ? L" (Experimental)" : L"");
            AppendMenuW(cities, MF_STRING, firstCity + i, name.c_str());
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(cities), L"&City");
        play.install(menu);
        play.catalog=&boards;
        play.selectCity=[this](size_t i){choose(i);};
        play.writeVideo=[this](const fs::path& file,size_t begin,size_t end){encodeHighlight(file,begin,end);};
        view.install(window,menu,graphicsIni,testing);
        aaMenu=CreatePopupMenu();
        for (size_t i=0; i<sampleCounts.size(); ++i) {
            UINT samples=sampleCounts[i];
            auto label=samples==1 ? std::wstring(L"Standard (1×)") : std::to_wstring(samples)+L"× MSAA";
            UINT flags=gpu.boardRenderer().supports(samples) ? MF_ENABLED : MF_GRAYED;
            AppendMenuW(aaMenu,MF_STRING|flags,firstAA+i,label.c_str());
        }
        AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(aaMenu),L"&Anti-aliasing");
        auto& renderer=gpu.boardRenderer();
        lightMenu=CreatePopupMenu();
        AppendMenuW(lightMenu,MF_STRING,lightingToggle,L"3D lighting and effects\tL");
        presetMenu=CreatePopupMenu();
        const wchar_t* presetNames[]={L"Performance",L"Quality",L"Cinematic"};
        const wchar_t* presetDetails[]={L"contact shadows",L"explosion lighting",L"wet streets"};
        for (UINT i=0;i<presetSamples.size();++i) {
            auto n=availableSamples(renderer,presetSamples[i]);
            auto label=std::wstring(presetNames[i])+L"   ·   "+(n==1?L"1×":std::to_wstring(n)+L"× MSAA")+
                       L"   ·   "+presetDetails[i];
            AppendMenuW(presetMenu,MF_STRING,firstPreset+i,label.c_str());
        }
        AppendMenuW(lightMenu,MF_POPUP,reinterpret_cast<UINT_PTR>(presetMenu),L"Graphics presets");
        AppendMenuW(lightMenu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(lightMenu,MF_STRING,firstLight,L"DXR global illumination");
        AppendMenuW(lightMenu,MF_STRING,firstLight+1,L"Ambient occlusion");
        AppendMenuW(lightMenu,MF_STRING,firstLight+5,L"DXR soft shadows");
        AppendMenuW(lightMenu,MF_STRING,firstLight+6,L"Explosion lighting");
        AppendMenuW(lightMenu,MF_STRING,firstLight+7,L"Wet street reflections");
        AppendMenuW(lightMenu,MF_STRING,firstLight+2,L"Water reflections");
        AppendMenuW(lightMenu,MF_STRING,firstLight+3,L"Bloom and color grading");
        AppendMenuW(lightMenu,MF_STRING,firstLight+8,L"Cinematic lighting detail");
        AppendMenuW(lightMenu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(lightMenu,MF_STRING,firstLight+4,L"Dusk and lit windows");
        weatherMenu=CreatePopupMenu();
        AppendMenuW(weatherMenu,MF_STRING,firstWeather,L"Clear   ·   still water");
        AppendMenuW(weatherMenu,MF_STRING,firstWeather+1,L"Clear   ·   moving water");
        AppendMenuW(weatherMenu,MF_STRING,firstWeather+2,L"Light rain");
        AppendMenuW(weatherMenu,MF_STRING,firstWeather+3,L"Heavy rain");
        AppendMenuW(weatherMenu,MF_STRING,firstWeather+4,L"Thunderstorm   ·   lightning");
        AppendMenuW(weatherMenu,MF_STRING,firstWeather+5,L"Rolling fog");
        hourMenu=CreatePopupMenu();
        AppendMenuW(hourMenu,MF_STRING,firstHour,L"Day");
        AppendMenuW(hourMenu,MF_STRING,firstHour+1,L"Dusk");
        AppendMenuW(hourMenu,MF_STRING,firstHour+2,L"Night");
        AppendMenuW(hourMenu,MF_STRING,firstHour+3,L"Day and night   ·   3 minute cycle");
        AppendMenuW(lightMenu,MF_POPUP,UINT_PTR(hourMenu),L"Time of day");
        AppendMenuW(lightMenu,MF_POPUP,reinterpret_cast<UINT_PTR>(weatherMenu),L"Weather");
        AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(lightMenu),L"&Lighting");
        UINT samples=GetPrivateProfileIntW(L"Display",L"Samples",presetSamples[1],graphicsIni.c_str());
        if (std::find(sampleCounts.begin(),sampleCounts.end(),samples)==sampleCounts.end()) samples=presetSamples[1];
        lightOptions=loadLighting(graphicsIni,samples,renderer.lighting.automatic());
        lightsOn=GetPrivateProfileIntW(L"Display",L"EffectsEnabled",1,graphicsIni.c_str())!=0;
        weather=GetPrivateProfileIntW(L"Display",L"Weather",0,graphicsIni.c_str());
        if (weather>5) weather=0;
        hour=std::min(3u,GetPrivateProfileIntW(L"Display",L"Hour",(lightOptions&Dusk)?1:0,graphicsIni.c_str()));
        setLighting(false);
        renderer.setSamples(samples);
        installControls(menu,testing);
        SetMenu(window, menu);
        RECT r{};
        GetClientRect(window, &r);
        resize(r.right,r.bottom);
        auto london = std::find_if(boards.begin(), boards.end(), [](const Board& b) { return b.name == L"London"; });
        choose(london == boards.end() ? 0 : static_cast<size_t>(london - boards.begin()));
    }

    void choose(size_t index) {
        if (play.game && &boards[index] != &play.game->board) return;
        play.stopLanding();
        if (play.fieldBattle.demo || !play.game) play.fieldBattle={};
        view.endPreview(true);
        current = index;
        gpu.boardRenderer().setMap(board().art.empty() ? fs::path() : mapArt/board().art, board().textureArea);
        gpu.boardRenderer().loadCity(mapArt.parent_path().parent_path()/L"cities",board());
        view.choose(board(),gpu.boardRenderer().city());
        selected = hovered = -1;keyFocus=false;play.focus=-1;
        regionLabels.clear();
        shapes.clear();
        auto geometry=[&](const auto& contours, bool filled) {
            ComPtr<ID2D1PathGeometry> geom;
            check_hresult(gpu.geometryFactory()->CreatePathGeometry(&geom));
            ComPtr<ID2D1GeometrySink> sink;
            check_hresult(geom->Open(&sink));
            sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
            for (const auto& ring : contours) {
                sink->BeginFigure(ring.front(), filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddLines(ring.data() + 1, static_cast<UINT32>(ring.size() - 1));
                sink->EndFigure(filled ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
            }
            check_hresult(sink->Close());
            return geom;
        };
        for (const auto& d:board().districts) shapes.push_back(geometry(d.contours,true));
        harborBlocks.Reset(); harborCrossings.Reset(); harborPiers.Reset(); harborDashes.Reset();
        if (!board().blocks.empty()) {
            harborBlocks=geometry(board().blocks,true);
            harborCrossings=geometry(board().crossings,false);
            harborPiers=geometry(board().piers,false);
            std::vector<std::vector<D2D1_POINT_2F>> dashes;
            for (const auto& route:board().routes) {
                auto at=[&](float t) {
                    return D2D1::Point2F(route.start.x+(route.end.x-route.start.x)*t,
                                        route.start.y+(route.end.y-route.start.y)*t);
                };
                for (int dash=0;dash<5;++dash) dashes.push_back({at(.08f+.17f*dash),at(.16f+.17f*dash)});
            }
            harborDashes=geometry(dashes,false);
        }
        CheckMenuRadioItem(cities, firstCity, firstCity + static_cast<UINT>(boards.size()) - 1,
                           firstCity + static_cast<UINT>(index), MF_BYCOMMAND);
        SetWindowTextW(window, (RISK_WINDOW_TITLE + board().name).c_str());
        InvalidateRect(window, nullptr, FALSE);
    }
    void cycle(int delta) {
        int size = static_cast<int>(boards.size());
        choose((static_cast<int>(current) + delta + size) % size);
    }
    const Board& board() const { return boards[current]; }
    void resize(UINT width,UINT height) {
        gpu.resize(width,height);
        applyScale();
        checkAA();
        checkLighting();
    }
    void antiAliasing(UINT samples,bool save=true) {
        if (!gpu.boardRenderer().supports(samples)) return;
        gpu.boardRenderer().setSamples(samples);
        checkAA();
        checkLighting();
        InvalidateRect(window,nullptr,FALSE);
        if (!save) return;
        std::error_code ec;
        fs::create_directories(graphicsIni.parent_path(),ec);
        // Once AA has been edited, its old value no longer identifies the
        // legacy preset. Keep migrated switches independent of future edits.
        if (!gpu.boardRenderer().lighting.disabled && !GetPrivateProfileIntW(L"Display",L"LightingVersion",0,graphicsIni.c_str())
            && GetPrivateProfileIntW(L"Display",L"Lighting",-1,graphicsIni.c_str())!=UINT(-1))
            saveLightMask();
        if (ec || !WritePrivateProfileStringW(L"Display",L"Samples",std::to_wstring(samples).c_str(),graphicsIni.c_str()))
            MessageBoxW(window,L"Anti-aliasing changed for this session. Windows could not save the setting.",
                        L"Risk Urban Assault",MB_OK|MB_ICONINFORMATION);
    }
    void resume(UINT kind=resumeSave) {
        if (play.resume(boards,kind)) choose(size_t(&play.game->board - boards.data()));
    }
    void displayDpi(UINT value) {monitorDpi=float(value?value:96);applyScale();}
    float pixels(float dips) const { return dips*dpi/96.f; }
    D2D1_POINT_2F screenPoint(D2D1_POINT_2F p) const {auto q=view.project(p);return {pixels(q.x),pixels(q.y)};}
    void manualView() {
        play.fieldBattle.following=play.fieldBattle.requestCamera=false;
        view.endPreview(false);
    }
    void selectDistrict(int index) {
        selected=index;
        if (index>=0 && !play.library && !play.handoff && !play.choosingAction() && !play.fieldBattle.demo) {
            manualView();
            play.turnOverview=false;
            view.districtView(index,play.reducedMotion);
            // A district pressed on the flat board returns to city mode
            // before the order is presented, including deployment scenes.
            play.inCity3D=true;
            hovered=index;
        }
        if (play.game) play.districtClick(index);
        else play.announceDistrict(board(),index);
        InvalidateRect(window,nullptr,FALSE);
    }
    bool viewCommand(UINT id,int direction=1) {
        if (id==borderless) {toggleScreen();return true;}
        if (id==previewClash) {
            if (play.fieldBattle.demo) {
                play.fieldBattle.finish();view.endPreview(true);InvalidateRect(window,nullptr,FALSE);return true;
            }
            if (play.game || play.overlay() || play.picking() || play.library || play.watchingFilm()) return true;
            const auto& ds=board().districts;
            int from=hovered>=0?hovered:selected;
            if (size_t(from)>=ds.size()) from=int(ds.size()/2);
            int to=-1;
            float best=1.e6f;
            for (auto link:ds[from].links) {
                auto a=ds[from].center,b=ds[link.to].center;
                float score=std::abs(std::hypot(a.x-b.x,a.y-b.y)-12.f)+(link.ghost?500.f:0.f);
                if (score<best) {best=score;to=int(link.to);}
            }
            if (to>=0) {
                hovered=-1;view.frameClash(from,to);
                play.previewSkirmish(from,to);
            }
            return true;
        }
        if (id==previewLanding || id==previewRelay || id==previewFlyover || (id>=previewWalker && id<=previewNuclear)) {
            bool blast=id==previewNuclear;
            auto type=blast?CityFrame::Orbital:id>=previewWalker?CityFrame::Actor(CityFrame::Walker+id-previewWalker):
                      id==previewFlyover?CityFrame::Flyover:id==previewRelay?CityFrame::Relay:CityFrame::Dropship;
            if (play.landingSite>=0 && play.actionModel==type && play.nuclearPreview==blast) {play.stopLanding();view.endPreview(true);return true;}
            if (play.aiTurn() || play.watchingFilm() || play.library || play.tape || play.handoff || play.fast) return true;
            int district=hovered>=0?hovered:selected;
            if (district<0 && play.game) {
                for (int i=0;i<int(play.game->cells.size());++i)
                    if (play.game->cells[i].owner==play.game->current) {district=i;break;}
            }
            if (district<0) district=int(board().districts.size()/2);
            if (size_t(district)>=board().districts.size()) return true;
            selected=district;hovered=-1;
            view.beginPreview(type==CityFrame::Orbital);
            view.command(focusSite,district,!!play.game);
            play.startLanding(district,type);
            play.nuclearPreview=blast;
            return true;
        }
        if (id>=firstPreset && id<firstPreset+presetSamples.size()) {
            auto& renderer=gpu.boardRenderer();
            UINT preset=id-firstPreset;
            antiAliasing(availableSamples(renderer,presetSamples[preset]),!renderer.lighting.disabled);
            lightsOn=true;
            lightOptions=presetEffects(preset,renderer.lighting.supported())|(lightOptions&Dusk);
            if (!preset) {weather=0;hour=(lightOptions&Dusk)?1:0;}
            setLighting(true);return true;
        }
        if (id>=firstHour && id<firstHour+4) {
            hour=id-firstHour;lightsOn=true;
            if (hour==1 || hour==2) lightOptions|=Dusk;
            else lightOptions&=~Dusk;
            if (hour>=2) lightOptions|=PostProcessing;
            setLighting(true);return true;
        }
        if (id>=firstWeather && id<=firstWeather+5) {
            weather=id-firstWeather;
            if (weather) {lightsOn=true;lightOptions|=Reflections;}
            if (weather>=2) lightOptions|=PostProcessing;
            setLighting(true);return true;
        }
        if (id>=lightingToggle && id<firstLight+lightCount) {
            if (id==lightingToggle) lightsOn=!lightsOn;
            else {
                UINT option=1u<<(id-firstLight);
                if (!(option&supportedLighting(gpu.boardRenderer().lighting))) return true;
                lightOptions^=option;
                if (option==Dusk || !(lightOptions&PostProcessing)) hour=(lightOptions&Dusk)?1:0;
                if (weather>=2 && !(lightOptions&PostProcessing)) weather=(lightOptions&Reflections)?1u:0u;
                if (weather==1 && !(lightOptions&Reflections)) weather=0;
                lightsOn=true;
            }
            setLighting(true);
            return true;
        }
        if (id==tacticalAdvice) {
            if (play.choosingAction()) return true;
            const int district=play.suggestMove();
            if (district>=0) {
                play.focus=-1;hovered=district;keyFocus=true;
                if (view.enabled && size_t(district)<view.markers.size()) {
                    auto p=view.markers[district];
                    if (!view.overMap(p.x,p.y) || view.moving()) {manualView();view.command(focusSite,district,true);}
                }
            } else if (play.focus>=0) keyFocus=false;
            return true;
        }
        if (id==irisHelp) {
            int point=hovered>=0?hovered:selected;
            UINT model=view.previewModel(point);
            if (play.game) model=play.game->visible(point)?UINT(play.game->cells[point].facility):0;
            play.guidance(model);
            return true;
        }
        if (id==nextPreview) {
            if (play.game) return true;
            int next=view.nextSite(selected,direction);
            if (next<0) return true;
            hovered=-1;
            selected=next;
            return view.command(focusSite,next,false);
        }
        int district=hovered>=0?hovered:selected;
        if (id>=toggle3D && id<=clearLayout) {
            manualView();play.turnOverview=false;
            if (id==focusSite && !play.reducedMotion && district>=0) {
                view.districtView(district,false);
                InvalidateRect(window,nullptr,FALSE);return true;
            }
            if (play.game && id==fitCity) {
                view.turnMap();
                InvalidateRect(window,nullptr,FALSE);return true;
            }
        }
        return view.command(id,district,!!play.game);
    }
    void startDrag(int x,int y,bool orbit) {
        if (!view.enabled || play.picking() || play.exchanging() || play.watchingFilm() || !view.overMap(x/pixels(1),y/pixels(1))) return;
        dragMode=orbit?1:2;
        dragPoint={x,y};
        SetCapture(window);
    }
    void endDrag() {
        dragMode=0;
        if (GetCapture()==window) ReleaseCapture();
    }
    void scroll(POINT p,float amount) {
        if (play.picking() || play.exchanging() || play.watchingFilm()) return;
        ScreenToClient(window,&p);
        if (view.zoomAt(p.x/pixels(1),p.y/pixels(1),amount,true)) manualView();
    }
    void hover(float x, float y) {
        keyFocus=false;
        if (dragMode) {
            manualView();
            view.drag((x-dragPoint.x)/pixels(1),(y-dragPoint.y)/pixels(1),dragMode==1);
            dragPoint={LONG(x),LONG(y)};
            hovered=-1;
            return;
        }
        if (play.photoAt) return;
        auto before=play.pointer;
        play.pointer={x/pixels(1),y/pixels(1)};
        int hit=play.picking() || play.exchanging() ? -1 : hitDistrict(play.pointer.x,play.pointer.y);
        if (hovered!=hit || play.buttonAt(before)!=play.buttonAt(play.pointer) || mapTool(before)!=mapTool(play.pointer) ||
            field::inside(adviceRect,before)!=field::inside(adviceRect,play.pointer)) {
            hovered=hit;
            InvalidateRect(window,nullptr,FALSE);
        }
    }
    D2D1_RECT_F adviceRect{};
    void click(float x, float y) {
        if (play.photoAt) return;
        inputMode(false);
        keyFocus=false;play.focus=-1;
        if (commands.active()) {dispatchMenu(commands.click(x/pixels(1),y/pixels(1)));return;}
        if (play.skipFilm()) return;
        x/=pixels(1); y/=pixels(1);
        if (play.panelClick(x,y,board())) return;
        if (play.overlay() || play.handoff || play.picking()) return;
        const UINT tool=mapTool({x,y});
        if (tool) {
            if (tool==VK_F2) menuKey(tool);
            else if (tool==VK_LEFT || tool==VK_RIGHT) {
                if (!play.game && !play.library) cycle(tool==VK_LEFT?-1:1);
            } else viewCommand(tool);
            return;
        }
        if (play.library) return;
        if (adviceRect.right>adviceRect.left && x>=adviceRect.left && x<=adviceRect.right &&
            y>=adviceRect.top && y<=adviceRect.bottom) {viewCommand(tacticalAdvice);return;}
        if (!view.overMap(x,y) || scale<=0) return;
        selectDistrict(hitDistrict(x,y));
    }
    int hitDistrict(float x, float y) const {
        if (!view.overMap(x,y) || scale<=0) return -1;
        if (view.enabled) {
            if (play.game && view.radii.size()==view.markers.size()) {
                float best=1;
                int hit=-1;
                for (size_t i=0;i<view.markers.size();++i) {
                    auto p=view.markers[i];
                    float r=view.radii[i];
                    float d=std::hypot(x-p.x,y-p.y)/r;
                    if (d<best) {best=d;hit=int(i);}
                }
                if (hit>=0) return hit;
            }
            int model=view.modelHit(x,y);
            if (model>=0) return model;
        }
        D2D1_POINT_2F p=view.unproject({x,y});
        for (size_t i = 0; i < shapes.size(); ++i) {
            BOOL inside = FALSE;
            check_hresult(shapes[i]->FillContainsPoint(p, nullptr, &inside));
            if (inside) return int(i);
        }
        return -1;
    }
    int focusedDistrict() const {return hovered;}
    Capture render(bool readPixels = false,bool fullScene = false) {
        auto size=gpu.size();
        float w=size.width/pixels(1), h=size.height/pixels(1);
        auto drawing=layoutBoard(w,h);
        // The normal match HUD paints three opaque plates. The transparent
        // setup, trading and commander screens still need the entire city.
        if (!play.photoAt && !fullScene && drawing.city.count && play.game && !play.overlay() &&
            !play.picking() && !play.exchanging() && !play.watchingFilm()) {
            constexpr LONG fringe=3;
            drawing.mapPixels={0,LONG(pixels(83))-fringe,LONG(std::ceil(pixels(split)))+fringe,
                               LONG(std::ceil(pixels(h-39)))+fringe};
        }
        auto frame=gpu.frame(drawing,[this,w,h](ID2D1DeviceContext* context) {
            play.beginFrame(write.Get());
            if (play.photoAt) {play.finishFrame(false);return;}
            drawOverlay(context,w,h);
            play.finishFrame(!commands.active() && !IsIconic(window));
            if (!play.overlay() && !play.handoff) drawSubtitle(context,h);
            commands.draw(context,brush.Get(),heading.Get(),body.Get(),w,h,play.contrast);
        }, readPixels);
        // A dynamic shadow allocation can fail after a successful DXR bake.
        // Keep the unaffected effects active and leave saved choices intact.
        if (lightOptions&~supportedLighting(gpu.boardRenderer().lighting)) setLighting(false);
        return frame;
    }
    #include "highlight_render.inl"
    Capture mapSurface() {
        // Use a common square projection for texture baking, independent of window DPI or framing.
        const UINT extent=3072;
        gpu.resize(extent,extent);
        auto drawing=layoutBoard(float(extent),float(extent));
        float units=extent/240.f;
        drawing.transform=D2D1::Matrix3x2F(units,0,0,units,extent*.5f,extent*.5f);
        drawing.dpi=96;
        return gpu.frame(drawing,[](ID2D1DeviceContext*){},true);
    }

    HWND window;
    Graphics gpu;
    std::vector<Board> boards;
    Play play;
    CityView view;
    int selected = -1;
    float forcedWeather=-1;
    float split = 0;
    std::exception_ptr failure;

#include "controls.inl"
private:
    WINDOWPLACEMENT windowed{};
    LONG_PTR frameStyle=0;
    bool fullScreen=false;
    void toggleScreen() {
        endDrag();
        if (!fullScreen) {
            windowed.length=sizeof(windowed);
            if (!GetWindowPlacement(window,&windowed)) winrt::throw_last_error();
            if (!IsWindowVisible(window)) windowed.showCmd=SW_HIDE;
            MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
            if (!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)) winrt::throw_last_error();
            auto& r=monitor.rcMonitor;
            frameStyle=GetWindowLongPtrW(window,GWL_STYLE);
            if (IsZoomed(window)) ShowWindow(window,SW_RESTORE);
            // Keep the menu accessible. DXGI stays in the windowed swap-chain path.
            SetWindowLongPtrW(window,GWL_STYLE,(frameStyle&~LONG_PTR(WS_OVERLAPPEDWINDOW|WS_MAXIMIZE))|WS_POPUP);
            if (!SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,
                              SWP_FRAMECHANGED|SWP_NOACTIVATE)) winrt::throw_last_error();
        } else {
            SetWindowLongPtrW(window,GWL_STYLE,frameStyle&~LONG_PTR(WS_MAXIMIZE));
            if (!SetWindowPlacement(window,&windowed) ||
                !SetWindowPos(window,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER|SWP_FRAMECHANGED))
                winrt::throw_last_error();
        }
        fullScreen=!fullScreen;
        CheckMenuItem(GetMenu(window),borderless,MF_BYCOMMAND|(fullScreen?MF_CHECKED:MF_UNCHECKED));
        InvalidateRect(window,nullptr,FALSE);
    }
    HMENU cities{}, aaMenu{};
    HMENU lightMenu{},weatherMenu{},presetMenu{},hourMenu{};
    UINT lightOptions=0,weather=0,hour=0;
    bool lightsOn=true;
    void checkLighting() {
        auto& r=gpu.boardRenderer();
        auto& gi=r.lighting;
        const UINT allowed=supportedLighting(gi);
        const bool available[]={gi.supported(),true,r.waterAvailable(),r.finishAvailable(),true,
                                (allowed&SoftShadows)!=0,true,r.waterAvailable(),true};
        static_assert(std::size(available)==lightCount);
        for (UINT i=0;i<presetSamples.size();++i) {
            bool chosen=lightsOn && (lightOptions&~Dusk)==(presetEffects(i,true)&allowed) &&
                        r.samples()==availableSamples(r,presetSamples[i]);
            CheckMenuItem(presetMenu,firstPreset+i,MF_BYCOMMAND|(chosen?MF_CHECKED:MF_UNCHECKED));
        }
        CheckMenuRadioItem(hourMenu,firstHour,firstHour+3,firstHour+hour,MF_BYCOMMAND);
        CheckMenuRadioItem(weatherMenu,firstWeather,firstWeather+5,firstWeather+weather,MF_BYCOMMAND);
        for (UINT w=1;w<=5;++w)
            EnableMenuItem(weatherMenu,firstWeather+w,MF_BYCOMMAND|(available[w==1?2:3]?MF_ENABLED:MF_GRAYED));
        CheckMenuItem(lightMenu,lightingToggle,MF_BYCOMMAND|(lightsOn?MF_CHECKED:MF_UNCHECKED));
        if (!gi.supported()) ModifyMenuW(lightMenu,firstLight,MF_BYCOMMAND|MF_STRING|MF_GRAYED,firstLight,
            gi.disabled?L"DXR disabled at launch":gi.failure.empty()?L"DXR global illumination (requires DXR 1.1)":L"DXR unavailable (fallback active)");
        if (!gi.shadowFailure.empty()) ModifyMenuW(lightMenu,firstLight+5,MF_BYCOMMAND|MF_STRING|MF_GRAYED,
            firstLight+5,L"DXR soft shadows (fallback active)");
        for (UINT i=0;i<lightCount;++i) {
            CheckMenuItem(lightMenu,firstLight+i,MF_BYCOMMAND|((lightOptions&(1u<<i)) && available[i]?MF_CHECKED:MF_UNCHECKED));
            EnableMenuItem(lightMenu,firstLight+i,MF_BYCOMMAND|(available[i]?MF_ENABLED:MF_GRAYED));
        }
    }
    void saveLightMask() const {
        if (WritePrivateProfileStringW(L"Display",L"Lighting",std::to_wstring(lightOptions).c_str(),graphicsIni.c_str()))
            WritePrivateProfileStringW(L"Display",L"LightingVersion",L"1",graphicsIni.c_str());
    }
    void setLighting(bool save) {
        auto& r=gpu.boardRenderer();
        lightOptions&=supportedLighting(r.lighting);
        r.effects(lightsOn?lightOptions:0);
        checkLighting();
        if (save && !r.lighting.disabled) {
            std::error_code ec;
            fs::create_directories(graphicsIni.parent_path(),ec);
            saveLightMask();
            WritePrivateProfileStringW(L"Display",L"EffectsEnabled",lightsOn?L"1":L"0",graphicsIni.c_str());
            WritePrivateProfileStringW(L"Display",L"Hour",std::to_wstring(hour).c_str(),graphicsIni.c_str());
            WritePrivateProfileStringW(L"Display",L"Weather",std::to_wstring(weather).c_str(),graphicsIni.c_str());
        }
        if (save) InvalidateRect(window,nullptr,FALSE);
    }
    size_t current = 0;
    float scale = 0;
    int dragMode=0;
    POINT dragPoint{};
    std::vector<ComPtr<ID2D1PathGeometry>> shapes;
    ComPtr<ID2D1PathGeometry> harborBlocks, harborCrossings, harborPiers, harborDashes;
    fs::path mapArt, graphicsIni;
    float dpi = 96;
    int hovered = -1;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<IDWriteFactory> write;
    ComPtr<IDWriteTextFormat> title, heading, body, subtitleFont, tag, mono, cityTitle, counter;
    ComPtr<ID2D1Bitmap1> skyline;
    field::Enamel enamel;
    std::wstring skylineArt;
    ComPtr<IDWriteTextLayout> subtitleLayout;
    std::wstring subtitleText;
    float subtitleWidth=0;

    void drawSubtitle(ID2D1DeviceContext* ctx,float height) {
        const auto& line=play.subtitle();
        if (line.empty()) return;
        const float available=std::clamp(split-68.f,100.f,724.f);
        if (!subtitleLayout || line!=subtitleText || subtitleWidth!=available) {
            subtitleWidth=available;
            subtitleText=line;
            check_hresult(write->CreateTextLayout(line.c_str(),UINT32(line.size()),subtitleFont.Get(),available,
                                                 256.f,subtitleLayout.ReleaseAndGetAddressOf()));
        }
        DWRITE_TEXT_METRICS metrics{};
        check_hresult(subtitleLayout->GetMetrics(&metrics));
        float bottom=height-(play.game?49.f:32.f);
        if (play.watchingFilm()) {
            const float filmWidth=std::min({split-44,(height-116)*16/9,1920.f});
            bottom=(height+filmWidth*9/16)*.5f-13;
        }
        const float y=bottom-metrics.height-9;
        const float x=(split-metrics.width)*.5f;
        ctx->SetTransform(D2D1::Matrix3x2F::Identity());
        brush->SetColor(D2D1::ColorF(0x061119,.95f));
        ctx->FillRoundedRectangle(D2D1::RoundedRect({x-15,y-9,split-x+15,bottom},6,6),brush.Get());
        brush->SetColor(D2D1::ColorF(0xf7fbfb));
        ctx->DrawTextLayout({(split-available)*.5f,y},subtitleLayout.Get(),brush.Get());
    }

    void checkAA() {
        auto mode=std::find(sampleCounts.begin(),sampleCounts.end(),gpu.boardRenderer().samples());
        CheckMenuRadioItem(aaMenu,firstAA,firstAA+UINT(sampleCounts.size())-1,
                           firstAA+UINT(mode-sampleCounts.begin()),MF_BYCOMMAND);
    }
    BoardDrawing layoutBoard(float w,float h) {
        const auto& b = board();
        split = w - std::clamp(w * (play.game ? .31f : .26f), play.game ? 310.f : 292.f, play.game ? 395.f : 340.f);
        split=std::round(pixels(split))/pixels(1);
        if (play.photoAt) split=w;
        const float top = play.photoAt?0.f:92.f, bottom = play.photoAt?h:h - (play.game ? 48.f : 41.f);
        view.speed=play.cameraRate()/.64f;
        auto& battle=play.fieldBattle;
        if (play.turnOverview && play.game) {
            play.turnOverview=false;
            selected=hovered=-1;keyFocus=false;play.focus=-1;
            // Preserve the wide, immediate reset at setup and local handoff.
            // During a live turn change, glide out of the last district.
            view.turnMap(!play.handoff && !play.fast && !play.reducedMotion &&
                         play.battleCamera && !play.game->orders().empty());
        }
        view.reducedMotion=play.reducedMotion || play.overlay() || play.watchingFilm() || commands.active();
        const auto sceneTime=view.captureClock?view.captureClock:play.photoAt?play.photoAt:FieldPlayback::nowMs();
        if (battle.requestCamera && !play.watchingFilm()) {
            battle.requestCamera=false;
            if (play.game && !play.reducedMotion && battle.action.active()) {
                view.frameClash(battle.action.district[0],battle.action.district[1],true);
                battle.following=true;
            }
        }
        if (battle.following) view.followTime(battle.time(sceneTime));
        else if (!battle.demo && (view.tracking() || play.landingSite<0)) view.endPreview(true,true);
        view.tour=play.picking() && play.landingSite<0 && !dragMode;
        const bool sky=(lightOptions&PostProcessing) && gpu.boardRenderer().finishAvailable();
        bool rain=weather>=2 && weather<=4 && sky;
        bool water=weather && (lightOptions&Reflections) && gpu.boardRenderer().waterAvailable();
        view.weatherMoving=lightsOn && (water || rain || (sky && (weather==5 || hour==3)));
        if (play.picking() || play.exchanging()) view.layout(0,0,w,h,play.game.get());
        else view.layout(0,top,split,bottom,play.game.get());
        scale=view.scale;
        BoardDrawing drawing{D2D1::ColorF(background),view.transform,dpi,{}};
        std::vector<D2D1_COLOR_F> colors;
        colors.reserve(shapes.size());
        auto& layers=drawing.layers;
        layers.reserve(2*shapes.size()+8);
        if (!b.art.empty()) layers.push_back({nullptr,D2D1::ColorF(0xffffff,.72f),0,MapImage::Background});
        for (size_t i=0;i<shapes.size();++i) {
            unsigned color=!play.photoAt && int(i)==selected ? selectedFill : palette[b.districts[i].region % palette.size()];
            if (play.game) color=play.game->visible(int(i))?play.game->color(play.game->cells[i].owner):0x425157;
            layers.push_back({shapes[i].Get(),D2D1::ColorF(color)});
            colors.push_back(D2D1::ColorF(color));
        }
        if (!b.art.empty()) layers.push_back({nullptr,D2D1::ColorF(0xffffff,.76f),0,MapImage::Streets});
        for (size_t i=0;i<shapes.size();++i)
            layers.push_back({shapes[i].Get(),drawing.background,(view.enabled?2.85f:1.65f)/scale,MapImage::None,
                              view.enabled?&b.districts[i].contours:nullptr});
        if (harborBlocks) {
            layers.push_back({harborBlocks.Get(),D2D1::ColorF(0x112731,.25f)});
            layers.push_back({harborBlocks.Get(),D2D1::ColorF(0xd7dfd9,.26f),.34f});
            layers.push_back({harborPiers.Get(),D2D1::ColorF(0x8fa099),.75f});
            layers.push_back({harborCrossings.Get(),D2D1::ColorF(0x213e49),1.8f});
            layers.push_back({harborCrossings.Get(),D2D1::ColorF(0xcbcbb4),.72f});
            layers.push_back({harborDashes.Get(),D2D1::ColorF(0xc9d9d4),.48f});
        }
        drawing.city=view.frame(colors,play.game.get());
        if (drawing.city.count && lightsOn && sky) {
            drawing.city.climate=weather==4 && view.reducedMotion?3:weather;
            drawing.city.dayCycle=hour==3 && view.reducedMotion?0:hour;
        }
        if (drawing.city.count && view.weatherMoving) {
            drawing.city.waterTime=view.reducedMotion?0.f:
                (forcedWeather>=0?forcedWeather:float(sceneTime%3600000)*.001f);
            drawing.city.rain=rain?(weather==2?.43f:1.f):0.f;
        }
        play.sampleLanding(drawing.city);
        if (drawing.city.count && (play.game || play.fieldBattle.demo)) {
            auto& field=drawing.city.field;
            play.fieldBattle.sample(field,sceneTime);
            if (play.game && play.game->settings.fog) {
                for (auto& stain:field.stains)
                    if (stain.count && !play.game->visible(stain.district)) stain={};
            }
            if (!view.reducedMotion && (field.action.active() || scale>9.f)) {
                if (field.action.active()) field.embers=field.time;
                else if (std::any_of(field.ruin.sites.begin(),field.ruin.sites.end(),[](auto& site){return site.strikes!=0;}))
                    field.embers=float((sceneTime%3600000)/66)*.066f;
            }
            if (play.fieldBattle.demo) {
                const auto& demo=play.fieldBattle.action;
                drawing.city.field.ruin.record(demo);
                for (int i=0;i<2;i++) {
                    int index=demo.district[i];
                    drawing.city.field.troops[index]=demo.strength[i]-demo.lost[i];
                    drawing.city.sites[index].tint=D2D1::ColorF(demo.color[i]);
                }
            }
        }
        play.positionAudio(view.markers,{0,top,split,bottom});
        // Stable material colors keep selection and garrison changes out of the light cache.
        for (UINT i=0;i<drawing.city.count;++i)
            drawing.city.sites[i].material=palette[b.districts[i].region%palette.size()];
        return drawing;
    }
    #include "field_map.inl"
    void drawOverlay(ID2D1DeviceContext* ctx, float w,float h) {
        adviceRect={};
        mapTools.clear();
        if (!brush) check_hresult(ctx->CreateSolidColorBrush(D2D1::ColorF(paper), &brush));
        if (play.reportOpen) {
            play.drawReport(ctx,brush.Get(),title.Get(),heading.Get(),body.Get(),w,h);
            return;
        }
        if (play.overlay()) {
            play.drawCampaign(ctx,brush.Get(),title.Get(),heading.Get(),body.Get(),w,h);
            return;
        }
        if (play.picking()) {
            play.drawRoster(ctx,brush.Get(),title.Get(),heading.Get(),body.Get(),w,h);
            return;
        }
        if (play.exchanging()) {
            play.drawExchange(ctx,brush.Get(),title.Get(),heading.Get(),body.Get(),w,h,gpu.boardRenderer().city());
            return;
        }
        auto ink = [&](unsigned rgb) {
            brush->SetColor(D2D1::ColorF(rgb));
            return brush.Get();
        };
        auto text = [&](const std::wstring& str, IDWriteTextFormat* style, D2D1_RECT_F rect, unsigned rgb) {
            ctx->DrawText(str.c_str(), static_cast<UINT32>(str.size()), style, rect, ink(rgb), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        };
        const auto& b=board();
        auto facts = std::to_wstring(b.districts.size()) + L" districts   ·   " +
                     std::to_wstring(b.routes.size()) + L" trade routes";
        if (b.experimental) facts += L"   ·   Experimental";
        if (play.game && split>510) facts+=L"   ·   "+std::wstring(difficultyName(play.game->settings.difficulty))+L" AI";
        if (hovered>=0) {
            const auto& district=b.districts[hovered];
            facts=district.name+L"  ·  "+b.regions[district.region].name;
            if (play.game && !play.game->visible(hovered)) facts+=L"   ·   Beyond sight";
            else if (play.game) {
                auto& g=*play.game;
                if (g.settings.extended()) facts+=L"  ·  "+g.sideName(g.cells[hovered].owner);
                if (g.cells[hovered].owner>=0) facts+=L"  ·  "+std::to_wstring(g.cells[hovered].troops)+
                    (g.cells[hovered].troops==1?L" troop":L" troops");
                if(g.cells[hovered].facility!=Facility::None) facts+=L"  ·  "+std::wstring(facilityName(g.cells[hovered].facility));
            }
        }
        const auto& combat=play.fieldBattle;
        if (combat.action.active() && view.enabled && !play.watchingFilm()) {
            auto& clash=combat.action;
            float elapsed=combat.time(FieldPlayback::nowMs());
            if (elapsed>=.9f && clash.critical && elapsed<1.65f)
                facts=L"CRITICAL HIT    /    "+b.districts[clash.district[0]].name+L"    →    "+b.districts[clash.district[1]].name;
            else if (combat.demo || combat.following) {
                facts=b.districts[clash.district[0]].name+L"   "+std::to_wstring(clash.strength[0])+L"   →   "+
                      b.districts[clash.district[1]].name+L"   "+std::to_wstring(clash.strength[1]);
                if (elapsed<.9f && clash.runners()) facts+=L"    /    1 charging";
                else if (elapsed>=1.65f) {
                    const int losses=clash.lost[0]+clash.lost[1];
                    facts+=L"    /    "+std::to_wstring(losses)+(losses==1?L" casualty":L" casualties");
                }
            }
        }
        if (play.game && !play.tape && !combat.action.active() && !play.handoff && !play.watchingFilm()) {
            if (play.padInput && split<818 && (hovered<0 || play.focus>=0) && !play.aiTurn())
                facts=play.focus>=0?L"D-pad   Actions     A   Confirm     B   Back     X   Map":
                    L"D-pad   Move     A   Select     X   Actions     RB   IRIS";
            else if (hovered<0 && view.wideMap())
                facts=play.padInput?L"3D OVERVIEW     /     D-pad to move     /     A to select     /     RB for advice":
                    L"3D OVERVIEW     /     Select a district to zoom in";
        }
        consoleBar(ctx,h,facts);
        const D2D1_RECT_F mapClip{0,83,split,h-(play.game?39.f:33.f)};
        ctx->PushAxisAlignedClip(mapClip,D2D1_ANTIALIAS_MODE_ALIASED);
        ctx->SetTransform(view.transform);
        if (hovered>=0 && hovered!=selected) {
            ctx->DrawGeometry(shapes[hovered].Get(),ink(field::black),3.5f/scale);
            ctx->DrawGeometry(shapes[hovered].Get(),ink(0xb8f3d9),1.7f/scale);
        }
        if (play.game && play.source >= 0) {
            for (size_t i=0;i<shapes.size();++i) {
                if (play.targetHighlighted(int(i))) ctx->DrawGeometry(shapes[i].Get(),ink(0xd9ebe8),1.8f/scale);
            }
        } else if (!play.game && selected >= 0 && play.landingSite<0 && !play.fieldBattle.demo) {
            const auto& d = b.districts[selected];
            for (const auto& route : b.routes) {
                if (route.from != size_t(selected) && route.to != size_t(selected)) continue;
                ctx->DrawLine(route.start, route.end, ink(paper), 1.5f / scale);
            }
            ctx->DrawGeometry(shapes[selected].Get(), ink(paper), 2.15f / scale);
            if (!view.enabled) ctx->FillEllipse(D2D1::Ellipse(d.center, 3.5f / scale, 3.5f / scale), ink(background));
        }
        ctx->SetTransform(D2D1::Matrix3x2F::Identity());
        regionTags(ctx,h);
        if (play.game && !play.tape && play.source>=0 && hovered>=0 && play.targetHighlighted(hovered))
            showRoute(ctx,play.source,hovered);
        play.drawMarkers(ctx,brush.Get(),counter.Get(),view.markers,view.radii,mapClip,gpu.boardRenderer().city().population());
        const auto& hint=play.recommendation();
        field::Panel ui(ctx,brush.Get(),&play.paint);
        hintMarker(ui,hint,mapClip);
        if (keyFocus && play.focus<0 && play.game && hovered>=0 && size_t(hovered)<view.radii.size()) {
            auto center=view.markers[hovered];float r=view.radii[hovered]+5;
            ctx->DrawEllipse(D2D1::Ellipse(center,r,r),ink(0x000000),5);
            ctx->DrawEllipse(D2D1::Ellipse(center,r,r),ink(0xffef75),3);
        }
        ctx->PopAxisAlignedClip();
        if (play.game) actionBar(ui,h,hint);
        ui.gradient({split,0,w,h},play.contrast?field::black:0x202a23,play.contrast?field::black:0x111815);
        if (!play.contrast) enamel.paint(ctx,{split,0,w,h});
        ui.fill({split,0,split+9,h},field::black);
        ui.fill({split+1,0,split+8,h},0x374139);
        ui.fill({split+2,0,split+3,h},0x6d7666);
        for (float y:{15.f,h-16}) ui.bolt(split+4.5f,y);
        const float left=split+23,right=w-16;
        play.drawPanel(ctx,write.Get(),brush.Get(),heading.Get(),body.Get(),left,right,20,h-8,!play.game,hovered);
        if (play.game) {play.drawShow(ctx,brush.Get(),body.Get(),split,h);return;}
        if (play.library) return;
        float y=play.browseBottom+(h>655?14:6);
        ui.label(L"REGION BONUSES",heading.Get(),{left,y,right,y+24},paper);
        for (float x=left+160;x<right-3;x+=5) ui.line(x,y+7,x+2,y+13,field::seam,2);
        y+=30;
        const float row=h<640?23.f:h<730?25.f:29.f;
        const bool compactSelection=selected>=0 && y+row*b.regions.size()+210>h;
        for (size_t i=0;i<b.regions.size();++i) {
            if (compactSelection && b.districts[selected].region!=i) continue;
            const auto& region=b.regions[i];
            bool active=(hovered>=0 && b.districts[hovered].region==i) ||
                        (selected>=0 && b.districts[selected].region==i);
            if (active || i%2==0) ui.fill({left,y,right,y+row-1},active?0x445341:field::black,.5f);
            ui.fill({left,y+3,left+6,y+row-4},palette[i%palette.size()]);
            const float ty=y+std::floor((row-17)*.5f);
            ui.label(field::upper(region.name),tag.Get(),{left+16,ty,right-30,y+row},active?field::amber:paper);
            ui.label(L"+"+std::to_wstring(region.bonus),tag.Get(),{right-30,ty,right-6,y+row},field::mint,
                     DWRITE_TEXT_ALIGNMENT_TRAILING);
            y+=row;
        }
        y+=h>640?14:6;
        ui.line(left,y,right,y,field::seam);
        y+=h>640?13:6;
        const auto info=view.previewInfo(selected);
        if (selected < 0) {
            if (!info.empty()) {
                text(info,body.Get(),{left,y,right,y+24},selectedFill);
                y+=28;
            }
            if (h-y>135 && !b.art.empty()) {
                if (!skyline || skylineArt!=b.art) {
                    skyline=loadBitmap(ctx,mapArt/(L"pic"+b.art+L".png"));
                    skylineArt=b.art;
                }
                const float height=std::min(h-y-51,(right-left)*.55f);
                const auto size=skyline->GetSize();
                float half=std::min(size.width*.5f,size.height*.5f*(right-left)/height);
                const D2D1_RECT_F frame{left,y,right,y+height};
                ctx->DrawBitmap(skyline.Get(),frame,.91f,D2D1_INTERPOLATION_MODE_LINEAR,
                                {size.width*.5f-half,0,size.width*.5f+half,size.height});
                for (float rowY=y;rowY<frame.bottom;rowY+=3) ui.line(left,rowY,right,rowY,0,1,.26f);
                ui.fill({left+6,y+6,left+78,y+26},field::black,.86f);
                ui.disc(left+15,y+15,3,field::mint);
                ui.label(L"RECON",mono.Get(),{left+23,y+8,left+82,y+26},field::mint);
                ui.frame(frame,field::dim,9);
                y=frame.bottom+11;
            }
            ui.label(L"Select a district to see its connections.",body.Get(),{left,y,right,h-4},muted);
            return;
        }
        const auto& d = b.districts[selected];
        text(d.name, heading.Get(), {left, y, right, y + 52}, selectedFill);
        y += d.name.size()>20?52.f:29.f;
        if (!info.empty()) {
            text(info,body.Get(),{left,y,right,y+24},muted);
            y+=29;
        }
        text(L"CONNECTIONS",heading.Get(),{left,y,right,y+26},paper);
        y+=27;
        std::wstring names;
        for (const auto& edge : d.links) {
            if (!names.empty()) names+=h-y<d.links.size()*21?L"   ·   ":L"\n";
            names += b.districts[edge.to].name;
            if (edge.ghost) names += L"  (ghost)";
        }
        text(names, body.Get(), {left, y, right, h - 12}, muted);
    }
};

static LRESULT CALLBACK windowProc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<Viewer*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    try {
        if (msg == WM_DESTROY) { if (app) app->stopPad(); PostQuitMessage(0); return 0; }
        if (msg == WM_GETMINMAXINFO) {
            int dpi = GetDpiForWindow(window);
            if (!dpi) dpi = 96;
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {MulDiv(760,dpi,96),MulDiv(580,dpi,96)};
            return 0;
        }
        if (!app) return DefWindowProcW(window, msg, wp, lp);
        if (app->exportingHighlight) {
            if (msg==WM_CLOSE || (msg==WM_KEYDOWN && wp==VK_ESCAPE)) {app->cancelHighlight=true;return 0;}
            if (msg==WM_PAINT) {ValidateRect(window,nullptr);return 0;}
            if (msg==WM_TIMER || msg==WM_COMMAND || msg==WM_SIZE || msg==WM_DPICHANGED ||
                msg==WM_SYSCOMMAND || (msg>=WM_KEYFIRST && msg<=WM_KEYLAST) ||
                (msg>=WM_MOUSEFIRST && msg<=WM_MOUSELAST)) return 0;
            return DefWindowProcW(window,msg,wp,lp);
        }
        switch (msg) {
        case WM_ACTIVATEAPP:if (!wp) app->stopPad();break;
        case WM_ENTERMENULOOP:app->stopPad();app->commands.close();app->menuOpen=true;return 0;
        case WM_EXITMENULOOP:app->menuOpen=false;return 0;
        case WM_COMMAND:
            if (LOWORD(wp)==photoCamera) {app->togglePhoto();return 0;}
            if (app->play.photoAt) return 0;
            if (app->play.reportOpen && LOWORD(wp)!=statistics) return 0;
            if (app->access(LOWORD(wp))) return 0;
            if (app->play.overlay() && LOWORD(wp)!=borderless && LOWORD(wp)!=leaveMatch &&
                LOWORD(wp)!=writeSave && LOWORD(wp)!=writeNamed && LOWORD(wp)<campaignOpen) return 0;
            if (app->viewCommand(LOWORD(wp))) return 0;
            if (LOWORD(wp)>=firstAA && LOWORD(wp)<firstAA+sampleCounts.size()) {
                app->antiAliasing(sampleCounts[LOWORD(wp)-firstAA]);
                return 0;
            }
            if (LOWORD(wp)==resumeSave || LOWORD(wp)==openNamed || LOWORD(wp)==resumeAuto) {
                app->resume(LOWORD(wp));return 0;
            }
            if (app->play.command(LOWORD(wp),app->board())) return 0;
            if (LOWORD(wp) >= firstCity && LOWORD(wp) < firstCity + app->boards.size())
                app->choose(LOWORD(wp) - firstCity);
            return 0;
        case WM_TIMER:
            // Modal dialogs pump messages. A film ending inside the picker can restart the AI timer.
            if ((wp==playTimer || wp==18 || wp==22) && (app->play.photoAt || app->play.reportOpen || app->commands.active() || app->menuOpen || !IsWindowEnabled(window))) return 0;
            if (wp==18) {app->play.replayTick();return 0;}
            if (wp==19) {app->pollPad();return 0;}
            if (wp==22) {app->play.pollExtras();return 0;}
            if (wp==21) {app->play.pollAudio();return 0;}
            if (wp==20) {KillTimer(window,20);InvalidateRect(window,nullptr,FALSE);return 0;}
            if (wp == playTimer) app->play.tick();
            else if (wp == scoreTimer) app->play.scoreTick();
            else if (wp == motionTimer && (!app->scenePending || !IsWindowEnabled(window))) app->play.animate();
            else if (wp == subtitleTimer) {KillTimer(window,subtitleTimer);InvalidateRect(window,nullptr,FALSE);}
            else if (wp==cityTimer && !app->scenePending && !IsIconic(window)) InvalidateRect(window,nullptr,FALSE);
            return 0;
        case WM_MOUSEWHEEL:
            app->inputMode(false);
            if (app->commands.active()) {app->menuKey(GET_WHEEL_DELTA_WPARAM(wp)>0?VK_UP:VK_DOWN);return 0;}
            if (!app->play.overlay()) app->scroll({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)},GET_WHEEL_DELTA_WPARAM(wp)/120.f);return 0;
        case WM_MBUTTONDOWN:case WM_RBUTTONDOWN:
            if (app->commands.active() || app->play.overlay()) return 0;
            app->startDrag(GET_X_LPARAM(lp),GET_Y_LPARAM(lp),msg==WM_RBUTTONDOWN);return 0;
        case WM_MBUTTONUP:case WM_RBUTTONUP:case WM_CAPTURECHANGED:
            app->endDrag();return 0;
        case WM_LBUTTONDOWN: app->click(float(GET_X_LPARAM(lp)), float(GET_Y_LPARAM(lp))); return 0;
        case WM_MOUSEMOVE: {
            if (app->commands.active() || app->play.overlay()) return 0;
            app->inputMode(false);
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0}; TrackMouseEvent(&track);
            app->hover(float(GET_X_LPARAM(lp)),float(GET_Y_LPARAM(lp))); return 0;
        }
        case WM_MOUSELEAVE: app->hover(-1,-1); return 0;
        case WM_SYSKEYDOWN:
            if (wp==VK_RETURN && (lp&(1LL<<29))) {
                if (!(lp&(1LL<<30))) app->viewCommand(borderless);
                return 0;
            }
            break;
        case WM_KEYDOWN:
            app->inputMode(false);
            if ((lp&(1LL<<30)) && (wp==VK_F2 || wp==VK_F3 || wp==VK_RETURN || wp==VK_ESCAPE || (wp>='A' && wp<='Z'))) return 0;
            if ((wp==VK_F6 || wp==VK_F4 || wp==VK_F12) && (lp&(1LL<<30))) return 0;
            if (app->play.photoAt) {app->photoKey(UINT(wp));return 0;}
            if (app->play.reportOpen) {
                if (wp==VK_ESCAPE || wp==VK_F4 || wp==VK_RETURN) app->play.command(statistics,app->board());
                return 0;
            }
            if (app->menuKey(UINT(wp))) return 0;
            if (app->remap(wp)) return 0;
            if (wp==VK_F6) {app->togglePhoto();return 0;}
            if (wp==VK_F4) {app->play.command(statistics,app->board());return 0;}
            if (app->play.rosterKey(UINT(wp),app->board())) return 0;
            if (app->modifier(VK_CONTROL) && (wp=='S' || wp=='O')) {
                if (wp=='S') app->play.command(app->modifier(VK_SHIFT)?writeNamed:writeSave,app->board());
                else if (!app->play.overlay()) app->resume(app->modifier(VK_SHIFT)?openNamed:resumeSave);
                return 0;
            }
            if (app->modifier(VK_CONTROL) && wp=='Z') {app->play.command(cancelTarget,app->board());return 0;}
            if (wp==VK_RETURN && (lp&(1LL<<30))) return 0;
            if (!app->modifier(VK_CONTROL) && app->actionKey(UINT(wp))) return 0;
            if (wp!=VK_F11 && (wp=='P' || wp=='N' || app->play.overlay() || app->play.handoff)) {
                if (!(lp & (1LL<<30)) && app->play.campaignKey(UINT(wp),app->board())) return 0;
                if (app->play.overlay() || app->play.handoff || wp=='P' || wp=='N') return 0;
            }
            if (wp=='C' && !(lp & (1LL<<30))) {app->play.command(rosterOpen,app->board());return 0;}
            if (wp==VK_F11) {if (!(lp&(1LL<<30))) app->viewCommand(borderless);return 0;}
            if (wp=='L') {app->viewCommand(lightingToggle);return 0;}
            if (wp=='H') {app->viewCommand(irisHelp);return 0;}
            if (wp=='D' && !(lp & (1LL<<30))) {app->viewCommand(previewLanding);return 0;}
            if (wp=='Y' && !(lp & (1LL<<30))) {app->viewCommand(previewRelay);return 0;}
            if (wp=='U') {app->viewCommand(previewFlyover);return 0;}
            if (wp=='G') {app->viewCommand(tacticalAdvice);return 0;}
            if (wp==VK_TAB) {app->viewCommand(nextPreview,app->modifier(VK_SHIFT)?-1:1);return 0;}
            if (wp=='V' || wp==VK_HOME || wp=='T' || wp=='Z' || wp==VK_ADD || wp==VK_OEM_PLUS ||
                wp==VK_SUBTRACT || wp==VK_OEM_MINUS) {
                app->viewCommand(wp=='V'?toggle3D:wp==VK_HOME?fitCity:wp=='T'?topDown:wp=='Z'?focusSite:
                                 (wp==VK_ADD || wp==VK_OEM_PLUS)?zoomIn:zoomOut);
                return 0;
            }

            if (wp == VK_LEFT || wp == VK_RIGHT) app->cycle(wp == VK_LEFT ? -1 : 1);
            if ((wp == 'F' || wp == VK_SPACE) && !(lp & (1LL<<30))) app->play.command(fastForward,app->board());
            if (wp=='R' && !(lp & (1LL<<30))) app->play.command(aiRecap,app->board());
            if (wp == VK_RETURN && !(lp&(1LL<<30))) app->play.command(nextPhase,app->board());
            if (wp == 'A') app->play.command(commanderPower,app->board());
            if (wp == 'I') app->play.command(commanderInfo,app->board());
            if (wp == VK_ESCAPE) app->play.command(cancelTarget,app->board());
            return 0;
        case WM_CLOSE:
            if (app->play.photoAt) app->togglePhoto();
            if (app->play.confirmLeave()) DestroyWindow(window);
            return 0;
        case WM_DPICHANGED: {
            app->displayDpi(LOWORD(wp));
            auto rect=reinterpret_cast<RECT*>(lp);
            SetWindowPos(window,nullptr,rect->left,rect->top,rect->right-rect->left,rect->bottom-rect->top,
                         SWP_NOZORDER|SWP_NOACTIVATE);
            return 0;
        }
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) app->resize(LOWORD(lp), HIWORD(lp));
            else {app->motionPriority.update(false);app->play.finishFrame(false);}
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            BeginPaint(window, &paint);
            EndPaint(window, &paint);
            if (!IsIconic(window)) {
                app->paintLimited();
                if (!app->isolated) app->queueScene();
            }
            return 0;
        }
        }
    } catch (...) {
        app->failure = std::current_exception();
        PostQuitMessage(1);
        return 0;
    }
    return DefWindowProcW(window, msg, wp, lp);
}

static void writeBitmap(const fs::path& path, const Capture& frame) {
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = frame.width;
    info.biHeight = -static_cast<LONG>(frame.height);
    info.biPlanes = 1;
    info.biBitCount = 32;
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(frame.pixels.size() * 4);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&file), sizeof(file));
    out.write(reinterpret_cast<const char*>(&info), sizeof(info));
    out.write(reinterpret_cast<const char*>(frame.pixels.data()), static_cast<std::streamsize>(frame.pixels.size() * 4));
    if (!out) throw std::runtime_error("Could not write frame capture");
}

static void verifyAntiAliasing(Viewer& app, std::ostream& log, const fs::path& settings) {
    auto& renderer=app.gpu.boardRenderer();
    const UINT initial=renderer.samples();
    log << "Anti-aliasing at launch: " << initial << (initial>1 ? "x MSAA" : "x Direct2D") << ".\n";
    if (!renderer.lighting.disabled) {
        // The verifier owns an isolated settings path. Replay old combinations
        // before any 1.3 preference is saved, including a custom mask at dusk.
        auto legacy=[&](UINT mask,UINT aa) {
            if (!WritePrivateProfileStringW(L"Display",L"Lighting",std::to_wstring(mask).c_str(),settings.c_str()))
                throw std::runtime_error("Could not prepare lighting upgrade check");
            return loadLighting(settings,aa,true);
        };
        if (legacy(14,4)!=presetEffects(1,true) || legacy(31,8)!=(presetEffects(2,true)|Dusk) ||
            legacy(2,2)!=Occlusion || legacy(22,4)!=(Dusk|Occlusion|Reflections))
            throw std::runtime_error("Legacy presets or custom lighting options did not migrate");
        WritePrivateProfileStringW(L"Display",L"Lighting",nullptr,settings.c_str());
        log<<"Legacy presets, dusk and custom lighting preferences passed.\n";
    }

    // A white triangle on black exposes the resolved sample coverage directly.
    // Its shallow diagonal spans all subpixel offsets over several scanlines.
    ComPtr<ID2D1PathGeometry> triangle;
    ComPtr<ID2D1GeometrySink> sink;
    check_hresult(app.gpu.geometryFactory()->CreatePathGeometry(&triangle));
    check_hresult(triangle->Open(&sink));
    sink->BeginFigure({10,20},D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine({680,39});
    sink->AddLine({680,260});
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    check_hresult(sink->Close());
    BoardDrawing test{D2D1::ColorF(0x000000),D2D1::Matrix3x2F::Identity(),96.f,
                      {{triangle.Get(),D2D1::ColorF(0xffffff)}}};
    Capture standard;
    for(size_t i=0;i<sampleCounts.size();++i) {
        UINT count=sampleCounts[i];
        if (!renderer.supports(count)) {
            log << count << "x MSAA unavailable on this adapter.\n";
            continue;
        }
        SendMessageW(app.window,WM_COMMAND,firstAA+i,0);
        if (app.failure) std::rethrow_exception(app.failure);
        if (GetPrivateProfileIntW(L"Display",L"Samples",0,settings.c_str())!=count)
            throw std::runtime_error("Anti-aliasing preference did not persist");
        if (renderer.samples()!=count) {
            log << count << "x target allocation fell back to " << renderer.samples() << "x.\n";
            continue;
        }
        auto frame=app.render(true);
        if (count==1) { standard=std::move(frame); continue; }
        UINT panel=UINT(app.pixels(app.split))+2;
        size_t changed=0;
        for (size_t j=0;j<frame.pixels.size();++j) {
            if (frame.pixels[j]==standard.pixels[j]) continue;
            if (j%frame.width>=panel) throw std::runtime_error("Anti-aliasing changed a native UI pixel");
            ++changed;
        }
        if (changed<50) throw std::runtime_error("MSAA did not affect the textured board");
        auto probe=app.gpu.frame(test,[](ID2D1DeviceContext*) {},true);
        std::set<unsigned> levels;
        size_t partial=0;
        for (auto pixel:probe.pixels) {
            UINT gray=pixel&255;
            if (!gray || gray==255) continue;
            UINT covered=(gray*count+127)/255;
            if (!covered || covered==count || std::abs(int(gray*count)-int(255*covered))>int(count))
                throw std::runtime_error("Unexpected multisample resolve value");
            levels.insert(covered);
            ++partial;
        }
        if (levels.size()!=count-1 || partial<100) throw std::runtime_error("Incomplete edge coverage in GPU readback");
        log << count << "x MSAA resolved " << levels.size() << " of " << count-1
            << " expected intermediate shades across " << partial << " edge pixels. "
            << changed << " board pixels changed and the native panel matched exactly.\n";
    }
    if (renderer.samples()!=initial) app.antiAliasing(initial);
}

static size_t countChanges(const Capture& a,const Capture& b) {
    if (a.width!=b.width || a.height!=b.height) throw std::runtime_error("Capture dimensions differ");
    size_t changed=0;
    for (size_t i=0;i<a.pixels.size();++i) changed+=a.pixels[i]!=b.pixels[i];
    return changed;
}

// Independent geometry passes can round subpixel samples differently.
// Check both the number of affected pixels and the total RGB error.
static bool closeRedraw(const Capture& a,const Capture& b) {
    if (a.width!=b.width || a.height!=b.height || countChanges(a,b)>a.pixels.size()/1000) return false;
    size_t error=0;
    for (size_t i=0;i<a.pixels.size();++i) if (a.pixels[i]!=b.pixels[i]) {
        for (int shift:{0,8,16})
            error+=std::abs(int((a.pixels[i]>>shift)&255)-int((b.pixels[i]>>shift)&255));
    }
    return error<=a.pixels.size()/200;
}

static void verifyCities(Viewer& app,std::ostream& log,const fs::path& preview,const fs::path& settings,const GameRules& rules) {
    const auto original=app.gpu.boardRenderer().samples();
    auto command=[&](UINT id) {
        SendMessageW(app.window,WM_COMMAND,id,0);
        if (app.failure) std::rethrow_exception(app.failure);
    };
    auto snap=[&](const wchar_t* name,const Capture& frame){
        if (!preview.empty()) writeBitmap(preview.parent_path()/name,frame);
    };
    app.view.forcedKey=0;
    size_t tests=0;
    for (size_t index=0;index<app.boards.size();++index) {
        command(firstCity+UINT(index));
        auto flat=app.render(true);
        command(toggle3D);
        auto raised=app.render(true);
        app.gpu.boardRenderer().city().checkSites(log);
        auto& gi=app.gpu.boardRenderer().lighting;
        if (!gi.failure.empty()) throw std::runtime_error(gi.failure);
        if (!gi.shadowFailure.empty()) throw std::runtime_error(gi.shadowFailure);
        if (index==0) {
            if (gi.disabled) log << "DXR disabled at launch. Testing the raster fallback.\n";
            else log << "DXR tier " << (gi.tier/10) << "." << (gi.tier%10) << ". Default GI "
                << (gi.active()?"on":"off") << ".\n";
            log.flush();
        }
        if (gi.automatic() && (!gi.active() || gi.bouncePixels<500 || gi.occludedPixels<500))
            throw std::runtime_error("DXR returned an empty irradiance or occlusion map");
        log << winrt::to_string(app.board().name) << " light cache: " << gi.triangleCount << " triangles, "
            << (gi.active()?"DXR single bounce + AO":"contact AO") << ".\n";
        log.flush();
        if (countChanges(flat,raised)<10000 || app.render(true).pixels!=raised.pixels)
            throw std::runtime_error("City did not render consistently");
        if (app.board().art.empty()) snap(((app.board().name==L"Port Meridian"?L"port":app.board().cityKey())+L"-3d.bmp").c_str(),raised);
        if (app.board().art==L"London") snap(L"london-3d.bmp",raised);
        auto initialGeneration=gi.generation;
        for (int camera=0;camera<2;++camera) {
            if (camera) {app.view.drag(68,13,true);app.render();}
            for (size_t j=0;j<app.board().districts.size();++j) {
                auto center=app.board().districts[j].center;
                auto p=app.view.project(center),back=app.view.unproject(p);
                if (std::hypot(back.x-center.x,back.y-center.y)>.001f || app.hitDistrict(p.x,p.y)!=int(j))
                    throw std::runtime_error("3D projection or district selection failed in "+winrt::to_string(app.board().name));
                ++tests;
            }
        }
        if (gi.generation!=initialGeneration) throw std::runtime_error("Orbit rebuilt the world-space lighting");
        if (app.board().art==L"London") {
            auto& renderer=app.gpu.boardRenderer();
            const UINT originalFlags=renderer.effects();
            app.view.command(focusSite,20,false);
            app.view.drag(-28,92,true);
            app.render();
            app.view.drag(75,-58,false);
            auto enhanced=app.render(true);
            snap(L"river-3d.bmp",enhanced);
            if (gi.generation!=initialGeneration) throw std::runtime_error("Zoom invalidated light cache");
            auto compare=[&](const Capture& a,const Capture& b,const char* what) {
                int changes=0,strong=0;
                for (size_t i=0;i<a.pixels.size();++i) {
                    if (a.pixels[i]==b.pixels[i]) continue;
                    if (int(i%a.width)>=int(std::round(app.pixels(app.split))) || i/a.width<UINT(app.pixels(83)) ||
                        i/a.width>=a.height-UINT(app.pixels(23)))
                        throw std::runtime_error("Lighting changed UI pixels");
                    ++changes;
                    int delta=0;
                    for (int shift:{0,8,16})
                        delta+=std::abs(int((a.pixels[i]>>shift)&255)-int((b.pixels[i]>>shift)&255));
                    if (delta>12) ++strong;
                }
                if (changes<100 || strong<40) throw std::runtime_error(std::string(what)+" has no measurable contribution ("+
                    std::to_string(changes)+" pixels changed, "+std::to_string(strong)+" significant)");
            };
            SendMessageW(app.window,WM_KEYDOWN,'L',0);
            auto plain=app.render(true);
            snap(L"river-off-3d.bmp",plain);
            if (renderer.effects()!=0) throw std::runtime_error("Effects shortcut failed");
            compare(plain,enhanced,"Lighting");
            command(lightingToggle);
            if (renderer.effects()!=originalFlags || !closeRedraw(app.render(true),enhanced))
                throw std::runtime_error("Could not restore the lighting settings");
            auto options=[&](UINT flags) {
                for (UINT bit=0;bit<lightCount;++bit) if ((renderer.effects()^flags)&(1u<<bit)) command(firstLight+bit);
                if (renderer.effects()!=flags) throw std::runtime_error("An independent lighting switch changed another option");
                return app.render(true);
            };
            if (gi.supported()) {
                auto diffuse=options(GlobalLight);
                if (!gi.active()) throw std::runtime_error("DXR switch failed");
                compare(diffuse,plain,"Indirect light");
                snap(L"bounce-3d.bmp",diffuse);
                auto ao=options(GlobalLight|Occlusion);
                compare(ao,diffuse,"Ray traced AO");
                snap(L"indirect-3d.bmp",ao);
                log << "DXR diffuse bounce and occlusion independently changed the 3D city.\n";
            }
            auto fallback=options(Occlusion);
            if (gi.active() || gi.bouncePixels || !gi.occludedPixels)
                throw std::runtime_error("Raster contact fallback failed");
            compare(fallback,plain,"Contact AO");
            if (renderer.waterAvailable()) {
                auto reflection=options(Reflections);
                snap(L"water-3d.bmp",reflection);
                compare(reflection,plain,"Water reflections");
            }
            if (renderer.finishAvailable()) compare(options(PostProcessing),plain,"Post effects");
            auto evening=options(originalFlags|Dusk);
            compare(evening,enhanced,"Dusk lighting");
            snap(L"river-dusk-3d.bmp",evening);
            if (!gi.disabled && GetPrivateProfileIntW(L"Display",L"Lighting",0,settings.c_str())!=(originalFlags|Dusk))
                throw std::runtime_error("Lighting settings were not saved");
            auto restored=options(originalFlags);
            if (!closeRedraw(restored,enhanced)) throw std::runtime_error("Effect switches left stale lighting");
            UINT samples=renderer.samples();
            for (UINT preset=0;preset<=2;++preset) {
                command(firstPreset+preset);
                app.render();
                UINT requested=preset?4u:2u;
                while (requested>1 && !renderer.supports(requested)) requested/=2;
                UINT expected=Occlusion;
                if (preset) expected|=Reflections|PostProcessing|BlastLight;
                if (preset && gi.supported()) expected|=GlobalLight|SoftShadows;
                if (preset==2) expected|=WetStreets|CinematicLight;
                if (renderer.samples()!=requested || renderer.effects()!=expected)
                    throw std::runtime_error("Graphics preset or DXR fallback failed");
                if (!gi.disabled && (loadLighting(settings,requested,gi.automatic())!=expected ||
                    GetPrivateProfileIntW(L"Display",L"Samples",0,settings.c_str())!=requested))
                    throw std::runtime_error("Graphics preset did not survive a settings reload");
            }
            for (UINT bit=5;bit<lightCount;++bit) {
                const auto before=renderer.effects();
                command(firstLight+bit);
                UINT changed=bit==5 && !gi.supported()?0u:1u<<bit;
                if ((renderer.effects()^before)!=changed) throw std::runtime_error("Lighting feature toggle failed");
                command(firstLight+bit);
                if (renderer.effects()!=before) throw std::runtime_error("Lighting feature did not restore");
            }
            if (gi.disabled && GetPrivateProfileIntW(L"Display",L"LightingVersion",0,settings.c_str()))
                throw std::runtime_error("The DXR override changed saved lighting preferences");
            app.antiAliasing(samples);
            options(originalFlags|Dusk);
            if (renderer.waterAvailable() && renderer.finishAvailable()) {
                auto generation=gi.generation;
                app.forcedWeather=2.f;
                command(firstWeather+1);
                auto movingWater=app.render(true);
                compare(evening,movingWater,"Moving water");
                command(firstWeather+2);
                auto drizzle=app.render(true);
                compare(movingWater,drizzle,"Light rain");
                command(firstWeather+3);
                auto storm=app.render(true);
                snap(L"rain-3d.bmp",storm);
                compare(drizzle,storm,"Heavy rain");
                app.forcedWeather=2.125f;
                compare(storm,app.render(true),"Rain motion");
                app.forcedWeather=2.f;
                if (!closeRedraw(storm,app.render(true))) throw std::runtime_error("Weather clock did not rewind");
                command(firstWeather+4);
                auto thunder=app.render(true);
                compare(storm,thunder,"Thunderstorm");
                snap(L"thunderstorm-3d.bmp",thunder);
                command(firstWeather+5);
                auto mist=app.render(true);
                compare(thunder,mist,"Rolling fog");
                snap(L"fog-3d.bmp",mist);
                app.forcedWeather=16.f;
                compare(mist,app.render(true),"Fog motion");
                command(firstWeather+4);
                command(reduceMotion);
                auto still=app.render(true);
                app.forcedWeather=8.f;
                if (app.view.animated || !closeRedraw(still,app.render(true))) throw std::runtime_error("Reduced motion weather failed");
                command(reduceMotion);
                command(firstWeather);
                app.forcedWeather=-1;
                if (!closeRedraw(evening,app.render(true)) || generation!=gi.generation)
                    throw std::runtime_error("Weather reset or GI cache failed");
                command(firstHour+2);
                auto night=app.render(true);
                snap(L"night-3d.bmp",night);
                compare(evening,night,"Night");
                app.forcedWeather=0;command(firstHour+3);
                auto day=app.render(true);
                app.forcedWeather=45.f;
                auto dusk=app.render(true);
                compare(day,dusk,"Dynamic dusk");
                app.forcedWeather=90.f;
                compare(dusk,app.render(true),"Dynamic night");
                app.forcedWeather=-1;command(firstHour+1);
                log << "Moving water, two rain levels, thunderstorm, rolling fog, night and daylight cycle, clock rewind, motion freeze and unchanged UI and GI cache passed.\n";
            }
            options(originalFlags);
            log << "Performance, Quality and Cinematic chose supported MSAA and lighting paths. Independent soft shadows, explosion lighting, wet streets, detail and preference checks passed.\n";
            log << "Lighting shortcut, GPU readback, fallback contact AO, water reflections, dusk and finishing passes preserved the HUD.\n";
        }
        command(fitCity);
        // Capture the same live board at street scale, including per-city
        // rooflines. Verify that close inspection never rebuilds the light map.
        if (!preview.empty()) {
            auto generation=gi.generation;
            auto town=app.board().cityKey();
            app.resize(1920,1080);
            app.view.command(focusSite,town==L"London"?20:4,false);
            app.view.drag(39,88,true);
            app.render();
            for (int t=0;t<(app.board().art.empty()?1:4);++t) command(zoomIn);
            auto closeup=app.render(true);
            snap((town+L"-street-3d.bmp").c_str(),closeup);
            if (generation!=gi.generation || app.render(true).pixels!=closeup.pixels)
                throw std::runtime_error("Street view changed the light map or cached city");
            if (town==L"London") {
                for (int t=0;t<3;++t) command(zoomOut);
                app.render();
                app.view.drag(154,-95,false);
                snap(L"waterfront-3d.bmp",app.render(true));
            }
            app.resize(raised.width,raised.height);
            command(fitCity);
        }
        auto beforeLayout=app.render(true);
        std::vector<D2D1_COLOR_F> tints(app.board().districts.size(),D2D1::ColorF(paper));
        auto initialScene=app.view.frame(tints,nullptr);
        command(previewSites);
        auto models=app.render(true);
        if (!app.view.animated || countChanges(raised,models)<1000)
            throw std::runtime_error("No 3D site instances");
        command(clearLayout);
        auto cleared=app.render(true);
        auto finalScene=app.view.frame(tints,nullptr);
        if (app.view.hasLayout() || app.view.animated || std::memcmp(&initialScene,&finalScene,sizeof(CityFrame))!=0 ||
            !closeRedraw(beforeLayout,cleared) ||
            app.render(true).pixels!=cleared.pixels) {
            snap(L"start-3d.bmp",beforeLayout);snap(L"clear-3d.bmp",cleared);snap(L"placed-3d.bmp",models);
            throw std::runtime_error("3D layout did not clear on "+winrt::to_string(app.board().name)+
                                     " ("+std::to_string(countChanges(beforeLayout,cleared))+" changed pixels)");
        }
        command(toggle3D);
        if (app.render(true).pixels!=flat.pixels) throw std::runtime_error("2D restoration failed");
    }
    log << tests << " district projection and click checks passed across all 3D cities and two camera angles.\n";
    size_t london=0;
    while (london<app.boards.size() && app.boards[london].art!=L"London") ++london;
    command(firstCity+UINT(london));
    auto file=fs::path(settings.wstring()+L".layout.json");
    {std::ofstream out(file);out << R"({"city":"London","placements":[{"district":"KC_PADDINGTON","structure":"TownHall","yaw":12},{"district":"CA_BLOOMSBURY","structure":"BroadcastTower","yaw":-20}]})";}
    app.view.load(file);
    auto layout=app.render(true);
    snap(L"layout-3d.bmp",layout);
    for (const auto* invalid:{
        R"({"city":"London","placements":[{"district":"KC_PADDINGTON","structure":"MilitaryBase","scale":50}]})",
        R"({"city":"Paris","placements":[]})",
        R"({"city":"London","placements":[{"district":"KC_PADDINGTON","structure":"TownHall"},{"district":"KC_PADDINGTON","structure":"BroadcastTower"}]})"
    }) {
        {std::ofstream out(file);out<<invalid;}
        bool rejected=false;
        try {app.view.load(file);} catch (const std::exception&) {rejected=true;}
        if (!rejected || app.render(true).pixels!=layout.pixels) throw std::runtime_error("Invalid layout was applied");
    }
    fs::remove(file);
    command(nextPreview);
    int hall=app.selected;
    SendMessageW(app.window,WM_KEYDOWN,VK_TAB,0);
    int dish=app.selected;
    if (hall<0 || dish<0 || app.board().districts.at(hall).id!=L"KC_PADDINGTON" ||
        app.board().districts.at(dish).id!=L"CA_BLOOMSBURY" || app.view.nextSite(dish)!=hall ||
        app.view.nextSite(hall,-1)!=dish || app.view.previewInfo(dish).find(L"Broadcast tower")==std::wstring::npos)
        throw std::runtime_error("Layout navigation failed");
    Match test(app.board(),rules,Settings{});
    std::vector<D2D1_COLOR_F> tint(test.cells.size(),D2D1::ColorF(paper));
    test.cells[hall].hall=false;test.cells[hall].facility=Facility::None;
    test.cells[dish].hall=false;test.cells[dish].facility=Facility::Military;
    const auto empty=app.view.frame(tint,&test);
    if (empty.sites[hall].model || empty.sites[dish].model!=1 || empty.sites[dish].yaw!=0)
        throw std::runtime_error("Layout granted a structure or moved an unrelated model");
    test.cells[hall].hall=true;test.cells[dish].facility=Facility::Broadcast;
    auto state=test.fingerprint();
    const auto placed=app.view.frame(tint,&test);
    if (placed.sites[hall].model!=4 || std::abs(placed.sites[hall].yaw-.20943951f)>.0001f ||
        placed.sites[dish].model!=2 || std::abs(placed.sites[dish].yaw+.34906585f)>.0001f ||
        state!=test.fingerprint()) throw std::runtime_error("Matching structures did not follow the saved layout");
    log << "Layout navigation and match placement passed. Wrong city, duplicates and oversized models rejected.\n";
    for (UINT count:sampleCounts) if (app.gpu.boardRenderer().supports(count)) {
        app.antiAliasing(count);
        auto frame=app.render(true);
        if (app.gpu.boardRenderer().samples()!=count || frame.pixels!=app.render(true).pixels)
            throw std::runtime_error("3D AA mode failed");
    }
    app.antiAliasing(original);
    auto& districts=app.board().districts;
    auto tower=std::find_if(districts.begin(),districts.end(),[](auto& d){return d.id==L"CA_BLOOMSBURY";});
    app.selected=int(tower-districts.begin());
    command(focusSite);Sleep(CityView::focusMs+25);app.render();
    auto pin=app.view.project(tower->center);
    if (!app.view.zoomAt(pin.x,pin.y,2)) throw std::runtime_error("3D zoom failed");
    auto a=app.render(true);
    auto after=app.view.project(tower->center);
    if (std::hypot(pin.x-after.x,pin.y-after.y)>.01f) throw std::runtime_error("Zoom anchor drifted");
    app.view.forcedKey=52;
    auto b=app.render(true);
    if (countChanges(a,b)<12) throw std::runtime_error("Tower did not animate");
    if (app.gpu.boardRenderer().supportsRegionalClear()) {
        const auto& scene=app.gpu.boardRenderer().city();
        const float limit=app.pixels(scene.towerReach()*app.view.scale+5)+
            ((app.gpu.boardRenderer().effects()&Reflections)?app.pixels(8):0)+
            ((app.gpu.boardRenderer().effects()&PostProcessing)?app.pixels(10):0);
        for (size_t i=0;i<b.pixels.size();++i) if (a.pixels[i]!=b.pixels[i]) {
            if (std::abs(float(i%b.width)-app.pixels(after.x))>limit ||
                std::abs(float(i/b.width)-app.pixels(after.y))>limit)
                throw std::runtime_error("Tower motion changed a pixel outside its projected bounds");
        }
        app.gpu.boardRenderer().setSamples(original);
        auto fresh=app.render(true);
        if (!closeRedraw(b,fresh)) throw std::runtime_error("Regional tower update differs from a fresh frame");
        log << "Tower update preserved all pixels outside the animation bounds and matched a full redraw within tolerance.\n";
    }
    snap(L"tower-3d.bmp",b);
    command(voiceMenu);
    command(captionToggle);
    SendMessageW(app.window,WM_KEYDOWN,'H',0);
    if (app.play.subtitle().find(L"Every broadcast tower")!=0)
        throw std::runtime_error("IRIS did not describe the selected tower with voices off");
    auto captioned=app.render(true);
    if (countChanges(b,captioned)<1500) throw std::runtime_error("Subtitle did not render");
    snap(L"help-3d.bmp",captioned);
    command(captionToggle);command(voiceMenu+1);
    if (!app.play.subtitle().empty()) throw std::runtime_error("Subtitle did not clear");
    app.view.drag(58,29,false);app.render();
    auto moved=app.view.project(tower->center);
    if (std::abs(moved.x-pin.x-58)>.1f || std::abs(moved.y-pin.y-29)>.1f)
        throw std::runtime_error("Pan did not follow the pointer");
    log << "Map Studio layout, clearance rejection, all available AA modes, focus, zoom, pan and broadcast dish motion passed.\n";
    command(clearLayout);
    command(focusSite);Sleep(CityView::focusMs+25);
    auto emptySite=app.render(true);
    auto baked=app.gpu.boardRenderer().lighting.generation;
    SendMessageW(app.window,WM_KEYDOWN,'D',0);
    if (app.play.landingSite!=app.selected) throw std::runtime_error("Landing did not start at the selected district");
    app.play.forcedLanding=95.5f;
    auto arriving=app.render(true);
    app.play.forcedLanding=150;
    auto landed=app.render(true);
    snap(L"landing-3d.bmp",landed);
    snap(L"approach-3d.bmp",arriving);
    if (countChanges(arriving,landed)<600 || countChanges(emptySite,landed)<600)
        throw std::runtime_error("Dropship mesh or key interpolation failed");
    app.play.forcedLanding=249.5f;
    auto leaving=app.render(true);
    if (countChanges(landed,leaving)<600) throw std::runtime_error("Dropship did not depart");
    command(previewLanding);
    if (app.play.landingSite>=0 || !closeRedraw(emptySite,app.render(true)) ||
        baked!=app.gpu.boardRenderer().lighting.generation) throw std::runtime_error("Landing cleanup or cache failed");
    log << "Dropship preview, fractional approach and departure, 12-part landing, cancellation and stable city lighting passed.\n";
    SendMessageW(app.window,WM_KEYDOWN,'Y',0);
    if (app.play.actionModel!=CityFrame::Relay || app.play.landingSite!=app.selected) throw std::runtime_error("Relay preview failed");
    app.play.forcedLanding=1.5f;
    auto relayStart=app.render(true);
    app.play.forcedLanding=55.5f;
    auto relayMid=app.render(true);
    snap(L"relay-3d.bmp",relayMid);
    if (countChanges(relayStart,relayMid)<100 || countChanges(emptySite,relayMid)<400)
        throw std::runtime_error("Relay mesh or pose interpolation failed");
    command(previewRelay);
    if (app.play.landingSite>=0 || !closeRedraw(emptySite,app.render(true)) ||
        baked!=app.gpu.boardRenderer().lighting.generation) throw std::runtime_error("Relay cleanup or cache failed");
    command(fitCity);
    auto originalCamera=app.render(true);
    command(previewRelay);
    app.play.forcedLanding=153;
    app.render();
    if (app.play.landingSite>=0 || !closeRedraw(originalCamera,app.render(true))) throw std::runtime_error("Preview camera restoration failed");
    log << "Relay preview, fractional 10-part animation, cancellation, expiry and camera restoration passed.\n";
    command(previewFlyover);
    if (app.play.actionModel!=CityFrame::Flyover || app.play.landingSite!=app.selected) throw std::runtime_error("Flyover preview did not start");
    app.play.forcedLanding=67.25f;
    auto firstPass=app.render(true);
    app.play.forcedLanding=121.5f;
    auto passing=app.render(true);
    if (countChanges(firstPass,passing)<500) throw std::runtime_error("Static flyover");
    snap(L"flyover-3d.bmp",passing);
    app.play.forcedLanding=242.f;app.render();
    if (app.play.landingSite>=0 || baked!=app.gpu.boardRenderer().lighting.generation || !closeRedraw(originalCamera,app.render(true)))
        throw std::runtime_error("Flyover camera or indirect light changed");
    log<<"Flyover fractional poses, end of clip, camera and unchanged lighting passed.\n";
    for (UINT id:{previewWalker,previewCover,previewOrbital}) {
        UINT index=id-previewWalker;
        constexpr float still[]={249.75f,31.5f,53.5f};
        const wchar_t* names[]={L"walker-3d.bmp",L"cover-3d.bmp",L"orbital-3d.bmp"};
        command(id);
        if (app.play.landingSite!=app.selected || app.play.actionModel!=CityFrame::Walker+index)
            throw std::runtime_error("Commander preview did not start");
        app.play.forcedLanding=1.25f;
        auto arrival=app.render(true);
        app.play.forcedLanding=still[index];
        auto action=app.render(true);
        if (countChanges(arrival,action)<60 || !closeRedraw(action,app.render(true)))
            throw std::runtime_error("Missing or inconsistent commander motion "+std::to_string(index));
        snap(names[index],action);
        SendMessageW(app.window,WM_KEYDOWN,VK_ESCAPE,0);
        if (app.play.landingSite>=0 || !closeRedraw(originalCamera,app.render(true)))
            throw std::runtime_error("Commander cancellation did not restore the camera");
        command(id);
        app.play.forcedLanding=app.play.lastKey()+1;
        app.render();
        if (app.play.landingSite>=0 || baked!=app.gpu.boardRenderer().lighting.generation || !closeRedraw(originalCamera,app.render(true)))
            throw std::runtime_error("Commander sequence did not expire cleanly");
    }
    log<<"Weller, Brook and Brin animated with fractional poses. Repeated frames, skip, end, lighting and camera restoration passed.\n";
    app.view.forcedKey=-1;
    command(clearLayout);command(toggle3D);
    app.selected=-1;
}

static void verifyPlayControls(Viewer& app, std::ostream& log, const fs::path& preview) {
    auto command=[&](WPARAM id){
        SendMessageW(app.window,WM_COMMAND,id,0);
        if(app.failure) std::rethrow_exception(app.failure);
    };
    auto click=[&](size_t tile){
        auto p=app.screenPoint(app.board().districts[tile].center);
        if (!app.view.overMap(p.x/app.pixels(1),p.y/app.pixels(1))) {
            command(fitCity);app.render();
            p=app.screenPoint(app.board().districts[tile].center);
        }
        SendMessageW(app.window,WM_LBUTTONDOWN,0,MAKELPARAM(int(p.x),int(p.y)));
        if(app.failure) std::rethrow_exception(app.failure);
    };
    std::set<std::uint64_t> cards;
    for(int f=0;f<5;++f) for(int alt=0;alt<3;++alt) {
        command(factionMenu+f);command(commanderMenu+alt);
        auto frame=app.render(true);
        std::uint64_t hash=1469598103934665603ull;
        for(UINT y=UINT(app.pixels(22));y<UINT(app.pixels(80));++y)
            for(UINT x=UINT(app.pixels(app.split+25));x<UINT(app.pixels(app.split+82));++x) {
            hash ^= frame.pixels.at(size_t(y)*frame.width+x);hash*=1099511628211ull;
        }
        cards.insert(hash);
    }
    if(cards.size()!=15) throw std::runtime_error("Commander portraits did not render as fifteen distinct cards");
    command(commanderMenu+1);app.render();
    auto press=[&](UINT key) {SendMessageW(app.window,WM_KEYDOWN,key,0);if (app.failure) std::rethrow_exception(app.failure);};
    auto panel=[&](float x,float y) {
        SendMessageW(app.window,WM_LBUTTONDOWN,0,MAKELPARAM(int(app.pixels(app.split+x)),int(app.pixels(y))));
        if (app.failure) std::rethrow_exception(app.failure);
    };
    panel(43,40);
    if (!app.play.picking() || app.play.rosterChoice!=9) throw std::runtime_error("Portrait did not open the roster");
    press(VK_RIGHT);
    if (app.play.rosterChoice!=14) throw std::runtime_error("Third commander list unreachable");
    press(VK_RIGHT);press(VK_DOWN);
    if (app.play.rosterChoice!=0) throw std::runtime_error("Roster navigation failed");
    press(VK_ESCAPE);
    if (app.play.picking() || app.play.options.humanFaction!=4 || !app.play.options.newLeader)
        throw std::runtime_error("Roster cancellation changed setup");
    command(toggle3D);command(fitCity);
    press('C');app.render();
    // First leader in the vertical list. Resolve its client coordinates using
    // the live controls so this also exercises the scaling transform.
    press(VK_LEFT);app.render();
    bool clicked=false;
    for (float y=10;y<app.gpu.size().height && !clicked;y+=10)
        for (float x=10;x<app.gpu.size().width;x+=10)
            if (app.play.buttonAt({x/app.pixels(1),y/app.pixels(1)})==rosterSlot) {
                app.click(x,y);clicked=true;break;
            }
    if (!clicked) throw std::runtime_error("Leader list did not render");
    if (app.play.rosterChoice!=0 || !app.view.animated) throw std::runtime_error("Roster hit test or live preview failed");
    press(VK_RIGHT);press(VK_DOWN);press(VK_DOWN);
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"roster-3d.bmp",app.render(true));
    press(VK_RETURN);
    if (app.play.picking() || app.play.options.humanFaction!=2 || !app.play.options.newLeader)
        throw std::runtime_error("Roster confirmation failed");
    command(toggle3D);
    log << "Commander picker, live 3D preview, pointer, keyboard, cancel and confirm passed.\n";
    for (int level:{0,2,3,1}) {
        command(difficultyMenu+level);
        if (app.play.options.difficulty!=level) throw std::runtime_error("Difficulty menu did not change");
    }
    size_t london=0;while(london<app.boards.size() && app.boards[london].name!=L"London") ++london;
    command(firstCity+london);command(factionMenu+3);command(commanderMenu+1);command(countMenu+1);
    app.play.options.seed=8397;
    command(startMatch);
    auto& g=*app.play.game;
    app.play.scoreTick();
    if (app.play.hasMusic() && app.play.playingScore()!="Intro_Domination") throw std::runtime_error("Intro score missing");
    app.play.previewFilm(188);
    auto intro=app.render(true);
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"iris-preview.bmp",intro);
    app.play.previewFilm(263);
    if (app.render(true).pixels==intro.pixels) throw std::runtime_error("Cinematic frame did not change");
    command(cancelTarget);
    if (app.play.skipFilm()) throw std::runtime_error("Skip failed");
    log << "London IRIS sequence rendered and skipped via the match controls.\n";
    auto beforePresentation=g.fingerprint();
    for (UINT bus=0;bus<3;++bus) {
        for (UINT step=0;step<5;++step) {
            command(volumeMenu+5*bus+step);
            if (!bus && app.play.hasMusic() && app.play.playingScore()!=(step?"PhaseDraft":""))
                throw std::runtime_error("Draft music menu or mute failed");
        }
    }
    command(volumeMenu+2);
    log << "Menu volume steps and the welcome-to-draft score transition preserved the match.\n";
    command(captionToggle);
    command(irisHelp);
    if (app.play.subtitle().find(L"In the Draft Phase")!=0) throw std::runtime_error("Missing IRIS draft guidance");
    command(briefing);
    app.play.previewFilm(133);
    auto objective=app.render(true);
    if (app.play.subtitle().find(L"City governance")!=0) throw std::runtime_error("Missing mission captions");
    command(captionToggle);
    if (objective.pixels==intro.pixels) throw std::runtime_error("Mission briefing did not replace the welcome");
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"briefing-preview.bmp",objective);
    command(movieToggle);
    if (app.play.skipFilm()) throw std::runtime_error("Disabling cinematics left a movie active");
    command(movieToggle);
    for (UINT language=0;language<=6;++language) {
        command(voiceMenu+language);
        if (language) command(cityAdvice);
    }
    command(voiceMenu+1);
    command(soundToggle);command(soundToggle);
    command(feedToggle);command(feedToggle);
    command(diceToggle);command(diceToggle);
    if (g.fingerprint()!=beforePresentation) throw std::runtime_error("Presentation controls changed the match");
    log << "Mission briefing, voice menu, city advice, skip and presentation toggles preserved the match.\n";
    app.render();
    const auto stateBefore=g.fingerprint();
    const auto mode=app.gpu.boardRenderer().samples();
    command(firstAA);
    app.render();
    command(firstAA+size_t(std::find(sampleCounts.begin(),sampleCounts.end(),mode)-sampleCounts.begin()));
    app.render();
    if (g.fingerprint()!=stateBefore || app.gpu.boardRenderer().samples()!=mode)
        throw std::runtime_error("Switching anti-aliasing during a match changed game state or failed to restore the mode");
    log << "Live anti-aliasing switch preserved the match state.\n";
    RECT beforeWindow{},afterWindow{},monitorWindow{};
    GetWindowRect(app.window,&beforeWindow);
    SendMessageW(app.window,WM_KEYDOWN,VK_F11,0);
    if (app.failure) std::rethrow_exception(app.failure);
    GetWindowRect(app.window,&monitorWindow);
    MONITORINFO info{};info.cbSize=sizeof(info);
    if (!GetMonitorInfoW(MonitorFromWindow(app.window,MONITOR_DEFAULTTONEAREST),&info) ||
        !EqualRect(&monitorWindow,&info.rcMonitor) || !GetMenu(app.window) || IsWindowVisible(app.window))
        throw std::runtime_error("Borderless mode did not match the monitor");
    app.render();
    command(borderless);
    GetWindowRect(app.window,&afterWindow);
    if (!EqualRect(&beforeWindow,&afterWindow) || IsWindowVisible(app.window) || g.fingerprint()!=stateBefore)
        throw std::runtime_error("Window placement or game state changed on fullscreen exit");
    app.render();
    log << "F11 covered the monitor, retained menu access and restored the original window and match.\n";
    auto placeHall=[&](){
        while(g.pendingRegion>=0) {
            int region=g.pendingRegion;
            for(size_t i=0;i<g.cells.size() && g.pendingRegion==region;++i)
                if(app.board().districts[i].region==size_t(region)) click(i);
            if(g.pendingRegion==region)throw std::runtime_error("Town hall placement control failed");
        }
    };
    placeHall();
    {
        // A disposable copy gives the player funds for all three build controls.
        auto original=std::move(app.play.game);
        app.play.game=std::make_unique<Match>(*original);
        auto& trial=*app.play.game;
        trial.players[trial.current].stars=10;
        command(toggle3D);
        app.view.forcedKey=45;
        app.render();
        for (int type=1;type<=3;++type) {
            int district=0;
            while (district<int(trial.cells.size()) && !trial.mayBuild(district,Facility(type))) ++district;
            if (district>=int(trial.cells.size())) throw std::runtime_error("No available test site");
            command(buildMilitary+type-1);
            click(size_t(district));
            if (trial.cells[district].facility!=Facility(type)) throw std::runtime_error("3D construction click failed");
            app.render();
            auto p=app.view.markers[district];
            if (app.hitDistrict(p.x,p.y)!=district) throw std::runtime_error("3D marker selection failed");
        }
        auto before=trial.fingerprint();
        app.play.previewFilm(150);
        if (!preview.empty()) writeBitmap(preview.parent_path()/L"match-3d.bmp",app.render(true));
        auto options=app.gpu.boardRenderer().effects();
        auto generation=app.gpu.boardRenderer().lighting.generation;
        command(lightingToggle);app.render();
        if (app.gpu.boardRenderer().effects()!=0 || trial.fingerprint()!=before)
            throw std::runtime_error("Disabling lighting affected a match");
        command(lightingToggle);app.render();
        if (app.gpu.boardRenderer().effects()!=options || trial.fingerprint()!=before ||
            app.gpu.boardRenderer().lighting.generation!=generation)
            throw std::runtime_error("Restoring lighting changed the scene or a match");
        log << "Switching lighting during play reused the light cache and preserved the match.\n";
        command(fitCity);app.render();
        int focus=trial.players[trial.current].commander;
        float oldRadius=app.view.radii.at(focus);
        app.view.command(focusSite,focus,true);app.render();
        auto marker=app.view.markers.at(focus);
        if (app.view.radii.at(focus)<=oldRadius || app.hitDistrict(marker.x,marker.y)!=focus)
            throw std::runtime_error("Zoomed commander marker and input bounds diverged");
        log<<"Zoomed counters and district picking shared the same projected bounds.\n";
        command(topDown);app.render();
        command(fitCity);app.render();
        command(toggle3D);app.render();
        if (trial.fingerprint()!=before) throw std::runtime_error("Camera controls changed match rules");
        command(toggle3D);
        app.render();
        trial.phase=Phase::Attack;trial.pendingRegion=-1;trial.powerCharges=1;
        auto& brin=trial.players[trial.current];
        brin.faction=0;brin.alternate=false;
        auto expected=trial;
        if (!expected.apply({Order::ArmPower})) throw std::runtime_error("Invalid relay test position");
        command(commanderPower);
        if (app.play.actionModel!=CityFrame::Relay || app.play.landingSite!=brin.commander) throw std::runtime_error("Brin relay was not triggered");
        app.play.forcedLanding=74.3f;
        app.render();
        command(reduceMotion);
        app.render();
        if (app.play.landingSite>=0 || trial.fingerprint()!=expected.fingerprint())
            throw std::runtime_error("Relay presentation affected play");
        trial.armed=false;
        command(commanderPower);
        if (!trial.armed || app.play.landingSite>=0) throw std::runtime_error("Reduced motion failed to suppress automatic relay");
        command(reduceMotion);
        trial.armed=false;brin.faction=1;
        auto chen=trial;
        if (!chen.apply({Order::ArmPower})) throw std::runtime_error("Invalid flyover test position");
        command(commanderPower);app.play.forcedLanding=123.5f;app.render();
        if (app.play.actionModel!=CityFrame::Flyover || app.play.landingSite!=brin.commander ||
            trial.fingerprint()!=chen.fingerprint()) throw std::runtime_error("Chen flyover failed to preserve the match");
        for (int f:{3,4}) {
            app.play.stopLanding();trial.armed=false;brin.faction=f;
            auto test=trial;
            if (!test.apply({Order::ArmPower})) throw std::runtime_error("Invalid commander preview fixture");
            command(commanderPower);app.play.forcedLanding=26.5f;app.render();
            if (app.play.actionModel!=(f==3?CityFrame::Cover:CityFrame::Walker) || app.play.landingSite!=brin.commander ||
                trial.fingerprint()!=test.fingerprint()) throw std::runtime_error("Support preview changed game state");
        }
        app.play.stopLanding();command(toggle3D);
        log << "Difficulty selection, Brin relay and Chen flyover triggers, reduced motion and unchanged orders and dice passed.\n";
        app.view.forcedKey=-1;
        app.play.game=std::move(original);
        app.play.refresh();
        app.render();
        log << "Native 3D construction, marker selection, camera changes and return to 2D preserved the match.\n";
    }
    int border=-1,target=-1;
    for(int i=0;i<int(g.cells.size());++i) if(g.cells[i].owner==0) {
        for(auto e:app.board().districts[i].links) if(!e.ghost && g.cells[e.to].owner!=0) {
            if(border<0 || g.cells[i].troops>g.cells[border].troops) {border=i;target=int(e.to);}
        }
    }
    if(border<0) throw std::runtime_error("Human test found no frontier");
    for(int attempts=0;g.draft>0 && attempts<50;++attempts) click(border);
    if(g.draft) throw std::runtime_error("Human deployment controls failed");
    command(nextPhase);
    if(g.phase!=Phase::Attack)throw std::runtime_error("Attack phase control failed");
    click(border); command(commanderPower); int rolls=g.attackRolls;
    auto frozen=g.fingerprint();
    auto pointer=app.screenPoint(app.board().districts[target].center);
    app.hover(pointer.x,pointer.y);
    auto forecast=app.render(true);
    if (!app.play.forecastVisible) throw std::runtime_error("No combat forecast on a legal target");
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"forecast-3d.bmp",forecast);
    command(autoAttack);app.render();
    if (!app.play.forecastVisible || frozen!=g.fingerprint()) throw std::runtime_error("Forecast advanced the match");
    command(autoAttack);app.hover(-1,-1);
    log << "Hovering an attack target showed one-roll and auto-attack previews without consuming dice.\n";
    click(target);
    if(g.attackRolls!=rolls+1)throw std::runtime_error("Human attack did not roll combat dice");
    app.play.skipFilm();
    app.play.previewDice(312);
    auto rolling=app.render(true);
    app.play.previewDice(800);
    auto landed=app.render(true);
    if (rolling.pixels==landed.pixels) throw std::runtime_error("Dice did not animate");
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"dice-preview.bmp",landed);
    placeHall();
    app.play.skipFilm();
    if(!preview.empty()) writeBitmap(preview.parent_path()/L"match-preview.bmp",app.render(true));
    command(nextPhase);
    if(g.phase!=Phase::Fortify)throw std::runtime_error("Fortify phase control failed");
    command(nextPhase);
    if(!app.play.aiTurn())throw std::runtime_error("CPU turn did not start");
    auto before=g.fingerprint();
    auto original=std::move(app.play.game);
    std::string expected; std::wstring summary;
    std::vector<Command> trace;
    for (UINT speed=0;speed<=4;++speed) {
        app.play.skipFilm();
        app.play.game.reset();
        app.play.refresh();
        command(speedMenu+speed);
        app.play.game=std::make_unique<Match>(*original);
        app.play.refresh();
        if (app.play.playbackSpeed()!=speed || app.play.game->fingerprint()!=before)
            throw std::runtime_error("Playback speed not applied at AI handoff");
        if (speed==4) {
            SendMessageW(app.window,WM_KEYDOWN,VK_SPACE,0);
            if (app.play.fast) throw std::runtime_error("Instant mode could not be interrupted");
            SendMessageW(app.window,WM_KEYDOWN,'F',0);
            if (app.play.playbackSpeed()!=4) throw std::runtime_error("Lost instant mode preference");
        }
        for(int i=0;app.play.aiTurn() && i<5000;++i) {
            if (app.play.watchingFilm()) app.play.skipFilm();
            SendMessageW(app.window,WM_TIMER,playTimer,0);
            if(app.failure)std::rethrow_exception(app.failure);
            auto& encounter=app.play.fieldBattle;
            if (encounter.requestCamera && speed==0) {
                app.play.skipFilm();
                auto held=app.play.game->fingerprint();
                encounter.forced=.65f;app.render();
                if (!app.view.tracking() || !encounter.following) throw std::runtime_error("Missing AI battle camera");
                app.play.tick();
                if (app.play.game->fingerprint()!=held) throw std::runtime_error("AI cut its own battle short");
                encounter.forced=2.13f;app.play.animate();app.render();
            }
        }
        auto& outcome=*app.play.game;
        if(app.play.fast || app.play.aiTurn() || app.play.turnSummary().empty())
            throw std::runtime_error("AI recap or handoff failed");
        if(speed==0) {
            expected=outcome.fingerprint();
            trace=outcome.orders();
            summary=app.play.turnSummary();
        }
        auto same=[](const Command& a,const Command& b) {
            return a.order==b.order && a.from==b.from && a.to==b.to && a.amount==b.amount;
        };
        if (outcome.fingerprint()!=expected || app.play.turnSummary()!=summary ||
            !std::equal(trace.begin(),trace.end(),outcome.orders().begin(),outcome.orders().end(),same))
            throw std::runtime_error("AI playback changed orders, state, recap or dice");
    }
    app.play.skipFilm();
    command(speedMenu);
    app.play.game=std::move(original);
    app.play.refresh();
    log << "1x/2x/4x/8x/Instant matched " << trace.size()-g.orders().size()
        << " AI orders, state, dice stream and recap. Interrupt and resume passed.\n";
    SendMessageW(app.window,WM_KEYDOWN,'F',0);
    if(!app.play.fast || g.fingerprint()!=before)throw std::runtime_error("Fast-forward changed the simulation");
    for(int i=0;app.play.aiTurn() && i<5000;++i) {
        SendMessageW(app.window,WM_TIMER,playTimer,0);
        if(app.failure)std::rethrow_exception(app.failure);
    }
    if(app.play.aiTurn() || app.play.fast)throw std::runtime_error("Fast-forward did not stop at human input or victory");
    if(g.fingerprint()!=expected || app.play.turnSummary()!=summary) throw std::runtime_error("Keyboard playback diverged");
    auto saved=g.fingerprint();
    command(writeSave);
    app.play.game.reset();
    command(firstCity);
    command(resumeSave);
    if(!app.play.game || app.board().name!=L"London" || app.play.game->fingerprint()!=saved)
        throw std::runtime_error("Save and resume did not restore the matched city and state");
    if (app.play.game->winner<0) {
        app.play.game.reset();
        command(firstCity);
        command(resumeAuto);
        if (!app.play.game || app.board().name!=L"London" || app.play.game->fingerprint()!=saved)
            throw std::runtime_error("Automatic handoff checkpoint did not restore the human turn");
        log<<"Autosave at human handoff restored through the Match menu.\n";
    }
    log << "Rendered all fifteen commander cards. Human deployment, attack and turn handoff passed. "
        << "Real window timer fast-forward returned to normal at human input or victory.\n"
        << "Save and resume through the match menu restored the city, orders and dice state.\n";
    app.play.game.reset();app.play.refresh();
    press('P');
    if (!app.play.campaignPage || app.play.medals) throw std::runtime_error("New campaign did not start empty");
    auto campaignImage=app.render(true);
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"campaign-3d.bmp",campaignImage);
    std::set<std::uint64_t> screens;
    for (int i=0;i<missionCount;++i) {
        command(campaignSlot+i);
        auto frame=app.render(true);
        std::uint64_t hash=1;
        for (size_t j=0;j<frame.pixels.size();j+=17) hash=hash*1099511628211ull^frame.pixels[j];
        screens.insert(hash);
    }
    press(VK_RETURN);
    if (screens.size()!=missionCount || app.play.game || !app.play.campaignPage) throw std::runtime_error("Mission art or lock failed");
    app.play.options.seed=93091;
    press(VK_RIGHT);press('C');press(VK_RETURN);
    if (!app.play.game || app.play.game->settings.mission!=0 || app.play.game->players[0].faction!=missions[0].factions[1])
        throw std::runtime_error("Campaign launch or faction selection failed");
    app.play.previewFilm(380);Sleep(65);app.play.animate();
    app.play.previewFilm(410); // Longer than the London welcome. Must now be the three-hall objective.
    app.play.skipFilm();app.render();
    auto order=app.play.game->decide();
    int district=order.to;
    if (order.order==Order::Deploy) district=app.play.game->players[0].commander;
    if (district<0) throw std::runtime_error("Invalid mission opening");
    click(district);
    if (app.play.game->orders().empty()) throw std::runtime_error("Campaign did not accept district order");
    auto missionState=app.play.game->fingerprint();
    press('P');app.render();press(VK_ESCAPE);
    command(leaveMatch);
    if (!app.play.campaignPage || app.play.game) throw std::runtime_error("Campaign return failed");
    press('R');
    if (!app.play.game || app.play.game->fingerprint()!=missionState) throw std::runtime_error("Campaign checkpoint failed");
    auto& londonGame=*app.play.game;
    for (int i=0;i<50000 && londonGame.winner<0;++i)
        if (!londonGame.apply(londonGame.decide())) throw std::runtime_error("Campaign replay did not finish");
    command(writeSave);press('P');
    if (londonGame.winner!=londonGame.hero || app.play.medals!=londonGame.earnedMedals() || medalCount(app.play.medals)<2)
        throw std::runtime_error("London result did not unlock Shanghai");
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"objectives-3d.bmp",app.render(true));
    log<<"London welcome to objective transition and end-of-mission save passed. Medals earned in the UI run: "
       <<medalCount(app.play.medals)<<".\n";
    command(leaveMatch);
    auto banked=app.play.medals;
    app.play.medals=0;
    press(VK_ESCAPE);press('P');press(VK_RIGHT);press(VK_RETURN);
    if (!app.play.game || app.play.game->settings.mission!=1 || !app.play.aiTurn() || app.play.medals!=banked)
        throw std::runtime_error("Shanghai did not unlock after restoring the medal record");
    app.play.skipFilm();press('P');
    auto paused=app.play.game->fingerprint();
    SendMessageW(app.window,WM_TIMER,playTimer,0);
    if (!app.play.campaignPage || app.play.game->fingerprint()!=paused) throw std::runtime_error("AI ran while reading objectives");
    press(VK_ESCAPE);command(leaveMatch);press(VK_ESCAPE);command(resumeSave);
    app.play.options.seed=8397;
    if (!app.play.game || app.play.game->fingerprint()!=saved) throw std::runtime_error("Campaign changed the custom quick save");
    app.play.game.reset();app.play.refresh();
    command(seatsLocal+2);command(allocation+1);command(diplomacyChoice+1);
    press('C');press('2');command(rosterSlot+1);
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"local-3d.bmp",app.render(true));
    press(VK_RETURN);
    if (app.play.options.lineup()[1]!=1 || app.play.options.lineup()[0]!=8)
        throw std::runtime_error("Player two commander selection changed the first seat");
    press('C');press('3');command(rosterSlot+6);press(VK_RETURN);
    if (app.play.options.lineup()[2]!=6 || app.play.options.lineup()[1]!=0)
        throw std::runtime_error("Local faction swap failed");
    command(victoryChoice+1);command(finalChoice+2);
    command(startMatch);app.play.skipFilm();app.render();
    if (!app.play.game || app.play.game->phase!=Phase::Claim || !app.play.game->settings.conquest ||
        !app.play.game->settings.diplomacy || app.play.game->settings.finalRound!=15)
        throw std::runtime_error("Custom rules did not apply");
    click(0);
    if (!app.play.handoff || app.play.game->current!=1) throw std::runtime_error("Missing hot-seat handoff");
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"hotseat-3d.bmp",app.render(true));
    click(1);
    if (app.play.game->cells[1].owner!=-1) throw std::runtime_error("Handoff accepted a premature order");
    press(VK_RETURN);click(1);
    if (app.play.game->cells[1].owner!=1) throw std::runtime_error("Player two could not claim a district");
    press(VK_RETURN);
    for (size_t n=0;n<app.board().districts.size() && app.play.game->phase==Phase::Claim;++n) {
        command(autoPlace);if (app.play.handoff) press(VK_RETURN);
    }
    command(autoPlace);
    if (app.play.game->phase!=Phase::CommandPost) throw std::runtime_error("Auto-deploy skipped commander placement");
    click(0);
    if (!app.play.handoff || app.play.game->players[0].commander!=0)
        throw std::runtime_error("Manual commander placement failed");
    press(VK_RETURN);
    app.play.game.reset();app.play.refresh();
    command(resumeAuto);
    if (!app.play.game || !app.play.handoff || app.play.game->phase!=Phase::Placement ||
        app.play.game->players[0].commander!=0 || app.play.game->players[1].faction!=0 ||
        app.play.game->players[2].faction!=1 || !app.play.game->players[2].alternate)
        throw std::runtime_error("Hot-seat roster or handoff lost on resume");
    press(VK_RETURN);
    app.play.game.reset();app.play.refresh();
    press('C');press('2');command(rosterSlot+9);press(VK_RETURN);
    command(neutralCount+3);command(startMatch);app.play.skipFilm();app.render();
    auto& neutral=*app.play.game;
    if (neutral.phase!=Phase::Neutral || neutral.settings.humans!=2 || neutral.settings.manual)
        throw std::runtime_error("Two-player neutral setup failed");
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"neutral-3d.bmp",app.render(true));
    command(amountChoice);command(amountChoice);
    int tile=0;while (tile<int(neutral.cells.size()) && !neutral.mayAddNeutral(tile)) ++tile;
    if (tile==int(neutral.cells.size())) throw std::runtime_error("No neutral districts");
    click(tile);
    if (neutral.draft!=2 || neutral.neutralSide<0) throw std::runtime_error("Neutral click failed");
    command(amountChoice); // Restore the three-troop setting before the next match.
    press(VK_RETURN);
    if (neutral.phase!=Phase::Draft) throw std::runtime_error("Neutral deployment did not skip to draft");
    for (int i=0;i<1000 && !neutral.canOffer(1-neutral.current);++i)
        if (!neutral.apply(neutral.decide())) throw std::runtime_error("No eligible ceasefire turn");
    if (!neutral.canOffer(1-neutral.current)) throw std::runtime_error("Ceasefire never became available");
    auto opening=neutral.fingerprint();
    press('N');press(VK_RIGHT);press(VK_ESCAPE);
    if (app.play.pactsOpen || opening!=neutral.fingerprint()) throw std::runtime_error("Canceling altered the match");
    press('N');press(VK_RIGHT);press('1');
    if (!preview.empty()) writeBitmap(preview.parent_path()/L"ceasefire-3d.bmp",app.render(true));
    press(VK_RETURN);
    auto agreement=neutral.agreement(0,1);
    if (!agreement || app.play.pactsOpen || agreement->ends!=neutral.round+2 || agreement->stars!=1)
        throw std::runtime_error("Ceasefire selection failed");
    press('N');app.render();press(VK_RETURN);
    if (!app.play.pactsOpen || neutral.treaties.size()!=1) throw std::runtime_error("Duplicate ceasefire");
    press('N');
    log<<"Negotiations, cancel, two-round pledge, active agreement and duplicate prevention passed.\n";
    log<<"Twelve campaign pages, locked start, faction switch, mission orders, resume and custom save isolation passed.\n"
       <<"Local seat selection and swap, claim, auto-deploy, manual commander, handoff save and restore, neutral placement and skip passed.\n";
}

static void verify(Viewer& app, std::ostream& log, const fs::path& preview, const fs::path& settings,const GameRules& rules) {
    log << "Direct3D 12 adapter: " << winrt::to_string(app.gpu.adapter()) << "\n";
    verifyAntiAliasing(app,log,settings);
    verifyCities(app,log,preview,settings,rules);
    for (size_t i = 0; i < app.boards.size(); ++i) {
        if (app.view.enabled) app.viewCommand(toggle3D);
        SendMessageW(app.window, WM_COMMAND, firstCity + i, 0);
        if (app.failure) std::rethrow_exception(app.failure);
        if (&app.board() != &app.boards[i]) throw std::runtime_error("City selection failed");
        auto frame = app.render(true);
        std::array<size_t, palette.size()> fills{};
        for (UINT y = UINT(app.pixels(88)); y < frame.height; ++y) {
            for (UINT x = 0; x < UINT(app.pixels(app.split)); ++x) {
                auto rgb = frame.pixels[size_t(y) * frame.width + x] & 0xffffff;
                auto color = std::find(palette.begin(), palette.end(), rgb);
                if (color != palette.end()) ++fills[color - palette.begin()];
            }
        }
        if (*std::min_element(fills.begin(), fills.end()) < 100)
            throw std::runtime_error("Missing region in GPU board readback");
        for (const auto& d : app.board().districts) {
            auto p = app.screenPoint(d.center);
            SendMessageW(app.window, WM_LBUTTONDOWN, 0, MAKELPARAM(int(p.x), int(p.y)));
            if (app.failure) std::rethrow_exception(app.failure);
            if (app.selected >= 0 && &app.board().districts[app.selected] == &d) break;
            app.selected = -1;
        }
        if (app.selected < 0) throw std::runtime_error("No district accepted a map click");
        // Check the original palette in flat mode after testing the transition.
        // City lighting can change the exact RGB of the selected district.
        if (!app.view.enabled || !app.view.moving()) throw std::runtime_error("District press did not start a city flight");
        app.viewCommand(toggle3D);
        frame = app.render(true);
        size_t highlighted = 0;
        for (UINT y = UINT(app.pixels(88)); y < frame.height; ++y)
            for (UINT x = 0; x < UINT(app.pixels(app.split)); ++x)
                highlighted += (frame.pixels[size_t(y) * frame.width + x] & 0xffffff) == selectedFill;
        if (highlighted < 20) throw std::runtime_error("Selected district not present in GPU readback");
        if (!preview.empty() && app.board().name == L"London") writeBitmap(preview, frame);
        if (!preview.empty() && app.board().art.empty()) writeBitmap(preview.parent_path()/((app.board().name==L"Port Meridian"?L"meridian":app.board().cityKey())+L"-preview.bmp"),frame);
        log << winrt::to_string(app.board().name) << ": " << app.board().districts.size() << " districts, "
            << app.board().routes.size() << " trade routes, all " << fills.size()
            << " region fills verified in GPU readback. Click selected "
            << winrt::to_string(app.board().districts[app.selected].name) << "\n";
    }
    SendMessageW(app.window, WM_KEYDOWN, VK_RIGHT, 0);
    if (&app.board() != &app.boards.front()) throw std::runtime_error("Right arrow did not change city");
    SendMessageW(app.window, WM_KEYDOWN, VK_LEFT, 0);
    if (&app.board() != &app.boards.back()) throw std::runtime_error("Left arrow did not change city");
    if (!SetWindowPos(app.window, nullptr, 0, 0, 900, 660, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE))
        winrt::throw_last_error();
    if (app.failure) std::rethrow_exception(app.failure);
    auto resized = app.render(true);
    RECT area{};
    GetClientRect(app.window, &area);
    if (resized.width != static_cast<UINT>(area.right) || resized.height != static_cast<UINT>(area.bottom))
        throw std::runtime_error("Swap chain did not resize to the client area");
    log << "Keyboard city navigation and swap-chain resize passed.\n";
    if (app.view.enabled) app.viewCommand(toggle3D);
    app.displayDpi(192);
    app.resize(3840,2160);
    auto high=app.render(true);
    auto center=app.screenPoint(app.board().districts.front().center);
    SendMessageW(app.window,WM_LBUTTONDOWN,0,MAKELPARAM(int(center.x),int(center.y)));
    if (app.failure) std::rethrow_exception(app.failure);
    if (app.selected!=0 || !app.view.enabled || !app.view.moving() || app.render(true).pixels==high.pixels)
        throw std::runtime_error("High-DPI district click did not enter the 3D city");
    app.viewCommand(toggle3D);
    high=app.render(true);
    if (high.width!=3840 || high.height!=2160 || app.selected!=0 ||
        (high.pixels[size_t(int(center.y))*high.width+int(center.x)] & 0xffffff)!=background)
        throw std::runtime_error("High-DPI district selection or GPU readback failed");
    log << "3840x2160 at 200% display scale with " << app.gpu.boardRenderer().samples()
        << " samples per pixel passed district hit testing and GPU readback.\n";
    auto london=std::find_if(app.boards.begin(),app.boards.end(),[](const auto& b){return b.name==L"London";});
    if (london==app.boards.end()) throw std::runtime_error("London board missing");
    app.choose(size_t(london-app.boards.begin()));
    auto textured=app.render(true);
    if (textured.width!=3840 || textured.height!=2160 || textured.pixels==high.pixels)
        throw std::runtime_error("Switching to a textured city at 4K failed");
    if (app.render(true).pixels!=textured.pixels)
        throw std::runtime_error("Redrawing a static 4K city changed its pixels");
    app.selected=0;
    if (app.render(true).pixels==textured.pixels)
        throw std::runtime_error("The selected district did not update at 4K");
    app.selected=-1;
    if (app.render(true).pixels!=textured.pixels)
        throw std::runtime_error("The district fill was stale after clearing a 4K selection");
    log << "London at 4K passed repeated frame, selection and restoration comparisons.\n";
    app.viewCommand(toggle3D);
    app.view.drag(47,12,true);
    auto city=app.render(true);
    if (city.pixels==textured.pixels || city.width!=3840 || city.height!=2160)
        throw std::runtime_error("3D view did not render at 4K");
    for (size_t i=0;i<app.board().districts.size();++i) {
        auto p=app.screenPoint(app.board().districts[i].center);
        app.click(float(int(p.x)),float(int(p.y)));
        if (app.selected!=int(i)) throw std::runtime_error("High-DPI 3D selection failed");
    }
    app.selected=-1;app.hover(-1,-1);
    app.viewCommand(toggle3D);
    if (app.render(true).pixels!=textured.pixels) throw std::runtime_error("4K 2D view did not restore");
    log << "Rotated 3D London at 4K passed all district clicks at 200% scaling and restored the 2D frame.\n";
    app.displayDpi(96);
    if(!SetWindowPos(app.window,nullptr,0,0,1180,790,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))
        winrt::throw_last_error();
    app.play.verifyMedia(log);
    verifyPlayControls(app,log,preview);
}

#include "profile.inl"
#include "release_tests.inl"
#include "portrait_checks.inl"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    const auto started=std::chrono::steady_clock::now();
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    std::vector<std::wstring> args(argv, argv + argc);
    LocalFree(argv);
    const bool disableDxr=args.size()>1 && args[1]==L"--no-dxr";
    if (disableDxr) args.erase(args.begin()+1);
    bool headless=args.size()>1 && (args[1]==L"--seat" || args[1]==L"--seat-replay" || args[1]==L"--seat-resume");
    bool simulate = args.size() > 1 && args[1] == L"--simulate";
    bool seatCheck = args.size()>1 && args[1]==L"--seat-check";
    bool soak=args.size()>1 && args[1]==L"--soak";
    bool campaignTrials=args.size()>1 && args[1]==L"--campaign-trials";
    bool league=args.size()>1 && args[1]==L"--league";
    bool ladder=args.size()>1 && args[1]==L"--ladder";
    bool exporting = args.size() == 4 && args[1] == L"--export-maps";
    bool plumeSequence=args.size()==4 && args[1]==L"--export-plume";
    bool focusSequence=args.size()==4 && args[1]==L"--export-focus";
    bool cinematicSequence=args.size()==4 && args[1]==L"--export-cinematic";
    bool battleSequence=cinematicSequence || (args.size()==4 && args[1]==L"--export-battle");
    bool releaseOnly=args.size()>=3 && args[1]==L"--release-check";
    bool portraitCheck=args.size()>=3 && args[1]==L"--portrait-check";
    bool endurance=args.size()==3 && args[1]==L"--pace-profile";
    bool battleProfile=endurance || (args.size()>=3 && args[1]==L"--battle-profile");
    bool profiling=battleProfile || (args.size()>=3 && args[1]==L"--profile");
    bool testing = args.size() > 1 && (args[1] == L"--verify" || portraitCheck || seatCheck || soak || releaseOnly || profiling || simulate || campaignTrials || league || ladder || exporting || plumeSequence || battleSequence || focusSequence);
    std::ofstream log;
    std::wstring error;
    try {
        if (testing) {
            if (args.size()<3 || args.size()>(league || campaignTrials?6u:(ladder || soak)?5u:4u))
                throw std::runtime_error("Use --verify REPORT [PREVIEW.bmp], --ladder REPORT [OPENINGS] [START], --campaign-trials or --league REPORT [OPENINGS] [START] [0-3]");
            log.open(fs::path(args[2]), std::ios::binary);
            if (!log) throw std::runtime_error("Cannot write verification report");
        }
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        wchar_t module[32768]{};
        if (!GetModuleFileNameW(nullptr, module, static_cast<DWORD>(std::size(module))))
            winrt::throw_last_error();
        auto folder = fs::path(module).parent_path();
        auto boards = loadBoards(folder / L"boards" / L"boards.json");
        auto rules = loadRules(folder / L"boards" / L"rules.json");
        if(headless)return seat::serve(boards,rules,args);
        if(seatCheck){seat::verify(boards,rules,log);return 0;}
        if (simulate) { verifyMatches(boards,rules,log); return 0; }
        if (soak) {
            runSoak(boards,rules,log,args.size()>3?std::stoul(args[3]):10,args.size()>4?std::stoul(args[4]):220011);
            return 0;
        }
        if (campaignTrials) {
            runCampaignTrials(boards,rules,log,args.size()>3?std::stoul(args[3]):100,
                              args.size()>4?std::stoul(args[4]):91800,args.size()>5?std::stoi(args[5]):1);
            return 0;
        }
        if (league || ladder) {
            unsigned openings=args.size()>3?std::stoul(args[3]):10,start=args.size()>4?std::stoul(args[4]):0;
            if (ladder) runLadder(boards,rules,log,openings,start);
            else runLeague(boards,rules,log,openings,start,args.size()>5?std::stoi(args[5]):1);
            return 0;
        }
        WNDCLASSW wc{};
        wc.hInstance = instance;
        wc.lpszClassName = L"RiskConsoleNativeBoards";
        wc.lpfnWndProc = windowProc;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        if (!RegisterClassW(&wc)) winrt::throw_last_error();
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        int dpi=GetDpiForSystem();
        int width=std::min<int>(work.right-work.left,MulDiv(1180,dpi,96));
        int height=std::min<int>(work.bottom-work.top,MulDiv(790,dpi,96));
        HWND window = CreateWindowW(wc.lpszClassName, L"Risk Urban Assault", WS_OVERLAPPEDWINDOW,
                                    CW_USEDEFAULT, CW_USEDEFAULT, width, height, nullptr, nullptr, instance, nullptr);
        if (!window) winrt::throw_last_error();
        {
            fs::path slot;
            if (testing) {
                GUID id{};
                check_hresult(CoCreateGuid(&id));
                wchar_t unique[40]{};
                StringFromGUID2(id,unique,int(std::size(unique)));
                slot=fs::temp_directory_path()/(std::wstring(L"RiskConsole-ui-")+unique+L".sav");
            } else slot=defaultSaveSlot();
            auto ini=testing ? fs::path(slot.wstring()+L".ini") : slot.parent_path()/L"graphics.ini";
            Viewer app(window, std::move(boards),rules,folder / L"commanders",slot,ini,testing,disableDxr);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&app));
            if (testing) {
                if (portraitCheck) verifyPortrait(app,log,folder,args.size()==4?fs::path(args[3]):fs::path());
                else if (battleProfile) profile::battle(app,rules,log,args.size()==4?fs::path(args[3]):fs::path(),endurance);
                else if (profiling) profile::run(app,rules,log,started,args.size()==4?fs::path(args[3]):fs::path());
                else if (focusSequence) profile::captureFocus(app,rules,log,fs::path(args[3]));
                else if (plumeSequence || battleSequence) {
                    auto london=std::find_if(app.boards.begin(),app.boards.end(),[](const Board& b){return b.name==L"London";});
                    if (london==app.boards.end()) throw std::runtime_error("Missing London");
                    app.choose(size_t(london-app.boards.begin()));
                    app.displayDpi(96);
                    app.resize(1600,1000);
                    app.view.enabled=true;
                    if (battleSequence) {
                        fs::path destination(args[3]);fs::create_directories(destination);
                        int rate=cinematicSequence?60:30;
                        if (cinematicSequence) {
                            app.displayDpi(144);app.resize(2560,1440);
                            app.viewCommand(firstPreset+2);
                            app.viewCommand(firstWeather+2);
                        }
                        app.selected=13;app.forcedWeather=0;
                        app.viewCommand(previewClash);
                        auto& track=app.play.fieldBattle;
                        if (!track.demo) throw std::runtime_error("Street battle did not start");
                        auto start=track.began;
                        for (int n=0;n<4*rate;n++) {
                            app.forcedWeather=float(n)/rate;
                            track.forced=-1;
                            track.forced=track.time(start+(n*1000+rate/2)/rate);
                            writeBitmap(destination/(L"frame-"+std::to_wstring(1000+n)+L".bmp"),app.render(true));
                        }
                        log<<"Captured street battle at "<<rate<<" Hz, including time dilation on a critical impact.\n";
                    } else checkPlume(app,log,fs::path(args[3]),true);
                }
                else if (exporting) {
                    fs::create_directories(args[3]);
                    for (size_t i=0;i<app.boards.size();++i) {
                        app.choose(i);
                        auto name=app.board().cityKey();
                        writeBitmap(fs::path(args[3])/(name+L".bmp"),app.mapSurface());
                        log << winrt::to_string(name) << " 3072 x 3072, XZ bounds [-120,120]\n";
                    }
                } else {
                    auto preview=args.size()==4?fs::path(args[3]):fs::path();
                    if (!releaseOnly) verify(app,log,preview,ini,rules);
                    else {
                        auto options=missionSettings(0,missions[0].factions[1],1,93091);
                        Match test(app.board(),rules,options);
                        for (int n=0;n<50000 && test.winner<0;++n)
                            if (!test.apply(test.decide())) throw std::runtime_error("Release sample failed");
                        saveMatch(missionPath(slot,0),test);
                    }
                    verifyRelease(app,log,preview,slot,ini,rules);
                }
                std::error_code cleanupError;
                auto archive=historyPath(slot);
                if (fs::is_directory(archive,cleanupError)) {
                    for (auto& file:fs::directory_iterator(archive)) if (file.path().extension()==L".sav") fs::remove(file.path());
                    fs::remove(archive);
                }
                fs::remove(slot);
                for (int i=0;i<missionCount;++i) fs::remove(missionPath(slot,i));
                fs::remove(progressPath(slot));
                fs::remove(progressPath(slot).wstring()+L".bak");
                fs::remove(ini);
                for (const auto& file:autoSlots(slot)) fs::remove(file);
                fs::remove(autoSlots(slot)[0].parent_path());
            } else {
                ShowWindow(window, show);
                UpdateWindow(window);
                app.runWindow();
            }
            if (app.failure) std::rethrow_exception(app.failure);
            if (IsWindow(window)) SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        }
        if (IsWindow(window)) DestroyWindow(window);
        return 0;
    } catch (const winrt::hresult_error& e) {
        error = std::wstring(e.message()) + L" (" + std::to_wstring(e.code().value) + L")";
    } catch (const std::exception& e) {
        error = winrt::to_hstring(e.what());
    }
    if (testing) log << "FAILED: " << winrt::to_string(error) << "\n";
    else if(!headless)MessageBoxW(nullptr, error.c_str(), L"Risk Urban Assault", MB_ICONERROR);
    return 1;
}
