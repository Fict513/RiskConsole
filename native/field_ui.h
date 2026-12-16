#pragma once
#include <d2d1_1.h>
#include <dwrite.h>
#include <winrt/base.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <string>
#include <vector>

// Field console hardware, in the same logical units as the hit rectangles.
namespace field {
constexpr unsigned base=0x111815, steel=0x27312b, mint=0x93e6be, amber=0xffc454,
                   ivory=0xf6f3dd, dim=0xb8c6b8, seam=0x536257, black=0x090e0b;
inline bool inside(D2D1_RECT_F r,D2D1_POINT_2F p) {
    return p.x>=r.left && p.x<r.right && p.y>=r.top && p.y<r.bottom;
}
inline std::wstring upper(std::wstring s) {
    for (auto& c:s) c=wchar_t(std::towupper(c));
    return s;
}
inline std::wstring index(size_t n) {return (n<10?L"0":L"")+std::to_wstring(n);}

// A fixed tile of grit and hairline scuffs under the labels. Build it once,
// independently of the simulation seed, and tile in device-independent units.
class Enamel {
    Microsoft::WRL::ComPtr<ID2D1BitmapBrush1> grain;
public:
    void paint(ID2D1DeviceContext* ctx,D2D1_RECT_F area) {
        if (!grain) {
            constexpr UINT size=192;
            UINT state=0x91d22745;
            auto next=[&](){state=state*1664525u+1013904223u;return state>>16;};
            std::vector<UINT> texels(size*size);
            for (auto& pixel:texels) {
                unsigned n=next();
                pixel=(n&1)?0x01010101*((n>>1)%10):((n>>1)%38)<<24;
            }
            for (int i=0;i<110;++i) {
                UINT x=next()%size,y=next()%size;
                UINT length=1+next()%14;
                for (UINT k=0;k<length;++k)
                    texels[((x+k)%size)+((y+k/5)%size)*size]=0x01010101*(next()%17);
            }
            Microsoft::WRL::ComPtr<ID2D1Bitmap1> tile;
            auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
            winrt::check_hresult(ctx->CreateBitmap({size,size},texels.data(),size*4,props,&tile));
            D2D1_BITMAP_BRUSH_PROPERTIES1 brush{D2D1_EXTEND_MODE_WRAP,D2D1_EXTEND_MODE_WRAP,D2D1_INTERPOLATION_MODE_LINEAR};
            winrt::check_hresult(ctx->CreateBitmapBrush(tile.Get(),&brush,nullptr,&grain));
        }
        ctx->FillRectangle(area,grain.Get());
    }
};

// The device context and font objects belong to a single viewer. Keep
// recurring text and gradients there across presents, never in global state.
class PaintCache {
    struct Run {
        IDWriteTextFormat* face;
        DWRITE_TEXT_ALIGNMENT align;
        float width,height;
        std::wstring text;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    };
    struct Shade {
        unsigned top,bottom;
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    };
    std::vector<Run> runs;
    std::vector<Shade> shades;
    size_t cursor=0;
public:
    IDWriteFactory* factory=nullptr;
    void draw(ID2D1DeviceContext* ctx,const std::wstring& text,IDWriteTextFormat* face,
              D2D1_RECT_F rect,ID2D1Brush* foreground) {
        const float w=rect.right-rect.left,h=rect.bottom-rect.top;
        if (text.empty() || w<=0 || h<=0) return;
        const auto align=face->GetTextAlignment();
        auto it=std::find_if(runs.begin(),runs.end(),[&](const Run& r){
            return face==r.face && r.width==w && r.height==h && align==r.align && text==r.text;
        });
        if (it==runs.end()) {
            // Bound memory during continuous zoom and long games. Long
            // replay comments use their own measured layout.
            Run run{face,align,w,h,text,{}};
            winrt::check_hresult(factory->CreateTextLayout(text.c_str(),UINT32(text.size()),face,w,h,&run.layout));
            if (runs.size()<192) {runs.push_back(std::move(run));it=runs.end()-1;}
            else {it=runs.begin()+cursor;*it=std::move(run);cursor=(cursor+1)%runs.size();}
        }
        ctx->DrawTextLayout({rect.left,rect.top},it->layout.Get(),foreground,D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    ID2D1LinearGradientBrush* shade(ID2D1DeviceContext* ctx,D2D1_RECT_F r,unsigned top,unsigned bottom) {
        auto it=std::find_if(shades.begin(),shades.end(),[&](const Shade& s){return s.top==top && s.bottom==bottom;});
        if (it==shades.end()) {
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> stops;
            const D2D1_GRADIENT_STOP range[]={{0,D2D1::ColorF(top)},{1,D2D1::ColorF(bottom)}};
            winrt::check_hresult(ctx->CreateGradientStopCollection(range,2,&stops));
            Shade s{top,bottom,{}};
            winrt::check_hresult(ctx->CreateLinearGradientBrush({{0,r.top},{0,r.bottom}},stops.Get(),&s.brush));
            if (shades.size()>=32) shades.clear();
            shades.push_back(std::move(s));it=shades.end()-1;
        }
        it->brush->SetStartPoint({0,r.top});it->brush->SetEndPoint({0,r.bottom});
        return it->brush.Get();
    }
};

class Panel {
    ID2D1DeviceContext* ctx;
    ID2D1SolidColorBrush* color;
    PaintCache* cache;
public:
    Panel(ID2D1DeviceContext* dc,ID2D1SolidColorBrush* b,PaintCache* storage=nullptr):ctx(dc),color(b),cache(storage) {}
    ID2D1SolidColorBrush* ink(unsigned rgb,float a=1) {
        color->SetColor(D2D1::ColorF(rgb,a));
        return color;
    }
    void fill(D2D1_RECT_F r,unsigned rgb,float alpha=1) {
        ctx->FillRectangle(r,ink(rgb,alpha));
    }
    void line(float x,float y,float x1,float y1,unsigned rgb,float width=1,float alpha=1) {
        ctx->DrawLine({x,y},{x1,y1},ink(rgb,alpha),width);
    }
    void gradient(D2D1_RECT_F r,unsigned top,unsigned bottom) {
        if (cache) {ctx->FillRectangle(r,cache->shade(ctx,r,top,bottom));return;}
        using namespace Microsoft::WRL;
        ComPtr<ID2D1GradientStopCollection> stops;
        const D2D1_GRADIENT_STOP range[]={{0,D2D1::ColorF(top)},{1,D2D1::ColorF(bottom)}};
        winrt::check_hresult(ctx->CreateGradientStopCollection(range,2,&stops));
        ComPtr<ID2D1LinearGradientBrush> brush;
        winrt::check_hresult(ctx->CreateLinearGradientBrush({{0,r.top},{0,r.bottom}},stops.Get(),&brush));
        ctx->FillRectangle(r,brush.Get());
    }
    void frame(D2D1_RECT_F r,unsigned rgb,float length=8,float width=1.5f) {
        for (float x:{r.left,r.right}) for (float y:{r.top,r.bottom}) {
            line(x,y,x+(x==r.left?length:-length),y,rgb,width);
            line(x,y,x,y+(y==r.top?length:-length),rgb,width);
        }
    }
    void disc(float x,float y,float radius,unsigned rgb,float alpha=1) {
        ctx->FillEllipse({{x,y},radius,radius},ink(rgb,alpha));
    }
    void ring(float x,float y,float radius,unsigned rgb,float width=1,float alpha=1) {
        ctx->DrawEllipse({{x,y},radius,radius},ink(rgb,alpha),width);
    }
    void bolt(float x,float y) {
        disc(x,y+.8f,3.8f,0x778071,.65f);
        disc(x,y,3.8f,black);
        disc(x,y-.25f,2.6f,0x4b544c);
        line(x-1.7f,y+1.6f,x+1.7f,y-1.8f,black,1.1f);
    }
    void chevron(float x,float y,float dir,float size,unsigned rgb,float width=1.6f) {
        line(x-dir*size*.4f,y-size,x+dir*size*.6f,y+.45f,rgb,width);
        line(x-dir*size*.4f,y+size,x+dir*size*.6f,y-.45f,rgb,width);
    }
    void rank(float x,float y,float size,unsigned rgb) {
        for (float off:{-size*.33f,size*.33f}) {
            line(x-size,y+off+size*.48f,x+.4f,y+off,rgb,size*.35f);
            line(x+size,y+off+size*.48f,x-.4f,y+off,rgb,size*.35f);
        }
    }
    void button(D2D1_RECT_F r,bool primary,bool focused=false) {
        const float x=r.left,y=r.top,b=r.bottom,t=r.right;
        fill({x-1,y-1,t+1,b+1},0x060a08);
        gradient(r,primary?0xffdb75:focused?0x475f52:0x37453c,
                   primary?0xd99633:focused?0x243e34:0x242e29);
        fill({x,y,t,y+1},primary?0xffedad:focused?mint:0x657166);
        fill({x,y+1,x+1,b-1},primary?0xffdf90:0x505f55);
        fill({x,b-2,t,b},primary?0x976123:0x19201d);
        fill({x+1,y+1,t-1,y+3},0xffffff,.035f);
        if (focused) {
            ctx->DrawRectangle(r,ink(primary?ivory:mint),1.5f);
            frame({x-2,y-2,t+2,b+2},ivory,5,1.5f);
        }
    }
    void label(const std::wstring& text,IDWriteTextFormat* font,D2D1_RECT_F r,unsigned rgb,
               DWRITE_TEXT_ALIGNMENT alignment=DWRITE_TEXT_ALIGNMENT_LEADING) {
        const auto old=font->GetTextAlignment();
        if (old!=alignment) font->SetTextAlignment(alignment);
        if (cache) cache->draw(ctx,text,font,r,ink(rgb));
        else ctx->DrawText(text.c_str(),UINT32(text.size()),font,r,ink(rgb),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        if (old!=alignment) font->SetTextAlignment(old);
    }
};
}
