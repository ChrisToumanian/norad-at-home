#include "map-window.hpp"
#include "instruments.hpp"
#include "vector-tile.hpp"
#include <windowsx.h>
#include <commctrl.h>
#include <atomic>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>

namespace hud {
namespace {
constexpr wchar_t windowClass[]=L"NORAD@home.Map";
constexpr COLORREF canvas=RGB(24,24,24),rail=RGB(31,27,29),ink=RGB(239,238,240),
    text=RGB(209,205,208),muted=RGB(149,144,147),over=RGB(43,40,42),selected=RGB(48,45,48);
constexpr int modeActions=4; // Quick controls above the preset divider.
enum { ReportLinkItem=700,MenuItem=1000,PanelButton=1,FileButton,ModeButton,Minimize,Maximize,Close,WidgetButton,SaverButton,SettingsButton,
       MapPage,ReadingsPage,ScrollThumb,Density,Age,ReturnHome,ReportThumb,TopoButton,WaterButton,GroupButton=40,RowButton=100,SwitchButton=RowButton+ReadingEnd };
constexpr int footerButtons[]={WidgetButton,SaverButton,SettingsButton};
constexpr Mode groups[]={TrafficMode,EnvironmentMode,SpaceMode,RadioMode,
                         NetworkMode,InfrastructureMode,NewsMode};
bool belongs(Mode group,Metric id,bool readings){
    if(mapOnly(id) && readings)return false;
    if(id==LaunchBar)return group==SpaceMode;
    if(id>EndMetric)return readings && group==SystemMode;
    return (readings || MapWindow::supports(id)) && inMode(group,id);
}
void fill(HDC dc,RECT r,COLORREF color){
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,HBRUSH(GetStockObject(DC_BRUSH)));
}
void label(HDC dc,HFONT font,const wchar_t* title,RECT r,COLORREF color,UINT align=DT_LEFT){
    SelectObject(dc,font);SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,title,-1,&r,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX|align);
}
void pill(HDC dc,RECT r,int radius,COLORREF color){
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::SolidBrush brush(Gdiplus::Color(GetRValue(color),GetGValue(color),GetBValue(color)));
    int w=r.right-r.left,h=r.bottom-r.top,d=std::min({2*radius,w,h});
    if(d<=0)return;
    if(w==h && w==d){g.FillEllipse(&brush,r.left,r.top,w,h);return;}
    Gdiplus::GraphicsPath path;
    path.AddArc(r.left,r.top,d,d,180,90);path.AddArc(r.right-d,r.top,d,d,270,90);
    path.AddArc(r.right-d,r.bottom-d,d,d,0,90);path.AddArc(r.left,r.bottom-d,d,d,90,90);
    path.CloseFigure();g.FillPath(&brush,&path);
}
}

#include "map-search-ui.inc"
#include "street-tiles.inc"
#include "contours.inc"

void MapDetails::stop(HWND window,ManualMap& map){
    stopStreets(window,map);
    stopContours(window,map);
}
void MapDetails::update(HWND window,ManualMap& map,const Config& c,RECT plot){
    if(window && !c.browsingMap){stop(window,map);return;}
    int w=plot.right-plot.left,h=plot.bottom-plot.top;
    // Keep the last close-up cached while the widget tours more distant
    // readings. The plot only binds masks at their supported scales.
    if(window || map.miles<=detailMapMiles || (!c.on(Roads) && !c.waterways))
        updateStreets(window,map,c,w,h);
    if(window || map.miles<=500 || !c.topography)
        updateContours(window,map,c,w,h);
}

