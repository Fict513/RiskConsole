#include "play.h"
#include "field_ui.h"
#include "save.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <winrt/base.h>

namespace fs=std::filesystem;
using std::to_wstring;

void Play::syncMedals() {
    if (tape || library || !game || !game->isCampaign()) return;
    auto earned=game->earnedMedals();
    if (!(earned&~medals)) return;
    auto before=medalCount(medals);
    medals=mergeProgress(slot,medals|earned);
    if (!showing) sound.effect("Toast_MedalEarned");
    notice=L"Medal earned   ·   "+to_wstring(medalCount(medals))+L" / "+to_wstring(missionCount*5);
    for (const auto& m:missions)
        if (before<m.threshold && medalCount(medals)>=m.threshold) notice+=L"   ·   "+std::wstring(m.city)+L" unlocked";
}
bool Play::campaignKey(UINT key,const Board& board) {
    if (key=='S' && (GetKeyState(VK_CONTROL)&0x8000) && game)
        return command((GetKeyState(VK_SHIFT)&0x8000)?writeNamed:writeSave,board);
    if (pactsOpen) {
        if (key==VK_ESCAPE || key=='N') return command(offerDialog,board);
        if (key==VK_RETURN) return command(sendOffer,board);
        if (key>='1' && key<='3') return command(offerStars+key-'1',board);
        if (key==VK_LEFT || key==VK_RIGHT) return command(offerLength+(pactLength+(key==VK_LEFT?1:0))%3,board);
        if (key==VK_UP || key==VK_DOWN) {
            int n=game->settings.seats;
            for (int k=1;k<=n;++k) {
                int p=(pactTarget+n+(key==VK_UP?-k:k))%n;
                if (game->canOffer(p)) return command(recipient+p,board);
            }
        }
        return true;
    }
    if (handoff) {
        if (key==VK_RETURN) command(handoffConfirm,board);
        return true;
    }
    if (key=='P') return command(campaignOpen,board);
    if (!campaignPage) return key=='N' && command(offerDialog,board);
    if (key==VK_ESCAPE) return command(campaignBack,board);
    if (key==VK_RETURN) return command(game?campaignBack:campaignStart,board);
    if (!game) {
        if (key==VK_UP || key==VK_DOWN || key==VK_LEFT || key==VK_RIGHT)
            return command(campaignSlot+(missionPick+(key==VK_UP || key==VK_LEFT?missionCount-1:1))%missionCount,board);
        if (key=='C') return command(campaignFaction,board);
        if (key=='R') return command(campaignResume,board);
    }
    return true;
}
bool Play::campaignCommand(UINT id) {
    if (handoff) {
        if (id==handoffConfirm) {
            handoff=false;buttons.clear();sound.effect("UI_Button");
            if (game && game->phase==Phase::Neutral) setupSpeech();
            refresh();
        }
        return true;
    }
    if (id==autoPlace) {
        if (!showing && !campaignPage && game && !aiTurn() && game->placing() && game->phase!=Phase::Neutral) {
            Phase before=game->phase;
            do {
                if (!act(game->decide())) throw std::runtime_error("Invalid auto-placement");
            } while (before==Phase::Placement && game->phase==before);
            buttons.clear();refresh();
        }
        return true;
    }
    if (id>=seatsLocal && id<offerDialog) {
        if (game || campaignPage) return true;
        rosterChoice=-1;
        if (id<seatsLocal+5) {
            options.resizeLocal(int(id-seatsLocal)+1);
        } else if (id==allocation || id==allocation+1) {
            options.manual=id!=allocation;
            if (options.manual) options.seats=std::max(3,options.seats);
        } else if (id>=neutralCount && id<=neutralCount+3) {
            options.neutrals=int(id-neutralCount);
            if (options.neutrals) {
                options.seats=2;options.resizeLocal(std::min(options.humans,2));options.manual=false;
            }
        } else if (id==diplomacyChoice || id==diplomacyChoice+1) options.diplomacy=id!=diplomacyChoice;
        else if (id==victoryChoice || id==victoryChoice+1) options.conquest=id!=victoryChoice;
        else if (id>=finalChoice && id<=finalChoice+3) options.finalRound=id==finalChoice?0:5*int(id-finalChoice+1);
        if (options.seats>2) options.neutrals=0;
        refresh();return true;
    }
    if (showing) return true;
    if (id==offerDialog || id>=recipient || pactsOpen) {
        if (!campaignPage && game && game->settings.diplomacy && game->winner<0 && !aiTurn()) negotiationMenu(id);
        return true;
    }
    if (id==campaignOpen || id==campaignBack) {
        if (game && !game->isCampaign()) return true;
        campaignPage=id==campaignOpen && !campaignPage;
        if (campaignPage) {
            stopLanding();rosterChoice=-1;medals|=loadProgress(slot);
            if (game) missionPick=game->settings.mission;
        }
    } else if (!campaignPage || game) return true;
    else if (id>=campaignSlot && id<campaignSlot+missionCount) {
        missionPick=int(id-campaignSlot);chosenFaction=0;
    } else if (id==campaignFaction) {
        chosenFaction=(chosenFaction+1)%missions[missionPick].choices;
    } else if ((id==campaignStart || id==campaignResume) && catalog && selectCity) {
        auto& m=missions[missionPick];
        if (medalCount(medals)<m.threshold) return true;
        std::error_code ec;
        bool saved=fs::is_regular_file(missionPath(slot,missionPick),ec);
        if (id==campaignResume) {
            if (!saved || !resume(*catalog,campaignResume)) return true;
            selectCity(size_t(&game->board-catalog->data()));
        } else {
            if (saved && dialog(L"Replace this city's checkpoint with a fresh mission? Your medals will be kept.",
                m.title,MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) return true;
            auto b=std::find_if(catalog->begin(),catalog->end(),[&](const Board& city){return city.art==m.key && city.name==m.city;});
            if (b==catalog->end()) throw std::runtime_error("Campaign board missing");
            auto setup=missionSettings(missionPick,m.factions[chosenFaction],options.difficulty,
                                       options.seed?options.seed:std::random_device{}());
            if (!testSession) setup.portable=true;
            auto fresh=std::make_unique<Match>(*b,rules,setup);
            selectCity(size_t(b-catalog->begin()));
            game=std::move(fresh);
            turnOverview=true;
            campaignPage=false;source=-1;targetMode=0;recapRound=0;landingRound=0;
            fast=blitz=inAiRun=false;notice.clear();resetMedia();checkpoint();welcome();
        }
    }
    buttons.clear();
    sound.effect(campaignPage?"UI_Button":"UI_ButtonBack");
    refresh();return true;
}

void Play::negotiationMenu(UINT id) {
    auto& g=*game;
    if (id==offerDialog) {
        pactsOpen=!pactsOpen;stopLanding();
        if (pactsOpen) {
            pactTarget=-1;pactLength=pactStars=1;
            for (int i=0;i<g.settings.seats;++i) if (g.canOffer(i)) {pactTarget=i;break;}
            if (pactTarget>=0) sound.say("Tut_Fortify_CeasefirePlayer_01",false,true);
        }
    } else if (!pactsOpen) return;
    else if (id>=recipient && id<recipient+5 && g.canOffer(int(id-recipient))) pactTarget=int(id-recipient);
    else if (id>=offerLength && id<offerLength+3) pactLength=int(id-offerLength)+1;
    else if (id>=offerStars && id<offerStars+3 && int(id-offerStars)<g.players[g.current].stars)
        pactStars=int(id-offerStars)+1;
    else if (id==sendOffer && g.canOffer(pactTarget)) {
        if (act({Order::Offer,pactLength,pactTarget,pactStars})) pactsOpen=false;
    }
    if (id!=sendOffer) sound.effect(pactsOpen?"UI_Button":"UI_ButtonBack");
    buttons.clear();refresh();
}

std::wstring Play::goalProgress(const Match& g,int goal) {
    if (!g.isCampaign() || goal<0 || goal>=5) return {};
    auto& s=g.stats;
    auto fraction=[](int n,int target){return to_wstring(n)+L" / "+to_wstring(target);};
    auto& m=missions[g.settings.mission];
    if (!goal) return fraction(g.halls(g.hero),m.halls);
    auto halls=fraction(medalCount(s.regions&m.regions),medalCount(m.regions));
    switch (g.settings.mission*5+goal) {
    case 1:return fraction(s.eliminations,1);
    case 2:return fraction(medalCount(s.outlaws),2);
    case 3:case 8:case 19:return halls;
    case 4:return fraction(medalCount(s.commanders),1);
    case 6:return fraction(s.broken,2);
    case 7:return fraction(s.bounties,1);
    case 9:return s.failed?L"Missed":s.received?L"On track":L"No offers";
    case 11:return fraction(s.eliminations,2);
    case 12:return fraction(s.bases,1);
    case 13:return fraction(s.hits,10);
    case 14:return fraction(medalCount(s.commanders),m.seats-1);
    case 16:return fraction(s.towers,1);
    case 17:return fraction(s.maxSpent,20);
    case 18:return fraction(s.forts,4);
    case 21:return fraction(s.maxCapture,10);
    case 22:return fraction(s.facilities,5);
    case 23:return s.spent?L"Missed":L"On track";
    case 24:return s.built?L"Missed":L"On track";
    case 26:return fraction(s.districts,5);
    case 27:return fraction(medalCount(s.commanders),1);
    case 28:return halls;
    case 29:return s.spent?L"Missed":L"On track";
    case 31:return fraction(s.maxCapture,4);
    case 32:return fraction(s.eliminations,1);
    case 33:return fraction(s.forts,2);
    case 34:return g.round>12?L"Missed":fraction(g.round,12);
    case 36:return fraction(s.built,2);
    case 37:return fraction(s.maxCapture,3);
    case 38:return fraction(medalCount(s.commanders),1);
    case 39:return g.round>14?L"Missed":fraction(g.round,14);
    case 41:return fraction(s.spent,5);
    case 42:return fraction(s.forts,1);
    case 43:return fraction(s.hits,3);
    case 44:return fraction(s.eliminations,1);
    case 46:return fraction(s.districts,8);
    case 47:return fraction(s.bounties,1);
    case 48:return fraction(s.facilities,1);
    case 49:return s.broken?L"Missed":L"On track";
    case 51:return fraction(s.maxCapture,5);
    case 52:return fraction(medalCount(s.commanders),2);
    case 53:return fraction(s.built,2);
    case 54:return s.spent?L"Missed":L"On track";
    case 56:return fraction(s.eliminations,2);
    case 57:return fraction(s.maxSpent,6);
    case 58:return fraction(s.districts,12);
    case 59:return g.round>16?L"Missed":fraction(g.round,16);
    }
    return {};
}

void Play::drawCampaign(ID2D1DeviceContext* ctx,ID2D1SolidColorBrush* brush,IDWriteTextFormat* title,
                        IDWriteTextFormat* heading,IDWriteTextFormat* body,float w,float h) {
    buttons.clear();forecastVisible=false;
    const float scale=std::min(w/1080.f,h/700.f),dx=(w-1080*scale)*.5f,dy=(h-700*scale)*.5f;
    field::Panel ui(ctx,brush);
    const unsigned snow=contrast?0xffffff:field::ivory,muted=contrast?0xf3ffef:field::dim;
    const unsigned gold=contrast?0xffea62:field::amber,mint=contrast?0xc5ffde:field::mint;
    const unsigned dim=contrast?0xc6d3c5:0x9daea1;
    ui.fill({0,0,w,h},field::black,contrast?1.f:.93f);
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale)*D2D1::Matrix3x2F::Translation(dx,dy));
    auto box=[&](float x,float y,float r,float b,unsigned c,float a=1.f){
        ui.fill({x,y,r,b},c,a);
    };
    auto text=[&](const std::wstring& s,IDWriteTextFormat* font,float x,float y,float r,float b,unsigned color){
        ui.label(s,font,{x,y,r,b},color);
    };
    auto hit=[&](float x,float y,float r,float b,UINT id){
        buttons.push_back({{dx+x*scale,dy+y*scale,dx+r*scale,dy+b*scale},id});
    };
    auto button=[&](const std::wstring& label,float x,float r,UINT id,bool primary=false) {
        ui.button({x,626,r,674},primary);
        text(label,heading,x+16,639,r-8,673,primary?field::black:snow);
        hit(x,626,r,674,id);
    };
    // Common metal housing. All controls and hit regions use these same logical coordinates.
    box(12,8,1068,692,field::base,contrast?1.f:.86f);
    ctx->DrawRectangle({12,8,1068,692},ui.ink(field::seam),1);
    ui.gradient({13,9,1067,66},field::steel,field::base);
    ui.line(13,66,1067,66,field::seam);
    ui.line(13,615,1067,615,field::seam);
    ui.frame({12,8,1068,692},dim,14);
    for (float x:{29.f,1051.f}) ui.bolt(x,22);
    ui.rank(55,34,13,gold);
    text(pactsOpen?L"CEASEFIRES":L"CAMPAIGN",title,80,18,320,64,snow);
    if (pactsOpen && game) {
        auto& g=*game;
        bool canSend=g.canOffer(pactTarget);
        int balance=g.players[g.current].stars;
        text(g.sideName(g.current)+L"   /   "+to_wstring(balance)+(balance==1?L" star":L" stars"),heading,345,26,834,61,mint);
        text(L"ROUND   "+to_wstring(g.round),heading,912,26,1043,61,gold);
        text(L"CHOOSE A FACTION",heading,26,88,460,123,snow);
        text(L"ACTIVE AGREEMENTS",heading,530,88,1000,123,snow);
        int recipients=0;
        for (int p=0;p<g.settings.seats;++p)
            if (p!=g.current && g.owned(p)) ++recipients;
        // Let a lone counterpart's portrait fill the space normally used by four slots.
        const float rowHeight=std::min(210.f,272.f/std::max(1,recipients));
        float y=130;
        for (int p=0;p<g.settings.seats;++p) {
            if (p==g.current || !g.owned(p)) continue;
            bool enabled=g.canOffer(p),chosen=pactTarget==p;
            const auto& who=g.players[p];
            const float bottom=y+rowHeight-7,mid=(y+bottom)*.5f,left=38+rowHeight;
            ui.gradient({26,y,506,bottom},chosen?0x434230:field::steel,chosen?0x2c2c20:0x1c2521);
            box(26,y,30,bottom,g.color(p));
            ctx->DrawBitmap(cardArt(ctx,who.card()),{38,y+5,left-17,bottom-5},enabled?1.f:.62f,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
            const bool active=g.agreement(g.current,p)!=nullptr;
            const auto districts=to_wstring(g.owned(p))+L" districts";
            if (recipients==1) {
                text(g.sideName(p),heading,left,mid-56,497,mid-30,enabled?gold:muted);
                text(g.leaderName(p),title,left,mid-28,497,mid+18,snow);
                ui.line(left,mid+24,484,mid+24,field::seam);
                text(districts,body,left,mid+34,490,mid+66,muted);
                if (active) text(L"Active",body,433,mid+34,502,mid+66,gold);
            } else {
                text(g.sideName(p),heading,left,mid-25,497,mid+2,enabled?snow:muted);
                text(g.leaderName(p)+L"   /   "+districts,body,left,mid+2,431,mid+29,muted);
                if (active) text(L"Active",body,433,mid-11,502,mid+21,gold);
            }
            if (enabled) hit(26,y,506,bottom,recipient+p);
            if (chosen) ui.frame({25,y-1,507,bottom+1},gold,14,2);
            y+=rowHeight;
        }
        for (int k=0;k<2;++k) {
            float row=417+70.f*k;
            text(k?L"Pledge":L"Duration",heading,26,row+9,140,row+40,snow);
            for (int i=1;i<=3;++i) {
                float x=141+124.f*(i-1);
                bool available=canSend && (!k || i<=g.players[g.current].stars);
                bool selected=available && (k?pactStars:pactLength)==i;
                if (available) ui.button({x,row,x+116,row+45},selected);
                else box(x,row,x+116,row+45,field::black);
                text(to_wstring(i)+(k?(i==1?L" star":L" stars"):(i==1?L" round":L" rounds")),
                     body,x+23,row+11,x+115,row+43,selected?field::black:available?snow:dim);
                if (available) hit(x,row,x+116,row+45,(k?offerStars:offerLength)+i-1);
            }
        }
        if (g.treaties.empty()) {
            box(530,130,1054,302,field::black);
            ui.frame({530,130,1054,302},field::seam);
            text(L"No active ceasefires",heading,550,152,1031,184,mint);
            text(L"Make one offer during Fortify. The other faction collects the pledged stars at the start of your turn in the agreed round. If either side attacks sooner, the other side receives the stars immediately.",
                 body,550,190,1028,297,muted);
        }
        y=130;
        for (auto t:g.treaties) {
            bool involved=t.from==g.current || t.to==g.current;
            box(530,y,1054,y+44,involved?0x213730:field::steel);
            box(530,y,534,y+44,g.color(t.from));
            text(g.sideName(t.from)+L"   →   "+g.sideName(t.to),body,545,y+1,1051,y+23,involved?mint:snow);
            text(to_wstring(t.stars)+(t.stars==1?L" star":L" stars")+L"   /   Until sender's turn in round "+to_wstring(t.ends),
                 body,545,y+22,1051,y+44,muted);
            y+=48;
        }
        if (canSend && y<=400) {
            float top=std::max(327.f,y+16);
            ui.gradient({530,top,1054,top+150},field::steel,0x1c2521);
            box(530,top,534,top+150,mint);
            text(L"Proposed terms",heading,550,top+13,1034,top+46,mint);
            auto end=to_wstring(g.round+pactLength);
            auto promise=g.sideName(pactTarget)+L" receives "+to_wstring(pactStars)+
                (pactStars==1?L" star":L" stars")+L" when your turn begins in round "+end+L".";
            text(promise,body,550,top+51,1031,top+99,snow);
            text(L"Your remaining stars   ·   "+to_wstring(balance-pactStars),body,550,top+112,1031,top+145,gold);
        }
        std::wstring prompt=canSend?L"Arrows change faction and duration. Keys 1–3 set the pledge.":
            g.phase!=Phase::Fortify?L"You can make an offer during Fortify.":
            g.offered?L"You have made an offer this turn.":!g.players[g.current].stars?L"You need at least one star.":L"No eligible opponents.";
        text(prompt,body,26,548,510,606,canSend?muted:gold);
        button(L"Back   ·   Esc",26,241,offerDialog);
        if (canSend) button(L"Send offer   ·   Enter",252,506,sendOffer,true);
        auto& speech=subtitle();
        if (!speech.empty()) text(speech,body,530,620,1054,695,snow);
        ctx->SetTransform(D2D1::Matrix3x2F::Identity());
        return;
    }
    auto& m=missions[missionPick];
    int total=medalCount(medals);
    bool unlocked=total>=m.threshold;
    std::error_code ec;
    bool saved=!game && fs::is_regular_file(missionPath(slot,missionPick),ec);
    // Port Meridian has vector contours but no photographic art. Fit its
    // actual district outlines into the same frame used by the city banners.
    auto chart=[&](int index,D2D1_RECT_F r) {
        ui.gradient(r,0x1b4f57,0x0d242e);
        if (!catalog) return;
        auto it=std::find_if(catalog->begin(),catalog->end(),[&](auto& b){return b.name==missions[index].city;});
        if (it==catalog->end()) return;
        auto b=it->bounds;
        float zoom=.94f*std::min((r.right-r.left)/(b.right-b.left),(r.bottom-r.top)/(b.bottom-b.top));
        auto point=[&](D2D1_POINT_2F p){
            return D2D1::Point2F((r.left+r.right+zoom*(2*p.x-b.left-b.right))/2,
                                 (r.top+r.bottom+zoom*(2*p.y-b.top-b.bottom))/2);
        };
        for (float x=r.left+15;x<r.right;x+=17) ui.line(x,r.top,x,r.bottom,mint,.6f,.15f);
        for (float y=r.top+15;y<r.bottom;y+=17) ui.line(r.left,y,r.right,y,mint,.6f,.15f);
        for (const auto& district:it->districts) for (const auto& path:district.contours) {
            for (size_t i=0;i<path.size();++i)
                ctx->DrawLine(point(path[i]),point(path[(i+1)%path.size()]),ui.ink(mint,.78f),1.f);
            auto p=point(district.center);
            ui.disc(p.x,p.y,1.3f,gold);
        }
    };
    auto picture=[&](int index,bool map) {
        auto& bmp=campaignPics[index*2+int(map)];
        if (!bmp) bmp=loadBitmap(ctx,art.parent_path()/L"boards"/L"art"/
            (std::wstring(L"pic")+missions[index].key+(map?L"Map.png":L".png")));
        return bmp.Get();
    };
    text(game?L"MISSION REPORT":L"MISSION SELECT",heading,326,26,505,61,mint);
    text(to_wstring(total)+L" / "+to_wstring(missionCount*5)+L" MEDALS",heading,892,26,1043,61,gold);
    // Groups of five, in city and objective order. A medal keeps its slot across matches.
    for (int i=0;i<missionCount*5;++i) {
        float x=508.f+(i/5)*31.5f+(i%5)*5.4f;
        box(x,30,x+5,45,field::black);
        box(x+.5f,31,x+4.5f,44,(medals&(1ull<<i))?gold:field::seam);
    }
    // One fade over all maps, so the lettering stays legible on dense streets.
    const D2D1_GRADIENT_STOP fade[]={{0,D2D1::ColorF(field::base,contrast?1.f:.9f)},
                                     {1,D2D1::ColorF(field::base,0.f)}};
    ComPtr<ID2D1GradientStopCollection> stops;
    winrt::check_hresult(ctx->CreateGradientStopCollection(fade,2,&stops));
    ComPtr<ID2D1LinearGradientBrush> shade;
    winrt::check_hresult(ctx->CreateLinearGradientBrush({{166,0},{241,0}},stops.Get(),&shade));
    for (int i=0;i<missionCount;++i) {
        float y=78+44.f*i;
        auto& item=missions[i];
        bool selected=i==missionPick,open=total>=item.threshold;
        box(26,y,305,y+40,field::black);
        D2D1_RECT_F strip{114,y+1,304,y+39};
        if (!*item.key) chart(i,strip);
        else ctx->DrawBitmap(picture(i,true),strip,selected?.82f:open?.60f:.32f,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
        ctx->FillRectangle({27,y+1,304,y+39},shade.Get());
        unsigned edge=selected?gold:open?mint:field::seam;
        ctx->DrawRectangle({26,y,305,y+40},ui.ink(edge),1);
        box(26,y,30,y+40,edge);
        box(36,y+6,68,y+34,selected?gold:open?mint:field::steel);
        ui.label(field::index(i+1),heading,{36,y+9,68,y+34},selected || open?field::black:muted,DWRITE_TEXT_ALIGNMENT_CENTER);
        text(field::upper(item.city),heading,76,y+9,227,y+36,selected?gold:open?snow:muted);
        if (selected) ui.frame({24,y-1,307,y+41},gold,9,2);
        box(228,y+6,298,y+34,field::black,.89f);
        if (open) {
            for (int j=0;j<5;++j) {
                float x=234.f+12.f*j;
                box(x,y+13,x+8,y+27,(medals&(1ull<<(i*5+j)))?gold:field::seam);
            }
        } else {
            ui.ring(241,y+18,5,dim,2);
            box(234,y+18,248,y+28,dim);
            text(to_wstring(item.threshold),body,257,y+10,297,y+34,muted);
        }
        if (!game) hit(26,y,305,y+40,campaignSlot+i);
    }
    if (!*m.key) chart(missionPick,{326,82,1054,270});
    else {
        auto banner=picture(missionPick,false);
        auto size=banner->GetSize();
        float crop=std::min(size.height,size.width*188.f/728.f),top=(size.height-crop)*.5f;
        ctx->DrawBitmap(banner,{326,82,1054,270},1,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC,{0,top,size.width,top+crop});
    }
    if (!contrast)
        for (int y=85;y<216;y+=4) ui.line(326,float(y),1054,float(y),field::black,1,.17f);
    box(326,216,1054,270,field::black,contrast?1.f:.84f);
    box(343,228,348,257,gold);
    text(m.title,title,363,224,1040,269,snow);
    ui.frame({332,88,1048,264},snow,14,2);
    text(m.summary,body,329,277,1051,341,snow);
    std::wstring rulesText=to_wstring(m.seats)+L" factions     /     "+difficultyName(game?game->settings.difficulty:options.difficulty)+L" AI     /     ";
    if (!m.features) rulesText+=L"No facilities or negotiations";
    else {
        const wchar_t* features[]={L"Negotiations",L"Military",L"Broadcast",L"Missiles"};
        bool first=true;
        for (unsigned i=0;i<4;++i) if (m.features&(1u<<i)) {
            if (!first) rulesText+=L", ";
            rulesText+=features[i];first=false;
        }
    }
    box(326,342,1054,372,0x1b3027);
    box(326,342,329,372,mint);
    text(rulesText,body,342,346,1051,372,mint);
    for (int i=0;i<5;++i) {
        MedalMask bit=1ull<<i;
        bool earned=(medals&(bit<<(missionPick*5)))!=0,now=game && (game->stats.medals&bit);
        float y=380+i*46.f;
        box(326,y,1054,y+43,i==0?field::steel:(i%2?0x1a231d:0x1f2922));
        box(962,y,1054,y+43,field::black,.46f);
        unsigned color=earned?gold:i==0?mint:dim;
        ui.line(342,y+9,347,y+17,color,4);
        ui.line(354,y+9,349,y+17,color,4);
        ui.disc(348,y+25,8,earned?gold:field::black);
        ui.ring(348,y+25,8,color,1.5f);
        if (earned) {
            ui.line(343,y+25,347,y+29,field::black,2);
            ui.line(346,y+29,353,y+21,field::black,2);
        }
        text(m.goals[i],body,370,y+11,961,y+43,i==0?snow:muted);
        std::wstring count=game?(now?L"Earned":goalProgress(*game,i)):(earned?L"Earned":i==0?L"Victory":L"Bonus");
        ui.label(count,body,{962,y+11,1054,y+43},now || (!game && earned)?gold:i==0?mint:muted,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    button(padInput?(game?L"Return to match   ·   B":L"City boards   ·   B"):game?L"Return to match   ·   P":L"City boards   ·   Esc",26,305,campaignBack);
    if (game) {
        text(L"This attempt   ·   "+to_wstring(medalCount(game->stats.medals))+L" / 5     /     Gold marks permanent medals.",
             body,329,639,841,674,muted);
        button(game->winner>=0?L"Mission select":L"Save and return",850,1054,leaveMatch,true);
    } else if (!unlocked) {
        int needed=m.threshold-total;
        text(to_wstring(needed)+(needed==1?L" more medal to unlock ":L" more medals to unlock ")+m.city+L".",heading,329,638,1054,674,gold);
    } else {
        const auto& f=factions[m.factions[chosenFaction]];
        ui.button({326,626,662,674},false);
        hit(326,626,662,674,campaignFaction);
        box(330,630,334,670,f.color);
        ctx->DrawBitmap(portrait(ctx,m.factions[chosenFaction],false),{334,630,374,670},1,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
        text(f.name,heading,385,629,613,653,snow);
        text(f.leader,body,385,649,613,673,muted);
        box(618,637,645,663,field::black);
        text(padInput?L"X":L"C",heading,626,639,645,663,mint);
        if (saved) button(padInput?L"Resume   ·   Y":L"Resume   ·   R",674,831,campaignResume,true);
        button(padInput?(saved?L"Restart   ·   A":L"Start mission   ·   A"):saved?L"Restart   ·   Enter":L"Start mission   ·   Enter",saved?843.f:674.f,1054,campaignStart,!saved);
    }
    ctx->SetTransform(D2D1::Matrix3x2F::Identity());
}
