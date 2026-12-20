// The edit is a native Unicode control (including paste and IME). The
// result list is a clipped child so moving symbols never flash through it.
namespace {
// Window timers 5 and 6 already drive street tiles and terrain.
constexpr UINT findTimer=7,expireIndex=8;
constexpr COLORREF fieldColor=RGB(39,39,41);
template<class T> bool finished(std::future<T>& work){
    return work.valid() && work.wait_for(std::chrono::seconds(0))==std::future_status::ready;
}
}
void MapWindow::searchLayout(){
    auto& f=finder;
    if(!f.edit)return;
    auto b=f.box;
    int h=px(21);
    MoveWindow(f.edit,b.left+px(31),(b.top+b.bottom-h)/2,b.right-b.left-px(58),h,TRUE);
    if(!f.active || f.query.empty()){
        ShowWindow(f.list,SW_HIDE);
        return;
    }
    int w=std::min<int>(px(386),width-b.left-px(17));
    f.visible=std::clamp<int>(f.rows.size(),1,std::clamp<int>((height-b.bottom-px(24))/px(48),1,7));
    f.first=std::clamp(f.first,0,std::max(0,int(f.rows.size())-f.visible));
    h=px(10)+f.visible*px(48);
    auto shape=CreateRoundRectRgn(0,0,w+1,h+1,px(16),px(16));
    if(!SetWindowRgn(f.list,shape,FALSE))DeleteObject(shape);
    SetWindowPos(f.list,HWND_TOP,b.left,b.bottom+px(5),w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(f.list,nullptr,FALSE);
}
void MapWindow::startSearch(){
    if(readings || !finder.edit)return;
    dismiss();
    auto& f=finder;
    KillTimer(window,expireIndex);
    if(!f.active){
        f.active=true;
        SetWindowTextW(f.edit,L"");
        ShowWindow(f.edit,SW_SHOWNA);
        SetFocus(f.edit);
        InvalidateRect(window,&f.box,FALSE);
    }
    SendMessageW(f.edit,EM_SETSEL,0,-1);
}
void MapWindow::stopSearch(){
    auto& f=finder;
    if(!f.active)return;
    f.active=false;++f.serial;f.query.clear();f.live.clear();f.rows.clear();
    f.needReports=f.wantOnline=f.wantCity=f.pendingEnter=false;f.pendingShip=0;
    if(GetFocus()==f.edit)SetFocus(window);
    ShowWindow(f.list,SW_HIDE);ShowWindow(f.edit,SW_HIDE);
    KillTimer(window,findTimer);
    SetTimer(window,expireIndex,30000,nullptr);
    InvalidateRect(window,&f.box,FALSE);
}
void MapWindow::typeSearch(){
    auto& f=finder;
    if(!f.active)return;
    wchar_t value[97]{};
    GetWindowTextW(f.edit,value,97);
    f.query=value;f.typed=GetTickCount64();++f.serial;
    f.index=f.first=0;f.down=f.hover=-1;f.pendingShip=0;
    f.failed=f.wantOnline=f.needReports=f.pendingEnter=false;
    f.cityText=search::cityQuery(f.query);
    f.wantCity=!f.cityText.empty() && (f.cityText!=f.cachedCity || f.cachedLanguage!=prefs->language);
    f.live.clear();f.rows.clear();
    if(!search::fold(f.query).empty()){
        // The model stays on the tray thread. Its next submission gives us
        // a fresh snapshot including contacts outside the density limit.
        f.needReports=true;f.wantOnline=f.cityText.find(L',')==wstring::npos;
        PostMessageW(host,mapEvent,RedrawMap,0);
        SetTimer(window,findTimer,60,nullptr);
        checkSearch();
    }else{
        f.query.clear();
        KillTimer(window,findTimer);
    }
    searchLayout();
    InvalidateRect(window,&f.box,FALSE);
}
void MapWindow::showMatches(){
    auto& f=finder;
    if(!f.active || f.query.empty())return;
    auto old=f.rows;
    f.rows=f.live;
    const Tick now=utcSeconds();
    f.rows.erase(std::remove_if(f.rows.begin(),f.rows.end(),[&](auto& r){
        auto at=r.report?reportedAt(r.key.type,*r.report):0;
        return at && at+prefs->reportAge()<now;
    }),f.rows.end());
    search::combine(f.rows,search::catalog(f.query,*prefs));
    // Merge the provider first so a duplicate atlas marker keeps its
    // region and country in the dropdown. Object results still sort first.
    if(!f.cityText.empty() && f.cachedCity==f.cityText && f.cachedLanguage==prefs->language){
        auto hits=f.cities;
        for(auto& hit:hits)
            hit.miles=distanceMiles(f.origin.lat,f.origin.lon,hit.place.lat,hit.place.lon);
        search::combine(f.rows,std::move(hits));
    }
    if(f.atlas && f.parks==prefs->on(Parks))
        search::combine(f.rows,search::localPlaces(*f.atlas,f.origin,f.query));
    // Let late results sort into the correct section. Keep the keyboard
    // choice by identity and never change a target under a pressed button.
    auto matches=[](const search::Result& a,const search::Result& b){
        if(a.key.type!=Count || b.key.type!=Count)return a.key==b.key;
        return a.kind==b.kind && a.place.name==b.place.name && a.place.lat==b.place.lat && a.place.lon==b.place.lon;
    };
    if(f.down>=0){
        for(auto& a:old)for(auto& b:f.rows)if(matches(a,b)){a=b;break;}
        f.rows=std::move(old);
    }else if(f.index>0 && f.index<int(old.size())){
        auto found=std::find_if(f.rows.begin(),f.rows.end(),[&](auto& r){return matches(r,old[f.index]);});
        if(found!=f.rows.end())f.index=int(found-f.rows.begin());
    }
    f.index=std::clamp(f.index,0,std::max(0,int(f.rows.size())-1));
    searchLayout();
}
void MapWindow::checkSearch(){
    auto& f=finder;
    if(!f.active || f.query.empty())return;
    Tick now=GetTickCount64();
    const auto center=location.valid()?location:home;
    bool update=false;
    if(finished(f.building)){
        try{f.atlas=f.building.get();}catch(...){f.atlas=std::make_shared<search::Atlas>();}
        update=true;
    }
    if(!f.building.valid() && (!f.atlas || f.parks!=prefs->on(Parks) || f.language!=prefs->language ||
                              center.lat!=f.origin.lat || center.lon!=f.origin.lon)){
        f.atlas.reset();f.origin=center;
        bool parks=f.parks=prefs->on(Parks);
        auto language=f.language=prefs->language;
        try{
            f.building=std::async(std::launch::async,[center,parks,language]{
                auto index=std::make_shared<search::Atlas>();
                search::addPlaces(*index,center);
                if(parks)search::addParks(*index,language);
                return index;
            });
        }catch(...){f.atlas=std::make_shared<search::Atlas>();}
    }
    if(finished(f.cityWork)){
        search::Reply reply;
        try{reply=f.cityWork.get();}catch(...){reply.failed=true;}
        f.nextCity=std::max(f.nextCity,now+1000ull*reply.retry);
        if(f.wantCity && f.cityText==f.sentCity && prefs->language==f.sentLanguage){
            f.wantCity=false;update=true;
            if(reply.failed)f.failed=true;
            else{
                f.cachedCity=f.sentCity;f.cachedLanguage=f.sentLanguage;
                f.cities=std::move(reply.results);
            }
        }
    }
    if(f.wantCity && now>=f.typed+480){
        if(now>f.typed+5300 || f.nextCity>f.typed+5300){
            f.wantCity=false;f.failed=true;update=true;
        }else if(!f.cityWork.valid() && now>=f.nextCity){
            f.sentCity=f.cityText;f.sentLanguage=prefs->language;
            f.nextCity=now+800;
            try{f.cityWork=std::async(std::launch::async,search::cities,f.sentCity,f.sentLanguage);}
            catch(...){f.wantCity=false;f.failed=true;update=true;}
        }
    }
    if(finished(f.online)){
        search::Reply more;
        try{more=f.online.get();}catch(...){more.failed=true;}
        auto& next=f.provider==Aircraft?f.nextAir:f.nextSea;
        next=std::max(next,now+1000ull*more.retry);
        if(f.request==f.serial && prefs->readingOn(f.provider)){
            f.failed|=more.failed;
            if(f.provider==Marine && !more.results.empty()){
                f.shipCache=more.results;f.shipCacheUntil=now+30000;
                f.shipOrigin=center;f.movingOnly=prefs->hideStationary;
            }
            search::combine(f.live,std::move(more.results));update=true;
        }
    }
    if(update)showMatches();
    if(f.wantOnline && !f.needReports && f.atlas && now>=f.typed+650){
        auto query=search::lookup(f.query,*prefs);
        auto& next=query.type==Aircraft?f.nextAir:f.nextSea;
        bool exact=std::any_of(f.rows.begin(),f.rows.end(),[](const auto& hit){
            return !hit.rank && hit.kind!=search::Catalog;
        });
        if(query.type==Count || exact || now>f.typed+1800 || next>f.typed+1600)f.wantOnline=false;
        else if(!f.online.valid() && now>=next){
            f.wantOnline=false;f.request=f.serial;f.provider=query.type;
            next=now+(query.type==Aircraft?10000:query.more.empty()?6000:12000);
            auto c=*prefs;c.place=center;
            try{f.online=std::async(std::launch::async,search::fetch,query,c,flightLedger);}
            catch(...){f.failed=true;}
        }
    }
    if(f.online.valid() && f.request==f.serial && now>f.typed+5300){
        ++f.serial;f.failed=true; // An old response must never revive a dismissed list.
    }
    if(f.pendingEnter && !f.wantCity && !f.needReports && !f.building.valid() && !f.rows.empty()){
        f.pendingEnter=false;chooseMatch(f.index);
        if(!f.active)return;
    }
    if(!f.busy()){
        KillTimer(window,findTimer);
        InvalidateRect(f.list,nullptr,FALSE);
        if(f.pendingShip){
            unsigned wanted=f.pendingShip;f.pendingShip=0;
            for(int i=0;i<int(f.rows.size());++i){
                if(f.rows[i].key.type==Marine && f.rows[i].key.track==wanted){chooseMatch(i);return;}
            }
        }
    }
    InvalidateRect(window,&f.box,FALSE);
}
void MapWindow::chooseMatch(int index){
    auto& f=finder;
    if(index<0 || index>=int(f.rows.size()))return;
    auto& r=f.rows[index];
    if(r.key.type!=Count && !prefs->readingOn(r.key.type))return;
    // A fast Enter can arrive before the identifier batch. Wait only
    // for this bounded search, and cancel on edit, blur, or Escape.
    if(r.kind==search::Catalog && (f.wantOnline || (f.online.valid() && f.request==f.serial))){
        f.pendingShip=r.key.track;f.index=index;
        InvalidateRect(f.list,nullptr,FALSE);
        return;
    }
    if(focus!=r.key.type)focus=Count;
    if(r.kind==search::City)newsTown=r.place;
    search::center(manual,location,r,map.image.picks);
    pan={};pointer={-1,-1};
    stopSearch();
    InvalidateRect(window,nullptr,FALSE);
    PostMessageW(host,mapEvent,manual.catalogShip.empty()?RefreshMap:RedrawMap,0);
}
void MapWindow::searchKey(UINT k){
    auto& f=finder;
    if(k==VK_ESCAPE || k==VK_TAB){stopSearch();return;}
    if(k==VK_RETURN){
        // Don't jump to a partial atlas match while the exact town is
        // still loading. Explicit choices and exact matches are immediate.
        const bool partial=f.wantCity && f.index==0 && !f.rows.empty() &&
                           f.rows.front().key.type==Count && f.rows.front().rank>0;
        if((f.rows.empty() && f.busy()) || partial)f.pendingEnter=true;
        else chooseMatch(f.index);
        return;
    }
    f.pendingEnter=false;
    if(f.rows.empty())return;
    f.pendingShip=0;
    int step=(k==VK_PRIOR || k==VK_NEXT)?f.visible:1;
    f.index=std::clamp(f.index+(k==VK_UP || k==VK_PRIOR?-step:step),0,int(f.rows.size())-1);
    f.first=std::clamp(f.first,f.index-f.visible+1,f.index);f.hover=-1;
    InvalidateRect(f.list,nullptr,FALSE);
}
LRESULT CALLBACK MapWindow::searchControl(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    auto& self=*reinterpret_cast<MapWindow*>(data);
    auto& f=self.finder;
    if(msg==WM_MOUSEWHEEL && !f.rows.empty()){
        self.searchKey(GET_WHEEL_DELTA_WPARAM(wp)>0?VK_UP:VK_DOWN);return 0;
    }
    if(hwnd==f.edit){
        if(msg==WM_KEYDOWN){
            if(wp==VK_RETURN || wp==VK_TAB || wp==VK_ESCAPE || wp==VK_UP || wp==VK_DOWN || wp==VK_PRIOR || wp==VK_NEXT){
                self.searchKey(UINT(wp));return 0;
            }
            if(GetKeyState(VK_CONTROL)&0x8000){
                if(wp=='A' || wp=='F'){SendMessageW(hwnd,EM_SETSEL,0,-1);return 0;}
                if(wp=='W' || wp=='Q' || wp==VK_OEM_COMMA || wp==VK_HOME){
                    self.stopSearch();self.key(UINT(wp));return 0;
                }
            }
        }
        if(msg==WM_CHAR && (wp==VK_RETURN || wp==VK_ESCAPE || wp==VK_TAB || wp==1 || wp==6))return 0;
    }else{
        if(msg==WM_ERASEBKGND)return 1;
        if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
        if(msg==WM_MOUSELEAVE){f.hover=-1;InvalidateRect(hwnd,nullptr,FALSE);return 0;}
        if(msg==WM_CAPTURECHANGED){f.down=-1;return 0;}
        if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONUP || msg==WM_MOUSEMOVE){
            int y=GET_Y_LPARAM(lp)-self.px(5);
            int i=f.first+y/self.px(48);
            RECT r;GetClientRect(hwnd,&r);
            if(y<0 || GET_X_LPARAM(lp)<0 || GET_X_LPARAM(lp)>=r.right || i>=f.first+f.visible || i>=int(f.rows.size()))i=-1;
            if(msg==WM_LBUTTONDOWN){f.down=i;SetCapture(hwnd);}
            if(msg==WM_LBUTTONUP){
                int pressed=f.down;ReleaseCapture();
                if(i>=0 && pressed==i)self.chooseMatch(i);
                return 0;
            }
            TRACKMOUSEEVENT event{sizeof(event),TME_LEAVE,hwnd,0};TrackMouseEvent(&event);
            if(i>=0)SetCursor(LoadCursorW(nullptr,IDC_HAND));
            if(f.hover!=i){f.hover=i;InvalidateRect(hwnd,nullptr,FALSE);}
            return 0;
        }
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}
void MapWindow::paintMatches(HDC dc,RECT r){
    auto& f=finder;
    fill(dc,r,RGB(34,34,36));
    if(f.rows.empty()){
        bool busy=f.busy();
        label(dc,normal,tr(busy?L"Updating…":f.failed?L"Search failed. Check your internet connection.":L"No results"),
              {px(14),0,r.right-px(10),r.bottom},muted);
    }
    for(int row=0;row<f.visible && f.first+row<int(f.rows.size());++row){
        int i=f.first+row,y=px(5)+row*px(48);
        auto& result=f.rows[i];
        if(i==(f.hover<0?f.index:f.hover))
            pill(dc,{px(5),y,r.right-px(5),y+px(47)},px(6),RGB(54,54,57));
        auto& p=result.place;
        auto id=result.key.type;
        wstring name=p.name;
        wstring kind;
        if(id!=Count){
            MapPicks::Mark mark{0,0,35,result.key};
            if(result.report)mark.glyph=result.report->glyph;
            if(result.kind==search::Catalog)mark.glyph=Glyph::Cruise;
            mark.highlight(dc,float(px(25)),float(y+px(24)),.93f*dpi/96,false);
            kind=tr(readingName(id));
            if(result.kind==search::Catalog){
                bool checking=f.wantOnline || (f.online.valid() && f.request==f.serial);
                kind+=L"  ·  "+wstring(tr(checking?L"Updating…":L"No position"));
            }else if(datedReport(id) && result.report && result.report->utc && result.report->utc+300<utcSeconds()){
                kind=wstring(tr(L"Last reported"))+L"  "+prefs->timeLabel(result.report->utc,true);
            }else if(result.report && !result.report->subtitle.empty())kind+=L"  ·  "+prefs->tr(result.report->subtitle);
        }else{
            const wchar_t* glyphs[]={L"\ue707",L"\ue128",L"\ue709",L"\ue7c3",L"\ue1d6"};
            label(dc,icons,glyphs[result.kind],{px(10),y,px(40),y+px(48)},text,DT_CENTER);
            if(result.kind==search::Airport)name+=p.region;
            kind=tr(result.kind==search::City?L"City":result.kind==search::Region?L"Region":
                    result.kind==search::Airport?L"Airport":result.kind==search::Peak?L"Peak":L"Location");
            if(result.kind==search::City && !p.region.empty()){
                auto start=p.region.find_first_not_of(L", ");
                if(start!=wstring::npos)kind+=L"  ·  "+p.region.substr(start);
            }else kind+=format(L"  ·  %.2f°%lc  %.2f°%lc",std::abs(p.lat),p.lat<0?L'S':L'N',std::abs(p.lon),p.lon<0?L'W':L'E');
        }
        auto distance=result.kind==search::Catalog?std::to_wstring(result.key.track):
            format(result.miles<10?L"%.1f %ls":L"%.0f %ls",result.miles,tr(L"MI"));
        label(dc,bold,name.c_str(),{px(46),y+px(3),r.right-px(96),y+px(24)},ink);
        label(dc,normal,distance.c_str(),{r.right-px(96),y+px(3),r.right-px(16),y+px(24)},text,DT_RIGHT);
        label(dc,normal,kind.c_str(),{px(46),y+px(23),r.right-px(14),y+px(44)},RGB(169,168,173));
    }
    if(f.visible<int(f.rows.size())){
        int h=r.bottom-px(20),start=px(10)+h*f.first/int(f.rows.size());
        pill(dc,{r.right-px(5),start,r.right-px(2),start+h*f.visible/int(f.rows.size())},px(2),muted);
    }
}