bool MapWindow::supports(Metric id){return id==LaunchBar || (mapSource(id) && !FullMapView::isScene(id));}
void MapWindow::toggleGroup(Config& config,Mode group){
    // Use the same membership as the rail, even when a category is folded.
    // A Map click must leave the other readings in that category alone.
    ReadingSet members;
    bool any=false;
    for(int i=0;i<ReadingEnd;++i){
        auto id=Metric(i);
        if(!belongs(group,id,readings))continue;
        members.set(i);
        any|=config.readingOn(id);
    }
    if(!readings && group==EnvironmentMode){
        any|=config.topography || config.waterways;
        config.topography=config.waterways=!any;
    }
    for(int i=0;i<ReadingEnd;++i)if(members[i])config.setReading(Metric(i),!any);
    focus=Count;
}
// Fit whole widget cells at the current DPI. Density changes the space
// allotted to each cell without overwriting the desktop grid settings.
Grid MapWindow::readingGrid() const {
    if(!prefs)return Grid{1};
    return fitReadings(area.right-area.left,area.bottom-area.top,dpi,density,*prefs);
}
Grid MapWindow::fitReadings(int w,int h,int dpi,int density,const Config& source){
    double fraction=std::log(std::clamp(density,10,maxDensity)/10.)/std::log(maxDensity/10.);
    // Keep labels legible at high density and avoid enlarging a sparse
    // dashboard to fill the whole window. Sizes are in logical pixels.
    // Widget titles are about 11.7 px on a 320 px canvas. A 380 px cell
    // brings them to the rail's 14 px, with a narrow range for density.
    int target=std::max(1,MulDiv(int(390-60*fraction),dpi,96));
    int ceiling=MulDiv(int(413-48*fraction),dpi,96);
    int panels=0;
    ReadingSet strips;
    for(int i=0;i<ReadingEnd;++i){
        auto id=Metric(i);
        if(id==Count || id==EndMetric || mapOnly(id) || !source.readingOn(id))continue;
        if(source.wideReading(id))strips.set(barGroup(id));
        else ++panels;
    }
    int count=panels+int(strips.count());
    Grid g{320,std::clamp(w/target,1,std::clamp(count,1,maxGrid)),1,0};
    int panelRows=std::clamp((panels+g.columns-1)/g.columns,1,maxGrid);
    int barRows=(int(strips.count())+g.columns-1)/g.columns;
    // Leave room for both shapes in a crowded window. If all the panels
    // fit, spend the remaining height on as many short rows as possible.
    int budget=std::max(8+176+50,320*h/target);
    auto needed=[&](int rows){return 8+176*rows+50*std::min(barRows,std::max(1,rows-1));};
    while(g.rows<panelRows && needed(g.rows+1)<=budget)++g.rows;
    int height=needed(g.rows);
    if(g.rows==panelRows){
        int body=8+(panels?176*g.rows:0);
        height=std::max(height,body+50*std::min(barRows,(budget-body)/50));
    }
    g.cell=std::max(1,std::min({w/g.columns,h*320/height,ceiling}));
    g.dashboardHeight=std::min(8+176*g.rows+50*barRows,320*h/g.cell);
    return g;
}
Config MapWindow::selection(const Config& source) const {
    if(readings){
        auto c=source.active();
        c.setReading(RoadCameras,false);c.setReading(Roads,false);
        auto grid=readingGrid();
        c.columns=grid.columns;c.rows=grid.rows;c.corner=0;
        c.skin=Skin::Default;c.color=ink;c.brightness=100;
        c.fullMap=c.browsingMap=false;
        c.shuffle=false;
        return c;
    }
    Config c=source;
    c.setAllReadings(false);
    // The map window has its own neutral inspector. Keep the saved HUD
    // skin and custom tint for the widget and the screen saver.
    c.skin=Skin::Default;c.color=orange;c.brightness=100;
    c.fullMap=true;c.browsingMap=true;c.windowRadius=manual.miles;
    auto plot=plotRect();
    if(plot.bottom>plot.top && plot.right>plot.left)
        c.windowAspect=double(plot.right-plot.left)/(plot.bottom-plot.top);
    if(location.valid()){c.place=location;c.mapPanned=true;}
    c.newsTown=newsTown.valid()?newsTown:home;
    if(window){c.windowDensity=density;c.windowMinutes=minutes;}
    bool solo=supports(focus) && source.readingOn(focus);
    for(int i=0;i<ReadingEnd;++i){
        auto id=Metric(i);
        if(supports(id) && (solo && id!=Roads?id==focus:source.readingOn(id)))c.setReading(id,true);
    }
    return c;
}
bool MapWindow::open(HWND owner,const Config& config,const RECT& work){
    host=owner;prefs=&config;
    const bool opening=!window;
    if(!window){
        home=config.place;location={};newsTown={};density=config.windowDensity;minutes=config.windowMinutes;
        expanded=config.windowGroups;
        auto module=GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc=procedure;wc.hInstance=module;wc.lpszClassName=windowClass;
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.hIcon=LoadIconW(module,MAKEINTRESOURCEW(100));
        RegisterClassW(&wc);
        dpi=GetDpiForSystem();
        RECT bounds=work;
        bool restore=false;
        for(const auto& display:screens()){
            if(EqualRect(&display.work,&work))dpi=display.dpi;
            if(!config.windowDisplay.empty() && display.id==config.windowDisplay){
                dpi=display.dpi;bounds=display.work;restore=true;break;
            }
        }
        int w=std::min<int>(bounds.right-bounds.left,px(config.windowWidth));
        int h=std::min<int>(bounds.bottom-bounds.top,px(config.windowHeight));
        int roomX=bounds.right-bounds.left-w,roomY=bounds.bottom-bounds.top-h;
        int x=bounds.left+(restore?std::clamp(px(config.windowLeft),0,roomX):roomX/2);
        int y=bounds.top+(restore?std::clamp(px(config.windowTop),0,roomY):roomY/2);
        // WS_CAPTION would add a second set of title controls on first show.
        constexpr DWORD style=WS_CLIPCHILDREN|WS_POPUP|WS_THICKFRAME|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_SYSMENU;
        if(!CreateWindowExW(WS_EX_APPWINDOW,windowClass,L"NORAD@home",style,
            x,y,
            w,h,nullptr,nullptr,module,this))return false;
    }
    ShowWindow(window,opening && config.windowMaximized?SW_SHOWMAXIMIZED:IsIconic(window)?SW_RESTORE:SW_SHOW);
    SetForegroundWindow(window);
    return true;
}
bool MapWindow::rememberSize(Config& config) const {
    // The restored rectangle survives minimize and maximize. Never persist
    // the size of a taskbar icon or replace the user's normal window size.
    if(!window)return false;
    WINDOWPLACEMENT placement{};placement.length=sizeof(placement);
    if(!GetWindowPlacement(window,&placement))return false;
    RECT r=placement.rcNormalPosition;
    const bool maximized=IsZoomed(window) || (IsIconic(window) && (placement.flags&WPF_RESTORETOMAXIMIZED));
    // Normal placement uses workspace coordinates. Convert to screen
    // coordinates even with a top or left taskbar on a second display.
    MONITORINFOEXW display{};display.cbSize=sizeof(display);
    if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&display))return false;
    if(!IsIconic(window) && !maximized)GetWindowRect(window,&r);
    else OffsetRect(&r,display.rcWork.left-display.rcMonitor.left,display.rcWork.top-display.rcMonitor.top);
    int w=MulDiv(r.right-r.left,96,dpi),h=MulDiv(r.bottom-r.top,96,dpi);
    int x=MulDiv(r.left-display.rcWork.left,96,dpi),y=MulDiv(r.top-display.rcWork.top,96,dpi);
    if(w<810 || h<520)return false;
    unsigned groups=expanded.to_ulong();
    if(w==config.windowWidth && h==config.windowHeight && config.windowMaximized==maximized &&
       config.windowDisplay==display.szDevice && x==config.windowLeft && y==config.windowTop &&
       groups==config.windowGroups && (sliding || (density==config.windowDensity && minutes==config.windowMinutes)))return false;
    config.windowDisplay=display.szDevice;config.windowLeft=x;config.windowTop=y;
    config.windowGroups=groups;
    if(!sliding){config.windowDensity=density;config.windowMinutes=minutes;}
    config.windowWidth=w;config.windowHeight=h;config.windowMaximized=maximized;
    return true;
}
void MapWindow::close(){
    details.stop(window,manual);
    map.reset();cards.reset();readings=false;
    if(window)DestroyWindow(window);
    focus=Count;pressed=hover=cursor=-1;dragging=false;
    fetching.reset();waiting.reset();expanded.reset();offset=0;wheel=0;pointer={-1,-1};
    auto bulletins=manual.bulletins;
    manual={};manual.bulletins=std::move(bulletins);
    location={};pan={};mapPressed=panning=sliding=clockHover=false;
}
void MapWindow::rememberReports(const Model& model,const Config& config,Tick utc){
    history.refresh(model,config,manual,utc);
}
void MapWindow::submit(const Model& model,const Config& active){
    if(!window || IsIconic(window) || area.right-area.left<64 || area.bottom-area.top<64)return;
    if(readings){
        if(!cards)cards=std::make_unique<Surface>();
        if(cards->resize(model.layout.grid)){
            cards->render(model,active,nullptr,false);
            // Bake the charcoal background into the premultiplied pixels once.
            // One opaque blit avoids flashing the canvas between samples.
            auto opaque=[](uint32_t& pixel){
                unsigned gray=((255-(pixel>>24))*GetRValue(canvas)+127)/255;
                pixel=0xff000000u | (pixel+gray*0x010101u);
            };
            auto count=std::min(cards->pixelCount(),size_t(cards->grid.width())*cards->grid.visibleHeight());
            std::for_each(cards->pixels,cards->pixels+count,opaque);
            for(auto& title:cards->titles)std::for_each(title.ink.begin(),title.ink.end(),opaque);
            if(!cards->titles.empty())SetTimer(window,4,40,nullptr);
            else KillTimer(window,4);
            InvalidateRect(window,&area,FALSE);
        }
        return;
    }
    auto all=active;
    for(int i=0;i<ReadingEnd;++i)if(supports(Metric(i)))all.setReading(Metric(i),prefs->readingOn(Metric(i)));
    history.refresh(model,all,manual,model.viewUtc?model.viewUtc:utcSeconds());
    if(finder.active && finder.needReports){
        finder.live=search::reports(model,all,finder.query,manual.recent);
        // Narrowing a fleet search can reuse recently returned positions
        // even while the provider is cooling down between requests.
        if(all.on(Marine) && finder.movingOnly==all.hideStationary && GetTickCount64()<finder.shipCacheUntil &&
           finder.shipOrigin.lat==all.place.lat && finder.shipOrigin.lon==all.place.lon){
            search::Results cached;
            auto q=search::fold(finder.query);
            for(auto r:finder.shipCache){
                auto key=search::fold(r.place.name);
                auto i=key.find(q);
                if(i==wstring::npos && q!=std::to_wstring(r.key.track))continue;
                r.rank=i==wstring::npos || key==q?0:i?6:3;
                cached.push_back(std::move(r));
            }
            search::combine(finder.live,std::move(cached));
        }
        finder.needReports=false;
        showMatches();
    }
    manual.layer=focus;
    manual.startingCity=home;
    manual.dpi=dpi/96.f;
    details.update(window,manual,active,plotRect());
    map.submitWindow(window,model,active,area,manual);
}
void MapWindow::refresh(){
    stopSearch();
    if(alertFilter!=prefs->alertsOnly){
        alertFilter=prefs->alertsOnly;
        finder.shipCache.clear();
        if(manual.selected.type!=Parks && manual.selected.type!=Count)manual.setSelection();
        manual.catalogShip.clear();
    }
    if(home.lat!=prefs->place.lat || home.lon!=prefs->place.lon || home.name!=prefs->place.name){
        home=prefs->place;location={};newsTown={};manual.miles=ManualMap::homeRadius;manual.setSelection();pan={};
    }
    if(focus!=Count && (!supports(focus) || !prefs->readingOn(focus)))focus=Count;
    auto id=manual.selected.type;
    if(id!=Count && (!prefs->readingOn(id) || (focus!=Count && id!=focus)))manual.setSelection();
    fonts();layout();
    InvalidateRect(window,nullptr,FALSE);
}
wstring MapWindow::estimate(const Config& c,Tick deadline,Tick utc){
    if(deadline<=utc)return c.tr(L"Queued");
    Tick left=deadline-utc;
    return wstring(c.tr(L"Next check"))+L"  ~"+(left>=3600?
        format(L"%llu:%02llu:%02llu",left/3600,(left/60)%60,left%60):
        format(L"%llu:%02llu",left/60,left%60));
}
wstring MapWindow::sources(Metric id){
    switch(id){
    case Aircraft:return L"adsb.lol";
    case Marine:return L"Open Waters AIS";
    case Satellites:case CrewStations:return L"CelesTrak / SGP4";
    case LaunchBar:return L"Launch Library 2";
    case Radar:return L"RainViewer / Open-Meteo";
    case LocalNews:return L"FairGazette / regional RSS";
    case GoogleNews:return L"Google News RSS · personal use";
    default:return extra(id)?channel(id).source:L"";
    }
}
void MapWindow::updateFacts(ReadingSet& pending,ReadingSet& queued,Deadlines& times){
    const Tick now=utcSeconds();
    baseBusy=pending;
    factBusy.reset();
    // A late response belongs to its original ID, even after a selection
    // change. Only a cache hit on the current key can populate the panel.
    if(lookup.valid() && lookup.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        RegistryFacts reply;
        try{reply=lookup.get();}catch(...){reply.retry=30;}
        lookupAt=std::max(lookupAt,now+reply.retry);
        Tick until=now+std::max(reply.retry,reply.fields.empty()?600u:21600u);
        if(facts.size()>=128)facts.erase(std::min_element(facts.begin(),facts.end(),
            [](auto& a,auto& b){return a.second.until<b.second.until;}));
        facts[looking]={std::move(reply),until};
    }
    if(lookup.valid() && looking.first!=Count){
        pending.set(looking.first);factBusy.set(looking.first);
    }
    auto id=manual.selected.type;
    if(readings || !prefs)return;
    MapSubject subject;
    if(id==Count){
        if(!manual.namedPin.valid())return;
        subject.object=manual.namedPin;
    }else{
        auto& frame=map.image.picks;
        if(!prefs->readingOn(id) || !(frame.selected==manual.selected) || frame.subject.type!=id)return;
        subject=frame.subject;
    }
    subject.language=prefs->language;
    FactKey key{id,subject.cacheKey()};
    if(key.second.empty())return;
    auto cached=facts.find(key);
    if(cached!=facts.end() && cached->second.until>now){
        manual.registry=cached->second.facts.fields;
        manual.attribution=cached->second.facts.source;
        return;
    }
    if(lookup.valid() && looking==key)return;
    if(id!=Count)factBusy.set(id);
    if(lookup.valid() || now<lookupAt){
        if(id==Count)return;
        if(!queued[id] || times[id]>lookupAt)times[id]=lookupAt;
        queued.set(id);return;
    }
    lookupAt=now+5;
    looking=key;
    try{
        lookup=std::async(std::launch::async,[subject]{return objectFacts(subject);});
        if(id!=Count)pending.set(id);
    }catch(...){lookupAt=now+30;queued.set(id);times[id]=lookupAt;}
}
void MapWindow::indicate(ReadingSet pending,ReadingSet queued,Deadlines times){
    auto previous=factBusy,previousBase=baseBusy;
    if(details.streets && details.streets->active && details.streets->camera.roads && details.streets->busy())pending.set(Roads);
    updateFacts(pending,queued,times);
    queued&=~pending;
    deadlines=times;
    if(fetching==pending && waiting==queued && previous==factBusy && previousBase==baseBusy){
        // The feed timer ticks once per second. Repaint a countdown only
        // while someone is looking at it.
        if(clockHover){
            RECT list{0,0,side,last};InvalidateRect(window,&list,FALSE);
        }
        return;
    }
    fetching=pending;waiting=queued;
    if(fetching.any())SetTimer(window,3,65,nullptr);
    else KillTimer(window,3);
    RECT railArea{0,0,side,last};InvalidateRect(window,&railArea,FALSE);
}
void MapWindow::fonts(){
    for(auto f:{normal,bold,icons})if(f)DeleteObject(f);
    auto make=[&](int size,int weight,const wchar_t* family){
        return CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,family);
    };
    auto face=prefs->language==Language::English?L"Segoe UI Variable Text":prefs->locale().font;
    normal=make(14,FW_MEDIUM,face);bold=make(14,FW_SEMIBOLD,face);
    icons=make(12,FW_NORMAL,L"Segoe MDL2 Assets");
    if(finder.edit)SendMessageW(finder.edit,WM_SETFONT,WPARAM(normal),TRUE);
}
void MapWindow::layout(){
    dismiss();
    top=px(36);side=collapsed?0:px(240);
    first=top+px(80);last=height-px(55);
    int margin=px(17);
    area={side+margin,top+px(50),width-margin,height-margin};
    HDC dc=GetDC(window);
    auto old=SelectObject(dc,normal);
    auto menu=[&](int left,const wchar_t* s){
        SIZE sz{};GetTextExtentPoint32W(dc,s,lstrlenW(s),&sz);
        return RECT{left,px(3),left+sz.cx+px(24),top-px(3)};
    };
    SIZE name{};
    auto caption=tr(L"Density");
    GetTextExtentPoint32W(dc,caption,lstrlenW(caption),&name);
    SIZE ageName{};
    auto ageCaption=tr(L"Updated within");
    GetTextExtentPoint32W(dc,ageCaption,lstrlenW(ageCaption),&ageName);
    // A second toolbar row keeps both controls usable at minimum width.
    int available=width-side-name.cx-ageName.cx;
    bool wrap=!readings && available<px(610);
    int offset=wrap?px(38):0;
    area.top+=offset;
    int field=std::clamp((wrap?width-side-px(245):(available-px(310))/2),px(136),px(272));
    finder.box={area.left,top+px(10),area.left+field,top+px(40)};
    searchLayout();
    int a=(readings || wrap?side+px(36):finder.box.right+px(30))+name.cx;
    int length=readings?std::clamp((width-side)/7,px(74),px(158)):
        std::clamp((available-(wrap?px(175):field+px(385)))/2,px(63),px(144));
    slider={a,top+offset+px(12),a+length,top+offset+px(38)};
    a=slider.right+px(72)+ageName.cx;
    ageSlider={a,slider.top,a+length,slider.bottom};
    int end=wrap?finder.box.right:readings?slider.right+px(46):ageSlider.right+px(59);
    homeButton={std::max<LONG>(end+px(73),width-px(204)),top+px(8),width-px(14),top+px(42)};
    file=menu(px(45),tr(L"File"));
    mode=menu(file.right,tr(L"Mode"));
    SelectObject(dc,old);ReleaseDC(window,dc);
    // Extend the system material only behind the rail. The map stays opaque.
    MARGINS m{side,0,top,0};
    DwmExtendFrameIntoClientArea(window,&m);
    rows.clear();
    int y=0;
    const int groupCount=readings?ModeCount-1:int(std::size(groups));
    for(int n=0;n<groupCount;++n){
        Mode group=readings?Mode(n+1):groups[n];
        bool heading=false;
        for(int i=0;i<ReadingEnd;++i)if(belongs(group,Metric(i),readings)){
            if(!heading){
                rows.push_back({group,Count,y});y+=px(34);heading=true;
                if(!expanded[group])break;
                if(!readings && group==EnvironmentMode){
                    rows.push_back({group,Count,y,TopoButton});y+=px(31);
                    rows.push_back({group,Count,y,WaterButton});y+=px(31);
                }
            }
            if(mapOnly(Metric(i)))continue;
            rows.push_back({group,Metric(i),y});y+=px(31);
            if(i==Road && !readings){
                rows.push_back({group,Roads,y});y+=px(31);
                rows.push_back({group,RoadCameras,y});y+=px(31);
            }
        }
        if(heading)y+=px(expanded[group]?7:2);
    }
    limit=std::max(0,y-(last-first));
    scroll(offset);
}
void MapWindow::scroll(int y){
    offset=std::clamp(y,0,limit);
    int h=std::max(1,last-first),size=std::max(px(28),h*h/(h+limit));
    int pos=first+(limit?MulDiv(offset,h-size,limit):0);
    thumb={side-px(6),pos,side-px(2),pos+size};
    RECT r{0,first,side,last};InvalidateRect(window,&r,FALSE);
}
void MapWindow::scrollReport(int y){
    const int next=std::clamp(y,0,map.image.picks.maxScroll);
    if(next==manual.scroll)return;
    manual.scroll=next;
    PostMessageW(host,mapEvent,RedrawMap,0);
}
void MapWindow::dragReport(int y){
    const auto& image=map.image;
    const auto& track=image.picks.scrollTrack;
    const auto& grip=image.picks.scrollThumb;
    int travel=track.bottom-track.top-(grip.bottom-grip.top);
    if(travel<=0 || area.bottom<=area.top)return;
    int pos=MulDiv(y-area.top,image.height,area.bottom-area.top)-track.top-grab;
    scrollReport(MulDiv(pos,image.picks.maxScroll,travel));
}
const ReadingLink* MapWindow::readingAt(POINT p) const{
    if(!readings || openMenu || !cards || !prefs->anyReading() || !PtInRect(&area,p))return nullptr;
    return cards->linkAt({p.x-area.left,p.y-area.top});
}
wstring MapWindow::linkTarget(int id,POINT p) const{
    if(id<ReportLinkItem || id>=MenuItem)return {};
    if(readings){
        auto link=readingAt(p);
        return link?link->source.url:wstring{};
    }
    size_t i=id-ReportLinkItem;
    return i<map.image.picks.links.size()?map.image.picks.links[i].second:wstring{};
}
// Share the same DPI-scaled bounds for painting and pointer input.
RECT MapWindow::footerButton(int id) const{
    int x=px(8+40*(id-WidgetButton)),y=last+px(8);
    return {x,y,id==SettingsButton?side-px(10):x+px(36),y+px(36)};
}
int MapWindow::hit(POINT p) const {
    if(openMenu && p.y>=top-px(5) && PtInRect(&dropdown,p)){
        int offset=p.y-dropdown.top-px(5);
        if(openMenu==ModeButton && offset>=modeActions*px(29)){
            if(offset<modeActions*px(29)+px(9))return -1;
            offset-=px(9);
        }
        int i=offset/px(29);
        return MenuItem+std::clamp(i,0,int(items.size())-1);
    }
    if(p.y<top){
        if(p.x<px(46))return PanelButton;
        if(PtInRect(&file,p))return FileButton;
        if(PtInRect(&mode,p))return ModeButton;
        if(p.x>=width-px(46))return Close;
        if(p.x>=width-px(92))return Maximize;
        if(p.x>=width-px(138))return Minimize;
        return -1;
    }
    RECT track=slider;InflateRect(&track,px(8),0);
    if(PtInRect(&track,p))return Density;
    track=ageSlider;InflateRect(&track,px(8),0);
    if(!readings && PtInRect(&track,p))return Age;
    if(!readings && PtInRect(&homeButton,p))return ReturnHome;
    if(readingAt(p))return ReportLinkItem;
    if(inInspector(p,map.image.picks.scrollTrack))return ReportThumb;
    if(!readings && !openMenu)for(size_t i=0;i<map.image.picks.links.size();++i)
        if(inInspector(p,map.image.picks.links[i].first))return ReportLinkItem+int(i);
    if(p.x<0 || p.x>=side)return -1;
    if(p.y>=last){
        for(int id:footerButtons){
            auto r=footerButton(id);
            if(PtInRect(&r,p))return id;
        }
        return -1;
    }
    if(p.y>=first-px(72) && p.y<first)return p.y<first-px(36)?MapPage:ReadingsPage;
    if(p.y>=first && p.y<last){
        if(p.x>=side-px(9) && limit)return ScrollThumb;
        for(auto row:rows){
            int y=first+row.y-offset;
            if(row.overlay){
                if(p.y>=y && p.y<y+px(31))return row.overlay;
                continue;
            }
            if(row.id==Count && p.y>=y && p.y<y+px(34))return GroupButton+row.group;
            if(row.id!=Count && p.y>=y && p.y<y+px(31))
                return (p.x>=side-px(55)?SwitchButton:RowButton)+row.id;
        }
    }
    return -1;
}
void MapWindow::act(int id){
    if(id>=MenuItem){choose(id-MenuItem);return;}
    if(id>=ReportLinkItem){
        if(!pressedLink.empty())openReport(window,pressedLink);
        return;
    }
    if(id==FileButton || id==ModeButton){popup(id);return;}
    if(id==ReturnHome){recenter();return;}
    if(id==Minimize){ShowWindow(window,SW_MINIMIZE);return;}
    if(id==Maximize){ShowWindow(window,IsZoomed(window)?SW_RESTORE:SW_MAXIMIZE);return;}
    if(id==Close){PostMessageW(host,mapEvent,CloseMap,0);return;}
    if(id==WidgetButton){PostMessageW(host,mapEvent,MapWidget,0);return;}
    if(id==SaverButton){PostMessageW(host,mapEvent,MapSaver,0);return;}
    if(id==SettingsButton){PostMessageW(host,mapEvent,MapSettings,0);return;}
    if(id==TopoButton || id==WaterButton){
        PostMessageW(host,mapEvent,id==TopoButton?ToggleTopography:ToggleWaterways,0);
        return;
    }
    if(id==PanelButton){collapsed=!collapsed;layout();}
    else if(id==MapPage || id==ReadingsPage){
        focus=Count;
        if(readings!=(id==ReadingsPage)){
            details.stop(window,manual);
            readings=id==ReadingsPage;
            // Keep the map's center, zoom and selection but stop its renderer.
            map.reset();pan={};cards.reset();KillTimer(window,4);
            indicate({},{},{});
            offset=0;hover=-1;layout();
        }else if(!readings)manual.setSelection();
    }
    else if(id>=GroupButton && id<GroupButton+ModeCount){
        expanded.flip(id-GroupButton);
        PostMessageW(host,mapEvent,SaveWindow,0);
        layout();
        RECT r{0,first,side,last};InvalidateRect(window,&r,FALSE);
        return;
    }
    else if(id>=SwitchButton){
        PostMessageW(host,mapEvent,ChangeReading,id-SwitchButton);
        return;
    }else if(id>=RowButton){
        auto reading=Metric(id-RowButton);
        if(readings){
            if(!prefs->readingOn(reading))PostMessageW(host,mapEvent,ChangeReading,reading);
            PostMessageW(host,previewMsg,reading,0);
            return;
        }
        focus=focus==reading?Count:reading;
        manual.setSelection();
        if(!prefs->readingOn(reading)){
            PostMessageW(host,mapEvent,ChangeReading,reading);
            return;
        }
    }else return;
    InvalidateRect(window,nullptr,FALSE);
    PostMessageW(host,mapEvent,RefreshMap,0);
}
// The drop-down shares the client surface so the live map can show
// through it without a second rectangular Windows menu border.
void MapWindow::popup(int id){
    stopSearch();
    bool closing=id==openMenu;
    dismiss();
    if(closing)return;
    openMenu=id;
    auto add=[&](int command,const wchar_t* title,const wchar_t* shortcut=L"",bool checked=false){
        wstring name(title);
        name.erase(std::remove(name.begin(),name.end(),L'&'),name.end());
        items.push_back({command,name,shortcut,checked});
    };
    if(id==ModeButton){
        add(ToggleAlerts,tr(L"Alerts only"),L"",prefs->alertsOnly);
        add(TogglePriority,tr(L"Event priority"),L"",prefs->priority);
        add(ToggleSounds,tr(L"Sound effects"),L"",prefs->tones);
        add(ToggleAll,tr(prefs->anyReading()?L"Clear all":L"Turn all on"));
        for(int i=0;i<ModeCount;++i){
            if(i && std::none_of(rows.begin(),rows.end(),[i](auto r){return r.group==i;}))continue;
            add(100+i,tr(modes[i]),L"",prefs->mode==i);
        }
    }else{
        add(MapSettings,tr(L"&Settings…"),L"Ctrl+,");
        add(MapWidget,tr(L"Widget mode"));
        add(MapSaver,tr(L"Screensaver"));
        add(CloseMap,tr(L"Close window"),L"Ctrl+W");
        add(MapQuit,tr(L"&Quit"),L"Ctrl+Q");
    }
    int left=id==ModeButton?mode.left:file.left;
    int y=top-px(5);
    dropdown={left,y,left+px(id==ModeButton?209:228),y+px(id==ModeButton?19:10)+int(items.size())*px(29)};
    InvalidateRect(window,nullptr,FALSE);
}
void MapWindow::dismiss(){
    if(!openMenu)return;
    items.clear();openMenu=0;choice=-1;hover=-1;
    InvalidateRect(window,nullptr,FALSE);
}
void MapWindow::choose(int index){
    if(index<0 || index>=int(items.size()))return;
    int cmd=items[index].command;
    dismiss();
    if(cmd>=100)PostMessageW(host,mapEvent,ChangeMode,cmd-100);
    else PostMessageW(host,mapEvent,cmd,0);
}
void MapWindow::drawMenu(HDC dc){
    using namespace Gdiplus;
    const auto& r=dropdown;
    int diam=px(16);
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        GraphicsPath path;
        path.AddArc(r.left,r.top,diam,diam,180,90);
        path.AddArc(r.right-diam,r.top,diam,diam,270,90);
        path.AddArc(r.right-diam,r.bottom-diam,diam,diam,0,90);
        path.AddArc(r.left,r.bottom-diam,diam,diam,90,90);
        path.CloseFigure();
        for(int i=1;i<=4;++i){
            Pen shade(Color(14,0,0,0),float(px(4*i)));
            g.DrawPath(&shade,&path);
        }
        SolidBrush surface(Color(237,32,32,32));
        g.FillPath(&surface,&path);
    }
    for(int i=0;i<int(items.size());++i){
        auto& e=items[i];
        int y=r.top+px(5)+i*px(29);
        if(openMenu==ModeButton && i>=modeActions){
            if(i==modeActions)fill(dc,{r.left+px(12),y+px(4),r.right-px(12),y+px(4)+1},RGB(63,63,65));
            y+=px(9);
        }
        RECT item{r.left+px(5),y,r.right-px(5),y+px(28)};
        if(choice==i)pill(dc,item,px(6),RGB(50,50,50));
        if(e.checked)label(dc,icons,L"\ue73e",{r.left+px(10),y,r.left+px(29),item.bottom},ink,DT_CENTER);
        item.left+=px(openMenu==ModeButton?28:10);item.right-=px(10);
        label(dc,normal,e.shortcut.c_str(),item,muted,DT_RIGHT);
        if(!e.shortcut.empty())item.right-=px(60);
        label(dc,normal,e.title.c_str(),item,ink);
    }
}

