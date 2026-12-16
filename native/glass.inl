namespace {
// All three sheets use one fitted 1160 x 660 coordinate system. Convert the
// rectangles used for drawing back to DIPs for mouse and controller hit tests.
class Glass : public field::Panel {
    ID2D1DeviceContext* dc;
    D2D1_MATRIX_3X2_F previous{};
    float zoom,dx,dy;
    D2D1_POINT_2F pointer;
public:
    const bool solid;
    const unsigned mint,gold,paper;
    static constexpr unsigned night=0x061d1b,dark=0x0a2624,teal=0x286e62;
    static constexpr auto center=DWRITE_TEXT_ALIGNMENT_CENTER,trail=DWRITE_TEXT_ALIGNMENT_TRAILING;
    Glass(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,float w,float h,
          D2D1_POINT_2F mouse,bool high):Panel(ctx,brush),dc(ctx),solid(high),
          mint(high?0xbaffeb:0x84e2c8),gold(high?0xffeb53:0xf6cc38),paper(high?0xffffff:0xf0fffa) {
        zoom=std::min(w/1160.f,h/660.f);
        dx=(w-zoom*1160)*.5f;dy=(h-zoom*660)*.5f;
        pointer={(mouse.x-dx)/zoom,(mouse.y-dy)/zoom};
        dc->GetTransform(&previous);
        fill({0,0,w,h},0x021015,solid?1.f:.48f);
        dc->SetTransform(D2D1::Matrix3x2F::Scale(zoom,zoom)*D2D1::Matrix3x2F::Translation(dx,dy));
        const D2D1_RECT_F pane{60,34,1100,626};
        fill(pane,solid?field::black:0x0c443d,solid?1.f:.53f);
        if (!solid) {
            fill({60,34,1100,116},0x8bcdbd,.09f);
            for (float y=37;y<626;y+=4) line(61,y,1099,y,y<116?0xd0fff4:0x001510,.6f,.085f);
        }
        dc->DrawRectangle(pane,ink(mint,solid?1.f:.34f),1.2f);
        frame(pane,mint,13,1.6f);
    }
    ~Glass() {dc->SetTransform(previous);}
    D2D1_RECT_F hit(D2D1_RECT_F r) const {
        return {dx+r.left*zoom,dy+r.top*zoom,dx+r.right*zoom,dy+r.bottom*zoom};
    }
    bool hot(D2D1_RECT_F r) const {return field::inside(r,pointer);}
    void headingBar(const wchar_t* text,IDWriteTextFormat* face,float end,float barEnd=1068) {
        fill({94,69,107,108},mint,solid?1.f:.74f);
        label(text,face,{118,68,end,113},paper);
        fill({end,69,barEnd,108},mint,solid?1.f:.47f);
    }
    void brackets(D2D1_RECT_F r,bool active) {
        frame({r.left-4,r.top-4,r.right+4,r.bottom+4},active?paper:mint,8,1.6f);
    }
    void tab(D2D1_RECT_F r,const std::wstring& text,IDWriteTextFormat* face,bool selected,bool enabled=true) {
        bool hover=enabled && hot(r);
        auto fillColor=selected?gold:solid?night:hover?0x348677:enabled?teal:0x25413d;
        float alpha=solid||selected?1.f:enabled?.88f:.66f;
        fill({r.left+6,r.top,r.right-6,r.bottom},fillColor,alpha);
        fill({r.left,r.top+6,r.left+6,r.bottom},fillColor,alpha);
        fill({r.right-6,r.top,r.right,r.bottom-6},fillColor,alpha);
        line(r.left+1,r.top+6,r.left+6,r.top+1,fillColor,4,alpha);
        line(r.right-6,r.bottom-1,r.right-1,r.bottom-6,fillColor,4,alpha);
        if (selected || hover) brackets(r,selected);
        if (!selected && solid) frame(r,mint,6);
        label(text,face,{r.left+3,(r.top+r.bottom)*.5f-face->GetFontSize()*.62f,r.right-3,r.bottom},
              selected?night:enabled?paper:solid?0xd3dada:0xadc6bf,center);
    }
    void hex(float x,float y,float radius,unsigned rgb,float width) {
        float dx0=radius*.8660254f,dy0=radius*.5f;
        for (float dir:{-1.f,1.f}) {
            line(x,y-radius,x+dir*dx0,y-dy0,rgb,width);
            line(x+dir*dx0,y-dy0-.3f,x+dir*dx0,y+dy0+.3f,rgb,width);
            line(x+dir*dx0,y+dy0,x,y+radius,rgb,width);
        }
    }
    void badge(float x,float y,float r,unsigned rgb) {
        disc(x,y,r*.93f,night);
        hex(x,y,r,0xd1efe7,1.1f);
        disc(x,y,r*.69f,rgb);
        hex(x,y,r*.72f,rgb,r*.12f);
    }
    void factionMark(float x,float y,int faction,unsigned rgb) {
        badge(x,y,29,rgb);
        if (faction==0) {
            disc(x,y-10,3,night);
            line(x,y-5,x,y+14,night,4);
            for (float d:{-1.f,1.f}) for (float v:{-5.f,1.f,7.f})
                line(x,y+v+4,x+d*(v==7?9:14),y+v-3,night,3.5f);
        } else if (faction==1) {
            disc(x,y-6,8,night);
            fill({x-4,y-1,x+4,y+4},night);
            for (float d:{-1.f,1.f}) {
                disc(x+3*d,y-5,2,rgb);
                line(x+12*d,y+3,x-12*d,y+12,night,3);
            }
        } else if (faction==2) {
            for (float d:{-1.f,1.f}) {
                line(x,y-14,x+13*d,y-6,night,4);
                line(x+12*d,y-6,x+8*d,y+8,night,4);
                line(x,y-5,x+6*d,y+12,night,3);
            }
            disc(x,y+11,3,night);
        } else if (faction==3) {
            line(x,y-12,x,y+15,night,3);
            for (float d:{-1.f,1.f}) for (float v:{-6.f,2.f,10.f})
                line(x,y+v+2,x+d*(v==-6?7:12),y+v-5,night,4);
        } else {
            for (float a=0;a<6.28f;a+=.785398f)
                line(x,y,x+15*std::cos(a),y+15*std::sin(a),night,5);
            disc(x,y,12,night);disc(x,y,8,rgb);disc(x,y,4,night);
        }
    }
    void insignia(float x,float y,float r,unsigned rgb,int kind=0) {
        badge(x,y,r,rgb);
        if (kind==1) {
            hex(x,y,r*.43f,night,r*.11f);hex(x,y,r*.27f,night,r*.08f);
        } else if (kind==2) {
            ring(x,y-r*.1f,r*.36f,night,2);disc(x,y-r*.1f,r*.13f,night);
            line(x,y,x,y+r*.51f,night,3);
        } else if (kind==3) {
            for (int i=-1;i<=1;++i) {
                float p=x+i*r*.29f;
                line(p,y+r*.28f,p,y-r*(i?.25f:.46f),night,r*.17f);
                disc(p,y+r*.44f,r*.08f,night);
            }
        } else {
            rank(x,y-r*.26f,r*.4f,night);
            rank(x,y+r*.02f,r*.4f,night);
        }
    }
    void rule(float x,float y,float end,const wchar_t* text,IDWriteTextFormat* font) {
        label(text,font,{x,y,end,y+25},paper,center);
        fill({x,y+26,end,y+31},mint,solid?1.f:.62f);
    }
};
}
