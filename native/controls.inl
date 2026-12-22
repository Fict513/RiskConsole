// Viewer members. Both input paths use the same logical actions.
    HMENU photoMenu=nullptr;
    fs::path lastPhoto;
    int priorKey=-1;
    void togglePhoto() {
        if (!play.photoAt && (commands.active() || play.overlay() || play.handoff || play.picking() ||
            play.choosingAction() || play.watchingFilm() || play.library || binding>=0)) return;
        endDrag();stopPad();
        if (play.photoAt) {
            play.freezePhoto(false);
            view.photoMode(false);
            view.forcedKey=priorKey;
            SetMenu(window,photoMenu);photoMenu=nullptr;
            SetWindowTextW(window,(RISK_WINDOW_TITLE+board().name).c_str());
        } else {
            play.freezePhoto(true);
            play.fieldBattle.following=play.fieldBattle.requestCamera=false;
            view.photoMode(true);
            priorKey=view.forcedKey;
            if (priorKey<0) view.forcedKey=int((GetTickCount64()%10000)*30/1000);
            photoMenu=GetMenu(window);
            SetMenu(window,nullptr);
            SetWindowTextW(window,L"Photo mode    /    Middle drag to pan, right drag to orbit, scroll to zoom    /    F12 or A to save    /    Esc or B to return");
        }
        InvalidateRect(window,nullptr,FALSE);
    }
    void photoKey(UINT key) {
        if (key==VK_ESCAPE || key==VK_F6) {togglePhoto();return;}
        if (key==VK_F12 || key==VK_RETURN) {
            auto frame=render(true,true);
            try {
                const auto folder=isolated?fs::path(graphicsIni.wstring()+L".photos"):graphicsIni.parent_path()/L"Photos";
                fs::create_directories(folder);
                SYSTEMTIME t{};GetLocalTime(&t);
                wchar_t stamp[80]{};
                swprintf_s(stamp,L"%04u-%02u-%02u %02u-%02u-%02u.%03u",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
                auto file=folder/(board().name+L" "+stamp+L".bmp");
                for (int n=1;fs::exists(file);++n)
                    file=folder/(board().name+L" "+stamp+L"-"+std::to_wstring(n)+L".bmp");
                writeBitmap(file,frame);
                lastPhoto=file;
                SetWindowTextW(window,(L"Saved    /    "+file.wstring()+L"    /    Esc or B to return").c_str());
            } catch (const std::exception&) {
                SetWindowTextW(window,L"Screenshot could not be saved. Check disk space and folder access. Esc to return.");
            }
        }
        if (key==VK_LEFT || key==VK_RIGHT) view.drag(key==VK_LEFT?23.f:-23.f,0,false);
        if (key==VK_UP || key==VK_DOWN) view.drag(0,key==VK_UP?23.f:-23.f,false);
        if (key=='Q' || key=='E') view.drag(key=='Q'?-12.f:12.f,0,true);
        if (key=='W' || key=='S') view.drag(0,key=='W'?-12.f:12.f,true);
        if (key==VK_ADD || key==VK_OEM_PLUS || key==VK_SUBTRACT || key==VK_OEM_MINUS)
            view.command(key==VK_ADD || key==VK_OEM_PLUS?zoomIn:zoomOut,-1,false);
        if (key==VK_HOME) view.reset();
    }
    HMENU accessMenu=nullptr,keysMenu=nullptr;
    const std::wstring defaultKeys=L"VZTFARICJPNHLDYUG";
    std::wstring keys=defaultKeys;
    int binding=-1;
    UINT scaleStep=0,frameCap=0;
    float monitorDpi=96;
    bool keyFocus=false,menuOpen=false;
    CommandMenu commands;
    bool isolated=false;
    bool testCtrl=false,testShift=false;
    bool modifier(int key) const {return isolated?(key==VK_CONTROL?testCtrl:testShift):GetKeyState(key)<0;}
    void dispatchMenu(UINT command) {
        if (command) SendMessageW(window,WM_COMMAND,command,0);
        InvalidateRect(window,nullptr,FALSE);
    }
    bool menuKey(UINT k) {
        if (k==VK_F2) {
            if (commands.active()) commands.close();
            else if (!play.overlay() && !play.handoff && !play.watchingFilm()) {
                endDrag();commands.open(window);play.focus=-1;
            }
            InvalidateRect(window,nullptr,FALSE);
            return true;
        }
        if (!commands.active()) return false;
        dispatchMenu(commands.key(k));return true;
    }
    void updateMenuKeys(HMENU menu) {
        for (int i=0;i<GetMenuItemCount(menu);++i) {
            HMENU child=GetSubMenu(menu,i);
            if (child) {if (child!=keysMenu) updateMenuKeys(child);continue;}
            UINT id=GetMenuItemID(menu,i);
            const UINT cmds[]={toggle3D,focusSite,topDown,fastForward,commanderPower,aiRecap,commanderInfo,rosterOpen,historyOpen,campaignOpen,offerDialog,irisHelp,lightingToggle,previewLanding,previewRelay,previewFlyover,tacticalAdvice};
            auto pos=std::find(std::begin(cmds),std::end(cmds),id);
            if (pos==std::end(cmds)) continue;
            wchar_t oldLabel[256]{};
            GetMenuStringW(menu,i,oldLabel,256,MF_BYPOSITION);
            std::wstring label=oldLabel;
            label=label.substr(0,label.find(L'\t'))+L"\t"+keys[pos-std::begin(cmds)];
            MENUITEMINFOW item{sizeof(item)};item.fMask=MIIM_STRING;item.dwTypeData=label.data();
            SetMenuItemInfoW(menu,i,TRUE,&item);
        }
    }
    WORD lastButtons=0;
    WORD heldDirection=0;
    ULONGLONG repeatAt=0;
    void inputMode(bool pad) {
        if (play.padInput==pad) return;
        play.padInput=pad;
        if (pad) {
            if (!keyFocus && play.pointer.x>=0) hovered=-1;
            play.pointer={-1,-1};
        }
        else {heldDirection=0;repeatAt=0;}
        InvalidateRect(window,nullptr,FALSE);
    }
    // Only direction keys repeat. Confirmation, end phase and every
    // destructive or state-changing button remain rising-edge actions.
    WORD repeatDirection(WORD direction,ULONGLONG now) {
        if (!direction) {heldDirection=0;return 0;}
        if (direction!=heldDirection) {heldDirection=direction;repeatAt=now+375;return direction;}
        if (now<repeatAt) return 0;
        repeatAt=now+135;
        return direction;
    }
    ULONGLONG retryPad=0;
    std::chrono::steady_clock::time_point lastPaint{};
    winrt::handle frameClock;
    // Keep the UI thread responsive at animation deadlines, without polling
    // or changing process-wide priorities. Respect any existing adjustment.
    struct MotionPriority {
        bool raised=false;
        void update(bool moving) {
            if (raised==moving) return;
            HANDLE thread=GetCurrentThread();
            const int before=moving?THREAD_PRIORITY_NORMAL:THREAD_PRIORITY_ABOVE_NORMAL;
            if (GetThreadPriority(thread)!=before) {raised=false;return;}
            if (SetThreadPriority(thread,moving?THREAD_PRIORITY_ABOVE_NORMAL:THREAD_PRIORITY_NORMAL)) raised=moving;
        }
        ~MotionPriority() {update(false);}
    } motionPriority;
    bool framePending=false,highResolution=false,scenePending=false;
    std::chrono::steady_clock::time_point sceneDeadline{},limitDeadline{};
    UINT lastLimit=0;
    void applyScale() {
        auto sz=gpu.size();
        float room=std::min(sz.width/760.f,sz.height/510.f)*96.f;
        dpi=std::min(monitorDpi*(1+.15f*scaleStep),std::max(monitorDpi,room));
        InvalidateRect(window,nullptr,FALSE);
    }
    void updateAccess() {
        for (UINT i=0;i<3;++i) {
            CheckMenuItem(accessMenu,810+i,MF_BYCOMMAND|((i==0?play.contrast:i==1?play.symbols:gpu.vsync)?MF_CHECKED:MF_UNCHECKED));
        }
        CheckMenuItem(accessMenu,vibration,MF_BYCOMMAND|(haptics?MF_CHECKED:MF_UNCHECKED));
        CheckMenuRadioItem(accessMenu,813,815,813+scaleStep,MF_BYCOMMAND);
        CheckMenuRadioItem(accessMenu,816,818,816+frameCap,MF_BYCOMMAND);
        const wchar_t* labels[]={L"3D map",L"Focus district",L"Top view",L"AI / replay speed",L"Power",L"Recap",L"Commander info",L"Roster",L"History",L"Campaign",L"Diplomacy",L"IRIS",L"Lighting",L"Landing",L"Relay",L"Flyover",L"IRIS advice"};
        for (UINT i=0;i<keys.size();++i) {
            std::wstring label=std::wstring(labels[i])+L"\t"+keys[i];
            ModifyMenuW(keysMenu,830+i,MF_BYCOMMAND|MF_STRING,830+i,label.c_str());
        }
    }
    void installControls(HMENU menu,bool testing) {
        isolated=testing;monitorDpi=dpi;
        accessMenu=CreatePopupMenu();
        keysMenu=CreatePopupMenu();
        const wchar_t* names[]={L"High contrast",L"Player numbers",L"V-Sync",L"Interface   100%",L"Interface   115%",L"Interface   130%",L"No frame limit",L"60 fps limit",L"30 fps limit"};
        for (UINT i=0;i<std::size(names);++i) {
            if (i==3 || i==6) AppendMenuW(accessMenu,MF_SEPARATOR,0,nullptr);
            AppendMenuW(accessMenu,MF_STRING,810+i,names[i]);
        }
        for (UINT i=0;i<keys.size();++i) AppendMenuW(keysMenu,MF_STRING,830+i,L"");
        AppendMenuW(keysMenu,MF_STRING,850,L"Restore shortcuts");
        AppendMenuW(accessMenu,MF_POPUP,UINT_PTR(keysMenu),L"Rebind shortcut");
        AppendMenuW(accessMenu,MF_STRING,photoCamera,L"Photo mode    /    F12 to save\tF6");
        AppendMenuW(accessMenu,MF_STRING,vibration,L"Controller vibration");
        AppendMenuW(menu,MF_POPUP,UINT_PTR(accessMenu),L"&Options");
        auto get=[&](const wchar_t* key,int fallback){return GetPrivateProfileIntW(L"Controls",key,fallback,graphicsIni.c_str());};
        haptics=get(L"Vibration",1)!=0;
        play.contrast=get(L"Contrast",0)!=0;play.symbols=get(L"Numbers",0)!=0;
        gpu.vsync=get(L"Vsync",1)!=0;scaleStep=std::min(2u,get(L"Scale",0));frameCap=std::min(2u,get(L"Cap",0));
        wchar_t saved[64]{};
        GetPrivateProfileStringW(L"Controls",L"Keys",L"",saved,64,graphicsIni.c_str());
        std::set<wchar_t> unique(saved,saved+wcslen(saved));
        if (wcslen(saved)==keys.size() && unique.size()==keys.size() && *unique.begin()>=L'A' && *unique.rbegin()<=L'Z') keys=saved;
        play.keyLabel=[this](wchar_t action){auto pos=defaultKeys.find(action);return pos==std::wstring::npos?action:keys[pos];};
        updateAccess();updateMenuKeys(menu);
        if (!testing) SetTimer(window,19,25,nullptr);
    }
    void persistControls() {
        std::error_code ec;
        fs::create_directories(graphicsIni.parent_path(),ec);
        auto put=[&](const wchar_t* key,UINT n) {WritePrivateProfileStringW(L"Controls",key,std::to_wstring(n).c_str(),graphicsIni.c_str());};
        put(L"Vibration",haptics);
        put(L"Scale",scaleStep);put(L"Contrast",play.contrast);put(L"Numbers",play.symbols);put(L"Vsync",gpu.vsync);put(L"Cap",frameCap);
        WritePrivateProfileStringW(L"Controls",L"Keys",keys.c_str(),graphicsIni.c_str());
        updateAccess();updateMenuKeys(GetMenu(window));applyScale();
    }
    bool access(UINT id) {
        if (id==vibration) {haptics=!haptics;stopPad();}
        else if (id==810) play.contrast=!play.contrast;
        else if (id==811) play.symbols=!play.symbols;
        else if (id==812) gpu.vsync=!gpu.vsync;
        else if (id>=813 && id<=815) scaleStep=id-813;
        else if (id>=816 && id<=818) frameCap=id-816;
        else if (id==850) keys=defaultKeys;
        else if (id>=830 && id<830+keys.size()) {
            binding=int(id-830);
            SetWindowTextW(window,L"Press A–Z to assign this shortcut    ·    Esc to cancel");
            return true;
        } else return false;
        persistControls();return true;
    }
    bool remap(WPARAM& key) {
        if (binding>=0) {
            if (key>='A' && key<='Z') {
                auto idx=keys.find(wchar_t(key));
                if (idx!=std::wstring::npos) std::swap(keys[idx],keys[binding]);
                else keys[binding]=wchar_t(key);
                persistControls();
            } else if (key!=VK_ESCAPE) return true;
            binding=-1;
            SetWindowTextW(window,(RISK_WINDOW_TITLE+board().name).c_str());
            return true;
        }
        if (modifier(VK_CONTROL) || play.overlay() || play.handoff || play.picking()) return false;
        if (key>='A' && key<='Z') {
            auto idx=keys.find(wchar_t(key));
            if (idx==std::wstring::npos) return true;
            key=defaultKeys[idx];
        }
        return false;
    }
    void pointDistrict(int dx,int dy,int cycleBy=0) {
        auto& pts=view.markers;
        if (pts.empty()) return;
        int next=-1;
        float best=1e10f;
        if (cycleBy) {
            int count=int(pts.size());
            next=hovered<0 || hovered>=count?(cycleBy>0?0:count-1):(hovered+count+cycleBy)%count;
            play.focus=-1;
        } else if (hovered<0 || size_t(hovered)>=pts.size()) {
            for (size_t i=0;i<pts.size();++i) {
                if (next<0) next=int(i);
                if (play.game->cells[i].owner==play.game->current) {next=int(i);break;}
            }
        } else {
            auto a=pts[hovered];
            for (size_t i=0;i<pts.size();++i) {
                float x=pts[i].x-a.x,y=pts[i].y-a.y;
                float ahead=x*dx+y*dy,side=std::abs(x*dy-y*dx);
                if (ahead<1) continue;
                float cost=ahead+side*2+side*side/ahead;
                if (cost<best) {best=cost;next=int(i);}
            }
        }
        if (next>=0) {
            hovered=next;keyFocus=true;
            if (view.moving() || !view.overMap(pts[next].x,pts[next].y)) {manualView();view.command(focusSite,next,true);}
        }
        InvalidateRect(window,nullptr,FALSE);
    }
    bool actionKey(UINT key) {
        if (key==VK_ESCAPE && play.fieldBattle.demo) return viewCommand(previewClash);
        if (key==VK_F3 && !play.overlay() && !play.picking() && !play.watchingFilm())
            return play.command(followClashes,board());
        if (key==VK_ESCAPE && play.fieldBattle.following) {
            play.fieldBattle.following=false;view.endPreview(true,true);
            InvalidateRect(window,nullptr,FALSE);return true;
        }
        if (play.watchingFilm() && (key==VK_ESCAPE || key==VK_RETURN || key==VK_SPACE)) {
            play.skipFilm();return true;
        }
        if (key==VK_ESCAPE && play.landingSite>=0 && (!play.game || view.previewing())) {
            play.stopLanding();view.endPreview(true);return true;
        }
        if (play.timelineKey(key)) return true;
        if (play.overlay() || play.handoff || play.picking()) return false;
        if (play.game && !play.tape && !play.choosingAction() && (key==VK_PRIOR || key==VK_NEXT)) {
            pointDistrict(0,0,key==VK_PRIOR?-1:1);
            return true;
        }
        int delta=(key==VK_UP || key==VK_LEFT)?-1:(key==VK_DOWN || key==VK_RIGHT)?1:0;
        if (key==VK_TAB && play.game && !play.tape) return play.navigate(modifier(VK_SHIFT)?-1:1,false);
        if (!play.game && (key==VK_UP || key==VK_DOWN)) return play.navigate(delta,false);
        if (play.focus>=0) {
            if (delta) return play.navigate(delta,false);
            if (key==VK_RETURN) return play.navigate(0,true);
            if (key==VK_ESCAPE) {
                play.focus=-1;
                if (play.choosingAction()) play.command(cancelTarget,board());
                InvalidateRect(window,nullptr,FALSE);return true;
            }
        }
        if (play.game && !play.tape && delta) {
            pointDistrict(key==VK_LEFT || key==VK_RIGHT?delta:0,key==VK_UP || key==VK_DOWN?delta:0);
            return true;
        }
        if (key==VK_RETURN && keyFocus && play.game && hovered>=0) {
            selectDistrict(hovered);return true;
        }
        if (key==VK_ESCAPE) keyFocus=false;
        return false;
    }
    void controller(WORD pressed) {
        if (!pressed) return;
        inputMode(true);
        if (play.watchingFilm()) {if (pressed&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B)) play.skipFilm();return;}
        auto button=[&](WORD mask){return !!(pressed&mask);};
        UINT k=button(XINPUT_GAMEPAD_A)?VK_RETURN:button(XINPUT_GAMEPAD_B)?VK_ESCAPE:
          button(XINPUT_GAMEPAD_DPAD_UP)?VK_UP:button(XINPUT_GAMEPAD_DPAD_DOWN)?VK_DOWN:
          button(XINPUT_GAMEPAD_DPAD_LEFT)?VK_LEFT:button(XINPUT_GAMEPAD_DPAD_RIGHT)?VK_RIGHT:0;
        bool lb=button(XINPUT_GAMEPAD_LEFT_SHOULDER),rb=button(XINPUT_GAMEPAD_RIGHT_SHOULDER);
        if (play.photoAt) {
            if (button(XINPUT_GAMEPAD_START)) k=VK_ESCAPE;
            if (button(XINPUT_GAMEPAD_LEFT_THUMB)) k=VK_HOME;
            photoKey(k);return;
        }
        if (play.reportOpen) {
            if (k==VK_RETURN || k==VK_ESCAPE || button(XINPUT_GAMEPAD_START)) play.command(statistics,board());
            return;
        }
        if (binding>=0) {if (k==VK_ESCAPE) {WPARAM esc=k;remap(esc);}return;}
        if (button(XINPUT_GAMEPAD_START)) {menuKey(VK_F2);return;}
        if (commands.active()) {menuKey(lb?VK_PRIOR:rb?VK_NEXT:k);return;}
        if (play.library || play.tape) {
            if (play.tape && k==VK_ESCAPE && play.fieldBattle.following) {actionKey(k);return;}
            if (play.tape && button(XINPUT_GAMEPAD_X)) {play.timeline(markIn);return;}
            if (play.tape && button(XINPUT_GAMEPAD_Y)) {play.timeline(markOut);return;}
            if (play.tape && button(XINPUT_GAMEPAD_LEFT_THUMB)) {play.timeline(previewHighlight);return;}
            if (play.tape && button(XINPUT_GAMEPAD_RIGHT_THUMB)) {play.timeline(saveHighlight);return;}
            play.timelineKey(play.library && button(XINPUT_GAMEPAD_X)?VK_INSERT:rb?'F':lb?VK_HOME:k);
            return;
        }
        if (play.overlay() || play.handoff) {
            if (play.campaignPage && button(XINPUT_GAMEPAD_X)) k='C';
            if (play.campaignPage && button(XINPUT_GAMEPAD_Y)) k='R';
            if (play.pactsOpen && (lb||rb||button(XINPUT_GAMEPAD_X))) k=lb?'1':rb?'3':'2';
            play.campaignKey(k,board());return;
        }
        if (play.picking()) {
            if (lb || rb) k=play.playerSetup()?(lb?VK_SUBTRACT:VK_ADD):
                UINT('1'+(play.rosterSeat+play.rosterSeats()+(lb?-1:1))%play.rosterSeats());
            if (play.playerSetup() && button(XINPUT_GAMEPAD_X)) k=VK_SPACE;
            play.rosterKey(k,board());return;
        }
        if (play.choosingAction()) {
            if (k==VK_ESCAPE) play.command(cancelTarget,board());
            else if (k==VK_RETURN) play.navigate(0,true);
            else if (k==VK_UP || k==VK_DOWN || k==VK_LEFT || k==VK_RIGHT)
                play.navigate(k==VK_UP || k==VK_LEFT?-1:1,false);
            return;
        }
        if (button(XINPUT_GAMEPAD_BACK)) {if(play.game) play.command(writeSave,board());else resume();return;}
        if (button(XINPUT_GAMEPAD_RIGHT_THUMB)) {viewCommand(toggle3D);return;}
        if (button(XINPUT_GAMEPAD_LEFT_THUMB)) {viewCommand(fitCity);return;}
        if (play.game && ((pressed|lastButtons)&XINPUT_GAMEPAD_X) && (k==VK_LEFT || k==VK_RIGHT)) {
            actionKey(k==VK_LEFT?VK_PRIOR:VK_NEXT);return;
        }
        if (button(XINPUT_GAMEPAD_X)) {
            if (play.focus>=0 && play.game) {
                play.focus=-1;keyFocus=hovered>=0;
                InvalidateRect(window,nullptr,FALSE);
            } else if (!play.focusAction(play.recommendation().action)) play.navigate(1,false);
            return;
        }
        if (button(XINPUT_GAMEPAD_Y)) {
            if (!play.game) play.command(rosterOpen,board());
            else if (play.aiTurn()) play.command(fastForward,board());
            else if (play.game->validate(play.game->current,{Order::EndPhase})) {
                keyFocus=hovered>=0;play.command(nextPhase,board());
            } else viewCommand(tacticalAdvice);
            return;
        }
        if (lb || rb) {
            if (!play.game) cycle(lb?-1:1);
            else if (play.aiTurn()) play.command(fastForward,board());
            else if (rb) viewCommand(tacticalAdvice);
            else play.command(commanderPower,board());
            return;
        }
        if (k==VK_RETURN && !play.game && play.focus<0) {play.command(startMatch,board());return;}
        if (k==VK_RETURN && play.game && play.focus<0) {
            if (play.game->winner>=0) {play.focusAction(leaveMatch);return;}
            if (hovered<0) {viewCommand(tacticalAdvice);return;}
            keyFocus=true;
        }
        if (!actionKey(k)) {
            if (k==VK_ESCAPE) {
                if (play.game && !play.targeting()) {hovered=selected=-1;viewCommand(fitCity);}
                else play.command(cancelTarget,board());
            }
            else if (!play.game && (k==VK_LEFT || k==VK_RIGHT)) cycle(k==VK_LEFT?-1:1);
        }
    }
    int padIndex=-1;
    bool haptics=true,rumbling=false;
    ULONGLONG rumbleEnd=0,rumbleEvent=0;
    void stopPad() {
        if (rumbling && padIndex>=0) {
            XINPUT_VIBRATION off{};
            XInputSetState(padIndex,&off);
        }
        rumbling=false;
    }
    void updatePad(ULONGLONG now) {
        const auto& fight=play.fieldBattle;
        if (!haptics || isolated || play.photoAt || play.overlay() || play.watchingFilm() ||
            commands.active() || !fight.action.active() || play.fast) {stopPad();return;}
        const auto t=fight.time(FieldPlayback::nowMs());
        if (fight.began==rumbleEvent || t<.92f || t>1.21f) return;
        rumbleEvent=fight.began;
        const bool heavy=fight.action.critical || fight.action.orbital || fight.action.base;
        XINPUT_VIBRATION pulse{WORD(heavy?24500:11200),WORD(heavy?16700:7800)};
        rumbling=XInputSetState(padIndex,&pulse)==ERROR_SUCCESS;
        rumbleEnd=now+(heavy?165:85);
    }
    void pollPad() {
        auto now=GetTickCount64();
        HWND active=GetForegroundWindow();
        if (rumbling && (now>=rumbleEnd || active!=window || menuOpen || IsIconic(window))) stopPad();
        bool dialog=play.hasDialog && active && GetWindow(active,GW_OWNER)==window;
        if (now<retryPad || menuOpen || (active!=window && !dialog) || IsIconic(window)) return;
        XINPUT_STATE pad{};
        if (padIndex<0) {
            // Let the active shot finish before probing four disconnected slots.
            // Never defer an existing pad or the first scan after launch.
            if (retryPad && now-retryPad<2000 && (play.fieldBattle.action.active() || view.moving())) return;
            for (int i=0;i<XUSER_MAX_COUNT;++i) if (XInputGetState(i,&pad)==ERROR_SUCCESS) {
                padIndex=i;lastButtons=pad.Gamepad.wButtons;heldDirection=0;
                inputMode(true);return;
            }
        }
        if (padIndex<0 || XInputGetState(padIndex,&pad)!=ERROR_SUCCESS) {
            if (padIndex>=0) {stopPad();inputMode(false);}
            retryPad=now+1100;lastButtons=0;padIndex=-1;return;
        }
        auto& p=pad.Gamepad;
        WORD pressed=WORD(p.wButtons&~lastButtons);lastButtons=p.wButtons;
        if (dialog) {
            // Only handle the game's own active message box. File choosers keep native input.
            HWND control=GetFocus();
            if (pressed&XINPUT_GAMEPAD_B) {
                int back=GetDlgItem(active,IDCANCEL)?IDCANCEL:GetDlgItem(active,IDNO)?IDNO:IDOK;
                SendMessageW(active,WM_COMMAND,back,0);
            } else if ((pressed&XINPUT_GAMEPAD_A) && control && GetParent(control)==active)
                SendMessageW(control,BM_CLICK,0,0);
            else if (pressed&(XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT|XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN))
                SendMessageW(active,WM_NEXTDLGCTL,!!(pressed&(XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_UP)),0);
            return;
        }
        updatePad(now);
        constexpr WORD arrows=XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT;
        WORD direction=p.wButtons&arrows;
        if (!play.photoAt && !direction && (commands.active() || play.picking() || play.library || play.overlay() ||
                           play.choosingAction() || play.focus>=0 || !play.game)) {
            int x=p.sThumbLX,y=p.sThumbLY;
            if (std::max(std::abs(x),std::abs(y))>19000)
                direction=std::abs(x)>std::abs(y)?(x<0?XINPUT_GAMEPAD_DPAD_LEFT:XINPUT_GAMEPAD_DPAD_RIGHT):
                                                   (y<0?XINPUT_GAMEPAD_DPAD_DOWN:XINPUT_GAMEPAD_DPAD_UP);
        }
        const auto repeat=repeatDirection(direction,now);
        if (!pressed && repeat) pressed=repeat;
        if (pressed) {controller(pressed);return;}
        if (!commands.active() && !play.overlay() && !play.picking() && !play.exchanging() &&
            !play.watchingFilm() && !play.handoff && (play.photoAt || play.focus<0) && view.enabled) {
            auto axis=[](SHORT v){
                float a=std::max(0,std::abs(int(v))-9000)/23768.f;
                return std::copysign(a*(.32f+.68f*a),float(v));
            };
            float x=axis(p.sThumbRX),y=axis(p.sThumbRY),px=axis(p.sThumbLX),py=axis(p.sThumbLY);
            if (!play.photoAt && !play.game) px=py=0;
            int zoom=int(p.bRightTrigger)-p.bLeftTrigger;
            if (x || y || px || py || std::abs(zoom)>30) {
                inputMode(true);manualView();
                if (x || y) view.drag(x*9,-y*8,true);
                if (px || py) view.drag(-px*10,py*10,false);
                if (std::abs(zoom)>30) view.zoomAt(split/2,gpu.size().height/pixels(2),zoom/1800.f);
                InvalidateRect(window,nullptr,FALSE);
            }
        }
    }
    // A window timer rounds short waits up to a scheduler tick. A waitable
    // timer can wake the message loop at the deadline without blocking input.
    bool waitFrame(double milliseconds) {
        if (!frameClock) {
            frameClock.attach(CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                      TIMER_MODIFY_STATE|SYNCHRONIZE));
            highResolution=bool(frameClock);
            if (!frameClock) frameClock.attach(CreateWaitableTimerW(nullptr,FALSE,nullptr));
        }
        LARGE_INTEGER due{};
        due.QuadPart=-std::max<LONGLONG>(1,LONGLONG(std::ceil(milliseconds*10000)));
        framePending=frameClock && SetWaitableTimer(frameClock.get(),&due,0,nullptr,nullptr,FALSE);
        return framePending;
    }
    static std::chrono::nanoseconds period(UINT cap) {
        return std::chrono::nanoseconds(cap==2?33333334:16666667);
    }
    // Carry small timing errors forward instead of adding the timer's
    // wake-up cost to every frame. Rebase after a stall to avoid bursts.
    static auto advance(std::chrono::steady_clock::time_point deadline,
                        std::chrono::steady_clock::time_point now,UINT cap) {
        const auto step=period(cap);
        if (deadline==std::chrono::steady_clock::time_point{} ||
            now-deadline>step || deadline>now) deadline=now;
        return std::max(deadline+step,now+step*3/4);
    }
    // WM_TIMER remains the fallback during modal dialogs. An expired scene
    // deadline is already ready. Don't pay a second timer tick after Present.
    void queueScene() {
        if (framePending) return;
        if (play.photoAt || !view.enabled || commands.active() || play.overlay() || play.watchingFilm() ||
            !(play.fieldBattle.action.active() || view.moving() || play.landingSite>=0 || (view.weatherMoving && view.animated))) {
            motionPriority.update(false);
            sceneDeadline={};
            return;
        }
        motionPriority.update(play.fieldBattle.action.active() || view.moving());
        using namespace std::chrono;
        sceneDeadline=frameCap?limitDeadline:advance(sceneDeadline,lastPaint,0);
        auto now=steady_clock::now();
        scenePending=now>=sceneDeadline || waitFrame(duration<double,std::milli>(sceneDeadline-now).count());
    }
    void wakeFrame() {
        framePending=false;
        if (scenePending) {
            scenePending=false;
            if (play.animationRunning()) play.animate();
        }
        InvalidateRect(window,nullptr,FALSE);
    }
    void paintLimited() {
        // Pointer and controller updates between ticks can share the next
        // paint. The wake-up invalidates the complete client area.
        if (scenePending && framePending) return;
        auto now=std::chrono::steady_clock::now();
        if (lastLimit!=frameCap) {
            lastLimit=frameCap;
            limitDeadline=frameCap?lastPaint+period(frameCap):decltype(limitDeadline){};
        }
        if (frameCap && now<limitDeadline) {
            double remaining=std::chrono::duration<double,std::milli>(limitDeadline-now).count();
            if (framePending || waitFrame(remaining)) return;
            if (SetTimer(window,20,UINT(std::ceil(remaining)),nullptr)) return;
        }
        KillTimer(window,20);
        if (framePending && !scenePending) {CancelWaitableTimer(frameClock.get());framePending=false;}
        if (frameCap) limitDeadline=advance(limitDeadline,now,frameCap);
        lastPaint=now;render();
    }
    void runWindow() {
        for (;;) {
            MSG m{};
            if (scenePending && !framePending) wakeFrame();
            if (framePending) {
                HANDLE timer=frameClock.get();
                auto result=MsgWaitForMultipleObjectsEx(1,&timer,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                if (result==WAIT_FAILED) winrt::throw_last_error();
                if (result==WAIT_OBJECT_0) {
                    wakeFrame();
                    continue;
                }
                if (!PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) continue;
                if (m.message==WM_QUIT) break;
            } else {
                int result=GetMessageW(&m,nullptr,0,0);
                if (result<0) winrt::throw_last_error();
                if (!result) break;
            }
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