void MapWindow::chrome(HDC dc){
    fill(dc,{0,0,width,height},rail);
    pill(dc,{side,top,width+px(14),height+px(14)},px(13),canvas);
    auto icon=[&](const wchar_t* glyph,int center,int y,COLORREF color){
        label(dc,icons,glyph,{center-px(13),y-px(13),center+px(13),y+px(13)},color,DT_CENTER);
    };
    auto hoverBox=[&](int id,RECT r){
        if(hover==id || openMenu==id)pill(dc,r,px(6),id==Close?RGB(181,45,55):pressed==id?selected:over);
    };
    hoverBox(PanelButton,{px(6),px(3),px(40),top-px(3)});
    icon(L"\ue700",px(23),top/2,muted);
    auto menuHover=[&](int id,RECT r){
        r.top+=px(2);r.bottom-=px(2);
        hoverBox(id,r);
    };
    menuHover(FileButton,file);menuHover(ModeButton,mode);
    label(dc,normal,tr(L"File"),file,hover==FileButton||openMenu==FileButton?ink:muted,DT_CENTER);
    label(dc,normal,tr(L"Mode"),mode,hover==ModeButton||openMenu==ModeButton?ink:muted,DT_CENTER);
    const wchar_t* glyphs[]={L"\ue921",IsZoomed(window)?L"\ue923":L"\ue922",L"\ue8bb"};
    for(int i=0;i<3;i++){
        int x=width-(3-i)*px(46);
        hoverBox(Minimize+i,{x,0,x+px(46),top});
        icon(glyphs[i],x+px(23),top/2,text);
    }
    int center=top+px(25),right=width-px(23);
    // Logarithmic spacing keeps the lower, commonly used counts easy to set.
    double fraction=std::log(density/10.)/std::log(maxDensity/10.);
    int knob=slider.left+int(std::round(fraction*(slider.right-slider.left)));
    auto& f=finder;
    if(!readings){
        RECT b=f.box;
        pill(dc,b,px(8),f.active?RGB(79,79,82):RGB(fieldBorder>>16,(fieldBorder>>8)&255,fieldBorder&255));
        InflateRect(&b,-1,-1);
        pill(dc,b,px(8),fieldColor);
        bool busy=f.active && !f.query.empty() && f.busy();
        if(busy){
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::Pen pen(Gdiplus::Color(169,168,173),1.45f*dpi/96);
            g.DrawArc(&pen,int(b.left)+px(10),center-px(6),px(12),px(12),float(GetTickCount64()%950)*360/950,244.f);
        }else icon(L"\ue721",b.left+px(15),center,muted);
        if(!f.active)label(dc,normal,tr(L"Search"),{b.left+px(30),b.top,b.right-px(5),b.bottom},muted);
        if(f.active && !f.query.empty())icon(L"\ue711",b.right-px(14),center,muted);
    }
    bool wrap=slider.top>top+px(35);
    auto control=[&](const RECT& bar,int id,int left,int thumb,const wchar_t* title,const wstring& value){
        int y=(bar.top+bar.bottom)/2;
        label(dc,normal,title,{left,bar.top,bar.left-px(6),bar.bottom},text);
        pill(dc,{bar.left,y-px(2),bar.right,y+px(2)},px(2),RGB(72,72,75));
        if(thumb>bar.left)pill(dc,{bar.left,y-px(2),thumb,y+px(2)},px(2),RGB(194,194,198));
        int rad=px((sliding && pressed==id)||hover==id?7:6);
        pill(dc,{thumb-rad,y-rad,thumb+rad,y+rad},rad,ink);
        label(dc,normal,value.c_str(),{bar.right+px(14),bar.top,bar.right+px(62),bar.bottom},ink);
    };
    control(slider,Density,readings||wrap?side+px(22):f.box.right+px(16),knob,tr(L"Density"),std::to_wstring(density));
    if(!readings){
        int i=int(std::lower_bound(std::begin(reportMinutes),std::end(reportMinutes),minutes)-std::begin(reportMinutes));
        int ageKnob=ageSlider.left+MulDiv(i,ageSlider.right-ageSlider.left,int(std::size(reportMinutes))-1);
        auto value=minutes<60?format(L"%d min",minutes):format(L"%d h",minutes/60);
        control(ageSlider,Age,slider.right+px(58),ageKnob,tr(L"Updated within"),value);
    }
    int countX=wrap?f.box.right:readings?slider.right+px(14):ageSlider.right+px(26);
    const auto& place=!readings && location.valid()?location:prefs->place;
    SIZE sz{};SelectObject(dc,normal);
    GetTextExtentPoint32W(dc,place.name.c_str(),int(place.name.size()),&sz);
    int pin=std::max<int>(std::max<int>(homeButton.left+px(14),countX+px(126)),right-sz.cx-px(16));
    hoverBox(ReturnHome,homeButton);
    bool away=!readings && (location.valid() || manual.miles!=ManualMap::homeRadius);
    icon(away || hover==ReturnHome?L"\ue72c":L"\ue707",pin,center,away?ink:muted);
    if(!readings){
        auto range=format(manual.miles<10?L"%.1f %ls":L"%.0f %ls",manual.miles,tr(L"MI"));
        label(dc,normal,range.c_str(),{pin-px(100),top,pin-px(20),top+px(50)},muted,DT_RIGHT);
    }
    label(dc,normal,place.name.c_str(),{pin+px(14),top,right,top+px(50)},text,DT_RIGHT);
    if(focus!=Count && pin-countX>px(290))
        label(dc,bold,tr(readingName(focus)),{countX+px(51),top,pin-px(109),top+px(50)},text);
    if(collapsed)return;
    auto page=[&](int id,int y,const wchar_t* glyph,const wchar_t* name,bool active){
        RECT r{px(8),y,side-px(10),y+px(34)};
        if(active || hover==id || cursor==id)pill(dc,r,px(8),active?selected:over);
        icon(glyph,px(27),y+px(17),active?ink:text);
        r.left=px(46);r.right-=px(10);
        label(dc,active?bold:normal,tr(name),r,active?ink:text);
    };
    page(MapPage,first-px(72),L"\ue774",L"Map",!readings && focus==Count);
    page(ReadingsPage,first-px(36),L"\ue9d2",L"Readings",readings);
    auto saved=SaveDC(dc);
    IntersectClipRect(dc,0,first,side,last);
    // While the camera is still, every enabled layer retains a hover
    // target for its source and next scheduled check.
    auto offline=[](Metric id){return id==Parks || id==Plants || id==RadioWx || id==Repeater;};
    auto paused=[&](Metric id){return focus!=Count && focus!=id;};
    auto scheduled=[&](Metric id){return id!=Roads && !readings && !paused(id) && !offline(id);};
    int tipY=-1;
    Tick tipTime=0;
    bool tipBusy=false,tipPaused=false,tipOffline=false;
    vector<wstring> tipSources;
    // These two switches fetch tiles on camera changes, so only show a
    // spinner while a worker is running. There is no timed refresh.
    const bool terrainBusy=details.contours && details.contours->active && !details.contours->ready();
    const bool waterBusy=details.streets && details.streets->active && details.streets->camera.water && details.streets->busy();
    auto status=[&](int y,bool busy,Tick deadline,const Row& row){
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float x=float(side-px(65)),r=5.f*dpi/96;
        Gdiplus::Pen pen(busy?Gdiplus::Color(166,164,169):Gdiplus::Color(116,114,120),
                         (busy?1.45f:1.f)*dpi/96);
        if(!openMenu && clockHover && std::abs(pointer.y-y)<=px(10)){
            tipY=y;tipTime=deadline;tipBusy=busy;
            tipPaused=!busy && (row.id==Count?deadline==~Tick(0) && focus!=Count && !belongs(row.group,focus,false):paused(row.id));
            tipOffline=!busy && !tipPaused && (row.id==Count?deadline==~Tick(0):offline(row.id));
            auto addSource=[&](wstring s){
                if(!s.empty() && std::find(tipSources.begin(),tipSources.end(),s)==tipSources.end())tipSources.push_back(s);
            };
            if(row.id==Count && row.group==EnvironmentMode){
                if(terrainBusy && row.overlay!=WaterButton)addSource(L"Mapzen Terrain");
                if(waterBusy && row.overlay!=TopoButton)addSource(L"OpenFreeMap");
            }
            for(int i=0;!row.overlay && i<ReadingEnd;++i){
                auto id=Metric(i);
                if(row.id==Count?!belongs(row.group,id,readings):id!=row.id)continue;
                if(!prefs->readingOn(id) || (busy && !fetching[i]))continue;
                if(row.id==Count && !busy && !tipOffline && !tipPaused &&
                    (!scheduled(id) || deadlines[i]!=deadline))continue;
                if(!factBusy[i] || baseBusy[i]){
                    const auto& center=location.valid()?location:prefs->place;
                    if(id==Rail)addSource(finnishRail(center)?L"Fintraffic / digitraffic.fi":
                        northAmericanRail(center)?L"Amtraker":L"trains.csv");
                    else addSource(sources(id));
                }
                if(factBusy[i])addSource(id==Aircraft?L"ADSBdb / Wikidata":id==Marine?L"Open Waters / Wikidata":L"Wikidata");
            }
        }
        if(busy)g.DrawArc(&pen,x-r,y-r,2*r,2*r,float(GetTickCount64()%1120)*360/1120,240.f);
        else{
            g.DrawEllipse(&pen,x-r,y-r,2*r,2*r);
            g.DrawLine(&pen,x,float(y),x,y-r*.62f);
            g.DrawLine(&pen,x,float(y),x+r*.51f,y+r*.22f);
        }
    };
    for(auto row:rows){
        int y=first+row.y-offset;
        if(y+px(34)<first || y>=last)continue;
        if(!row.overlay && row.id==Count){
            int id=GroupButton+row.group;
            bool hot=hover==id || cursor==id;
            if(hot)pill(dc,{px(8),y,side-px(10),y+px(33)},px(7),over);
            icon(expanded[row.group]?L"\ue70d":L"\ue76c",px(25),y+px(17),hot?ink:muted);
            int enabled=0;
            bool pending=false;
            Tick earliest=~Tick(0);
            for(int i=0;i<ReadingEnd;++i)
                if(belongs(row.group,Metric(i),readings) && prefs->readingOn(Metric(i))){
                    ++enabled;pending|=fetching[i];
                    if(scheduled(Metric(i)))earliest=std::min(earliest,deadlines[i]);
                }
            if(!readings && row.group==EnvironmentMode){
                if(terrainBusy || waterBusy)pending=true;
                if(enabled || pending){
                    if(!expanded[row.group])status(y+px(17),pending,earliest,row);
                }
                enabled+=int(prefs->topography)+int(prefs->waterways);
            }else if(!readings && enabled && !expanded[row.group])status(y+px(17),pending,earliest,row);
            label(dc,bold,tr(modes[row.group]),{px(44),y,side-px(76),y+px(34)},hot?ink:RGB(187,183,186));
            if(enabled)label(dc,normal,std::to_wstring(enabled).c_str(),{side-px(44),y,side-px(23),y+px(34)},muted,DT_RIGHT);
            continue;
        }
        bool active=!row.overlay && focus==row.id;
        bool enabled=row.overlay==TopoButton?prefs->topography:row.overlay==WaterButton?prefs->waterways:prefs->readingOn(row.id);
        bool hot=row.overlay?(hover==row.overlay || cursor==row.overlay):
            hover==RowButton+row.id || hover==SwitchButton+row.id || cursor==RowButton+row.id;
        RECT r{px(8),y,side-px(10),y+px(30)};
        if(active||hot)pill(dc,r,px(7),active?selected:over);
        // The row focuses a feed. Only the switch can turn an enabled one off.
        r.left=px(34);r.right=side-px(57);
        if(!readings && enabled){
            bool tileBusy=row.overlay==TopoButton?terrainBusy:waterBusy;
            if(row.id==Roads?fetching[Roads]:(!row.overlay || tileBusy)){
                r.right=side-px(75);
                if(row.overlay)status(y+px(15),true,0,row);
                else status(y+px(15),fetching[row.id],deadlines[row.id],row);
            }
        }
        auto title=row.overlay==TopoButton?L"Topography":row.overlay==WaterButton?L"Waterways":readingName(row.id);
        label(dc,active?bold:normal,tr(title),r,active?ink:enabled?text:muted);
        int a=side-px(49),b=side-px(21),cy=y+px(15),h=px(8),k=h-px(2);
        pill(dc,{a,cy-h,b,cy+h},h,enabled?RGB(226,225,228):hot?RGB(104,101,108):RGB(77,75,80));
        int cx=enabled?b-h:a+h;
        pill(dc,{cx-k,cy-k,cx+k,cy+k},k,enabled?RGB(40,39,42):RGB(206,204,209));
    }
    if(tipY>=0){
        wstring tip=tipBusy?prefs->tr(L"Loading"):tipPaused?prefs->tr(L"Paused"):
            tipOffline?prefs->tr(L"Local data"):estimate(*prefs,tipTime,utcSeconds());
        for(const auto& source:tipSources)tip+=L"\n"+source;
        SelectObject(dc,normal);
        constexpr UINT flags=DT_CENTER|DT_WORDBREAK|DT_NOPREFIX;
        RECT measured{0,0,side-px(47),0};
        DrawTextW(dc,tip.c_str(),-1,&measured,flags|DT_CALCRECT);
        int h=std::min<int>(measured.bottom+px(14),std::max(1,last-first));
        int y=tipY-h-px(15);
        if(y<first)y=std::min(last-h,tipY+px(15));
        RECT box{px(11),y,side-px(14),y+h};
        pill(dc,box,px(7),RGB(57,56,60));
        InflateRect(&box,-px(10),-px(7));SetTextColor(dc,ink);
        DrawTextW(dc,tip.c_str(),-1,&box,flags|DT_END_ELLIPSIS);
    }
    if(limit)pill(dc,thumb,px(2),dragging?muted:RGB(72,69,74));
    RestoreDC(dc,saved);
    for(int id:footerButtons){
        auto r=footerButton(id);
        bool hot=hover==id || cursor==id;
        if(hot)pill(dc,r,px(7),pressed==id?selected:over);
        int x=r.left+px(18),y=(r.top+r.bottom)/2;
        // Keep all three outlines neutral, even on hover. The background
        // shows which shortcut is active.
        constexpr auto color=RGB(224,224,224);
        if(id==SettingsButton){
            r.left+=px(35);
            label(dc,normal,tr(L"Settings"),r,color);
        }
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.TranslateTransform(float(x),float(y));
        g.ScaleTransform(dpi/96.f,dpi/96.f);
        Gdiplus::Color tint(GetRValue(color),GetGValue(color),GetBValue(color));
        Gdiplus::Pen pen(tint,1.f);
        if(id==WidgetButton){
            g.DrawRectangle(&pen,-6,-6,5,7);
            g.DrawRectangle(&pen,-6,4,5,2);
            g.DrawRectangle(&pen,2,-6,4,3);
            g.DrawRectangle(&pen,2,0,4,6);
        }else if(id==SaverButton){
            g.DrawRectangle(&pen,-7,-6,14,10);
            g.DrawLine(&pen,0,4,0,7);
            g.DrawLine(&pen,-4,7,4,7);
            Gdiplus::SolidBrush brush(tint);
            Gdiplus::PointF play[]={{-1.5f,-3.8f},{2.8f,-1.f},{-1.5f,1.8f}};
            g.FillPolygon(&brush,play,3);
        }else{
            // Match the monitor's 14-unit span without relying on font metrics.
            const Gdiplus::PointF gear[]={
                {-1,-7},{1,-7},{1.5f,-5},{2.5f,-4.5f},{4,-5.5f},{5.5f,-4},{4.5f,-2.5f},{5,-1.5f},
                {7,-1},{7,1},{5,1.5f},{4.5f,2.5f},{5.5f,4},{4,5.5f},{2.5f,4.5f},{1.5f,5},
                {1,7},{-1,7},{-1.5f,5},{-2.5f,4.5f},{-4,5.5f},{-5.5f,4},{-4.5f,2.5f},{-5,1.5f},
                {-7,1},{-7,-1},{-5,-1.5f},{-4.5f,-2.5f},{-5.5f,-4},{-4,-5.5f},{-2.5f,-4.5f},{-1.5f,-5}
            };
            pen.SetLineJoin(Gdiplus::LineJoinRound);
            g.DrawPolygon(&pen,gear,int(std::size(gear)));
            g.DrawEllipse(&pen,-2.3f,-2.3f,4.6f,4.6f);
        }
    }
    int hint=cursor>=0?cursor:hover;
    if(!openMenu && (hint==WidgetButton || hint==SaverButton)){
        auto title=tr(hint==WidgetButton?L"Widget mode":L"Screensaver");
        auto r=footerButton(hint);
        SIZE size{};SelectObject(dc,normal);
        GetTextExtentPoint32W(dc,title,lstrlenW(title),&size);
        int w=std::min<int>(side-px(18),size.cx+px(20));
        int x=std::max<int>(px(8),(r.left+r.right-w)/2);
        RECT tip{x,r.top-px(35),x+w,r.top-px(6)};
        pill(dc,tip,px(7),RGB(57,56,60));
        label(dc,normal,title,tip,ink,DT_CENTER);
    }
}
// Convert to the displayed bitmap, including interim stretch during resizing.
// The details column never participates in hit testing or wheel zoom.
bool MapWindow::insidePlot(POINT p) const{
    return inInspector(p,map.image.picks.plot);
}
bool MapWindow::inInspector(POINT p,const RECT& bounds)const{
    if(readings)return false;
    const auto& image=map.image;
    if(!PtInRect(&area,p) || image.pixels.empty())return false;
    POINT local{MulDiv(p.x-area.left,image.width,area.right-area.left),
                MulDiv(p.y-area.top,image.height,area.bottom-area.top)};
    return PtInRect(&bounds,local);
}
const MapPicks::Mark* MapWindow::pick(POINT p) const{
    if(!insidePlot(p))return nullptr;
    const auto& image=map.image;
    float sx=float(image.width)/(area.right-area.left),sy=float(image.height)/(area.bottom-area.top);
    return image.picks.nearest((p.x-area.left)*sx,(p.y-area.top)*sy,px(10)*std::min(sx,sy));
}
RECT MapWindow::plotRect()const{
    const auto& image=map.image;
    if(image.pixels.empty())return {};
    const auto& r=image.picks.plot;
    int w=area.right-area.left,h=area.bottom-area.top;
    return {area.left+MulDiv(r.left,w,image.width),area.top+MulDiv(r.top,h,image.height),
            area.left+MulDiv(r.right,w,image.width),area.top+MulDiv(r.bottom,h,image.height)};
}
void MapWindow::moveSlider(int x){
    if(pressed==Age){
        auto index=MulDiv(std::clamp<LONG>(x-ageSlider.left,0,ageSlider.right-ageSlider.left),
                          int(std::size(reportMinutes))-1,ageSlider.right-ageSlider.left);
        if(minutes==reportMinutes[index])return;
        minutes=reportMinutes[index];
        RECT header{side,top,width,area.top};
        InvalidateRect(window,&header,FALSE);
        SetTimer(window,2,35,nullptr);
        return;
    }
    double t=std::clamp(double(x-slider.left)/(slider.right-slider.left),0.,1.);
    double raw=10*std::pow(maxDensity/10.,t);
    int step=raw<100?5:10;
    int next=raw>=505?maxDensity:std::max(10,int(std::round(raw/step))*step);
    if(density==next)return;
    density=next;
    RECT header{side,top,width,area.top};
    InvalidateRect(window,&header,FALSE);
    SetTimer(window,2,35,nullptr);
}
void MapWindow::recenter(){
    location={};newsTown={};manual.miles=ManualMap::homeRadius;manual.setSelection();pan={};pointer={-1,-1};
    InvalidateRect(window,nullptr,FALSE);
    PostMessageW(host,mapEvent,RefreshMap,0);
}
// Capture the current sharp center once per gesture. Keep the scale,
// attribution and count in screen space while the geography moves.
void MapWindow::Pan::begin(const SaverImage& image){
    const auto& p=image.picks;
    const auto& plot=p.plot;
    w=plot.right-plot.left;h=plot.bottom-plot.top;
    if(w<4 || h<4 || image.pixels.empty())return;
    origin={L"Map",p.lat,p.lon};
    streets=p.streets;contours=p.contours;shore=p.shore;
    milesPerPixel=2*p.miles/h;
    center.resize(size_t(w)*h);frame.resize(center.size());
    for(int y=0;y<h;++y){
        auto src=image.pixels.data()+size_t(y+plot.top)*image.width+plot.left;
        auto dst=center.data()+size_t(y)*w;
        if(y<p.band || y>=h-p.band){
            auto clean=p.underlay.data()+size_t(y<p.band?y:y-h+2*p.band)*w;
            std::copy_n(clean,w,dst);
            for(int x=1;x<w-1;x++)if((clean[x]&0xffffff)!=(src[x]&0xffffff))
                legend.emplace_back(y*w+x,src[x]);
        }else std::copy_n(src,w,dst);
    }
    if(p.vicinity){
        auto& v=*p.vicinity;
        outerW=v.width;outerH=v.height;outer=v.pixels;
        scale=p.miles*outerH/(h*double(v.range));
        p.drawNeighbors(outer,scale);
    }
}
// Reproject the preview continuously, using the same inverse/forward
// azimuthal transforms as the atlas. Only mesh vertices need trigonometry.
// Interpolating source coordinates keeps a pan independent of feed updates.
void MapWindow::Pan::project(){
    constexpr int cell=32,precision=4096;
    struct Point {int x,y;};
    const int nx=(w+cell-1)/cell,ny=(h+cell-1)/cell;
    vector<Point> grid(size_t(nx+1)*(ny+1));
    for(int j=0;j<=ny;j++)for(int i=0;i<=nx;i++){
        auto [lat,lon]=coordinatesAtOffset(destination,(i*cell-w/2)*milesPerPixel,
                                                     (h/2-j*cell)*milesPerPixel);
        double d=distanceMiles(origin.lat,origin.lon,lat,lon)/milesPerPixel;
        double angle=bearingTo(origin,lat,lon)*deg;
        auto fixed=[](double v){return int(std::round(std::clamp(v,-120000.,120000.)*precision));};
        grid[j*(nx+1)+i]={fixed(w*.5+d*std::sin(angle)),fixed(h*.5-d*std::cos(angle))};
    }
    auto sample=[](const uint32_t* src,int width,int x,int y){
        auto p=src+size_t(y>>8)*width+(x>>8);
        if(p[0]==p[1] && p[0]==p[width] && p[0]==p[width+1])return p[0];
        return mixRgb(mixRgb(p[0],p[1],x&255),mixRgb(p[width],p[width+1],x&255),y&255);
    };
    auto render=[&](int j){
        auto nodes=grid.data()+size_t(j)*(nx+1);
        int last=std::min(h-1,(j+1)*cell);
        for(int y=std::max(1,j*cell);y<last;++y){
            auto row=frame.data()+size_t(y)*w;
            auto vertex=[&](int i){
                auto a=nodes[i],b=nodes[i+nx+1];
                int f=y-j*cell;
                return Point{a.x+int(int64_t(b.x-a.x)*f/cell),a.y+int(int64_t(b.y-a.y)*f/cell)};
            };
            auto start=vertex(0);
            for(int i=0;i<nx;i++){
                auto end=vertex(i+1);
                int x=start.x,y0=start.y,dx=(end.x-x)/cell,dy=(end.y-y0)/cell;
                int right=std::min(w-1,(i+1)*cell);
                for(int col=i*cell;col<right;++col,x+=dx,y0+=dy){
                    // Leave the one-pixel frame in screen coordinates.
                    if(x>=precision && y0>=precision && x<(w-2)*precision && y0<(h-2)*precision)
                        row[col]=sample(center.data(),w,x>>4,y0>>4);
                    else if(!outer.empty()){
                        int sx=int(outerW*128+(x-w*(precision/2))*(scale/16));
                        int sy=int(outerH*128+(y0-h*(precision/2))*(scale/16));
                        row[col]=sample(outer.data(),outerW,std::clamp(sx,0,(outerW-1)*256-1),
                                                             std::clamp(sy,0,(outerH-1)*256-1));
                        // The center image already has these layers baked in.
                        // Use the same source masks beyond its edge while dragging.
                        double mx=double(x)/precision,my=double(y0)/precision;
                        if(shore.source)row[col]=shore.shoreColor(row[col],shore.sample(mx,my));
                        if(contours.source)row[col]=contours.tint(row[col],contours.sample(mx,my));
                        if(streets.source)if(auto ink=streets.sample(mx,my))
                            row[col]=streets.streetColor(row[col],ink);
                    }else row[col]=0x050f16;
                }
                start=end;
            }

        }
    };
    // At desktop sizes a few workers can sample independent rows while
    // the UI thread participates. Never queue more than one pointer frame.
    struct Rows {
        decltype(render)& draw;
        int count;
        std::atomic<int> next{0};
        void run(){
            for(int i=next.fetch_add(1);i<count;i=next.fetch_add(1))draw(i);
        }
    } rows{render,ny};
    auto work=w*h>=500000?CreateThreadpoolWork([](PTP_CALLBACK_INSTANCE,void* data,PTP_WORK){
        static_cast<Rows*>(data)->run();
    },&rows,nullptr):nullptr;
    if(work)for(int i=0;i<3;++i)SubmitThreadpoolWork(work);
    rows.run();
    if(work){
        WaitForThreadpoolWorkCallbacks(work,FALSE);
        CloseThreadpoolWork(work);
    }
    for(auto& pixel:legend)frame[pixel.first]=pixel.second;
    outlinePlot(frame.data(),w,w,h,corner);
    dirty=false;
}
void MapWindow::Pan::present(HDC dc,const RECT& plot){
    int width=plot.right-plot.left,height=plot.bottom-plot.top;
    if(width<1 || height<1 || frame.empty())return;
    if(dirty)project();
    BITMAPINFO info{};
    auto& b=info.bmiHeader;
    b.biSize=sizeof(b);b.biWidth=w;b.biHeight=-h;b.biPlanes=1;b.biBitCount=32;
    if(w==width && h==height)
        SetDIBitsToDevice(dc,plot.left,plot.top,w,h,0,0,0,h,frame.data(),&info,DIB_RGB_COLORS);
    else StretchDIBits(dc,plot.left,plot.top,width,height,0,0,w,h,frame.data(),&info,DIB_RGB_COLORS,SRCCOPY);
}
void MapWindow::panTo(POINT pt){
    dragDelta={pt.x-dragStart.x,pt.y-dragStart.y};
    if(!panning && std::abs(dragDelta.x)<px(4) && std::abs(dragDelta.y)<px(4))return;
    auto plot=plotRect();
    if(plot.bottom<=plot.top)return;
    if(!panning){
        if(pan.center.empty()){pan.corner=px(8);pan.begin(map.image);}
        panning=true;
    }
    const double miles=pan.milesPerPixel*pan.h/(plot.bottom-plot.top);
    pan.destination=offsetPlace(location.valid()?location:prefs->place,-dragDelta.x*miles,dragDelta.y*miles);
    pan.dirty=true;
    SetCursor(LoadCursorW(nullptr,IDC_SIZEALL));
    InvalidateRect(window,&plot,FALSE);
}
void MapWindow::select(POINT p){
    auto mark=pick(p);
    manual.setSelection(mark && !(manual.selected==mark->key)?mark->key:MapKey{});
    PostMessageW(host,mapEvent,RedrawMap,0);
}
void MapWindow::highlight(HDC dc) const{
    auto mark=pick(pointer);
    if(!mark || mark->key==manual.selected || !pan.center.empty())return;
    const auto& image=map.image;
    float sx=float(area.right-area.left)/image.width,sy=float(area.bottom-area.top)/image.height;
    int x=area.left+int(mark->x*sx+.5f),y=area.top+int(mark->y*sy+.5f);
    auto bounds=image.picks.plot;
    int left=area.left+int(bounds.left*sx),right=area.left+int(bounds.right*sx);
    int topEdge=area.top+int(bounds.top*sy),bottom=area.top+int(bounds.bottom*sy);
    int save=SaveDC(dc);
    IntersectClipRect(dc,left,topEdge,right,bottom);
    mark->highlight(dc,float(x),float(y),1.10f*dpi/96,false);
    RestoreDC(dc,save);
}
void MapWindow::paint(HDC dc,RECT damage){
    // File and Mode straddle the rail and the live map. Never expose either
    // layer before the translucent menu, its shadow and the highlight are ready.
    RECT shadow=dropdown,overlap{};
    InflateRect(&shadow,px(9),px(9));
    bool menu=openMenu && IntersectRect(&overlap,&damage,&shadow);
    bool chromeDirty=damage.left<area.left || damage.top<area.top ||
                     damage.right>area.right || damage.bottom>area.bottom;
    if(chromeDirty || menu){
        // GDI+ paths need a stable origin across hover and timer repaints.
        // A map-only frame needs a buffer just up to the edge of the popup.
        RECT layer=chromeDirty?damage:overlap;
        if(menu)layer.left=layer.top=0;
        int w=layer.right-layer.left,h=layer.bottom-layer.top;
        if(w<=0||h<=0)return;
        BITMAPINFO info{};
        auto& b=info.bmiHeader;b.biSize=sizeof(b);b.biWidth=w;b.biHeight=-h;b.biPlanes=1;b.biBitCount=32;
        void* bits=nullptr;
        HBITMAP buffer=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(buffer){
            HDC memory=CreateCompatibleDC(dc);
            auto old=SelectObject(memory,buffer);
            SetViewportOrgEx(memory,-layer.left,-layer.top,nullptr);
            chrome(memory);
            if(menu){
                paintContent(memory,layer);
                drawMenu(memory);
            }
            GdiFlush();
            // A translucent DWM sidebar on Windows 11, solid charcoal on
            // Windows 10 or when the system material is unavailable.
            auto pixels=static_cast<uint32_t*>(bits);
            for(int y=0;y<h;++y){
                int n=std::clamp<int>((y+layer.top<top?width:side)-layer.left,0,w);
                // GDI text can zero alpha. Keep menu text opaque on acrylic.
                if(menu && y>=dropdown.top && y<dropdown.bottom)n=std::max(n,std::min<int>(w,dropdown.right));
                for(int x=0;x<n;++x){
                    auto& v=pixels[y*w+x];
                    if(glass && (v&0xffffff)==0x1f1b1d)v=0xdb141011;
                    else v|=0xff000000;
                }
            }
            int save=SaveDC(dc);
            if(!menu)ExcludeClipRect(dc,area.left,area.top,area.right,area.bottom);
            RECT copy=chromeDirty?damage:overlap;
            BitBlt(dc,copy.left,copy.top,copy.right-copy.left,copy.bottom-copy.top,
                   memory,copy.left,copy.top,SRCCOPY);
            SelectObject(memory,old);DeleteDC(memory);DeleteObject(buffer);
            if(menu && !chromeDirty && !EqualRect(&copy,&damage)){
                ExcludeClipRect(dc,copy.left,copy.top,copy.right,copy.bottom);
                paintContent(dc,damage);
            }
            RestoreDC(dc,save);
            if(menu)return;
        }
    }
    paintContent(dc,damage);
    if(menu)drawMenu(dc); // Low-memory fallback if the buffer couldn't be allocated.
}
void MapWindow::paintContent(HDC dc,RECT damage){
    RECT overlap{};
    if(IntersectRect(&overlap,&damage,&area)){
        if(readings){
            int w=0,h=0;
            if(prefs->anyReading() && cards && cards->dc){
                w=std::min<int>(area.right-area.left,cards->grid.width());
                h=std::min<int>(area.bottom-area.top,std::min(cards->grid.height(),cards->grid.visibleHeight()));
                if(w>0 && h>0)BitBlt(dc,area.left,area.top,w,h,cards->dc,0,0,SRCCOPY);
                if(auto link=readingAt(pointer)){
                    RECT bounds=link->bounds,footer=link->footer();
                    OffsetRect(&bounds,area.left,area.top);
                    OffsetRect(&footer,area.left,area.top);
                    FrameRect(dc,&bounds,HBRUSH(GetStockObject(WHITE_BRUSH)));
                    link->drawFooter(dc,footer,PtInRect(&footer,pointer));
                }
            }
            fill(dc,{area.left+w,area.top,area.right,area.top+h},canvas);
            fill(dc,{area.left,area.top+h,area.right,area.bottom},canvas);
            if(!prefs->anyReading())label(dc,normal,tr(L"No readings selected"),area,muted,DT_CENTER);
        }else if(!map.image.pixels.empty()){
            if(!pan.center.empty()){
                auto plot=plotRect();
                // Paint the chrome only on full repaints. Pointer motion
                // damages just the plot, which is presented in one blit.
                if(damage.left<plot.left || damage.top<plot.top || damage.right>plot.right || damage.bottom>plot.bottom){
                    int saved=SaveDC(dc);
                    ExcludeClipRect(dc,plot.left,plot.top,plot.right,plot.bottom);
                    map.image.present(dc,area,GetTickCount64());
                    RestoreDC(dc,saved);
                }
                pan.present(dc,plot);
            }else{
                map.image.present(dc,area,GetTickCount64());
                if(!openMenu)highlight(dc);
            }
        }
        else{
            fill(dc,area,canvas);
            label(dc,normal,tr(L"Updating…"),area,muted,DT_CENTER);
        }
    }
}
void MapWindow::key(UINT k){
    if(openMenu){
        int n=int(items.size());
        if(k==VK_ESCAPE || k==VK_F10)dismiss();
        else if(k==VK_RETURN || k==VK_SPACE)choose(choice);
        else if(k==VK_LEFT || k==VK_RIGHT)popup(openMenu==FileButton?ModeButton:FileButton);
        else if(k==VK_UP || k==VK_DOWN){
            choice=choice<0?(k==VK_UP?n-1:0):(choice+n+(k==VK_UP?-1:1))%n;
            InvalidateRect(window,&dropdown,FALSE);
        }
        return;
    }
    if(GetKeyState(VK_CONTROL)&0x8000){
        if(k=='F' && !readings)startSearch();
        else if(k==VK_HOME && !readings)recenter();
        else if(k=='W')act(Close);
        else if(k=='Q')PostMessageW(host,mapEvent,MapQuit,0);
        else if(k==VK_OEM_COMMA)act(SettingsButton);
        else if(k=='B')act(PanelButton);
        return;
    }
    if(k==VK_ESCAPE){
        cursor=-1;
        if(!readings && (manual.selected.type!=Count || manual.namedPin.valid())){manual.setSelection();PostMessageW(host,mapEvent,RedrawMap,0);}
        else if(!readings)act(MapPage);
        return;
    }
    if(k==VK_F10){popup(FileButton);return;}
    if(!readings && (k==VK_PRIOR || k==VK_NEXT) && map.image.picks.maxScroll){
        int page=std::max(1,map.image.picks.scrollPage-28);
        scrollReport(manual.scroll+(k==VK_NEXT?page:-page));return;
    }
    if(collapsed)return;
    if(k==VK_RETURN||k==VK_SPACE){
        if(cursor>=RowButton && k==VK_SPACE)act(cursor-RowButton+SwitchButton);
        else act(cursor);
        return;
    }
    if(k!=VK_UP && k!=VK_DOWN && k!=VK_HOME && k!=VK_END && k!=VK_TAB)return;
    vector<int> stops{MapPage,ReadingsPage};
    for(auto r:rows)stops.push_back(r.overlay?r.overlay:r.id==Count?GroupButton+r.group:RowButton+r.id);
    int lastReading=int(stops.size())-1;
    for(int id:footerButtons)stops.push_back(id);
    int i=int(std::find(stops.begin(),stops.end(),cursor)-stops.begin());
    int count=int(stops.size());
    bool back=k==VK_UP || (k==VK_TAB && (GetKeyState(VK_SHIFT)&0x8000));
    if(k==VK_HOME)i=0;
    else if(k==VK_END)i=lastReading;
    else if(i==count)i=back?count-1:0;
    else i=(i+(back?-1:1)+count)%count;
    cursor=stops[i];
    if(cursor==MapPage || cursor==ReadingsPage)scroll(0);
    for(auto r:rows)if(cursor==(r.overlay?r.overlay:r.id==Count?GroupButton+r.group:RowButton+r.id)){
        if(r.y<offset)scroll(r.y-px(34));
        if(first+r.y-offset+px(31)>last)scroll(first+r.y+px(31)-last);
    }
    RECT sidebar{0,top,side,height};InvalidateRect(window,&sidebar,FALSE);
}

