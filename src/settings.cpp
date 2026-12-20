#include "hud.hpp"
#include <commdlg.h>
#include <shellapi.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>

namespace hud {
namespace {
constexpr COLORREF bg=RGB(22,23,27),panel=RGB(39,41,47),fg=RGB(237,238,241),muted=RGB(176,182,191);
enum Control {
    GeneralTab=100, Readings, LocationTab, WidgetTab, LaunchTab, AircraftTab, SatelliteTab, MarineTab, Done, ColorPick, Bright, Level, Corner, Monitor, Scale, Margin,
    Shuffle, Animate, Meter, Graph, UnitC, UnitF, City, Search, Matches, Selected, Status, DefaultColor,
    Warning, SwitchInterval, TrackLaunches, SpaceXOnly, HideEmpty, Radius, LaunchStatus, LanguagePick, Decorative, Startup, NowPlaying,
    GridWidth, GridHeight, WidthValue, HeightValue, ChangeLocation, HideStarlink, HideNorad, PublicIp, AirMap, GovernmentOnly, SatelliteMap, MarineMap, HideStationary, MarineCredit, ReadingList, ModePick, Priority, Sounds, ToReadings, ToggleReadings, UseUtc, RateInput, PlugInput, ApplyEnergy, ShuffleNow, SkinPick, FullMap, MapHighlights, WidgetMode, CategoryFirst=170, HeadingFirst=190, ModesFirst=230, BandsFirst=234, MetricStart=400, InspectStart=600
};
static_assert(WidgetMode<CategoryFirst);
constexpr UINT refreshLanguage=WM_APP+22,refreshStartup=WM_APP+23;
constexpr wchar_t settingsClass[]=L"norad-at-home.Settings";
// The control coordinates below use this compact layout as their reference.
constexpr int layoutWidth=460,layoutHeight=582;
Metric switchReading(int id){
    if(id>=MetricStart && id<MetricStart+EndMetric)return Metric(id-MetricStart);
    switch(id){
        case TrackLaunches:return LaunchBar;
        case NowPlaying:return MusicBar;
        case Meter:return MeterBar;
        case Graph:return GraphBar;
        default:return Count;
    }
}
constexpr wchar_t readingClass[]=L"norad-at-home.Readings";
constexpr auto categories=modes+1;
constexpr int categoryCount=ModeCount-1;
void fill(HDC dc,RECT r,COLORREF color){
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,HBRUSH(GetStockObject(DC_BRUSH)));
}
// GDI+ paints just the control surfaces. Keep native text, focus and hit testing.
struct ControlPaint {
    Gdiplus::Graphics g;
    explicit ControlPaint(HDC dc):g(dc){
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias8x8);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    }
    static Gdiplus::Color tint(COLORREF rgb,int lift=0){
        auto channel=[&](int c){return BYTE(std::clamp(c+lift,0,255));};
        return {channel(GetRValue(rgb)),channel(GetGValue(rgb)),channel(GetBValue(rgb))};
    }
    void rounded(float x,float y,float w,float h,float radius,COLORREF rgb,bool highlight=false){
        using namespace Gdiplus;
        if(w<=0 || h<=0)return;
        float d=std::min({radius*2,w,h});
        GraphicsPath path;
        if(w==h && d==h)path.AddEllipse(x,y,w,h);
        else{
            path.AddArc(x,y,d,d,180,90);
            path.AddArc(x+w-d,y,d,d,270,90);
            path.AddArc(x+w-d,y+h-d,d,d,0,90);
            path.AddArc(x,y+h-d,d,d,90,90);
            path.CloseFigure();
        }
        if(highlight){
            LinearGradientBrush brush(PointF(x,y-1),PointF(x,y+h+1),tint(rgb,7),tint(rgb,-3));
            g.FillPath(&brush,&path);
        }else{
            SolidBrush brush(tint(rgb));g.FillPath(&brush,&path);
        }
    }
    void knob(float x,float y,float r,COLORREF rgb){
        Gdiplus::SolidBrush shade(Gdiplus::Color(58,0,0,0));
        g.FillEllipse(&shade,x-r,y-r+r*.17f,r*2,r*2);
        rounded(x-r,y-r,2*r,2*r,r,rgb,true);
    }
};
void paintSlider(const NMCUSTOMDRAW& draw,const Settings& settings){
    HWND slider=draw.hdr.hwndFrom;
    RECT area{},thumb{},channel{};
    GetClientRect(slider,&area);
    SendMessageW(slider,TBM_GETTHUMBRECT,0,LPARAM(&thumb));
    SendMessageW(slider,TBM_GETCHANNELRECT,0,LPARAM(&channel));
    fill(draw.hdc,area,bg);
    float scale=settings.dpi/96.f,r=6.5f*scale;
    float inset=r+2.5f*scale; // Keep the keyboard focus ring inside both endpoints.
    float left=std::max(float(channel.left),inset),right=std::min(float(channel.right),area.right-inset);
    if(right<=left)return;
    float x=std::clamp((thumb.left+thumb.right)*.5f,left,right);
    bool ticks=draw.hdr.idFrom!=Bright;
    float y=std::max(inset,(thumb.top+thumb.bottom)*.5f),h=4*scale;
    ControlPaint paint(draw.hdc);
    paint.rounded(left,y-h/2,right-left,h,h/2,RGB(75,80,91));
    paint.rounded(left,y-h/2,x-left,h,h/2,fg);
    if(ticks){
        int step=int(SendMessageW(slider,TBM_GETPOS,0,0));
        for(int i=0;i<maxGrid;++i){
            float tick=left+(right-left)*i/(maxGrid-1);
            paint.rounded(tick-scale,area.bottom-4*scale,2*scale,2*scale,scale,
                          i<step?fg:RGB(132,139,151));
        }
    }
    if(GetFocus()==slider && !(SendMessageW(slider,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)){
        Gdiplus::Pen focus(ControlPaint::tint(fg),scale);
        float outer=r+2*scale;
        paint.g.DrawEllipse(&focus,x-outer,y-outer,outer*2,outer*2);
    }
    paint.knob(x,y,r,fg);
}
wstring caption(HWND w){
    wchar_t s[256]{};
    GetWindowTextW(w,s,256);return s;
}
void populate(HWND combo,const wstring& text){
    SendMessageW(combo,CB_ADDSTRING,0,LPARAM(text.c_str()));
}
void choose(HWND combo,int i){SendMessageW(combo,CB_SETCURSEL,i,0);}
void title(HWND parent,int id,const wstring& text){
    auto w=GetDlgItem(parent,id);
    if(w&&caption(w)!=text)SetWindowTextW(w,text.c_str());
}
bool scrollWheel(Settings& s,WPARAM wp){
    if(!s.readingList)return false;
    s.wheelDelta+=GET_WHEEL_DELTA_WPARAM(wp);
    int steps=s.wheelDelta/WHEEL_DELTA;
    s.wheelDelta%=WHEEL_DELTA;
    if(steps)s.scrollReadings(s.readingScroll-steps*s.px(108));
    return true;
}
LRESULT CALLBACK readingProcedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    HWND parent=GetParent(hwnd);
    auto* s=reinterpret_cast<Settings*>(GetWindowLongPtrW(parent,GWLP_USERDATA));
    if(!s)return DefWindowProcW(hwnd,msg,wp,lp);
    switch(msg){
    case WM_ERASEBKGND:{
        RECT area{};GetClientRect(hwnd,&area);
        FillRect(HDC(wp),&area,s->background);return 1;
    }
    case WM_VSCROLL:{
        SCROLLINFO info{};info.cbSize=sizeof(info);info.fMask=SIF_ALL;
        GetScrollInfo(hwnd,SB_VERT,&info);
        int pos=info.nPos;
        switch(LOWORD(wp)){
        case SB_LINEUP:pos-=s->px(36);break;
        case SB_LINEDOWN:pos+=s->px(36);break;
        case SB_PAGEUP:pos-=int(info.nPage)-s->px(36);break;
        case SB_PAGEDOWN:pos+=int(info.nPage)-s->px(36);break;
        case SB_TOP:pos=0;break;
        case SB_BOTTOM:pos=info.nMax;break;
        case SB_THUMBTRACK:case SB_THUMBPOSITION:pos=info.nTrackPos;break;
        default:return 0;
        }
        s->scrollReadings(pos);return 0;
    }
    case WM_MOUSEWHEEL:scrollWheel(*s,wp);return 0;
    case WM_COMMAND:
        if(HIWORD(wp)==BN_SETFOCUS && lp){
            RECT r{},bounds{};GetWindowRect(HWND(lp),&r);GetClientRect(hwnd,&bounds);
            MapWindowPoints(nullptr,hwnd,reinterpret_cast<POINT*>(&r),2);
            if(r.top<0)s->scrollReadings(s->readingScroll+r.top-s->px(3));
            else if(r.bottom>bounds.bottom)s->scrollReadings(s->readingScroll+r.bottom-bounds.bottom+s->px(3));
            return 0;
        }
        [[fallthrough]];
    case WM_DRAWITEM:case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:
        return SendMessageW(parent,msg,wp,lp);
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    auto* s=reinterpret_cast<Settings*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE){
        s=static_cast<Settings*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        s->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,LONG_PTR(s));
    }
    if(!s)return DefWindowProcW(hwnd,msg,wp,lp);
    switch(msg){
    case WM_CREATE:{
        BOOL dark=TRUE;DwmSetWindowAttribute(hwnd,20,&dark,sizeof(dark));
        s->background=CreateSolidBrush(bg);s->input=CreateSolidBrush(panel);
        s->build();return 0;
    }
    case WM_ACTIVATE:
        // Let the first paint finish before checking the shell shortcut again.
        if(LOWORD(wp)!=WA_INACTIVE && s->tab==Settings::GeneralPage)
            PostMessageW(hwnd,refreshStartup,0,0);
        break;
    case refreshStartup:
        if(s->tab==Settings::GeneralPage){
            s->runAtStartup=s->startup.enabled();
            if(auto control=GetDlgItem(hwnd,Startup))InvalidateRect(control,nullptr,FALSE);
        }
        return 0;
    case refreshLanguage:
        s->build();SetFocus(GetDlgItem(hwnd,LanguagePick));return 0;
    case WM_DPICHANGED:{
        auto r=reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        s->build();return 0;
    }
    case WM_ERASEBKGND:{
        RECT area{};GetClientRect(hwnd,&area);
        FillRect(HDC(wp),&area,s->background);return 1;
    }
    case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:{
        auto dc=HDC(wp);
        bool field=msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX;
        SetBkColor(dc,field?panel:bg);SetTextColor(dc,field?fg:muted);
        return LRESULT(field?s->input:s->background);
    }
    case WM_DRAWITEM:
        s->paintItem(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;
    case WM_NOTIFY:{
        const auto* h=reinterpret_cast<NMHDR*>(lp);
        if(h->code==NM_CUSTOMDRAW && (h->idFrom==Bright || h->idFrom==GridWidth || h->idFrom==GridHeight)){
            auto& draw=*reinterpret_cast<NMCUSTOMDRAW*>(lp);
            if(draw.dwDrawStage==CDDS_PREPAINT){
                paintSlider(draw,*s);
                return CDRF_SKIPDEFAULT;
            }
        }
        break;
    }
    case WM_MOUSEWHEEL:
        if(scrollWheel(*s,wp))return 0;
        break;
    case WM_HSCROLL:
        if(lp){
            int id=GetDlgCtrlID(HWND(lp));
            int* value=id==Bright?&s->cfg->brightness:id==GridWidth?&s->cfg->columns:id==GridHeight?&s->cfg->rows:nullptr;
            if(!value)return 0;
            int pos=int(SendMessageW(HWND(lp),TBM_GETPOS,0,0));
            if(pos==*value)return 0;
            *value=pos;
            InvalidateRect(HWND(lp),nullptr,FALSE); // Refresh the filled portion of the rail too.
            s->sync();SendMessageW(s->owner,changedMsg,0,0);
        }
        return 0;
    case WM_COMMAND:
        if(LOWORD(wp)==IDCANCEL||LOWORD(wp)==Done){DestroyWindow(hwnd);return 0;}
        if(LOWORD(wp)==IDOK){
            if(s->tab==Settings::WidgetPage && GetFocus()==GetDlgItem(hwnd,MapHighlights)){
                s->action(MapHighlights,EN_KILLFOCUS);
                SendDlgItemMessageW(hwnd,MapHighlights,EM_SETSEL,0,-1);
                return 0;
            }
            if(s->tab==Settings::LocationPage&&GetFocus()==GetDlgItem(hwnd,City))s->action(Search,BN_CLICKED);
            else if(GetFocus()&&IsChild(hwnd,GetFocus()))SendMessageW(GetFocus(),BM_CLICK,0,0);
            return 0;
        }
        s->action(LOWORD(wp),HIWORD(wp));return 0;
    case WM_CLOSE:DestroyWindow(hwnd);return 0;
    case WM_DESTROY:
        DeleteObject(s->ui);DeleteObject(s->heading);DeleteObject(s->background);DeleteObject(s->input);
        s->ui=s->heading=nullptr;s->readingList=nullptr;s->window=nullptr;return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
void presentSettings(HWND window){
    if(IsIconic(window))ShowWindow(window,SW_RESTORE);
    // A tray app can be launched with SW_HIDE. An explicit user request to
    // open Settings must not inherit that first-ShowWindow startup hint.
    if(!IsWindowVisible(window))
        SetWindowPos(window,HWND_TOP,0,0,0,0,SWP_SHOWWINDOW|SWP_NOMOVE|SWP_NOSIZE);
    SetForegroundWindow(window);
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
}
}
void Settings::open(HWND parent,Config& settings,bool show,HWND dialogOwner){
    if(window){
        if(show)presentSettings(window);
        return;
    }
    owner=parent;cfg=&settings;tab=GeneralPage;readingScroll=activeCategory=wheelDelta=0;
    displays=screens();
    auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.hInstance=instance;wc.lpszClassName=settingsClass;wc.lpfnWndProc=procedure;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(100));
    RegisterClassW(&wc);
    wc.lpszClassName=readingClass;wc.lpfnWndProc=readingProcedure;
    RegisterClassW(&wc);
    auto screen=displays.front();
    if(!cfg->monitor.empty())for(auto& item:displays)if(item.id==cfg->monitor)screen=item;
    dpi=int(screen.dpi);
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT frame{};
    AdjustWindowRectExForDpi(&frame,style,FALSE,0,dpi);
    auto a=screen.work;
    // Use the extra spacing only where it fits above the taskbar.
    int borderX=frame.right-frame.left,borderY=frame.bottom-frame.top;
    int w=borderX+std::clamp<int>(a.right-a.left-borderX,px(layoutWidth),px(700));
    int h=borderY+std::clamp<int>(a.bottom-a.top-borderY,px(layoutHeight),px(626));
    int x=a.left+std::max(0L,(a.right-a.left-w)/2);
    int y=a.top+std::max(0L,(a.bottom-a.top-h)/2);
    CreateWindowExW(0,settingsClass,L"NORAD@home",style,x,y,w,h,dialogOwner,nullptr,instance,this);
    if(window&&show){
        presentSettings(window);
        SetFocus(GetDlgItem(window,GeneralTab));
    }
}
void Settings::scrollReadings(int position){
    if(!readingList || categoryOffsets.empty())return;
    SCROLLINFO range{};range.cbSize=sizeof(range);range.fMask=SIF_POS;range.nPos=position;
    SetScrollInfo(readingList,SB_VERT,&range,TRUE);
    int next=GetScrollPos(readingList,SB_VERT),delta=readingScroll-next;
    if(!delta)return;
    // Move every row, including the ones beyond the current clipping rectangle.
    auto batch=BeginDeferWindowPos(256);
    for(HWND row=GetWindow(readingList,GW_CHILD);row && batch;row=GetWindow(row,GW_HWNDNEXT)){
        RECT r{};GetWindowRect(row,&r);
        MapWindowPoints(nullptr,readingList,reinterpret_cast<POINT*>(&r),2);
        batch=DeferWindowPos(batch,row,nullptr,r.left,r.top+delta,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    if(!batch || !EndDeferWindowPos(batch))return;
    readingScroll=next;
    int selected=0;
    while(selected+1<int(categoryOffsets.size()) && categoryOffsets[selected+1]<=next)++selected;
    if(selected!=activeCategory){
        InvalidateRect(GetDlgItem(window,CategoryFirst+activeCategory),nullptr,FALSE);
        activeCategory=selected;
        InvalidateRect(GetDlgItem(window,CategoryFirst+activeCategory),nullptr,FALSE);
    }
    RedrawWindow(readingList,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}

void Settings::buildReadings(int top,int bottom){
    RECT area{};GetClientRect(window,&area);
    auto x=[&](int n){return MulDiv(n,area.right,700);};
    auto make=[&](HWND parent,int id,const wchar_t* title,int left,int y,int width,int h,bool label=false){
        auto handle=CreateWindowExW(0,label?L"STATIC":L"BUTTON",title,WS_CHILD|WS_VISIBLE|
            (label?SS_OWNERDRAW:BS_OWNERDRAW|BS_NOTIFY|WS_TABSTOP),left,y,width,h,
            parent,HMENU(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(handle,WM_SETFONT,WPARAM(ui),0);
    };
    int restore=readingScroll;
    readingScroll=activeCategory=wheelDelta=0;
    categoryOffsets.clear();
    int height=bottom-top;
    make(window,ToggleReadings,L"",x(21),top,x(149),px(32));
    int navTop=top+px(40),navHeight=bottom-navTop;
    for(int i=0;i<categoryCount;++i){
        int start=MulDiv(i,navHeight,categoryCount),end=MulDiv(i+1,navHeight,categoryCount);
        make(window,CategoryFirst+i,cfg->tr(categories[i]),x(21),navTop+start,x(149),end-start-px(4));
    }
    readingList=CreateWindowExW(WS_EX_CONTROLPARENT,readingClass,L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|WS_VSCROLL,
        x(187),top,x(492),height,window,HMENU(INT_PTR(ReadingList)),GetModuleHandleW(nullptr),nullptr);
    if(!readingList)return;
    RECT list{};GetClientRect(readingList,&list);
    int width=list.right-px(9),gutter=px(10),col=(width-gutter)/2;
    int y=0;
    auto section=[&]{
        int i=int(categoryOffsets.size());
        categoryOffsets.push_back(y);
        make(readingList,HeadingFirst+i,cfg->tr(categories[i]),0,y,width,px(26),true);
        y+=px(32);
    };
    // Separate keyboard and pointer targets for the label and power switch.
    auto item=[&](int id,const wchar_t* text,int left,int span){
        auto metric=switchReading(id);
        if(metric!=Count){
            int body=span-px(57);
            make(readingList,InspectStart+metric,cfg->tr(text),left,y,body,px(30));
            left+=body+px(2);span=px(55);
        }
        make(readingList,id,cfg->tr(text),left,y,span,px(30));
    };
    auto pair=[&](int first,const wchar_t* a,int second,const wchar_t* b){
        item(first,a,0,col);
        item(second,b,col+gutter,col);
        y+=px(36);
    };
    auto metrics=[&](Metric a,Metric b){pair(MetricStart+a,names[a],MetricStart+b,names[b]);};
    auto instrument=[&](const Channel& spec){
        item(MetricStart+spec.id,spec.name,0,width);
        y+=px(36);
    };
    auto instruments=[&](Group group){
        for(auto& spec:channels)if(spec.group==group)instrument(spec);
    };
    // Categories are bookmarks into a single list. Nothing is filtered out.
    section();
    metrics(Cpu,Ram);
    metrics(Gpu,Disk);
    metrics(SystemInfo,Processes);
    metrics(Audio,Idle);
    pair(NowPlaying,L"Now playing",MetricStart+Battery,names[Battery]);
    pair(Meter,L"Segment meter",Graph,L"History graph");
    section();
    metrics(Temperatures,Fans);
    instruments(HardwareGroup);
    section();
    metrics(Rx,Tx);
    pair(MetricStart+Adapter,names[Adapter],PublicIp,L"Public IP");
    instruments(NetworkGroup);
    section();
    metrics(Aircraft,Marine);
    pair(AirMap,L"Flight map",MarineMap,L"Marine map");
    make(readingList,GovernmentOnly,cfg->tr(L"Government aircraft only"),0,y,width,px(30));y+=px(36);
    make(readingList,HideStationary,cfg->tr(L"Hide stationary vessels"),0,y,width,px(30));y+=px(36);
    instruments(TrafficGroup);
    section();
    instruments(RadioGroup);
    make(readingList,HeadingFirst+categoryCount,cfg->tr(L"Repeater filters"),0,y,width,px(26),true);
    y+=px(30);
    const wchar_t* filters[]={L"FM",L"DMR",L"D-STAR",L"Fusion",L"2 m",L"70 cm",L"Other"};
    for(int k=0;k<7;k++){
        int slot=(width+px(6))/4;
        make(readingList,ModesFirst+k,cfg->tr(filters[k]),(k%4)*slot,y+(k/4)*px(36),slot-px(6),px(30));
    }
    y+=px(72);
    section();
    pair(TrackLaunches,L"Rocket launches",MetricStart+Satellites,names[Satellites]);
    pair(HideStarlink,L"Hide Starlink",HideNorad,L"Hide NORAD-only satellites");
    make(readingList,SatelliteMap,cfg->tr(L"Ground map with cities"),0,y,width,px(30));y+=px(36);
    instruments(SpaceGroup);
    make(readingList,SpaceXOnly,cfg->tr(L"SpaceX only"),0,y,width,px(30));y+=px(36);
    make(readingList,HideEmpty,cfg->tr(L"Hide strip when no launches match"),0,y,width,px(30));y+=px(36);
    section();
    metrics(Weather,Weekly);
    instruments(EarthGroup);
    section();
    pair(MetricStart+Clock,cfg->useUtc?L"UTC clock":names[Clock],MetricStart+LocalDate,names[LocalDate]);
    pair(MetricStart+Uptime,names[Uptime],Decorative,L"Decorative Japanese text");
    instruments(TimeGroup);
    section();
    auto energyEdit=[&](int id,int left,int span,const wchar_t* label,const wstring& value){
        auto text=CreateWindowExW(0,L"STATIC",cfg->tr(label),WS_CHILD|WS_VISIBLE|SS_NOPREFIX|SS_CENTERIMAGE,
            left,y,span,px(21),readingList,nullptr,GetModuleHandleW(nullptr),nullptr);
        auto edit=CreateWindowExW(0,L"EDIT",value.c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_BORDER|ES_AUTOHSCROLL,
            left,y+px(23),span,px(28),readingList,HMENU(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
        for(auto control:{text,edit})SendMessageW(control,WM_SETFONT,WPARAM(ui),0);
        SendMessageW(edit,EM_SETLIMITTEXT,24,0);
    };
    int apply=px(86);
    energyEdit(RateInput,0,col,L"Rate (USD/kWh)",cfg->energyRate?format(L"%.8g",cfg->energyRate):L"");
    energyEdit(PlugInput,col+gutter,col-apply-gutter,L"Shelly IPv4",cfg->plugIp);
    make(readingList,ApplyEnergy,cfg->tr(L"Apply"),width-apply,y+px(22),apply,px(30));
    y+=px(62);
    // Keep the summaries together with their rate and plug address controls.
    for(auto id:{PcPower,EnergyUse,PowerCost,PlugPower})instrument(channel(id));
    for(auto& spec:channels)if(spec.group==InfrastructureGroup && (spec.id<PcPower || spec.id>PlugPower))instrument(spec);
    SCROLLINFO range{};range.cbSize=sizeof(range);
    range.fMask=SIF_RANGE|SIF_PAGE|SIF_POS;range.nPage=height;
    range.nMax=std::max(y,categoryOffsets.back()+height)-1;
    SetScrollInfo(readingList,SB_VERT,&range,TRUE);
    scrollReadings(restore);
}
void Settings::build(){
    // WM_SETREDRAW(TRUE) sets WS_VISIBLE even during WM_CREATE. Only
    // suspend and restore painting for an already visible settings window.
    const bool visible=IsWindowVisible(window);
    if(visible)SendMessageW(window,WM_SETREDRAW,FALSE,0);
    SetWindowTextW(window,(wstring(L"NORAD@home   /   ")+cfg->tr(L"Settings")).c_str());
    readingList=nullptr;
    while(HWND child=GetWindow(window,GW_CHILD))DestroyWindow(child);
    DeleteObject(ui);DeleteObject(heading);
    dpi=GetDpiForWindow(window);
    ui=CreateFontW(-px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,cfg->locale().font);
    heading=CreateFontW(-px(14),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,cfg->locale().font);
    // Spread rows and widen labels while keeping native control heights and font sizes.
    RECT client{};
    GetClientRect(window,&client);
    auto horizontal=[&](int x){return MulDiv(x,client.right,layoutWidth);};
    int offset=0;
    auto child=[&](const wchar_t* cls,int id,const wstring& label,int x,int y,int w,int h,DWORD style){
        int left=horizontal(x),top=MulDiv(y+offset,client.bottom,layoutHeight);
        auto handle=CreateWindowExW(0,cls,label.c_str(),WS_CHILD|WS_VISIBLE|style,
            left,top,horizontal(x+w)-left,px(h),window,HMENU(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(handle,WM_SETFONT,WPARAM(ui),0);return handle;
    };
    auto button=[&](int id,const wstring& text,int x,int y,int w,int h=37){
        return child(L"BUTTON",id,text,x,y,w,h,WS_TABSTOP|BS_OWNERDRAW);
    };
    auto text=[&](const wstring& str,int x,int y,int w,int h=22,int id=-1){
        child(L"STATIC",id,str,x,y,w,h,SS_NOPREFIX);
    };
    auto combo=[&](int id,int x,int y,int width){
        return child(L"COMBOBOX",id,L"",x,y,width,210,WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST|CBS_HASSTRINGS);
    };
    auto tr=[&](const wchar_t* key){return cfg->tr(key);};
    auto locationSearch=[&](int y){
        auto input=child(L"EDIT",City,lookup.query,20,y,301,34,ES_AUTOHSCROLL|WS_BORDER|WS_TABSTOP);
        SendMessageW(input,EM_SETLIMITTEXT,100,0);
        button(Search,tr(L"Search"),331,y-1,109,36);
        auto cities=combo(Matches,20,y+45,420);
        populate(cities,tr(lookup.results.empty()?L"Search to choose a new location":L"Choose a location"));
        for(const auto& p:lookup.results)populate(cities,p.name+p.region);
        choose(cities,0);
    };
    // Use the translated widths to keep all eight tabs on one row.
    const wchar_t* sections[]={L"General",L"Readings",L"Location",L"Widget",L"Launches",L"Aircraft",L"Satellites",L"Marine"};
    static_assert(std::size(sections)==PageCount && MarineTab-GeneralTab+1==PageCount);
    int widths[PageCount]{},total=0;
    HDC dc=GetDC(window);
    auto oldFont=SelectObject(dc,heading);
    for(int i=0;i<PageCount;++i){
        auto caption=tr(sections[i]);
        SIZE size{};GetTextExtentPoint32W(dc,caption,lstrlenW(caption),&size);
        widths[i]=size.cx+px(20);
        total+=widths[i];
    }
    SelectObject(dc,oldFont);ReleaseDC(window,dc);
    for(int i=0,used=0,x=6;i<PageCount;++i){
        used+=widths[i];
        int right=6+MulDiv(used,layoutWidth-12,total);
        button(GeneralTab+i,tr(sections[i]),x,10,right-x);
        x=right;
    }
    if(tab==GeneralPage){
        runAtStartup=startup.enabled();
        auto startupButton=button(Startup,tr(L"Run at startup"),20,72,420);
        if(startup.path.empty())EnableWindow(startupButton,FALSE);
        text(tr(L"Language"),20,144,204);
        auto language=combo(LanguagePick,245,139,195);
        for(auto& item:locales)populate(language,item.name);
        choose(language,int(cfg->language));
        text(tr(L"Temperature unit"),20,199,204);
        button(UnitC,L"°C",245,191,95,34);
        button(UnitF,L"°F",345,191,95,34);
        button(UseUtc,tr(L"Use UTC (Zulu)"),20,250,420);
        text(tr(L"Open the Widget tab to switch between the map window and the desktop widget."),20,325,420,76);
    }else if(tab==WidgetPage){
        button(WidgetMode,tr(L"Widget mode"),20,56,420,32);
        offset=42;
        text(tr(L"Primary color"),20,58,155);
        button(ColorPick,tr(L"Choose color"),20,78,134,36);
        button(DefaultColor,tr(L"Reset"),160,78,72,36);
        text(tr(L"Brightness"),245,58,130);
        text(L"",398,58,48,22,Level);
        auto track=child(TRACKBAR_CLASSW,Bright,L"",240,81,204,32,WS_TABSTOP|TBS_HORZ|TBS_NOTICKS);
        SendMessageW(track,TBM_SETRANGE,TRUE,MAKELPARAM(20,100));
        SendMessageW(track,TBM_SETPOS,TRUE,cfg->brightness);
        text(tr(L"Monitor"),20,118,180);text(tr(L"Anchor corner"),245,118,182);
        displays=screens();
        auto mon=combo(Monitor,20,138,204);populate(mon,tr(L"Primary display"));
        int selected=0;
        for(size_t i=0;i<displays.size();i++){
            auto& s=displays[i];
            populate(mon,format(tr(L"Display %u   ·   %ld × %ld"),unsigned(i+1),s.work.right-s.work.left,s.work.bottom-s.work.top));
            if(s.id==cfg->monitor)selected=int(i)+1;
        }
        choose(mon,selected);
        auto corner=combo(Corner,245,138,195);
        for(auto label:corners)populate(corner,tr(label));
        choose(corner,cfg->corner);
        text(tr(L"HUD size"),20,169,180);text(tr(L"Edge margin"),245,169,182);
        auto size=combo(Scale,20,189,204);
        int pos=0;
        for(auto scale:scales){
            populate(size,format(L"%d%%    ·    %d px",scale,320*scale/100));
            if(scale==cfg->scale)choose(size,pos);
            pos++;
        }
        auto margin=combo(Margin,245,189,195);
        for(int v=0;v<=120;v+=5)populate(margin,format(L"%d px",v));
        choose(margin,cfg->margin/5);
        auto dimension=[&](int id,int readout,const wchar_t* label,int x,int w,int value){
            text(label,x,220,54,20);
            child(L"STATIC",readout,L"",x+54,220,w-54,20,SS_RIGHT|SS_NOPREFIX|SS_CENTERIMAGE);
            auto slider=child(TRACKBAR_CLASSW,id,label,x-4,240,w+8,25,WS_TABSTOP|TBS_HORZ|TBS_AUTOTICKS);
            SendMessageW(slider,TBM_SETRANGE,TRUE,MAKELPARAM(1,maxGrid));
            SendMessageW(slider,TBM_SETPAGESIZE,0,1);
            SendMessageW(slider,TBM_SETPOS,TRUE,value);
        };
        dimension(GridWidth,WidthValue,tr(L"Width"),20,204,cfg->columns);
        dimension(GridHeight,HeightValue,tr(L"Height"),245,195,cfg->rows);
        text(tr(L"Switching pace"),20,271,204);
        auto interval=combo(SwitchInterval,245,266,195);
        for(int i=0;i<int(std::size(switchIntervals));++i){
            int seconds=switchIntervals[i];
            populate(interval,seconds==originalSwitchSeconds?tr(L"~4 s per shuffle (original)"):
                     seconds<60?format(tr(L"~%d s per shuffle"),seconds):format(tr(L"~%d min per shuffle"),seconds/60));
            if(seconds==cfg->switchSeconds)choose(interval,i);
        }
        // Separate native buttons keep mouse, touch and keyboard activation
        // independent. Reserve the same switch width at every monitor DPI.
        int switchWidth=MulDiv(px(60),layoutWidth,client.right);
        button(ShuffleNow,tr(L"Shuffle sections"),20,300,420-switchWidth-3,32);
        button(Shuffle,tr(L"Automatic shuffle"),440-switchWidth,300,switchWidth,32);
        button(Animate,tr(L"Fade between readings"),20,338,204,32);
        button(Decorative,tr(L"Decorative Japanese text"),235,338,205,32);
        button(FullMap,tr(L"Full size map"),20,376,204,32);
        text(wstring(tr(L"Per reading"))+format(L" (1–%d)",int(mapFeedLimit)),245,383,144);
        auto count=child(L"EDIT",MapHighlights,std::to_wstring(cfg->mapStopLimit()),
                         390,380,50,24,ES_CENTER|ES_NUMBER|WS_BORDER|WS_TABSTOP);
        SendMessageW(count,EM_SETLIMITTEXT,2,0);
        text(tr(L"Skin"),20,419,204);
        auto skin=combo(SkinPick,245,414,195);
        for(const auto& option:skins())populate(skin,tr(option.name.c_str()));
        choose(skin,int(cfg->skin));
    }else if(tab==ReadingsPage){
        text(tr(L"Operating mode"),14,69,105);
        auto mode=combo(ModePick,123,65,104);
        for(auto key:modes)populate(mode,tr(key));
        SendMessageW(mode,CB_SETMINVISIBLE,ModeCount,0);
        SendMessageW(mode,CB_SETDROPPEDWIDTH,px(185),0);
        choose(mode,int(cfg->mode));
        button(Priority,tr(L"Event priority"),235,62,102,32);
        button(Sounds,tr(L"Sound effects"),344,62,102,32);
        buildReadings(MulDiv(105,client.bottom,layoutHeight),MulDiv(493,client.bottom,layoutHeight));
        text(L"",14,497,432,32,Warning);
    }else if(tab==LocationPage){
        text(tr(L"Current location"),20,65,155);
        text(L"",178,65,262,22,Selected);
        text(tr(L"Weather, launches, aircraft, satellites and vessels share this location."),20,90,420,40);
        text(tr(L"Find a city or postal code"),20,132,420);
        locationSearch(156);
        text(L"",20,233,420,46,Status);
        button(ToReadings,wstring(tr(L"Readings"))+L"   /   "+tr(L"Environment")+L"   →",20,282,420,34);
        text(tr(L"Open-Meteo receives searches and weather coordinates, adsb.lol receives flight coordinates and Open Waters receives the marine search area. Launch and satellite distances stay local."),20,378,420,110);
    }else if(tab==AircraftPage || tab==SatellitePage || tab==MarinePage){
        Metric id=tab==AircraftPage?Aircraft:tab==SatellitePage?Satellites:Marine;
        button(ToReadings,wstring(tr(L"Readings"))+L"   /   "+tr(names[id])+L"   →",20,65,420,34);
        text(tr(L"Current location"),20,118,155);
        text(L"",178,118,262,22,Selected);
        button(ChangeLocation,tr(L"Change location"),20,148,420,34);
        text(L"",20,tab==SatellitePage?306:270,420,38,Status);
        if(tab==MarinePage){
            button(HideStationary,tr(L"Hide stationary vessels"),20,190,420,34);
            button(MarineMap,tr(L"City and coastline map"),20,230,420,34);
            text(tr(L"Open Waters AIS receives the search area. For personal, noncommercial display only."),20,368,420,63);
            button(MarineCredit,L"Data: AISHub contributors   ·   www.aishub.net ↗",20,438,420,34);
        }else if(tab==SatellitePage){
            button(HideStarlink,tr(L"Hide Starlink"),20,190,420,34);
            button(HideNorad,tr(L"Hide NORAD-only satellites"),20,230,420,34);
            button(SatelliteMap,tr(L"Ground map with cities"),20,270,420,34);
            text(tr(L"The 8 nearest satellites above the horizon. Positions are estimated locally every five seconds while visible."),20,343,420,62);
            text(tr(L"CelesTrak supplies orbit data every six hours. Your coordinates stay on this PC for orbit calculations."),20,405,420,78);
        }else{
            button(AirMap,tr(L"City and coastline map"),20,190,420,34);
            button(GovernmentOnly,tr(L"Government aircraft only"),20,230,420,34);
            text(tr(L"Up to 8 aircraft within 25 miles. Positions refresh every five minutes while the grid is visible."),20,304,420,66);
            text(tr(L"adsb.lol receives the selected coordinates. The time shown is local to your PC. For display only."),20,378,420,96);
        }
    }else{
        button(ToReadings,wstring(tr(L"Readings"))+L"   /   "+tr(L"Rocket launches")+L"   →",20,65,420);
        text(tr(L"Current location"),20,113,155);
        text(L"",178,113,262,22,Selected);
        button(ChangeLocation,tr(L"Change location"),20,145,420,34);
        text(tr(L"Search radius"),20,227,155);
        auto radius=combo(Radius,178,222,262);
        for(int i=0;i<int(std::size(launchRadii));++i){
            populate(radius,format(tr(L"%d miles"),launchRadii[i]));
            if(cfg->launchRadius==launchRadii[i])choose(radius,i);
        }
        button(SpaceXOnly,tr(L"SpaceX only"),20,261,420);
        button(HideEmpty,tr(L"Hide strip when no launches match"),20,306,420);
        text(L"",20,353,420,39,LaunchStatus);
        text(tr(L"Hourly updates from The Space Devs. Red marks the final 10 minutes of a confirmed countdown."),20,394,420,50);
    }
    offset=0;
    button(Done,tr(L"Done"),334,534,106,34);
    sync();
    if(visible){
        SendMessageW(window,WM_SETREDRAW,TRUE,0);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
}
static bool optionAvailable(const Config& c,int id){
    if(id>=ModesFirst && id<BandsFirst+3)return c.on(Repeater);
    switch(id){
    case AirMap:case GovernmentOnly:return c.on(Aircraft);
    case MarineMap:case HideStationary:return c.on(Marine);
    case HideStarlink:case HideNorad:case SatelliteMap:return c.on(Satellites);
    case SpaceXOnly:case HideEmpty:return c.launches;
    case PublicIp:return c.on(Adapter);
    default:return true;
    }
}
bool Settings::checked(int id)const{
    if(tab==ReadingsPage && !optionAvailable(*cfg,id))return false;
    if(id>=ModesFirst && id<BandsFirst)return cfg->radioModes&(1u<<(id-ModesFirst));
    if(id>=BandsFirst && id<BandsFirst+3)return cfg->radioBands&(1u<<(id-BandsFirst));
    switch(id){
    case UseUtc:return cfg->useUtc;
    case Priority:return cfg->priority;
    case Sounds:return cfg->tones;
    case Startup:return runAtStartup;
    case NowPlaying:return cfg->nowPlaying;
    case PublicIp:return cfg->publicIp && cfg->on(Adapter);
    case Decorative:return cfg->decorativeJapanese;
    case Shuffle:return cfg->shuffle;
    case Animate:return cfg->animate;
    case FullMap:return cfg->fullMap;
    case Meter:return cfg->meter;
    case Graph:return cfg->graph;
    case WidgetMode:return !cfg->windowed;
    case UnitC:return !cfg->fahrenheit;
    case UnitF:return cfg->fahrenheit;
    case HideStarlink:return cfg->hideStarlink;
    case HideNorad:return cfg->hideNorad;
    case AirMap:return cfg->aircraftMap;
    case GovernmentOnly:return cfg->governmentAircraftOnly;
    case SatelliteMap:return cfg->satelliteMap;
    case MarineMap:return cfg->marineMap;
    case HideStationary:return cfg->hideStationary;
    case TrackLaunches:return cfg->launches;
    case SpaceXOnly:return cfg->spaceXOnly;
    case HideEmpty:return cfg->hideEmptyLaunches;
    default:return id>=MetricStart&&id<MetricStart+EndMetric&&cfg->on(Metric(id-MetricStart));
    }
}
void Settings::sync(){
    if(!window)return;
    if(tab==ReadingsPage && readingList){
        title(window,ToggleReadings,cfg->tr(cfg->anyReading()?L"Clear all":L"Turn all on"));
        const wchar_t* hint=L"";
        if(lockLimit)hint=cfg->tr(L"No free slots. Unlock a reading or enlarge the grid.");
        else if(!cfg->anyReading())
            hint=cfg->tr(L"All off. “Turn all on” includes network probes, audio analysis and app names.");
        else if(cfg->mode!=AllMode)
            hint=cfg->tr(L"Select a mode again to reset it. Auto restores the default readings.");
        else hint=cfg->tr(L"Click a name to show it. Click an enabled name to lock or unlock it.");
        title(window,Warning,hint);
        for(int id:{PublicIp,AirMap,GovernmentOnly,MarineMap,HideStationary,HideStarlink,HideNorad,SatelliteMap,SpaceXOnly,HideEmpty})
            EnableWindow(GetDlgItem(readingList,id),optionAvailable(*cfg,id));
        for(int id=ModesFirst;id<BandsFirst+3;++id)
            EnableWindow(GetDlgItem(readingList,id),optionAvailable(*cfg,id));
        for(auto& spec:channels)InvalidateRect(GetDlgItem(readingList,InspectStart+spec.id),nullptr,FALSE);
        return;
    }
    title(window,Level,format(L"%d%%",cfg->brightness));
    if(tab==WidgetPage && !displays.empty()){
        auto target=displays.front();
        for(const auto& display:displays)if(display.id==cfg->monitor)target=display;
        auto grid=fitGrid(target,*cfg);
        auto value=[](int requested,int actual,int pixels){
            return requested==actual?format(L"%d×  ·  %d px",actual,pixels):
                                     format(L"%d× → %d× · %d px",requested,actual,pixels);
        };
        title(window,WidthValue,value(cfg->columns,grid.columns,grid.width()));
        title(window,HeightValue,value(cfg->rows,grid.rows,grid.height()));
    }
    const auto& place=cfg->place;
    title(window,Selected,place.name+place.region);
    if(tab==GeneralPage || tab==WidgetPage)return;
    wstring message;
    if(tab==LocationPage && lookup.searching)message=cfg->tr(L"Looking up cities…");
    else if(tab==LocationPage && !lookup.notice.empty())message=cfg->tr(lookup.notice);
    else if(tab==MarinePage)message=cfg->on(Marine)?marineStatus:cfg->tr(L"Tracker off.");
    else if(tab==SatellitePage)message=cfg->on(Satellites)?satelliteStatus:cfg->tr(L"Tracker off.");
    else if(tab==AircraftPage)message=cfg->on(Aircraft)?aircraftStatus:cfg->tr(L"Tracker off.");
    else if(tab==LaunchPage)message=cfg->launches?launchStatus:cfg->tr(L"Tracker off.");
    else if(!cfg->wantsWeather())message=cfg->tr(L"Weather is off.");
    else if(!status.empty())message=cfg->tr(status);
    else if(forecastTime.wYear)message=format(cfg->tr(L"Forecast updated at %02d:%02d. Hourly updates. Rain shows each day's highest hourly chance."),forecastTime.wHour,forecastTime.wMinute);
    title(window,tab==LaunchPage?LaunchStatus:Status,message);
    if(auto button=GetDlgItem(window,Search))EnableWindow(button,!lookup.searching);
}
void Settings::updateStatus(wstring text){status=std::move(text);sync();}
void Settings::found(Report reply){
    auto& results=lookup.results;
    lookup.searching=false;results=std::move(reply.matches);
    lookup.notice=results.empty()?reply.error:L"Choose a matching city from the list.";
    if(window&&tab==LocationPage){
        auto list=GetDlgItem(window,Matches);
        SendMessageW(list,CB_RESETCONTENT,0,0);
        populate(list,cfg->tr(results.empty()?L"No results":L"Choose a location"));
        for(const auto& p:results)populate(list,p.name+p.region);
        choose(list,0);sync();
        if(!results.empty()&&GetForegroundWindow()==window){
            SetFocus(list);SendMessageW(list,CB_SHOWDROPDOWN,TRUE,0);
        }
    }
}
void Settings::action(int id,int code){
    if(id==MapHighlights){
        if(code!=EN_CHANGE && code!=EN_KILLFOCUS)return;
        auto field=GetDlgItem(window,id);
        if(!field)return;
        // ES_NUMBER filters keystrokes but pasted text still needs checking.
        auto value=caption(field);
        if(!value.empty() && value.size()<=2 && value.find_first_not_of(L"0123456789")==wstring::npos){
            int n=int(wcstol(value.c_str(),nullptr,10));
            if(code==EN_KILLFOCUS)n=std::clamp(n,1,int(mapFeedLimit));
            if(n>=1 && n<=int(mapFeedLimit) && n!=cfg->mapHighlights){
                cfg->mapHighlights=n;
                SendMessageW(owner,changedMsg,0,0);
            }
        }
        if(code==EN_KILLFOCUS)title(window,id,std::to_wstring(cfg->mapStopLimit()));
        return;
    }
    if(id==ShuffleNow && code==BN_CLICKED){
        SendMessageW(owner,shuffleMsg,0,0);
        return;
    }
    if(id>=CategoryFirst && id<CategoryFirst+categoryCount && code==BN_CLICKED){
        if(readingList)scrollReadings(categoryOffsets.at(id-CategoryFirst));
        return;
    }
    if(code==BN_CLICKED)lockLimit=false;
    const bool row=id>=InspectStart && id<InspectStart+ReadingEnd;
    auto reading=row?Metric(id-InspectStart):switchReading(id);
    if(code==BN_CLICKED && reading!=Count){
        bool enabled=cfg->readingOn(reading);
        if(row && enabled){
            Grid grid{0,cfg->columns,cfg->rows};
            for(auto& screen:displays)if(screen.id==cfg->monitor){grid=fitGrid(screen,*cfg);break;}
            lockLimit=!cfg->toggleLock(reading,grid.capacity(),grid.columns*grid.lanes());
        }else cfg->setReading(reading,!enabled);
        sync();
        SendMessageW(owner,changedMsg,0,0);
        if(owner && cfg->readingOn(reading))PostMessageW(owner,previewMsg,reading,0);
        RedrawWindow(readingList,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
        return;
    }
    if(id==RateInput || id==PlugInput)return;
    if(id==ApplyEnergy && code==BN_CLICKED){
        auto rate=caption(GetDlgItem(readingList,RateInput)),ip=caption(GetDlgItem(readingList,PlugInput));
        std::replace(rate.begin(),rate.end(),L',',L'.');
        wchar_t* end=nullptr;double n=wcstod(rate.c_str(),&end);
        bool invalid=!rate.empty() && (end==rate.c_str() || *end || !(n>0 && n<=1000));
        if(invalid || (!ip.empty() && !validPlug(ip))){
            MessageBoxW(window,cfg->tr(invalid?L"Enter a positive rate or leave blank.":L"Enter a private IPv4 address or leave blank."),
                        cfg->tr(L"Infrastructure"),MB_ICONWARNING);
            SetFocus(GetDlgItem(readingList,invalid?RateInput:PlugInput));return;
        }
        if(n!=cfg->energyRate)cfg->setReading(PowerCost,n>0);
        if(ip!=cfg->plugIp)cfg->setReading(PlugPower,!ip.empty());
        cfg->energyRate=n;cfg->plugIp=ip;
        sync();SendMessageW(owner,changedMsg,0,0);return;
    }
    if(id==City&&code==EN_CHANGE){
        lookup.query=caption(GetDlgItem(window,City));return;
    }
    if(id==ToReadings && code==BN_CLICKED){
        const Mode category=tab==LocationPage?EnvironmentMode:
                            (tab==LaunchPage || tab==SatellitePage)?SpaceMode:TrafficMode;
        const int target=tab==LaunchPage?int(TrackLaunches):MetricStart+(tab==LocationPage?Weather:tab==AircraftPage?Aircraft:tab==SatellitePage?Satellites:Marine);
        tab=ReadingsPage;build();
        if(readingList){
            scrollReadings(categoryOffsets.at(category-1));
            SetFocus(GetDlgItem(readingList,target));
        }
        return;
    }
    if(id==ChangeLocation && code==BN_CLICKED){
        tab=LocationPage;build();SetFocus(GetDlgItem(window,City));return;
    }
    if(id>=GeneralTab&&id<=MarineTab&&code==BN_CLICKED){
        tab=id-GeneralTab;build();SetFocus(GetDlgItem(window,id));return;
    }
    // Windows also sends SELENDOK when the user clicks the current item.
    // Wait for a committed choice before resetting a mode or a skin color.
    const bool preset=id==ModePick || id==SkinPick;
    if(preset && code==CBN_SELCHANGE && SendDlgItemMessageW(window,id,CB_GETDROPPEDSTATE,0,0))return;
    if(code==CBN_SELCHANGE || (preset && code==CBN_SELENDOK)){
        int selected=int(SendDlgItemMessageW(window,id,CB_GETCURSEL,0,0));
        if(selected<0)return;
        switch(id){
        case ModePick:lockLimit=false;if(selected<ModeCount)cfg->selectMode(Mode(selected));break;
        case SkinPick:
            if(size_t(selected)>=skins().size())return;
            cfg->skin=size_t(selected);cfg->color=cfg->skinPrimary();break;
        case LanguagePick:
            if(selected>=int(std::size(locales))||selected==int(cfg->language))return;
            cfg->language=Language(selected);
            // Let the combo finish handling the selection before destroying it.
            PostMessageW(window,refreshLanguage,0,0);
            break;
        case Corner:cfg->corner=selected;break;
        case Scale:cfg->scale=scales[selected];break;
        case SwitchInterval:cfg->switchSeconds=switchIntervals[selected];break;
        case Radius:cfg->launchRadius=launchRadii[selected];break;
        case Margin:cfg->margin=selected*5;break;
        case Monitor:cfg->monitor=selected?displays.at(selected-1).id:L"";break;
        case Matches:
            if(!selected||selected>int(lookup.results.size()))return;
            lookup.notice.clear();
            cfg->place=lookup.results[selected-1];
            if(cfg->wantsWeather())status=L"Updating forecast…";
            break;
        default:return;
        }
    }else if(code==BN_CLICKED){
        switch(id){
        case ToggleReadings:cfg->setAllReadings(!cfg->anyReading());break;
        case UseUtc:cfg->useUtc=!cfg->useUtc;break;
        case Priority:cfg->priority=!cfg->priority;break;
        case Sounds:cfg->tones=!cfg->tones;break;
        case ColorPick:{
            static COLORREF colors[16]{orange,RGB(255,174,42),RGB(129,228,242),RGB(114,252,160),RGB(242,76,52)};
            CHOOSECOLORW c{};c.lStructSize=sizeof(c);c.hwndOwner=window;c.rgbResult=cfg->color;
            c.lpCustColors=colors;c.Flags=CC_RGBINIT|CC_FULLOPEN;
            if(!ChooseColorW(&c))return;
            cfg->color=c.rgbResult;break;
        }
        case DefaultColor:cfg->color=cfg->skinPrimary();break;
        case Startup:{
            const bool requested=!runAtStartup;
            const bool changed=startup.setEnabled(requested);
            runAtStartup=startup.enabled();
            InvalidateRect(GetDlgItem(window,Startup),nullptr,FALSE);
            if(!changed || runAtStartup!=requested)
                MessageBoxW(window,cfg->tr(L"Could not update the startup shortcut. Check NORAD@home.lnk in shell:startup."),
                            L"NORAD@home",MB_OK|MB_ICONWARNING);
            return;
        }
        case Decorative:cfg->decorativeJapanese=!cfg->decorativeJapanese;break;
        case Shuffle:cfg->shuffle=!cfg->shuffle;break;
        case Animate:cfg->animate=!cfg->animate;break;
        case WidgetMode:cfg->windowed=!cfg->windowed;break;
        case FullMap:cfg->fullMap=!cfg->fullMap;break;
        case PublicIp:cfg->publicIp=!cfg->publicIp;break;
        case UnitC:case UnitF:
            if(checked(id))return;
            cfg->fahrenheit=id==UnitF;
            break;
        case HideStarlink:cfg->hideStarlink=!cfg->hideStarlink;break;
        case HideNorad:cfg->hideNorad=!cfg->hideNorad;break;
        case AirMap:cfg->aircraftMap=!cfg->aircraftMap;break;
        case GovernmentOnly:cfg->governmentAircraftOnly=!cfg->governmentAircraftOnly;break;
        case SatelliteMap:cfg->satelliteMap=!cfg->satelliteMap;break;
        case MarineMap:cfg->marineMap=!cfg->marineMap;break;
        case HideStationary:cfg->hideStationary=!cfg->hideStationary;break;
        case MarineCredit:ShellExecuteW(window,L"open",L"https://www.aishub.net/",nullptr,nullptr,SW_SHOWNORMAL);return;
        case SpaceXOnly:cfg->spaceXOnly=!cfg->spaceXOnly;break;
        case HideEmpty:cfg->hideEmptyLaunches=!cfg->hideEmptyLaunches;break;
        case Search:
            if(lookup.searching)return;
            lookup.query=caption(GetDlgItem(window,City));
            if(lookup.query.size()<2){lookup.notice=L"Enter at least two characters.";sync();return;}
            lookup.searching=true;sync();PostMessageW(owner,searchMsg,0,0);return;
        default:
            if(id>=ModesFirst && id<BandsFirst+3){
                bool bands=id>=BandsFirst;
                auto& bits=bands?cfg->radioBands:cfg->radioModes;
                unsigned toggle=1u<<(id-(bands?BandsFirst:ModesFirst));
                if(bits!=toggle)bits^=toggle;
                break;
            }
            return;
        }
    }else return;
    sync();SendMessageW(owner,changedMsg,0,0);
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
void Settings::paintItem(const DRAWITEMSTRUCT& item){
    auto dc=item.hDC;auto r=item.rcItem;
    int id=item.CtlID;
    bool category=id>=CategoryFirst && id<CategoryFirst+categoryCount;
    bool headingRow=item.CtlType==ODT_STATIC && id>=HeadingFirst && id<=HeadingFirst+categoryCount;
    bool tabButton=id>=GeneralTab&&id<=MarineTab,active=tabButton&&id==GeneralTab+tab;
    if(category)active=id==CategoryFirst+activeCategory;
    if(id==UnitC||id==UnitF)active=checked(id);
    bool toggle=(id>=HideStarlink&&id<=HideStationary)||id==NowPlaying||id==Startup||id==UseUtc||id==FullMap||id==WidgetMode||id==Decorative||(id>=Shuffle&&id<=Graph)||(id>=TrackLaunches&&id<=HideEmpty)||(id>=MetricStart&&id<InspectStart)||id==Priority||id==Sounds||(id>=ModesFirst&&id<BandsFirst+3);
    bool readingRow=id>=InspectStart && id<InspectStart+ReadingEnd;
    auto metric=readingRow?Metric(id-InspectStart):Count;
    bool locked=readingRow && cfg->locks[metric];
    bool solid=id==Done||id==Search;
    constexpr COLORREF accent=fg;
    fill(dc,r,bg);
    auto color=solid?accent:headingRow || ((tabButton||category)&&!active)?bg:panel;
    if(item.itemState&ODS_SELECTED)color=solid?RGB(192,193,196):RGB(63,64,69);
    const int switchX=r.right-px(switchReading(id)!=Count?46:48);
    if(color!=bg){
        ControlPaint paint(dc);
        paint.rounded(r.left,r.top,r.right-r.left,r.bottom-r.top,px(5),color,!(item.itemState&ODS_SELECTED));
        if(toggle){
            bool on=checked(id);
            float y=r.bottom*.5f,half=px(10);
            paint.rounded(switchX,y-half,px(36),2*half,half,on?accent:RGB(91,96,107),true);
            paint.knob(switchX+(on?px(36)-half:half),y,px(7),on?bg:fg);
        }else if(locked){
            float x=r.right-px(19),y=r.bottom*.5f;
            Gdiplus::Pen pen(ControlPaint::tint(accent),float(px(2)));
            paint.g.DrawArc(&pen,x-px(4),y-px(8),float(px(8)),float(px(10)),180.f,180.f);
            paint.rounded(x-px(6),y-px(3),px(12),px(10),px(2),accent);
            paint.rounded(x-px(1),y,px(2),px(4),px(1),bg);
        }else if(id==ColorPick){
            paint.rounded(px(10),px(7),px(28),r.bottom-2*px(7),px(3),cfg->color);
        }
    }
    auto old=SelectObject(dc,solid||active||headingRow?heading:ui);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,(item.itemState&ODS_DISABLED)?muted:solid?bg:active||headingRow||id==ToggleReadings?accent:tabButton||category?muted:fg);
    auto label=caption(item.hwndItem);
    UINT flags=DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_CENTER;
    if(headingRow || category){
        flags&=~DT_CENTER;
        if(category)r.left+=px(10);
        if(headingRow){
            SIZE extent{};GetTextExtentPoint32W(dc,label.c_str(),int(label.size()),&extent);
            fill(dc,{extent.cx+px(12),r.bottom/2,r.right,r.bottom/2+px(1)},RGB(60,62,68));
        }
    }else if(readingRow){
        flags&=~DT_CENTER;r.left+=px(10);r.right-=px(locked?33:6);
        if(extra(metric)){
            RECT status=r;
            r.right=item.rcItem.right/2+px(4);status.left=r.right+px(6);
            wstring message=reports[metric].empty()?channel(metric).source:reports[metric];
            if(!cfg->on(metric))message=cfg->tr(L"Off");
            else if(metric==PowerCost && !cfg->energyRate)message=cfg->tr(L"Set rate");
            else if(metric==PlugPower && cfg->plugIp.empty())message=cfg->tr(L"Set plug IP");
            auto ink=SetTextColor(dc,muted);
            DrawTextW(dc,message.c_str(),-1,&status,flags|DT_END_ELLIPSIS);
            SetTextColor(dc,ink);
        }
    }else if(id==Shuffle || switchReading(id)!=Count){
        // The native name labels the switch for accessibility.
        label.clear();
    }else if(id==ShuffleNow){
        flags&=~DT_CENTER;r.left+=px(12);
    }else if(toggle){
        flags&=~DT_CENTER;r.left+=px(12);r.right=switchX-px(4);
    }else if(id==ColorPick){
        auto c=cfg->color;
        r.left=px(35);label=format(L"#%02X%02X%02X",GetRValue(c),GetGValue(c),GetBValue(c));
    }
    HFONT fitted=nullptr;
    if(readingRow || tabButton || toggle || category || id==ToggleReadings || id==ShuffleNow){
        SIZE bounds{};
        GetTextExtentPoint32W(dc,label.c_str(),int(label.size()),&bounds);
        int available=r.right-r.left-px(6);
        LOGFONTW font{};
        if(bounds.cx>available && GetObjectW(solid||active?heading:ui,sizeof(font),&font)){
            font.lfHeight=MulDiv(font.lfHeight,available,bounds.cx);
            fitted=CreateFontIndirectW(&font);
            if(fitted)SelectObject(dc,fitted);
        }
    }
    DrawTextW(dc,label.c_str(),-1,&r,flags);
    if(category && active)fill(dc,{0,px(5),px(3),r.bottom-px(5)},accent);
    else if(active)fill(dc,{0,r.bottom-px(2),r.right,r.bottom},accent);
    if(item.itemState&ODS_FOCUS){
        RECT focus=item.rcItem;InflateRect(&focus,-2,-2);DrawFocusRect(dc,&focus);
    }
    SelectObject(dc,old);
    if(fitted)DeleteObject(fitted);
}
}
