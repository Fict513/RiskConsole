public:
    bool extrasHosting() const {return table.live() && game && hosted==game.get();}
    bool remoteTurn() const {return extrasHosting() && game->winner<0 && game->current==1 && game->players[1].human;}
    unsigned rank(int card) const {
        if(testSession) return 0;
        auto xp=GetPrivateProfileIntW(L"Service",std::to_wstring(card).c_str(),0,settings.c_str());
        return (xp>=1)+(xp>=5)+(xp>=15);
    }
    void extrasInstall(HMENU root) {
        extras=CreatePopupMenu();
        AppendMenuW(root,MF_POPUP,UINT_PTR(extras),L"E&xpedition");
        AppendMenuW(extras,MF_STRING,920,L"Weekly operation");
        AppendMenuW(extras,MF_STRING,921,L"Fog of war   /   Hide distant forces");
        AppendMenuW(extras,MF_STRING,922,L"Starting district...");
        AppendMenuW(extras,MF_STRING,923,L"Starting garrison bonus");
        AppendMenuW(extras,MF_STRING,924,L"Starting stars");
        AppendMenuW(extras,MF_SEPARATOR,0,nullptr);
        AppendMenuW(extras,MF_STRING,925,L"Copy mobile transfer code");
        AppendMenuW(extras,MF_STRING,926,L"Resume from clipboard");
        AppendMenuW(extras,MF_STRING,927,L"Host LAN table");
        AppendMenuW(extras,MF_STRING,928,L"Commander service record");
    }
    void extrasChecks() {
        if(!extras) return;
        if(table.live() && !extrasHosting()) {table.stop();hosted=nullptr;}
        CheckMenuItem(extras,921,MF_BYCOMMAND|(options.fog?MF_CHECKED:MF_UNCHECKED));
        auto name=[&](UINT id,std::wstring label){ModifyMenuW(extras,id,MF_BYCOMMAND|MF_STRING,id,label.c_str());};
        name(923,L"Extra troops per commander   /   "+std::to_wstring(options.homeTroops));
        name(924,L"Starting stars per faction   /   "+std::to_wstring(options.openingStars));
        name(927,extrasHosting()?L"Show LAN address and code":L"Host LAN table...");
        for(UINT id=920;id<=927;++id) {
            bool available=id==925?game && game->settings.portable && !tape:
                (id==927 && extrasHosting()) || (!game && !picking() && !library && !overlay());
            EnableMenuItem(extras,id,MF_BYCOMMAND|(available?MF_ENABLED:MF_GRAYED));
        }
    }
    void extrasTick() {
        if(!game || tape || library || testSession) return;
        if(extrasHosting() && !showing) {
            auto move=table.sync(*game);
            if(move && remoteTurn() && !showing && move->tick==game->orders().size() &&
               game->validate(1,move->action) && act(move->action,true)) refresh();
        }
        if(game->winner<0 || !game->players[game->winner].human || recorded==game->history || game->settings.spectator) return;
        recorded=game->history;
        auto key=std::to_wstring(game->players[game->winner].card());
        auto value=std::to_wstring(game->history);
        wchar_t previous[32]{};
        GetPrivateProfileStringW(L"LastVictory",key.c_str(),L"",previous,32,settings.c_str());
        if(value==previous) return;
        auto wins=GetPrivateProfileIntW(L"Service",key.c_str(),0,settings.c_str())+1;
        WritePrivateProfileStringW(L"Service",key.c_str(),std::to_wstring(wins).c_str(),settings.c_str());
        WritePrivateProfileStringW(L"LastVictory",key.c_str(),value.c_str(),settings.c_str());
    }
    bool extrasCommand(UINT id,const Board& board) {
        if(id<920 || id>928) return false;
        try {
            if(id==928) {
                std::wstring text=L"Win 1, 5 or 15 matches for bronze, silver or gold frames.\n";
                for(int i=0;i<15;++i) text+=L"\n"+std::wstring(cardName(i))+L"    "+std::to_wstring(
                    GetPrivateProfileIntW(L"Service",std::to_wstring(i).c_str(),0,settings.c_str()));
                dialog(text.c_str(),L"Victories",MB_OK);return true;
            }
            if(id==925 && game && !tape) {
                auto data=portableSave(*game);
                std::wstring value(data.begin(),data.end());
                size_t bytes=(value.size()+1)*sizeof(wchar_t);
                bool copied=false;
                if(OpenClipboard(window)) {
                    auto memory=GlobalAlloc(GMEM_MOVEABLE,bytes);
                    if(memory) {
                        if(auto p=GlobalLock(memory)) {
                            memcpy(p,value.c_str(),bytes);GlobalUnlock(memory);
                            copied=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,memory);
                        }
                        if(!copied) GlobalFree(memory);
                    }
                    CloseClipboard();
                }
                notice=copied?L"Copied. On mobile use Play more > Transfer a save.":L"Clipboard unavailable.";
            } else if(id==927 && extrasHosting()) dialog(table.open().c_str(),L"LAN table",MB_OK);
            else if(!game && !picking() && !overlay() && !library && catalog && selectCity) {
                if(id==920) {
                    auto week=operationWeek();
                    auto setup=weeklySettings(week);
                    auto index=week%catalog->size();
                    auto label=catalog->at(index).name+L"\n"+operationTitle(setup.operation)+L"\nAfter 15 rounds, districts then troops break ties.\n\nStart operation?";
                    if(dialog(label.c_str(),L"Weekly operation",MB_YESNO)==IDYES){
                        selectCity(index);beginMatch(catalog->at(index),setup);notice=operationTitle(setup.operation);
                    }
                } else if(id==921) options.fog=!options.fog;
                else if(id==922) {
                    HMENU list=CreatePopupMenu();
                    AppendMenuW(list,MF_STRING,1,L"Random");
                    for(size_t i=0;i<board.districts.size();++i)
                        AppendMenuW(list,MF_STRING,i+2,board.districts[i].name.c_str());
                    POINT pos{};GetCursorPos(&pos);
                    int pick=TrackPopupMenu(list,TPM_RETURNCMD|TPM_NONOTIFY,pos.x,pos.y,0,window,nullptr);
                    DestroyMenu(list);
                    if(pick) {
                        options.home=pick-2;options.manual=false;homeCity=board.name;
                        notice=pick==1?L"Random opening":L"Start in "+board.districts[pick-2].name;
                    }
                } else if(id==923) {options.homeTroops=(options.homeTroops+2)%14;options.manual=false;}
                else if(id==924) options.openingStars=(options.openingStars+2)%12;
                else if(id==926) {
                    std::wstring code;
                    if(OpenClipboard(window)) {
                        auto mem=GetClipboardData(CF_UNICODETEXT);
                        if(mem && GlobalSize(mem)<=1600100) if(auto p=static_cast<const wchar_t*>(GlobalLock(mem))) {
                            code.assign(p,wcsnlen_s(p,GlobalSize(mem)/sizeof(wchar_t)));GlobalUnlock(mem);
                        }
                        CloseClipboard();
                    }
                    while(!code.empty() && iswspace(code.back())) code.pop_back();
                    std::string ascii;
                    for(wchar_t c:code) ascii+=static_cast<char>(c);
                    if(!code.empty()) adopt(portableLoad(ascii,*catalog,rules));
                    else notice=L"Copy a mobile save code first.";
                } else if(id==927) {
                    if(dialog(L"Host a two-player game on a trusted LAN? The pairing code and match travel unencrypted. Only share the code with your opponent.",L"Host LAN table",MB_YESNO)!=IDYES) return true;
                    auto setup=options;setup.manual=false;setup.neutrals=0;setup.seats=2;setup.resizeLocal(2);
                    setup.fog=false;setup.portable=true;
                    LocalTable opening;
                    auto info=opening.open();
                    beginMatch(board,setup);hosted=game.get();handoff=false;
                    table=std::move(opening);
                    table.sync(*game);dialog(info.c_str(),L"LAN table",MB_OK);
                }
            }
        } catch(const std::exception& e) {
            if(!game) table.stop();
            std::string why=e.what();dialog(std::wstring(why.begin(),why.end()).c_str(),L"Expedition",MB_OK|MB_ICONWARNING);
        }
        refresh();return true;
    }
private:
    LocalTable table;
    const Match* hosted=nullptr;
    HMENU extras=nullptr;
    std::wstring homeCity;
    uint64_t recorded=0;