LRESULT CALLBACK MapWindow::procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    auto self=reinterpret_cast<MapWindow*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE){
        self=static_cast<MapWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->window=hwnd;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,LONG_PTR(self));
    }
    if(!self)return DefWindowProcW(hwnd,msg,wp,lp);
    auto result=self->message(msg,wp,lp);
    if(msg==WM_NCDESTROY)self->window=nullptr;
    return result;
}
LRESULT MapWindow::message(UINT msg,WPARAM wp,LPARAM lp){
    POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    switch(msg){
    case WM_CREATE:{
        auto instance=GetModuleHandleW(nullptr);
        finder.edit=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|ES_AUTOHSCROLL,0,0,0,0,window,HMENU(301),instance,nullptr);
        finder.list=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|SS_OWNERDRAW|SS_NOTIFY,0,0,0,0,window,HMENU(302),instance,nullptr);
        for(auto child:{finder.edit,finder.list})SetWindowSubclass(child,searchControl,1,DWORD_PTR(this));
        SendMessageW(finder.edit,EM_SETLIMITTEXT,96,0);
        dpi=GetDpiForWindow(window);fonts();
        BOOL dark=TRUE;DwmSetWindowAttribute(window,20,&dark,sizeof(dark));
        COLORREF border=RGB(61,58,60);
        DwmSetWindowAttribute(window,34,&border,sizeof(border));
        int backdrop=3;
        glass=SUCCEEDED(DwmSetWindowAttribute(window,38,&backdrop,sizeof(backdrop)));
        return 0;
    }
    case WM_CTLCOLOREDIT:
        if(HWND(lp)==finder.edit){
            auto dc=HDC(wp);
            SetTextColor(dc,text);SetBkColor(dc,fieldColor);SetDCBrushColor(dc,fieldColor);
            return LRESULT(GetStockObject(DC_BRUSH));
        }
        break;
    case WM_COMMAND:
        if(HWND(lp)==finder.edit){
            if(HIWORD(wp)==EN_CHANGE)typeSearch();
            if(HIWORD(wp)==EN_KILLFOCUS)stopSearch();
            return 0;
        }
        break;
    case WM_DRAWITEM:
        if(wp==302){
            auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            auto dc=CreateCompatibleDC(item.hDC);
            auto bitmap=CreateCompatibleBitmap(item.hDC,item.rcItem.right,item.rcItem.bottom);
            auto old=SelectObject(dc,bitmap);
            paintMatches(dc,item.rcItem);
            BitBlt(item.hDC,0,0,item.rcItem.right,item.rcItem.bottom,dc,0,0,SRCCOPY);
            SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
            return TRUE;
        }
        break;
    case WM_NCCALCSIZE:return 0;
    case WM_NCACTIVATE:
        // NCCALCSIZE gives us the entire frame. Let Windows track activation
        // without drawing its inactive white sizing border over our pixels.
        return DefWindowProcW(window,msg,wp,-1);
    case WM_NCPAINT:return 0;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE){pointer={-1,-1};hover=-1;dismiss();}
        InvalidateRect(window,nullptr,FALSE);
        break;
    case WM_NCHITTEST:{
        ScreenToClient(window,&pt);
        if(!IsZoomed(window)){
            int edge=px(5);
            bool l=pt.x<edge,r=pt.x>=width-edge,t=pt.y<edge,b=pt.y>=height-edge;
            if(t)return l?HTTOPLEFT:r?HTTOPRIGHT:HTTOP;
            if(b)return l?HTBOTTOMLEFT:r?HTBOTTOMRIGHT:HTBOTTOM;
            if(l||r)return l?HTLEFT:HTRIGHT;
        }
        return pt.y<top && hit(pt)<0?HTCAPTION:HTCLIENT;
    }
    case WM_GETMINMAXINFO:{
        auto info=reinterpret_cast<MINMAXINFO*>(lp);
        info->ptMinTrackSize={px(810),px(520)};
        // A borderless popup otherwise maximizes over the shell, even if
        // its client drawing is clipped. Reserve the taskbar on any edge.
        MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
        if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)){
            auto& work=monitor.rcWork;
            info->ptMaxPosition={work.left-monitor.rcMonitor.left,work.top-monitor.rcMonitor.top};
            info->ptMaxSize={work.right-work.left,work.bottom-work.top};
            info->ptMinTrackSize.x=std::min(info->ptMinTrackSize.x,info->ptMaxSize.x);
            info->ptMinTrackSize.y=std::min(info->ptMinTrackSize.y,info->ptMaxSize.y);
        }
        return 0;
    }
    case WM_DPICHANGED:{
        dpi=HIWORD(wp);fonts();
        auto r=reinterpret_cast<RECT*>(lp);
        SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        return 0;
    }
    case WM_EXITSIZEMOVE:PostMessageW(host,mapEvent,SaveWindow,0);return 0;
    case WM_SIZE:
        if(wp==SIZE_MINIMIZED){details.stop(window,manual);KillTimer(window,1);pan={};map.reset();return 0;}
        width=LOWORD(lp);height=HIWORD(lp);
        layout();InvalidateRect(window,nullptr,FALSE);
        SetTimer(window,1,90,nullptr);
        return 0;
    case WM_TIMER:
        if(wp==findTimer){checkSearch();return 0;}
        if(wp==expireIndex){
            if(!finder.active){
                finder.atlas.reset();finder.shipCache.clear();
                finder.cities.clear();finder.cachedCity.clear();
                if(finished(finder.cityWork))finder.cityWork={};
                if(finished(finder.building))finder.building={};
            }
            KillTimer(window,expireIndex);return 0;
        }
        if((wp==5 || wp==6) && !fetching.any() && !collapsed && !IsIconic(window)){
            RECT list{0,first,side,last};InvalidateRect(window,&list,FALSE);
        }
        if(wp==6){
            if(!details.contours || readings || IsIconic(window)){KillTimer(window,6);return 0;}
            if(details.contours->ready() && GetTickCount64()>=details.contours->start)PostMessageW(host,mapEvent,RedrawMap,0);
            return 0;
        }
        if(wp==5){
            if(!details.streets || readings || IsIconic(window)){KillTimer(window,5);return 0;}
            if(details.streets->changed(manual.streets))PostMessageW(host,mapEvent,RedrawMap,0);
            return 0;
        }
        if(wp==4){
            if(cards && !IsIconic(window) && cards->scrollTitles(GetTickCount64())){
                for(auto& title:cards->titles){
                    auto r=title.area;
                    OffsetRect(&r,area.left,area.top);
                    InvalidateRect(window,&r,FALSE);
                }
            }
            return 0;
        }
        if(wp==3){
            if(!collapsed && !IsIconic(window)){
                // GDI+ arcs draw in the backing bitmap's coordinates. Keep
                // its origin at (0,0) even without a full map repaint.
                RECT railArea{0,0,side,last};InvalidateRect(window,&railArea,FALSE);
            }
            return 0;
        }
        if(wp==2){KillTimer(window,2);PostMessageW(host,mapEvent,RedrawMap,0);return 0;}
        if(wp==1){KillTimer(window,1);PostMessageW(host,mapEvent,RefreshMap,0);}
        return 0;
    case WM_SYSKEYDOWN:
        if(wp=='F'||wp=='M'){popup(wp=='M'?ModeButton:FileButton);return 0;}
        break;
    case WM_KEYDOWN:key(UINT(wp));return 0;
    case WM_MOUSEWHEEL:
        if(openMenu || sliding || mapPressed)return 0;
        if(finder.active){stopSearch();return 0;}
        ScreenToClient(window,&pt);
        if(inInspector(pt,map.image.picks.inspector)){
            int current=std::min(manual.scroll,map.image.picks.maxScroll);
            scrollReport(current-MulDiv(GET_WHEEL_DELTA_WPARAM(wp),69,WHEEL_DELTA));
            return 0;
        }
        if(insidePlot(pt)){
            const auto& r=map.image.picks.plot;
            manual.zoom(GET_WHEEL_DELTA_WPARAM(wp)/double(WHEEL_DELTA),ManualMap::limit(r.right-r.left,r.bottom-r.top));
            RECT header{side,top,width,top+px(50)};
            InvalidateRect(window,&header,FALSE);
            SetTimer(window,2,22,nullptr);
        }else if(!collapsed && pt.x<side){
            wheel+=GET_WHEEL_DELTA_WPARAM(wp);
            scroll(offset-(wheel/WHEEL_DELTA)*px(93));wheel%=WHEEL_DELTA;
        }
        return 0;
    case WM_MOUSEMOVE:{
        if(pressed==ReportThumb){dragReport(pt.y);return 0;}
        if(mapPressed){panTo(pt);return 0;}
        if(sliding){moveSlider(pt.x);return 0;}
        if(dragging){
            int span=last-first-(thumb.bottom-thumb.top);
            if(span>0)scroll(MulDiv(pt.y-first-grab,limit,span));
            return 0;
        }
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};TrackMouseEvent(&track);
        int id=hit(pt);
        if(openMenu){
            if((id==ModeButton || id==FileButton) && openMenu!=id)popup(id);
            int next=id>=MenuItem?id-MenuItem:-1;
            if(choice!=next){choice=next;InvalidateRect(window,&dropdown,FALSE);}
            return 0;
        }
        auto before=pick(pointer);
        auto previousCard=readingAt(pointer);
        POINT previousPointer=pointer;
        bool nearClock=!collapsed && pt.y>=first && pt.y<last && std::abs(pt.x-(side-px(65)))<=px(10);
        if(!readings && (nearClock || clockHover)){
            RECT list{0,0,side,last};InvalidateRect(window,&list,FALSE);
        }
        clockHover=nearClock;
        pointer=pt;
        auto after=pick(pointer);
        if(before!=after)InvalidateRect(window,&area,FALSE);
        auto nextCard=readingAt(pointer);
        if(previousCard==nextCard && nextCard){
            auto footer=nextCard->footer();
            OffsetRect(&footer,area.left,area.top);
            if(PtInRect(&footer,pointer)!=PtInRect(&footer,previousPointer))InvalidateRect(window,&footer,FALSE);
        }else if(previousCard!=nextCard){
            for(auto link:{previousCard,nextCard})if(link){
                RECT r=link->bounds;
                OffsetRect(&r,area.left,area.top);
                InvalidateRect(window,&r,FALSE);
            }
        }
        if(after || id>=ReportLinkItem || id==ReportThumb || id==Density || id==Age ||
           id==ReturnHome || (id>=WidgetButton && id<=SettingsButton))SetCursor(LoadCursorW(nullptr,IDC_HAND));
        if(hover!=id || cursor!=-1){
            if(id==Density || hover==Density || id==Age || hover==Age || id==ReturnHome || hover==ReturnHome){
                RECT controls{side,top,width,area.top};InvalidateRect(window,&controls,FALSE);
            }
            bool caption=pt.y<top||hover<=Close;
            hover=id;cursor=-1;
            RECT r{0,0,side,height};InvalidateRect(window,&r,FALSE);
            if(caption){RECT bar{0,0,width,top};InvalidateRect(window,&bar,FALSE);}
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        clockHover=false;pointer={-1,-1};hover=-1;InvalidateRect(window,nullptr,FALSE);return 0;
    case WM_RBUTTONDOWN:{
        stopSearch();
        if(openMenu){dismiss();return 0;}
        int id=hit(pt);
        if(id>GroupButton && id<GroupButton+ModeCount && GetCapture()!=window){
            rightPressed=id;
            SetCapture(window);
        }
        return 0;
    }
    case WM_RBUTTONUP:{
        int id=rightPressed;
        if(id>=0){
            ReleaseCapture();
            if(id==hit(pt))PostMessageW(host,mapEvent,ToggleGroup,id-GroupButton);
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
        if(rightPressed>=0)return 0;
        if(!readings && !openMenu && PtInRect(&finder.box,pt)){
            if(finder.active && pt.x>=finder.box.right-px(26))SetWindowTextW(finder.edit,L"");
            else startSearch();
            return 0;
        }
        if(finder.active){
            stopSearch();
            if(insidePlot(pt))return 0;
        }
        pressed=hit(pt);
        pressedLink=linkTarget(pressed,pt);
        if(openMenu && pressed<MenuItem && pressed!=FileButton && pressed!=ModeButton){
            pressed=-1;dismiss();return 0;
        }
        if(pressed<0 && insidePlot(pt)){
            mapPressed=true;dragStart=pt;dragDelta={};SetCapture(window);return 0;
        }
        if(pressed==Density || pressed==Age){
            sliding=true;SetCapture(window);moveSlider(pt.x);return 0;
        }
        if(pressed>=0)SetCapture(window);
        if(pressed==ReportThumb){
            const auto& image=map.image;
            const auto& grip=image.picks.scrollThumb;
            int y=MulDiv(pt.y-area.top,image.height,area.bottom-area.top);
            grab=inInspector(pt,grip)?y-grip.top:(grip.bottom-grip.top)/2;
            dragReport(pt.y);
        }
        if(pressed==ScrollThumb){
            dragging=true;grab=PtInRect(&thumb,pt)?pt.y-thumb.top:(thumb.bottom-thumb.top)/2;
            SendMessageW(window,WM_MOUSEMOVE,0,lp);
        }
        return 0;
    case WM_LBUTTONUP:{
        if(sliding){
            bool age=pressed==Age;
            moveSlider(pt.x);sliding=false;ReleaseCapture();
            KillTimer(window,2);
            PostMessageW(host,mapEvent,age?ChangeAge:ChangeDensity,age?minutes:density);
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if(mapPressed){
            panTo(pt);
            bool moved=panning;
            mapPressed=panning=false;
            ReleaseCapture();
            if(!moved){select(pt);return 0;}
            if(pan.destination.valid()){
                // Commit exactly the preview center. Keep that preview until
                // its sharp replacement arrives, skipping older worker frames.
                location=pan.destination;
                pointer={-1,-1};
                PostMessageW(host,mapEvent,RefreshMap,0);
            }
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if(pressed==ReportThumb)dragReport(pt.y);
        int id=pressed;ReleaseCapture();
        // A timed rotation between press and release must never open a
        // different article. Compare the displayed URL, not just the slot.
        if(id>=0 && id==hit(pt) && linkTarget(id,pt)==pressedLink)act(id);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if(sliding || mapPressed){
            if(sliding){density=prefs->windowDensity;minutes=prefs->windowMinutes;PostMessageW(host,mapEvent,RedrawMap,0);}
            if(mapPressed)pan={};
            mapPressed=panning=sliding=false;
            InvalidateRect(window,nullptr,FALSE);
        }
        pressed=rightPressed=-1;dragging=false;return 0;
    case WM_NCLBUTTONDOWN:stopSearch();dismiss();break;
    case widgetMapReady:
        if(readings)return 0;
        if(!wp){details.stop(window,manual);pan={};map.reset();}
        else if(map.take()){
            const auto& next=map.image.picks;
            if(!panning && pan.destination.valid() && next.lat==pan.destination.lat &&
               next.lon==pan.destination.lon)pan={};
            const auto& r=next.plot;
            auto limit=ManualMap::limit(r.right-r.left,r.bottom-r.top);
            if(manual.miles>limit){
                manual.miles=limit;
                InvalidateRect(window,nullptr,FALSE);
            }else InvalidateRect(window,&area,FALSE);
        }
        return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PRINTCLIENT:paint(HDC(wp),{0,0,width,height});return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps{};auto dc=BeginPaint(window,&ps);
        paint(dc,ps.rcPaint);EndPaint(window,&ps);
        return 0;
    }
    case WM_CLOSE:act(Close);return 0;
    case WM_DESTROY:
        stopSearch();finder.atlas.reset();
        finder.edit=finder.list=nullptr;
        dismiss();
        for(auto f:{normal,bold,icons})if(f)DeleteObject(f);
        normal=bold=icons=nullptr;
        return 0;
    }
    return DefWindowProcW(window,msg,wp,lp);
}
}
