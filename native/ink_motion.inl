namespace {
// Hand-placed eyes and a reflective detail on each uniform or headset.
// Coordinates are in the square 396-unit cells of the embedded ink sheet.
struct InkRig {
    struct Eye {float x,y,width,slope;};
    Eye eyes[2];
    float gleamX,gleamY,look;
    unsigned lid;
};
constexpr InkRig inkRigs[]={
    {{{141,80,15,-.18f},{217,73,17,.04f}},257,307,-1,0xd87a39},
    {{{133,115,11,-.19f},{207,94,19,-.22f}},90,315,-1,0xf29b51},
    {{{203,114,17,.21f},{278,131,12,.08f}},159,308,1,0xc87a47},
    {{{179,82,19,.10f},{}},273,98,1,0xa55e32},
    {{{227,86,17,-.07f},{297,98,8,.14f}},312,47,1,0xe98647},
    {{{131,158,17,.12f},{209,141,19,-.34f}},297,146,-1,0xe59451},
    {{{211,95,22,.22f},{288,122,13,.37f}},120,306,1,0xda8747},
    {{{190,100,22,-.15f},{269,105,15,.11f}},111,223,1,0xc6773d},
    {{{206,136,22,.27f},{286,145,14,-.16f}},330,291,1,0xb76435},
    {{{223,94,23,.21f},{296,125,10,.32f}},102,138,1,0xe38d4c},
    // The new paintings are natively 300 by 450. Their square reaction
    // badges use a 300-pixel crop starting 37 pixels below the top.
    {{{120,226,23,-.05f},{214,224,23,.04f}},261,423,-1,0xb66e55},
    {{{119,215,22,.07f},{211,213,23,-.10f}},110,414,1,0xad6342},
    {{{116,227,23,.02f},{212,226,24,.01f}},210,99,-1,0x7b3b23},
    {{{115,207,21,-.06f},{210,206,23,.06f}},221,425,-1,0x965134},
    {{{118,219,22,.02f},{212,216,23,.04f}},226,339,1,0xbe765f},
};
enum class Gesture { Pick, Victory, Defeat, Loss };
void drawInk(ID2D1DeviceContext* ctx,field::Panel& ui,ID2D1Bitmap1* face,D2D1_RECT_F box,int card,float t,Gesture gesture) {
    const auto& rig=inkRigs[card];
    auto ease=[](float u){u=std::clamp(u,0.f,1.f);return u*u*(3-2*u);};
    const bool picking=gesture==Gesture::Pick,win=gesture==Gesture::Victory,loss=gesture==Gesture::Loss;
    const float entry=1-ease(t/1.12f);
    const float idle=std::max(0.f,t-1.2f);
    const float breath=std::sin(idle*2.0943951f);
    const float nod=std::sin(3.141593f*ease(t/.72f));
    const float recoil=std::sin(t*18)*std::exp(-3.9f*t);
    const float angle=picking?rig.look*(1.8f*nod+.22f*breath):loss?5*recoil:win?-1.8f*nod:3.6f*ease(t/.86f);
    const float rise=picking?4*nod+1.6f*breath:loss?-12*recoil:win?14*ease(t/.85f):-16*ease(t/.86f);
    const float zoom=picking?1.035f+.095f*entry+.007f*breath:1.14f+.025f*nod;
    const bool officer=card>=10,tall=officer && picking;
    const float width=officer?300.f:396.f,height=tall?450.f:width;
    const float crop=officer && !tall?37.f:0.f;
    const float scale=(box.right-box.left)/width;
    D2D1::Matrix3x2F old;
    ctx->GetTransform(&old);
    ctx->PushAxisAlignedClip(box,D2D1_ANTIALIAS_MODE_ALIASED);
    ctx->SetTransform(D2D1::Matrix3x2F::Translation(-width*.5f,-height*.5f-crop)*
        D2D1::Matrix3x2F::Rotation(angle)*D2D1::Matrix3x2F::Scale(scale*zoom,scale*zoom)*
        D2D1::Matrix3x2F::Translation(box.left+(width*.5f+rig.look*entry*10)*scale,box.top+(height*.5f-rise)*scale)*old);
    ctx->DrawBitmap(face,{0,crop,width,height+crop},1,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
    const float cycle=std::fmod(idle+card*.37f,3.f);
    const float close=std::max(1-ease(std::abs(t-(loss?.22f:.46f))/.13f),
                    picking?1-ease(std::abs(cycle-1.35f)/.125f):win?0.f:.75f*ease(t/.84f));
    // Draw the lids in ink over the eyes. The monocle remains uncovered.
    if (close>.01f) for (const auto& e:rig.eyes) if (e.width>0) {
        for (int i=-10;i<10;++i) {
            float x=i*.1f;
            auto eyelid=[&](float u) {
                return e.y+u*e.width*e.slope+(1-u*u)*(close*11-5);
            };
            float left=e.x+x*e.width;
            float y=eyelid(x);
            ui.line(left,y-7*close,left+e.width*.11f,eyelid(x+.1f)-7*close,rig.lid,13*close);
            ui.line(left,y,left+e.width*.11f,eyelid(x+.1f),0x211611,3.4f);
        }
    }
    const float sparkle=std::max(1-ease(std::abs(t-.8f)/.34f),1-ease(std::abs(idle-3.4f)/.48f));
    if ((picking || win) && sparkle>0) {
        const auto x=rig.gleamX,y=rig.gleamY;
        for (int i=1;i<6;++i) ui.disc(x,y,i*4.f,0xffd480,sparkle*.1f);
        ui.line(x-18*sparkle,y,x+18*sparkle,y,0xfff1b3,2,sparkle);
        ui.line(x,y-9*sparkle,x,y+9*sparkle,0xffffff,2,sparkle);
    }
    ctx->SetTransform(old);ctx->PopAxisAlignedClip();
}
}
void Play::drawReaction(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,IDWriteTextFormat* font,float width) {
    if (!game || tape || handoff || !reaction.start || reducedMotion || fast) return;
    const bool ended=reaction.winner>=0;
    const float t=(FieldPlayback::nowMs()-reaction.start)*.001f;
    const float duration=ended?3.8f:2.3f;
    const float phase=std::clamp(std::min(t,duration-t)/.33f,0.f,1.f);
    const float slide=phase*phase*(3-2*phase);
    field::Panel ui(ctx,brush,&paint);
    auto badge=[&](int side,Gesture gesture) {
        if (side<0 || side>=game->settings.seats) return;
        const auto& p=game->players[side];
        const bool win=gesture==Gesture::Victory;
        const float w=std::min(250.f,(width-52)/(ended?2.f:1.f));
        const float x=ended && !win?width-21-slide*w:21-(1-slide)*w,y=102;
        unsigned accent=win?field::amber:0xff9f80;
        ui.fill({x,y,x+w,y+71},field::black,.94f);
        drawInk(ctx,ui,cardArt(ctx,p.card()),{x+3,y+3,x+68,y+68},p.card(),t,gesture);
        ui.fill({x+69,y+2,x+72,y+69},game->color(side));
        ui.label(game->leaderName(side),font,{x+79,y+9,x+w-5,y+33},field::ivory);
        ui.label(win?L"VICTORY":ended?L"DEFEAT":L"DISTRICT LOST",font,{x+79,y+36,x+w-4,y+62},accent);
        ui.frame({x,y,x+w,y+71},accent,9);
    };
    ctx->PushAxisAlignedClip({0,95,width,180},D2D1_ANTIALIAS_MODE_ALIASED);
    badge(reaction.winner,Gesture::Victory);
    badge(reaction.loser,ended?Gesture::Defeat:Gesture::Loss);
    ctx->PopAxisAlignedClip();
}
