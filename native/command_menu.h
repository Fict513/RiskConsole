#pragma once
#include "field_ui.h"

// Mirror enabled Windows menu commands for keyboard and XInput without sending
// synthetic input to the desktop. A command is dispatched only after dismissal.
class CommandMenu {
    struct Row {
        std::wstring label,shortcut;
        HMENU child=nullptr;
        UINT id=0;
        bool checked=false;
    };
    struct Page {
        std::wstring name;
        std::vector<Row> rows;
        int at=0;
    };
    std::vector<Page> pages;
    D2D1_RECT_F area{};
    float stride=0;
    int first=0,visible=0;
    void enter(HMENU menu,const std::wstring& name) {
        Page page{name,{},0};
        for (int i=0;i<GetMenuItemCount(menu);++i) {
            MENUITEMINFOW item{sizeof(item)};
            wchar_t buf[256]{};
            item.fMask=MIIM_FTYPE|MIIM_STATE|MIIM_SUBMENU|MIIM_STRING|MIIM_ID;
            item.dwTypeData=buf;item.cch=UINT(std::size(buf)-1);
            if (!GetMenuItemInfoW(menu,i,TRUE,&item) || (item.fType&MFT_SEPARATOR) ||
                (item.fState&MFS_DISABLED) || !buf[0]) continue;
            std::wstring label=buf,shortcut;
            label.erase(std::remove(label.begin(),label.end(),L'&'),label.end());
            auto idx=label.find(L'\t');
            if (idx!=std::wstring::npos) {shortcut=label.substr(idx+1);label.resize(idx);}
            page.rows.push_back({label,shortcut,item.hSubMenu,item.wID,!!(item.fState&MFS_CHECKED)});
        }
        if (!page.rows.empty()) {pages.push_back(std::move(page));visible=0;}
    }
public:
    bool active() const {return !pages.empty();}
    void close() {pages.clear();visible=0;}
    void open(HWND window) {
        close();
        enter(GetMenu(window),L"Game menu");
    }
    UINT key(UINT k) {
        if (!active()) return 0;
        auto& page=pages.back();
        int n=int(page.rows.size());
        int& at=page.at;
        if (k==VK_ESCAPE || k==VK_LEFT || k==VK_BACK) {pages.pop_back();visible=0;return 0;}
        if (k==VK_UP || k==VK_DOWN) at=(at+(k==VK_UP?n-1:1))%n;
        if (k==VK_HOME || k==VK_END) at=k==VK_HOME?0:n-1;
        if (k==VK_PRIOR || k==VK_NEXT) at=std::clamp(at+(k==VK_NEXT?1:-1)*std::max(visible,1),0,n-1);
        if (k==VK_RETURN || k==VK_RIGHT) {
            auto row=page.rows[at];
            if (row.child) enter(row.child,row.label);
            else if (k==VK_RETURN) {close();return row.id;}
        }
        return 0;
    }
    UINT click(float x,float y) {
        if (!active() || !visible) return 0;
        if (x<area.left || x>=area.right || y<area.top || y>=area.bottom) return key(VK_ESCAPE);
        int index=first+int((y-area.top)/stride);
        if (index>=int(pages.back().rows.size())) return 0;
        pages.back().at=index;
        return key(VK_RETURN);
    }
    void draw(ID2D1DeviceContext* ctx, ID2D1SolidColorBrush* brush, IDWriteTextFormat* heading,
              IDWriteTextFormat* body,float w,float h,bool contrast) {
        if (!active()) return;
        ctx->SetTransform(D2D1::Matrix3x2F::Identity());
        field::Panel ui(ctx,brush);
        const unsigned paper=contrast?0xffffff:field::ivory,edge=contrast?0xffffff:field::seam;
        const unsigned mint=contrast?0xbbffdf:field::mint,gold=contrast?0xffed69:field::amber;
        auto& page=pages.back();
        int n=int(page.rows.size());
        int rows=std::clamp(int((h-148)/36),3,12);
        visible=std::min(n,rows);
        first=std::clamp(page.at-visible/2,0,n-visible);
        stride=36;
        float width=std::min(492.f,w-44),height=visible*stride+113;
        float x=std::floor((w-width)/2),y=std::floor((h-height)/2),right=x+width;
        area={x+13,y+58,right-13,y+58+visible*stride};
        ui.fill({0,0,w,h},field::black,.76f);
        D2D1_RECT_F box{x,y,right,y+height};
        ui.fill(box,contrast?0x000000:field::base);
        ui.gradient({x,y,right,y+48},field::steel,field::base);
        ui.line(x,y+48,right,y+48,edge);
        ctx->DrawRectangle(box,ui.ink(edge),1);
        ui.frame(box,paper,11);
        ui.rank(x+29,y+22,10,gold);
        ui.label(field::upper(page.name),heading,{x+52,y+13,right-98,y+46},paper);
        ui.label(field::index(page.at+1)+L" / "+field::index(n),body,{right-90,y+14,right-20,y+46},
                 mint,DWRITE_TEXT_ALIGNMENT_TRAILING);
        for (int j=0;j<visible;++j) {
            auto& row=page.rows[first+j];
            bool on=page.at==first+j;
            float top=area.top+j*stride;
            const unsigned color=on?field::black:paper,accent=on?field::black:mint;
            D2D1_RECT_F rowBox{area.left,top,area.right,top+stride-2};
            if (on && !contrast) ui.button(rowBox,true);
            else ui.fill(rowBox,on?gold:contrast?0x000000:j%2?0x19211d:0x1f2922);
            if (row.checked) {
                ui.line(x+22,top+17,x+27,top+22,accent,2.5f);
                ui.line(x+26,top+22,x+35,top+12,accent,2.5f);
            } else if (on) ui.chevron(x+28,top+17,1,5,accent,2);
            float end=right-48;
            if (row.child) ui.chevron(right-30,top+17,1,5,accent);
            else if (!row.shortcut.empty()) {
                float keyWidth=row.shortcut.size()==1?26.f:row.shortcut.size()<=6?63.f:104.f;
                end=right-22-keyWidth;
                ui.fill({end,top+5,right-22,top+29},field::black,on?.12f:1.f);
                ui.label(row.shortcut,body,{end,top+6,right-22,top+30},accent,DWRITE_TEXT_ALIGNMENT_CENTER);
            }
            ui.label(row.label,body,{x+43,top+6,end-8,top+32},color);
        }
        if (n>visible) {
            float dy=(area.bottom-area.top)/n;
            ui.fill({right-8,area.top,right-5,area.bottom},field::steel);
            ui.fill({right-8,area.top+dy*first,right-5,area.top+dy*(first+visible)},mint);
        }
        float footer=y+height-47;
        ui.line(x,footer,right,footer,edge);
        ui.label(L"A / Enter   Select",body,{x+24,footer+12,x+168,footer+38},paper);
        ui.label(L"B / Esc   Back",body,{x+168,footer+12,right-174,footer+38},paper,DWRITE_TEXT_ALIGNMENT_CENTER);
        ui.label(L"Start / F2   Close",body,{right-174,footer+12,right-24,footer+38},paper,DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
};
