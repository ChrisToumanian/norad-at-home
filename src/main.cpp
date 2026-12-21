#include "instruments.hpp"
#include "updater.hpp"
#include "desktop.hpp"
#include "desktop-links.hpp"
#include "screensaver.hpp"
#include "map-window.hpp"
#include "windows-saver.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <commctrl.h>
#include <future>
#include <map>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <chrono>

namespace hud {
constexpr wchar_t hostName[]=L"norad-at-home.Tray.1";
enum : UINT { trayEvent=WM_APP+1, sampled, openSettings, menuEvent, saverRequest };
enum : UINT { OneSecond=1,SaveSoon,Fade,Reveal,Marquee };
enum : UINT { SettingsItem=1,Hold,Next,Hide,Quit,Notice,StartSaver,InstallSaver,OpenMap,CornerFirst=20,ModeFirst=40,AprsFirst=300 };
static UINT taskbarCreated;
class Worker {
    std::mutex lock;
    std::condition_variable ready;
    bool pending=false,stop=false,refreshDisplay=false,nowPlaying=false;
    unsigned mask=0;
    wstring monitor;
    Sample result;
    std::thread thread;
public:
    void start(HWND receiver){
        if(thread.joinable())return;
        thread=std::thread([this,receiver]{
            Sampler sampler;
            for(;;){
                std::unique_lock<std::mutex> guard(lock);
                ready.wait(guard,[this]{return stop||pending;});
                if(stop)break;
                auto flags=mask;
                auto display=monitor;
                auto refresh=refreshDisplay;
                auto music=nowPlaying;
                pending=refreshDisplay=false;
                guard.unlock();
                auto sample=sampler.poll(flags,display,refresh,music);
                guard.lock();
                result=std::move(sample);
                PostMessageW(receiver,sampled,0,0);
            }
        });
    }
    void request(const Config& config,const wstring& display,bool refresh=false){
        std::lock_guard<std::mutex> guard(lock);
        refreshDisplay|=refresh;
        mask=config.mask;nowPlaying=config.nowPlaying;
        monitor=display;pending=true;ready.notify_one();
    }
    Sample latest(){
        std::lock_guard<std::mutex> guard(lock);
        return result;
    }
    ~Worker(){
        {std::lock_guard<std::mutex> guard(lock);stop=true;ready.notify_one();}
        if(thread.joinable())thread.join();
    }
};

struct App {
    SaverCommand::Mode mode=SaverCommand::Tray;
    SaverSetup setup;
    Config config;
    Settings settings;
    HWND host=nullptr,hud=nullptr;
    NOTIFYICONDATAW tray{};
    bool icon=false,modernTray=false,hidden=false,dirty=false,saveFailed=false,anim=true,placing=false;
    unsigned activeMask=0;
    bool activeMusic=true;
    Mode activeMode=AllMode;
    wstring displayId;
    wstring path;
    RECT workArea{};
    int edgeMargin=0;
    Model model;
    Instruments board;
    HWND packetWindow=nullptr;
    std::future<wstring> packetTask;
    wstring packetHeader,wantedCall,loadingCall;
    Worker worker;
    Surface screen;
    DesktopCitation citation;
    ScreenSaver saver;
    WidgetMap widget;
    MapWindow monitor;
    bool beforeMapHidden=false,wasWindowed=false;
    bool mapping() const {return monitor.window && !saver.window;}
    bool readingWindow() const {return mapping() && monitor.readings;}
    Config activeView() const {return saver.window?config.saverView():mapping()?monitor.selection(config):config.active();}
    // Keep per-city deadlines when a user switches back and forth. Only the
    // selected city's last response and attempt time are persisted.
    std::map<std::pair<double,double>,WeatherCache> forecasts;
    wstring weatherPath,orbitPath;
    OrbitCatalog orbitCatalog;
    std::future<SatelliteSky> satelliteTask;
    Place requested;
    Tick lastSample=0;
    std::future<Report> forecastTask;
    std::future<Report> cityTask;
    std::future<wstring> addressTask;
    PublicAddress publicAddress;
    bool discardAddress=false;
    std::future<AircraftFeed> aircraftTask;
    MapSweep flightSweep,vesselSweep;
    Place aircraftRequest;
    bool regionalRequest=false,mapAirEnabled=false,mapAirCheck=false;
    wstring flightLedger;
    Tick nextFlightRequest=0;
    std::future<MarineFeed> marineTask;
    Place marineRequest;
    CruiseService liners;
    int marineRequested=0;
    LaunchTracker tracker;
    std::future<LaunchFeed> launchTask;
    bool scrolling=false,rollingRows=false;
    vector<uint32_t> oldFrame,newFrame;
    vector<Surface::Part> pendingParts,fadingParts;
    Tick stagedAt=0;
    size_t nextPart=0;
    Tick transition=0;


    void rememberMapSize(){
        if(monitor.rememberSize(config)){
            dirty=true;
            SetTimer(host,SaveSoon,400,nullptr);
        }
    }
    void save(){
        if(monitor.rememberSize(config))dirty=true;
        KillTimer(host,SaveSoon);
        if(!dirty)return;
        if(saveConfig(path,config)){dirty=false;return;}
        path=settingsPath(true);
        if(saveConfig(path,config)){dirty=false;return;}
        if(!saveFailed){
            saveFailed=true;
            MessageBoxW(settings.window,config.tr(L"Could not save settings. Changes will last until Quit."),L"NORAD@home",MB_OK|MB_ICONWARNING);
        }
    }
    void tip(){
        auto text=config.tr(L"NORAD@home  ·  Right-click for Settings");
        if(!wcscmp(tray.szTip,text))return;
        wcscpy_s(tray.szTip,text);
        if(icon)Shell_NotifyIconW(NIM_MODIFY,&tray);
    }
    void addIcon(){
        tray.cbSize=sizeof(tray);tray.uID=1;tray.hWnd=host;
        tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP|NIF_SHOWTIP;tray.uCallbackMessage=trayEvent;
        tray.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(100));
        if(!tray.hIcon)tray.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
        tip();
        icon=Shell_NotifyIconW(NIM_ADD,&tray)!=FALSE;
        if(icon){tray.uVersion=NOTIFYICON_VERSION_4;modernTray=Shell_NotifyIconW(NIM_SETVERSION,&tray)!=FALSE;}
    }
    void place(){
        if(mode!=SaverCommand::Tray || placing || saver.window)return;
        placing=true;
        citation.watch(hud,false);
        cancelReveal();
        if(!hud){
            hud=createDesktopOverlay();
            if(hud)SetWindowLongPtrW(hud,GWLP_USERDATA,LONG_PTR(this));
        }
        auto list=screens();
        if(!hud||list.empty()){placing=false;return;}
        Screen target=list.front();
        for(const auto& m:list)if(m.id==config.monitor)target=m;
        displayId=target.id;
        auto a=target.work;
        auto grid=fitGrid(target,config);
        auto previous=screen.pixelCount();
        if(screen.resize(grid)){
            if(screen.pixelCount()!=previous){
                KillTimer(host,Fade);transition=0;
                oldFrame={};newFrame={};
                oldFrame.shrink_to_fit();newFrame.shrink_to_fit();
            }
            if(model.layout.grid.columns==grid.columns && model.layout.grid.rows==grid.rows)
                grid.stacks=model.layout.grid.stacks;
            model.layout.grid=grid;
            model.arrange(config.active());
            workArea=a;
            edgeMargin=MulDiv(config.margin,target.dpi,96);
            auto dest=anchor(workArea,grid.width(),grid.height(),config.corner,edgeMargin);
            SetWindowPos(hud,HWND_BOTTOM,dest.left,dest.top,grid.width(),grid.height(),SWP_NOACTIVATE);
        }
        BOOL enabled=TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0);
        anim=enabled&&config.animate;
        placing=false;
    }
    void present(bool map=false){
        if(hidden||monitor.window||saver.window||!hud||!screen.dc)return;
        POINT start{};
        SIZE size{screen.grid.width(),map?screen.grid.height():screen.grid.visibleHeight()};
        // Crop the reusable backing bitmap, keeping the chosen screen edge fixed.
        auto dest=anchor(workArea,size.cx,size.cy,config.corner,edgeMargin);
        POINT position{dest.left,dest.top};
        BLENDFUNCTION alpha{AC_SRC_OVER,0,BYTE(config.brightness*255/100),AC_SRC_ALPHA};
        auto& lights=screen.motion;
        citation.watch(hud,!map && !screen.readingLinks.empty());
        if(!citation.link.source.url.empty()){
            const auto& r=citation.link.bounds;
            if(!citation.matches(screen.linkAt({r.left,r.top})))citation.clear();
        }
        if(!lights.tracks.empty())lights.paint(screen.pixels,size.cx,size.cy,GetTickCount64());
        citation.swapOutline(screen);
        BOOL shown=UpdateLayeredWindow(hud,nullptr,&position,&size,screen.dc,&start,0,&alpha,ULW_ALPHA);
        citation.swapOutline(screen);
        if(!lights.tracks.empty())lights.restore(screen.pixels,size.cx);
        if(!shown){
            RemovePropW(hud,frameProperty);
            return;
        }
        // Only expose a window after Windows accepts its first frame.
        if(!IsWindowVisible(hud))ShowWindow(hud,SW_SHOWNOACTIVATE);
        SetPropW(hud,frameProperty,reinterpret_cast<HANDLE>(GetTickCount64()));
    }
    void blend(size_t start,size_t end,unsigned a){
        unsigned b=256-a;
        for(size_t i=start;i<end;++i){
            uint32_t x=oldFrame[i],y=newFrame[i];
            if(x==y){screen.pixels[i]=y;continue;}
            constexpr uint32_t mask=0x00ff00ff;
            screen.pixels[i]=((((x&mask)*b+(y&mask)*a)>>8)&mask)|
                ((((x>>8)&mask)*b+((y>>8)&mask)*a)&0xff00ff00);
        }
    }
    void frame(){
        if(!transition||hidden||newFrame.size()!=screen.pixelCount()){
            KillTimer(host,Fade);transition=0;return;
        }
        Tick ms=GetTickCount64()-transition;
        unsigned duration=scrolling?360:170;
        if(ms>=duration){
            KillTimer(host,Fade);transition=0;
            std::copy(newFrame.begin(),newFrame.end(),screen.pixels);
        }else{
            blend(0,newFrame.size(),unsigned(ms*256/duration));
            // Roll only the history strip. All other sections stay in place.
            if(scrolling && screen.grid.stripRows()){
                int width=screen.size;
                int lane=model.layout.bands || screen.grid.stripRows()==1?0:1;
                int top=screen.grid.px(screen.grid.laneTop(lane));
                int bottom=screen.grid.px(screen.grid.laneBottom(lane));
                double t=double(ms)/duration;
                int shift=int(std::round((bottom-top)*t*t*(3-2*t)));
                std::copy_n(oldFrame.data()+(top+shift)*width,(bottom-top-shift)*width,screen.pixels+top*width);
                std::copy_n(newFrame.data()+top*width,shift*width,screen.pixels+(bottom-shift)*width);
            }
        }
        present();
    }
    void cancelReveal(){
        KillTimer(host,Reveal);
        rollingRows=false;
        pendingParts.clear();
        fadingParts.clear();
        nextPart=0;
    }
    void reveal(){
        if(hidden || newFrame.size()!=screen.pixelCount()){
            cancelReveal();
            return;
        }
        // One timer for the next changed section. Combine overdue updates
        // into a single presentation if Windows delayed the timer.
        Tick elapsed=GetTickCount64()-stagedAt;
        bool changed=false;
        while(nextPart<pendingParts.size() && pendingParts[nextPart].delayMs<=elapsed){
            const auto& part=pendingParts[nextPart++];
            if(anim && part.moving)fadingParts.push_back(part);
            else screen.reveal(part,newFrame);
            changed=true;
        }
        // Fade only the groups that moved. The clock, graphs and live
        // readings continue to arrive at their normal offsets.
        if(!fadingParts.empty()){
            constexpr Tick duration=170;
            for(auto& part:fadingParts){
                if(elapsed>=duration)screen.reveal(part,newFrame);
                else for(int y=part.area.top;y<part.area.bottom;++y){
                    size_t start=size_t(y)*screen.grid.width();
                    blend(start+part.area.left,start+part.area.right,unsigned(elapsed*256/duration));
                }
            }
            if(elapsed>=duration)fadingParts.clear();
            changed=true;
        }
        // The staged frame can be half a second older than the scrolling title.
        if(changed&&!screen.titles.empty())screen.scrollTitles(GetTickCount64(),screen.pixels);
        // Reuse the stagger timer. Only the rows move, using two existing
        // frames, with no extra sampling or text rendering during the slide.
        if(rollingRows){
            constexpr Tick duration=840;
            screen.scrollRows(model.layout,oldFrame,newFrame,double(elapsed)/duration);
            rollingRows=elapsed<duration;
            changed=true;
        }
        const bool active=rollingRows||!fadingParts.empty();
        if(nextPart==pendingParts.size()&&!active)cancelReveal();
        else{
            auto wait=nextPart<pendingParts.size()?UINT(pendingParts[nextPart].delayMs-elapsed):32u;
            if(!SetTimer(host,Reveal,active?std::min(32u,wait):wait,nullptr)){
                std::copy(newFrame.begin(),newFrame.end(),screen.pixels);
                cancelReveal();changed=true;
            }
        }
        if(changed)present();
    }
    void draw(bool crossfade=false,bool stagger=false,bool scroll=false,bool roll=false){
        KillTimer(host,Fade);transition=0;
        scrolling=scroll;
        cancelReveal();
        if(saver.window || widget.showing || mapping()){
            citation.watch(hud,false);
            auto view=activeView();
            model.mapLaunches.clear();
            if(view.fullMap && view.launches && !tracker.stale(GetTickCount64())){
                auto utc=utcSeconds();
                for(auto& item:tracker.feed.items){
                    if(item.utc<utc || (config.spaceXOnly && item.provider!=L"SpaceX"))continue;
                    double reach=mapping()?std::max(config.launchRadius,localNewsMiles(view)):config.launchRadius;
                    if(distanceMiles(view.place.lat,view.place.lon,item.lat,item.lon)<=reach)
                        model.mapLaunches.push_back(item);
                    if(model.mapLaunches.size()==size_t(mapping()?maxDensity:32))break;
                }
            }
            if(saver.window){saver.update(model,view);return;}
            if(mapping()){monitor.submit(model,view);return;}
            if(hidden || !screen.pixels)return;
            KillTimer(host,Marquee);
            screen.motion.clear();screen.titles.clear();
            if(widget.submit(host,model,view,screen.grid))return;
        }
        if(hidden||!screen.pixels)return;
        const auto active=config.active();
        Grid next=screen.grid;
        next.pack(model,active);
        // A changed footprint needs one complete frame before the per-reading
        // timers resume. Old strip positions may now belong to an instrument.
        if(next.visibleHeight()!=screen.grid.visibleHeight() || next.lowerOnly!=screen.grid.lowerOnly){
            stagger=crossfade=scrolling=false;
        }
        auto render=[&](uint32_t* dest){
            screen.motion.live=anim;
            screen.render(model,active,dest);
            if(screen.titles.empty() && screen.motion.tracks.empty())KillTimer(host,Marquee);
            else SetTimer(host,Marquee,40,nullptr);
        };
        const auto count=screen.pixelCount();
        if(stagger && (!crossfade || screen.grid.capacity()>1)){
            rollingRows=anim&&roll&&!crossfade;
            newFrame.resize(count);
            render(newFrame.data());
            pendingParts=screen.changes(model.layout,newFrame);
            if(rollingRows || (anim && std::any_of(pendingParts.begin(),pendingParts.end(),
               [](const auto& part){return part.moving;})))
                oldFrame.assign(screen.pixels,screen.pixels+count);
            stagedAt=GetTickCount64();
            reveal();
            return;
        }
        if(crossfade&&anim)oldFrame.assign(screen.pixels,screen.pixels+count);
        render(nullptr);
        if(crossfade&&anim){
            newFrame.assign(screen.pixels,screen.pixels+count);
            transition=GetTickCount64();
            if(SetTimer(host,Fade,32,nullptr)) {frame();return;}
        }
        present();
    }
    void updateAddress(AdapterInfo& adapter,Tick now){
        if(!config.on(Adapter))adapter={};
        if(publicAddress.select(config.publicIp?adapter:AdapterInfo{},now))discardAddress=true;
        if(ready(addressTask)){
            auto reply=addressTask.get();
            if(!discardAddress)publicAddress.accept(std::move(reply),now);
        }
        if(!hidden && board.demand[Adapter] && !publicAddress.local.empty() && !addressTask.valid() && now>=publicAddress.due){
            discardAddress=false;
            addressTask=std::async(std::launch::async,fetchAddress,publicAddress.local.find(L':')!=wstring::npos);
        }
        adapter.publicIp=publicAddress.address;
    }
    void preview(Metric id){
        if(!config.readingOn(id))return;
        // A preview would move an already visible bar to the first slot.
        if(readingWindow() && !model.layout.overflow && model.layout.shows(id))return;
        if(!readingWindow() && (mapping() || config.windowed)){
            if(MapWindow::supports(id)){
                monitor.focus=id;
                openMap();
            }
            return;
        }
        if(mapOnly(id))return;
        if(hidden)showHud();
        auto now=GetTickCount64();
        if(extra(id))board.show(model,id,now);
        else model.layout.reveal(id,now);
        update();
        if(id==Aircraft || id==Marine || id==Satellites || id==Weather || id==Weekly)web();
    }
    void update(bool record=false,bool next=false){
        if(hidden&&!settings.window)return;
        auto now=GetTickCount64();
        if(mapping() && IsIconic(monitor.window))return;
        if(mapping() && !monitor.readings){
            ReadingSet displayed;
            const auto view=monitor.selection(config);
            board.update(model,view,settings,now,orbitPath,false,&displayed);
            ReadingSet busy;
            for(auto& task:board.tasks)if(task.work.valid())
                for(const auto& spec:channels)if(spec.feed==task.feed && view.on(spec.id))busy.set(spec.id);
            if(aircraftTask.valid())for(auto id:{Aircraft,AirEmergency})if(view.on(id))busy.set(id);
            if((marineTask.valid() || liners.pending.valid()) && view.on(Marine))busy.set(Marine);
            if(launchTask.valid() && view.launches)busy.set(LaunchBar);
            if(satelliteTask.valid())
                for(auto id:{Satellites,CrewStations})if(view.on(id))busy.set(id);
            if(board.layerTask.valid())for(auto id:{Radar,Wildfires})
                if(view.on(id) && board.loadingLayers[id])busy.set(id);
            auto waiting=board.waitingOnMap(view);
            auto& air=model.air;
            auto& sea=model.marine;
            if((view.on(Aircraft) || view.on(AirEmergency)) && (mapAirCheck || !flightSweep.matches(view) || !air.feed.ok || now<air.blockedUntil ||
               (now<nextFlightRequest && now>=air.refreshAt)))waiting.set(Aircraft);
            if(view.on(Marine) && (!vesselSweep.matches(view) || !sea.feed.ok || now<sea.blockedUntil))waiting.set(Marine);
            if(view.launches && (!tracker.feed.ok || tracker.failed))waiting.set(LaunchBar);
            if(!model.satellites.sky.computed)
                for(auto id:{Satellites,CrewStations})if(view.on(id))waiting.set(id);
            // Translate monotonic network deadlines to the same seconds as
            // the general feeds. Show the next attempt, never a promised ETA.
            const Tick utc=utcSeconds();
            auto at=[&](Tick tick){return utc+(tick>now?(tick-now+999)/1000:0);};
            MapWindow::Deadlines times{};
            for(const auto& spec:channels)if(view.on(spec.id))times[spec.id]=board.due[spec.feed];
            if(board.nextClouds && view.on(Radar))times[Radar]=std::min(times[Radar],board.nextClouds);
            if(board.nextBoundaries && model.instruments.count(Wildfires) && board.nextBoundaries>utc)
                times[Wildfires]=std::min(times[Wildfires],board.nextBoundaries);
            Tick flight=air.refreshAt;
            if(flight>=FlightGrid::interval && !flightLedger.empty()){
                bool moved=mapAirCheck || !flightSweep.matches(view);
                if(moved || air.feed.ok)
                    flight=flight-FlightGrid::interval+(moved?FlightGrid::areaPoll:FlightGrid::windowPoll);
            }
            times[AirEmergency]=times[Aircraft]=at(std::max({flight,nextFlightRequest,air.blockedUntil}));
            if(view.on(AirEmergency))waiting.set(AirEmergency,waiting[Aircraft]);
            Tick vessel=sea.refreshAt;
            if(vessel>=MarineGrid::interval){
                bool moved=!vesselSweep.matches(view);
                if(moved || sea.feed.ok)
                    vessel=vessel-MarineGrid::interval+(moved?MarineGrid::areaPoll:MarineGrid::windowPoll);
            }
            times[Marine]=at(std::max(vessel,sea.blockedUntil));
            if(liners.next>now)times[Marine]=std::min(times[Marine],at(std::max(liners.next,sea.blockedUntil)));
            times[LaunchBar]=at(tracker.refreshAt);
            times[Satellites]=model.satellites.nextAt;
            times[CrewStations]=view.on(Satellites)?times[Satellites]:
                std::max(model.satellites.nextAt,model.satellites.sky.computed+1800);
            monitor.indicate(busy,waiting & ~busy,times);
            model.viewUtc=utcSeconds();
            draw();
            return;
        }
        auto current=worker.latest();
        auto active=activeView();
        // Reuse widget samples and locks with the window's own grid.
        if(readingWindow())model.layout.grid=monitor.readingGrid();
        bool wasMap=widget.showing;
        if(!saver.window && !hidden && !readingWindow())widget.configure(active);
        if(!saver.window)active.fullMap=!readingWindow() && widget.showing;
        auto displayed=saver.window?&saver.image.displayed:widget.showing?&widget.image.displayed:nullptr;
        board.update(model,active,settings,now,orbitPath,hidden,displayed);
        monitor.rememberReports(model,active,utcSeconds());
        if(active.on(Adapter))updateAddress(current.adapter,now);
        bool stagger=record && lastSample && now-lastSample>=800 && now-lastSample<2000;
        if(record){
            if(now-lastSample>5000)for(auto& history:model.history)history.clear();
            lastSample=now;
        }
        if(active.wantsWeather()){
            auto& cache=weatherFor(config.place);
            applyWeather(current,cache.data,config,utcSeconds());
            current.weatherUnavailable=cache.failed() && !forecastTask.valid();
        }
        bool bands=model.layout.bands;
        auto oldRow=model.firstRow;
        bool wasInfo=model.layout.shows(SystemInfo);
        bool move=model.update(active,std::move(current),now,record,next);
        bool roll=wasInfo && model.layout.shows(SystemInfo) && oldRow!=model.firstRow;
        // Extra cells have space for launch, music and history simultaneously.
        const bool expanded=model.layout.grid.capacity()>1 || model.customBars(active);
        auto strip=tracker.display(active,now,utcSeconds(),!expanded && model.layout.graph!=Count,
                                   model.layout.held,!expanded && model.sample.song.available(),
                                   !expanded && model.sample.cooling.available(),
                                   !expanded && model.sample.adapter.available(),!expanded && active.timeEnabled());
        const bool music=expanded?model.sample.song.available():tracker.band==LaunchTracker::Band::Music;
        const bool cooling=!expanded && tracker.band==LaunchTracker::Band::Cooling;
        const bool network=!expanded && tracker.band==LaunchTracker::Band::Network;
        const bool time=!expanded && tracker.band==LaunchTracker::Band::Time;
        bool changed=time!=model.showTime || network!=model.showNetwork || cooling!=model.showCooling || music!=model.showSong ||
                     strip.key!=model.strip.key || strip.urgent!=model.strip.urgent;
        model.showTime=time;
        model.showCooling=cooling;
        model.showNetwork=network;
        if(music&&!model.showSong)model.songSince=now;
        model.showSong=music;
        bool scroll=!expanded && changed && bands==model.layout.bands && !strip.urgent && !model.strip.urgent;
        model.strip=std::move(strip);
        if(expanded && changed)model.arrange(active);
        if(config.launches){
            wstring message;
            if(launchTask.valid())message=config.tr(L"Checking the launch schedule…");
            else if(!tracker.feed.ok||now-tracker.received>=2*LaunchTracker::hour)
                message=config.tr(L"Schedule unavailable. Retrying in an hour.");
            else message=format(config.tr(L"%u nearby  ·  %ls"),
                                unsigned(tracker.nearby),config.tr(tracker.stale(now)?L"Cached schedule":L"Schedule up to date"));
            if(settings.launchStatus!=message){settings.launchStatus=message;settings.sync();}
        }
        board.transitions(model,active,now);
        if(wasMap && !widget.showing)draw();
        else draw(move||changed,stagger,scroll,roll);
    }
    template<typename T> static bool ready(std::future<T>& task){
        return task.valid()&&task.wait_for(std::chrono::seconds(0))==std::future_status::ready;
    }
    WeatherCache& weatherFor(const Place& place){
        auto [entry,added]=forecasts.try_emplace({place.lat,place.lon});
        if(added)entry->second.load(weatherPath,place,utcSeconds());
        return entry->second;
    }
    void weatherStatus(const WeatherCache& cache){
        settings.forecastTime={};
        if(forecastTask.valid())settings.updateStatus(L"Updating forecast…");
        else if(cache.failed())settings.updateStatus(L"Forecast unavailable. Next check in an hour.");
        else{
            if(cache.data.fetched)settings.forecastTime=config.displayTime(cache.data.fetched);
            settings.updateStatus({});
        }
    }
    void web(bool settingsChanged=false){
        auto now=GetTickCount64();
        const auto active=activeView();
        const auto& center=active.place;
        auto& air=model.air;
        // While browsing, keep the original origin on a cached response.
        // Only move the query when the normal polling budget allows it.
        if(!active.browsingMap || !air.center.valid())air.select(center,active.governmentAircraftOnly);
        else air.select(air.center,active.governmentAircraftOnly);
        if(ready(aircraftTask)){
            auto result=aircraftTask.get();
            if(result.retrySeconds && !flightLedger.empty())
                flightAllowance(flightLedger,utcSeconds(),result.retrySeconds);
            if(active.browsingMap && !result.ok && air.feed.ok && air.stamp+600>utcSeconds()){
                air.refreshAt=now+FlightGrid::interval;
                air.blockedUntil=now+std::max(FlightGrid::interval,Tick(result.retrySeconds)*1000);
            }else{
                if(active.browsingMap)air.select(aircraftRequest,active.governmentAircraftOnly);
                air.accept(std::move(result),aircraftRequest,now);
            }
        }
        const bool full=(active.browsingMap || saver.window || widget.showing) && active.fullMap;
        bool visible=!hidden && (active.on(AirEmergency) || (active.on(Aircraft) &&
            (full || board.demand[Aircraft] || (!saver.window && model.layout.shows(Aircraft)))));
        const bool burst=full && !active.browsingMap && (saver.window?saver.image:widget.image).mapType==Aircraft && !flightLedger.empty();
        // A cached narrow snapshot can be empty. Permit one wider search
        // on entering the map, still subject to the burst gap and ledger.
        bool widen=full && visible && air.matches(center) && !regionalRequest && air.feed.ok &&
                   air.feed.mapPlanes.size()<FlightGrid::limit && !flightLedger.empty() &&
                   now>=air.blockedUntil && now+FlightGrid::interval>=air.refreshAt+FlightGrid::burst;
        const bool manualAir=active.browsingMap && visible;
        if(!manualAir)mapAirCheck=false;
        else if(!mapAirEnabled && !aircraftTask.valid())mapAirCheck=true;
        bool changedArea=manualAir && (!flightSweep.matches(active) || mapAirCheck) &&
                         !flightLedger.empty() && now>=air.blockedUntil &&
                         now+FlightGrid::interval>=air.refreshAt+FlightGrid::areaPoll;
        bool periodicAir=manualAir && air.feed.ok && !flightLedger.empty() && now>=air.blockedUntil &&
                         now+FlightGrid::interval>=air.refreshAt+FlightGrid::windowPoll;
        mapAirEnabled=manualAir;
        if(!aircraftTask.valid() && now>=nextFlightRequest && (changedArea || periodicAir || widen || air.due(now,visible,burst))){
            auto wait=flightLedger.empty()?0:flightAllowance(flightLedger,utcSeconds());
            nextFlightRequest=now+wait*1000;
            if(!wait){
                // Keep the last complete feed at its original coordinates
                // until its replacement is ready. The map reprojects it.
                mapAirCheck=false;
                // Keep the density slider independent from the search
                // radius when a wide view needs the full regional query.
                int requestedDensity=manualAir && localNewsMiles(active)>250?maxDensity:active.windowDensity;
                int reach=FlightGrid::regionalReach(requestedDensity);
                aircraftRequest=flightSweep.next(active,Aircraft,reach);
                regionalRequest=active.browsingMap || (full && air.feed.mapPlanes.size()<=FlightGrid::contextLimit);
                aircraftTask=std::async(std::launch::async,fetchMapAircraft,aircraftRequest,regionalRequest,
                                         active.browsingMap?requestedDensity:0);
            }
        }
        if(active.on(Aircraft)){
            auto status=air.status(now);
            auto stamp=config.displayTime(air.stamp);
            wstring message=status?config.tr(status):format(config.tr(L"%u aircraft  ·  %02d:%02d"),
                            unsigned(air.feed.planes.size()),stamp.wHour,stamp.wMinute)+(config.useUtc?L"Z":L"");
            if(!visible && status && now>=air.refreshAt && now>=air.blockedUntil)
                message=config.tr(L"Updates when the flight grid is visible.");
            if(settings.aircraftStatus!=message){settings.aircraftStatus=message;settings.sync();}
        }
        auto& sea=model.marine;
        if(!active.browsingMap || !sea.center.valid())sea.select(center,active.hideStationary);
        else sea.select(sea.center,active.hideStationary);
        bool marineChanged=false;
        if(ready(marineTask)){
            auto result=marineTask.get();
            if(active.browsingMap && !result.ok && sea.feed.ok && sea.stamp+600>utcSeconds()){
                sea.refreshAt=now+MarineGrid::interval;
                sea.blockedUntil=now+std::max(MarineGrid::mapInterval,Tick(result.retrySeconds)*1000);
            }else{
                if(active.browsingMap)sea.select(marineRequest,active.hideStationary);
                sea.accept(std::move(result),marineRequest,now);
                if(sea.center.lat==marineRequest.lat && sea.center.lon==marineRequest.lon){
                    marineChanged=true;
                }
            }
        }
        const bool showShips=active.on(Marine) && !hidden && (full || board.demand[Marine] || (!saver.window && model.layout.shows(Marine)));
        const size_t shipLimit=active.browsingMap?maxDensity:mapFeedLimit;
        liners.update(sea,now,showShips,marineChanged,shipLimit);
        if(active.on(Marine)){
            const bool showing=showShips;
            bool changed=!vesselSweep.matches(active);
            bool windowDue=active.browsingMap && showing && now>=sea.blockedUntil && (changed || sea.feed.ok) &&
                           now+MarineGrid::interval>=sea.refreshAt+(changed?MarineGrid::areaPoll:MarineGrid::windowPoll);
            if(!marineTask.valid() && (windowDue || sea.due(now,showing,full))){
                auto span=localNewsMiles(active);
                marineRequest=vesselSweep.next(active,Marine,marineRadius(center,span));
                marineRequested=active.browsingMap?marineRadius(marineRequest,span):MarineGrid::radius;
                marineTask=std::async(std::launch::async,fetchMapMarine,marineRequest,shipLimit,marineRequested);
            }
            auto status=sea.status(now);
            auto stamp=config.displayTime(sea.stamp);
            wstring message=status?config.tr(status):format(config.tr(L"%u vessels  ·  %02d:%02d"),
                              unsigned(sea.ships().size()),stamp.wHour,stamp.wMinute)+(config.useUtc?L"Z":L"");
            if(!showing && now>=sea.refreshAt && now>=sea.blockedUntil)
                message=config.tr(L"Updates when marine traffic is visible.");
            if(settings.marineStatus!=message){settings.marineStatus=message;settings.sync();}
        }
        auto& sat=model.satellites;
        const auto utc=utcSeconds();
        if(!active.browsingMap || !sat.sky.computed)sat.select(center,config.hideStarlink,config.hideNorad);
        else sat.select(sat.sky.center,config.hideStarlink,config.hideNorad);
        if(ready(satelliteTask)){
            auto result=satelliteTask.get();
            if(active.browsingMap && result.computed)sat.select(result.center,config.hideStarlink,config.hideNorad);
            if(active.browsingMap && !result.computed && sat.sky.computed && utc<sat.sky.computed+60)sat.nextAt=utc+5;
            else{
                if(active.browsingMap && !result.computed)sat.select(result.center,config.hideStarlink,config.hideNorad);
                sat.accept(std::move(result),now);
            }
        }
        const bool passData=active.on(Iss) || (active.on(HamPass) && board.demand[HamPass]) ||
            (active.on(TrainsSky) && board.demand[TrainsSky]) || (active.on(TotalSats) && board.demand[TotalSats]) ||
            (active.on(CrewStations) && board.demand[CrewStations]) ||
            (active.on(Orbitals) && board.demand[Orbitals]);
        if(active.on(Satellites)||passData){
            const bool showing=active.on(Satellites) && !hidden && (full || board.demand[Satellites] || (!saver.window && model.layout.shows(Satellites)));
            const bool catalogDue=passData && !hidden && (!sat.sky.computed || utc>=sat.sky.computed+1800);
            if((showing||catalogDue) && !satelliteTask.valid() && (utc>=sat.nextAt || utc<sat.sky.computed)){
                orbitCatalog.markerLimit=active.browsingMap?maxDensity:mapFeedLimit;
                orbitCatalog.markerArea=active.extraCapacity();
                satelliteTask=std::async(std::launch::async,&OrbitCatalog::poll,&orbitCatalog,center,orbitPath,config.hideStarlink,config.hideNorad);
            }
            auto status=sat.status(utc);
            wstring message=config.tr(!showing?L"Updates when the satellite grid is visible.":
                                      status?status:sat.sky.cached?L"CACHED":L"Orbit data ready");
            if(settings.satelliteStatus!=message){settings.satelliteStatus=message;settings.sync();}
        }
        if(ready(launchTask))tracker.accept(launchTask.get(),now);
        if(active.launches && !launchTask.valid() && now>=tracker.refreshAt && (!hidden||settings.window)){
            tracker.refreshAt=now+LaunchTracker::hour;
            launchTask=std::async(std::launch::async,fetchLaunches,false);
        }
        if(ready(cityTask))settings.found(cityTask.get());
        bool completed=ready(forecastTask);
        if(completed){
            auto report=forecastTask.get();
            auto& cache=weatherFor(requested);
            cache.accept(std::move(report.weather),utc);
            if(requested.lat==config.place.lat && requested.lon==config.place.lon)
                cache.save(weatherPath,requested);
        }
        if(!active.wantsWeather())return;
        auto& cache=weatherFor(config.place);
        if(!forecastTask.valid() && cache.due(utc) && !hidden &&
           (board.demand[Weather] || board.demand[Weekly])){
            requested=config.place;
            cache.attempted=utc;
            cache.save(weatherPath,requested);
            forecastTask=std::async(std::launch::async,forecast,requested);
            settingsChanged=true;
        }
        if(completed||settingsChanged)weatherStatus(cache);
        if(completed)update();
    }
    bool openMap(){
        endSaver();
        bool opening=!monitor.window;
        if(!monitor.open(host,config,workArea))return false;
        if(opening)beforeMapHidden=hidden;
        hidden=false;
        citation.watch(hud,false);
        if(hud)ShowWindow(hud,SW_HIDE);
        widget.reset();
        KillTimer(host,Marquee);
        cancelReveal();
        monitor.refresh();
        web();update();
        return true;
    }
    void closeMap(){
        rememberMapSize();
        monitor.close();
        hidden=config.windowed || beforeMapHidden;
        if(!hidden&&!saver.window)showHud();
    }
    void change(){
        dirty=true;SetTimer(host,SaveSoon,400,nullptr);
        if(mode==SaverCommand::Configure)return;
        tip();
        if(config.windowed!=wasWindowed){
            wasWindowed=config.windowed;
            if(config.windowed){
                if(!openMap())config.windowed=wasWindowed=false;
            }else{
                rememberMapSize();monitor.close();
                showHud();
            }
            if(settings.window)SetForegroundWindow(settings.window);
        }
        if(mapping()){
            if(activeMode!=config.mode){
                monitor.focus=Count;board.requested=Count;model.layout.preview=Count;
            }
            if(readingWindow())worker.request(activeView(),displayId);
            activeMode=config.mode;
            monitor.refresh();web(true);update();
            return;
        }
        const auto active=config.active();
        const bool switched=activeMode!=active.mode;
        if(switched){board.requested=Count;model.layout.preview=Count;}
        if(switched && active.mode==TrafficMode && active.on(Aircraft))
            model.showAircraft(GetTickCount64());
        else if(active.on(Aircraft) && !(activeMask&bit(Aircraft)))model.showAircraft(GetTickCount64());
        else if(active.on(Satellites) && (!(activeMask&bit(Satellites)) ||
           model.satellites.sky.hideStarlink!=config.hideStarlink || model.satellites.sky.hideNorad!=config.hideNorad))
            model.showSatellites(GetTickCount64());
        else if(active.on(Marine) && (!(activeMask&bit(Marine)) || model.marine.hideStationary!=config.hideStationary))
            model.showMarine(GetTickCount64());
        web(true);place();update();
        if(!hidden&&(activeMask!=active.mask || activeMusic!=active.nowPlaying))worker.request(active,displayId);
        activeMask=active.mask;activeMusic=active.nowPlaying;activeMode=active.mode;
    }
    void showHud(){
        hidden=false;
        place();
        model.layout.settle(GetTickCount64());
        update();
        worker.request(config.active(),displayId);
    }
    static INT_PTR CALLBACK packetProc(HWND dialog,UINT msg,WPARAM wp,LPARAM lp){
        if(msg==WM_INITDIALOG){
            SetWindowLongPtrW(dialog,DWLP_USER,lp);
            return TRUE;
        }
        if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){
            DestroyWindow(dialog);return TRUE;
        }
        if(msg==WM_DESTROY){
            if(auto app=reinterpret_cast<App*>(GetWindowLongPtrW(dialog,DWLP_USER))){
                app->packetWindow=nullptr;app->wantedCall.clear();app->packetHeader.clear();
            }
        }
        return FALSE;
    }
    void pollPackets(){
        if(ready(packetTask)){
            wstring packets;
            try{packets=packetTask.get();}catch(...){}
            if(packetWindow && loadingCall==wantedCall){
                auto body=packetHeader+(packets.empty()?config.tr(L"No reports"):packets);
                SetDlgItemTextW(packetWindow,101,body.c_str());
                wantedCall.clear();
            }
        }
        if(packetWindow && !wantedCall.empty() && !packetTask.valid()){
            loadingCall=wantedCall;
            packetTask=std::async(std::launch::async,[call=loadingCall]{return recentAprsPackets(call);});
        }
    }
    void showPackets(const Contact& station){
        if(!station.aprs || !config.on(Aprs))return;
        if(!packetWindow)packetWindow=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(9),
                                                       host,packetProc,reinterpret_cast<LPARAM>(this));
        if(!packetWindow)return;
        const auto& report=*station.aprs;
        wstring title=wstring(config.tr(L"APRS packets"))+L"  /  "+station.name;
        SetWindowTextW(packetWindow,title.c_str());
        packetHeader=station.name+L"    "+config.timeLabel(station.utc,true)+L"  "+config.zoneLabel()+L"\r\n";
        if(!report.text.empty())packetHeader+=L"\r\n"+config.tr(report.title)+L"\r\n"+report.text+L"\r\n";
        packetHeader+=L"\r\n";
        wantedCall.clear();
        wstring text=packetHeader;
        if(report.source==AprsReport::World){
            packetHeader+=L"APRS World  /  "+wstring(config.tr(L"APRS packets"))+L"\r\n\r\n";
            wantedCall=station.name;
            text=packetHeader+config.tr(L"Updating…");
        }else if(!report.packet.empty())text+=report.packet;
        else if(report.text.empty())text+=config.tr(L"No reports");
        SetDlgItemTextW(packetWindow,101,text.c_str());
        ShowWindow(packetWindow,SW_SHOWNORMAL);SetForegroundWindow(packetWindow);
        SendDlgItemMessageW(packetWindow,101,EM_SETSEL,0,0);
        pollPackets();
    }
    void startSaver(){
        auto view=config.saverView();
        auto list=screens();
        if(list.empty())return;
        auto target=list.front();
        for(auto& item:list)if(item.id==view.monitor)target=item;
        if(!saver.open(host,target.work,model,hidden,view.saverStyle()))return;
        displayId=target.id;
        if(mode==SaverCommand::Configure)worker.start(host);
        widget.reset();
        monitor.map.reset();
        KillTimer(host,Marquee);
        BOOL motion=TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&motion,0);
        saver.liveMotion=motion && view.animate;
        hidden=false;update();
        if(config.anyReading())worker.request(view,displayId,true);
    }
    void endSaver(){
        if(!saver.window)return;
        saver.close(model);
        hidden=saver.wasHidden;
        model.layout.settle(GetTickCount64());
        if(settings.window && settings.tab==Settings::SaverPage)SetForegroundWindow(settings.window);
        if(mode==SaverCommand::Configure)return;
        place();
        if(!hidden)update();
    }
    void menu(){
        HMENU m=CreatePopupMenu(),corner=CreatePopupMenu();
        for(unsigned i=0;i<4;i++)AppendMenuW(corner,MF_STRING|(int(i)==config.corner?MF_CHECKED:0),CornerFirst+i,config.tr(corners[i]));
        AppendMenuW(m,MF_STRING,OpenMap,config.tr(L"Map window"));
        AppendMenuW(m,MF_STRING,SettingsItem,config.tr(L"&Settings…"));
        AppendMenuW(m,MF_STRING,StartSaver,config.tr(L"Screensaver"));
        if(setup.available())AppendMenuW(m,MF_STRING,InstallSaver,config.tr(L"Install screen saver…"));
        SetMenuDefaultItem(m,config.windowed?OpenMap:SettingsItem,FALSE);
        auto operating=CreatePopupMenu();
        for(unsigned i=0;i<std::size(modes);++i)
            AppendMenuW(operating,MF_STRING|(config.mode==i?MF_CHECKED:0),ModeFirst+i,config.tr(modes[i]));
        AppendMenuW(m,MF_POPUP,UINT_PTR(operating),config.tr(L"Operating mode"));
        if(monitor.window || config.windowed)DestroyMenu(corner);
        else {
            AppendMenuW(m,MF_POPUP,UINT_PTR(corner),config.tr(L"&Corner"));
            AppendMenuW(m,MF_SEPARATOR,0,nullptr);
            AppendMenuW(m,MF_STRING,Hold,config.tr(model.layout.held?L"&Resume shuffle":L"&Hold layout"));
            AppendMenuW(m,MF_STRING,Next,config.tr(L"&Next reading"));
            AppendMenuW(m,MF_STRING,Hide,config.tr(hidden?L"S&how HUD":L"H&ide HUD"));
        }
        // Snapshot the reports. The highlight and live feed can both change
        // while the user is choosing a callsign in TrackPopupMenu.
        // Keep all publishers in the tray, including list-only stories and
        // articles that are not currently on a card.
        vector<wstring> articles;
        auto menuText=[](const wstring& s){
            wstring name;
            for(auto ch:s){name+=ch;if(ch==L'&')name+=ch;}
            return name;
        };
        auto news=CreatePopupMenu();
        for(auto id:{WorldNews,LocalNews,ConflictNews,CyberNews,GoogleNews}){
            auto it=model.instruments.find(id);
            if(!config.on(id) || it==model.instruments.end() || it->second.points.empty())continue;
            auto list=CreatePopupMenu();
            for(auto& story:it->second.points){
                auto sources=CreatePopupMenu();
                for(auto& l:story.sources){
                    AppendMenuW(sources,MF_STRING,10000+articles.size(),menuText(l.title).c_str());
                    articles.push_back(l.url);
                }
                auto name=story.name.size()>74?story.name.substr(0,73)+L"…":story.name;
                AppendMenuW(list,MF_POPUP,UINT_PTR(sources),menuText(name).c_str());
            }
            AppendMenuW(news,MF_POPUP,UINT_PTR(list),config.tr(channel(id).name));
        }
        if(!articles.empty())AppendMenuW(m,MF_POPUP,UINT_PTR(news),config.tr(L"News"));
        else DestroyMenu(news);
        vector<Contact> stations;
        if(auto it=model.instruments.find(Aprs);config.on(Aprs) && it!=model.instruments.end() && !it->second.points.empty()){
            auto packets=CreatePopupMenu();
            stations=it->second.points;
            auto selected=it->second.pick(model.viewUtc);
            for(size_t i=0;i<stations.size();++i){
                wstring name;
                for(auto c:stations[i].name){name+=c;if(c==L'&')name+=c;}
                AppendMenuW(packets,MF_STRING|(selected==i?MF_CHECKED:0),AprsFirst+i,name.c_str());
            }
            AppendMenuW(m,MF_POPUP,UINT_PTR(packets),config.tr(L"APRS packets"));
        }
        AppendMenuW(m,MF_SEPARATOR,0,nullptr);
        AppendMenuW(m,MF_STRING,Notice,config.tr(L"&About && credits"));
        AppendMenuW(m,MF_STRING,Quit,config.tr(L"&Quit"));
        POINT pt{};GetCursorPos(&pt);SetForegroundWindow(host);
        UINT cmd=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,host,nullptr);
        PostMessageW(host,WM_NULL,0,0);DestroyMenu(m);
        // Open after the tray menu has released focus and its message loop has unwound.
        if(cmd==SettingsItem || cmd==StartSaver || cmd==OpenMap)PostMessageW(host,menuEvent,cmd,0);
        else if(cmd==InstallSaver){
            wstring question=config.tr(L"Use NORAD@home as your Windows screen saver? Keep this folder in place.");
            question+=L"\n\n"+setup.saver;
            if(MessageBoxW(host,question.c_str(),L"NORAD@home",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES &&
               !setup.install(host))
                MessageBoxW(host,config.tr(L"Could not open screen saver setup. Extract both programs from the same ZIP and try again."),L"NORAD@home",MB_OK|MB_ICONWARNING);
        }
        else if(cmd>=10000 && cmd-10000<articles.size())openReport(host,articles[cmd-10000]);
        else if(cmd==Quit)DestroyWindow(host);
        else if(cmd>=AprsFirst && cmd-AprsFirst<stations.size())showPackets(stations[cmd-AprsFirst]);
        else if(cmd>=ModeFirst && cmd<ModeFirst+ModeCount){config.selectMode(Mode(cmd-ModeFirst));change();if(settings.window)settings.build();}
        else if(cmd==Notice){
            auto module=GetModuleHandleW(nullptr);
            auto res=FindResourceW(module,MAKEINTRESOURCEW(2),RT_RCDATA);
            wstring credits=L"NORAD@home   /   1.30.0   /   ZIPFX\n";
            credits+=L"Independent project. No affiliation with or endorsement by NORAD.\n";
            credits+=L"github.com/ChrisToumanian/norad-at-home\n\n";
            credits+=L"FairGazette · GDACS · NASA EONET · Caltrans · DriveBC · IMF PortWatch · World Bank\n";
            credits+=config.tr(L"Weather by Open-Meteo.com");
            credits+=L"  ·  CC BY 4.0\n";
            credits+=L"Power plants · WRI et al. 2021 · reduced Global Power Plant Database · CC BY 4.0\n";
            credits+=config.tr(L"City data by GeoNames");
            credits+=L"  ·  geonames.org  ·  selected, ranked and tiled\n";
            credits+=L"CC BY 4.0  ·  creativecommons.org/licenses/by/4.0/\n";
            credits+=L"Coastlines  ·  Natural Earth  ·  naturalearthdata.com";
            credits+=L"\nLaunch Library 2  ·  The Space Devs  ·  thespacedevs.com\n";
            credits+=L"CelesTrak  ·  celestrak.org  ·  SGP4  ·  github.com/aholinch/sgp4\n";
            credits+=config.tr(L"Public IP");credits+=L"  ·  ipify.org\n";
            credits+=L"Astronomy Engine  ·  Don Cross  ·  github.com/cosinekitty/astronomy\n";
            credits+=L"Sky catalog  ·  D3-Celestial  ·  © 2015 Olaf Frohn  ·  BSD-3-Clause\n";
            credits+=L"HearHam  ·  OurAirports  ·  GeoNames CC BY 4.0  ·  Natural Earth\n";
            credits+=L"NOAA  ·  NASA  ·  USGS  ·  NIFC WFIGS  ·  RainViewer  ·  CAMS / Open-Meteo\n";
            credits+=L"TeleGeography  ·  submarinecablemap.com  ·  IODA  ·  CAISO\n";
            credits+=L"FAA TFR  ·  tfr.faa.gov  ·  APRS World  ·  aprs.world  ·  Wikidata CC0\n";
            credits+=L"OpenFreeMap  ·  © OpenMapTiles  ·  © OpenStreetMap contributors  ·  openstreetmap.org/copyright\n";
            credits+=L"Terrain  ·  Mapzen  ·  SRTM, GMTED, NED and ETOPO1  ·  registry.opendata.aws/terrain-tiles/\n";
            credits+=L"Sea routes  ·  Eurostat / ORNL  ·  EUPL 1.2  ·  github.com/eurostat/searoute\n";
            credits+=L"Additional sources and licenses in INSTRUMENTS.md\n";
            credits+=L"Open Waters AIS  ·  openwaters.io/ais/  ·  Data: AISHub contributors  ·  www.aishub.net\n";
            credits+=L"adsb.lol  ·  ODbL 1.0  ·  opendatacommons.org/licenses/odbl/1-0/\n\n";
            if(res){
                auto p=static_cast<const char*>(LockResource(LoadResource(module,res)));
                if(p)for(DWORD i=0;i<SizeofResource(module,res);i++)credits.push_back(p[i]);
            }
            MessageBoxW(settings.window,credits.c_str(),config.tr(L"About NORAD@home"),MB_OK);
        }else if(cmd==Hide){
            if(hidden)showHud();
            else {hidden=true;citation.watch(hud,false);widget.reset();KillTimer(host,Marquee);cancelReveal();if(hud)ShowWindow(hud,SW_HIDE);}
        }else if(cmd==Hold){
            model.layout.held=!model.layout.held;
            model.layout.settle(GetTickCount64());draw();
        }else if(cmd==Next)update(false,true);
        else if(cmd>=CornerFirst&&cmd<CornerFirst+4){
            config.corner=cmd-CornerFirst;
            change();if(settings.window)settings.build();
        }
    }
};
static LRESULT CALLBACK hudProc(HWND w,UINT m,WPARAM wp,LPARAM lp){
    auto app=reinterpret_cast<App*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(!app)return DefWindowProcW(w,m,wp,lp);
    HWND host=app->host;
    switch(m){
    case WM_WINDOWPOSCHANGING:{
        auto pos=reinterpret_cast<WINDOWPOS*>(lp);
        pos->flags|=SWP_NOACTIVATE;
        if(!(pos->flags&SWP_NOZORDER))pos->hwndInsertAfter=HWND_BOTTOM;
        break;
    }
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_NCHITTEST:return HTTRANSPARENT;
    case WM_TIMER:
        if(wp==1 && app->citation.watching && !app->hidden && !app->monitor.window &&
           !app->saver.window && !app->widget.showing){
            bool settled=!app->transition && app->pendingParts.empty() && !app->rollingRows;
            if(app->citation.poll(w,app->screen,settled))app->present();
        }
        return 0;
    case WM_CLOSE:PostMessageW(host,WM_CLOSE,0,0);return 0;
    case WM_NCDESTROY:
        app->citation.watch(w,false);
        RemovePropW(w,frameProperty);
        if(app->hud==w)app->hud=nullptr;
        break;
    }
    return DefWindowProcW(w,m,wp,lp);
}
static LRESULT CALLBACK hostProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    auto app=reinterpret_cast<App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE){
        app=reinterpret_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        app->host=hwnd;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,LONG_PTR(app));
    }
    if(!app)return DefWindowProcW(hwnd,msg,wp,lp);
    auto& a=*app;
    if(a.mode==SaverCommand::Tray && msg==taskbarCreated){a.addIcon();a.place();a.draw();return 0;}
    switch(msg){
    case WM_TIMER:
        if(wp==OneSecond){
            if(a.mode==SaverCommand::Configure && !a.saver.window){
                if(a.ready(a.cityTask))a.settings.found(a.cityTask.get());
                return 0;
            }
            if(a.mode==SaverCommand::Tray){
                a.pollPackets();
                if(!a.icon)a.addIcon();
                if(!a.hud)a.place();
            }
            if(a.mapping() && IsIconic(a.monitor.window) && !a.settings.window)return 0;
            a.web();
            if(a.mapping() && !a.monitor.readings){a.update();return 0;}
            // The clock row keeps ticking even when the desktop has no readings.
            if(!a.hidden && a.config.anyReading())a.worker.request(a.activeView(),a.displayId);
            else if(a.saver.window)a.saver.update(a.model,a.config.saverView());
        }else if(wp==SaveSoon)a.save();
        else if(wp==Fade)a.frame();
        else if(wp==Reveal)a.reveal();
        else if(wp==Marquee && !a.hidden && !a.saver.window && !a.transition &&
                (a.screen.scrollTitles(GetTickCount64()) || !a.screen.motion.tracks.empty()))a.present();
        return 0;
    case WM_SETTINGCHANGE:case WM_DISPLAYCHANGE:case WM_DPICHANGED:
        if(a.hud&&!a.placing){
            a.place();a.draw();
            if(msg==WM_DISPLAYCHANGE && !a.hidden && a.config.on(SystemInfo))
                a.worker.request(a.activeView(),a.displayId,true);
        }
        return 0;
    case WM_POWERBROADCAST:
        if(wp==PBT_APMRESUMEAUTOMATIC){a.model.layout.settle(GetTickCount64());a.place();}
        return TRUE;
    case widgetMapReady:{
        if(!wp){a.widget.reset();a.draw();return 0;}
        if(!a.widget.take() || !a.widget.showing || a.hidden || a.saver.window || !a.screen.pixels)return 0;
        auto& image=a.widget.image;
        if(image.width!=a.screen.grid.width() || image.height!=a.screen.grid.height() ||
           image.pixels.size()!=a.screen.pixelCount())return 0;
        std::copy(image.pixels.begin(),image.pixels.end(),a.screen.pixels);
        a.present(true);return 0;
    }
    case sampled:a.update(true);return 0;
    case trayEvent:
        if(LOWORD(lp)==(a.modernTray?WM_CONTEXTMENU:WM_RBUTTONUP))a.menu();
        else if(LOWORD(lp)==NIN_SELECT||LOWORD(lp)==NIN_KEYSELECT||(!a.modernTray&&LOWORD(lp)==WM_LBUTTONUP))
            PostMessageW(hwnd,menuEvent,a.config.windowed?OpenMap:SettingsItem,0);
        return 0;
    case saverRequest:
        if(a.mode!=SaverCommand::Tray)return 0;
        if(wp==SaverCommand::Run){
            a.startSaver();return LRESULT(a.saver.window);
        }
        if(wp==SaverCommand::Configure){
            a.settings.open(hwnd,a.config);
            if(a.settings.window){a.settings.tab=Settings::SaverPage;a.settings.build();}
            return LRESULT(a.settings.window);
        }
        return 0;
    case exitSaverMsg:
        if(a.mode==SaverCommand::Run)DestroyWindow(hwnd);
        else a.endSaver();
        return 0;
    case mapEvent:
        if(!a.monitor.window)return 0;
        switch(wp){
        case MapQuit:DestroyWindow(hwnd);break;
        case CloseMap:a.closeMap();break;
        case MapWidget:
            if(a.config.windowed){
                a.config.windowed=false;
                a.change();
                if(a.settings.window)a.settings.build();
            }else{
                // The tray can open a temporary map even from a hidden widget.
                a.beforeMapHidden=false;
                a.closeMap();
            }
            break;
        case MapSaver:a.startSaver();break;
        case MapSettings:a.settings.open(hwnd,a.config);break;
        case SaveWindow:a.rememberMapSize();break;
        case RefreshMap:
            a.rememberMapSize();
            if(a.readingWindow())a.worker.request(a.activeView(),a.displayId);
            if(a.mapping()){a.web();a.update();}
            break;
        case RedrawMap:
            if(a.readingWindow())a.update();
            else if(a.mapping())a.draw();
            break;
        case ChangeAge:
            a.config.windowMinutes=std::clamp(int(lp),5,maxReportMinutes);
            a.dirty=true;SetTimer(hwnd,SaveSoon,400,nullptr);
            if(a.mapping())a.draw();
            break;
        case ChangeDensity:
            a.config.windowDensity=std::clamp(int(lp),10,maxDensity);
            a.dirty=true;SetTimer(hwnd,SaveSoon,400,nullptr);
            if(a.readingWindow())a.update();
            else if(a.mapping())a.draw();
            break;
        case ToggleTopography:case ToggleWaterways:
            if(wp==ToggleTopography)a.config.topography=!a.config.topography;
            else a.config.waterways=!a.config.waterways;
            a.change();
            break;
        case ToggleAlerts:case TogglePriority:case ToggleSounds:case ToggleAll:
        case ChangeReading:case ChangeMode:case ToggleGroup:
            if(wp==ToggleAlerts)a.config.alertsOnly=!a.config.alertsOnly;
            else if(wp==TogglePriority)a.config.priority=!a.config.priority;
            else if(wp==ToggleSounds){
                a.config.tones=!a.config.tones;
                if(a.config.tones)sound(0);
            }else if(wp==ToggleAll){
                a.config.setAllReadings(!a.config.anyReading());
                if(!a.readingWindow())a.config.topography=a.config.waterways=a.config.anyReading();
                a.monitor.focus=Count;a.monitor.manual.setSelection();
            }else if(wp==ToggleGroup && lp>AllMode && lp<ModeCount){
                a.monitor.toggleGroup(a.config,Mode(lp));
            }else if(wp==ChangeMode && lp>=0 && lp<ModeCount){
                a.config.selectMode(Mode(lp));a.monitor.focus=Count;a.monitor.manual.setSelection();
            }else if(wp==ChangeReading && lp>=0 && lp<ReadingEnd && lp!=Count && lp!=EndMetric &&
                     (a.monitor.readings || MapWindow::supports(Metric(lp)))){
                auto id=Metric(lp);
                a.config.setReading(id,!a.config.readingOn(id));
            }else break;
            a.change();
            if(a.settings.window)a.settings.build();
            break;
        }
        return 0;
    case menuEvent:
        if(wp==OpenMap)a.openMap();
        else if(wp==StartSaver)a.startSaver();
        else if(wp==SettingsItem)a.settings.open(hwnd,a.config);
        return 0;
    case openSettings:
        a.endSaver();
        if(wp==OpenMap || (!wp && a.config.windowed))a.openMap();
        else{
            if(!a.mapping() && !a.config.windowed)a.showHud();
            a.settings.open(hwnd,a.config);
        }
        return 0;
    case changedMsg:
        // Editing an inactive screen saver should not reload the map or widget.
        if(wp){a.dirty=true;SetTimer(hwnd,SaveSoon,400,nullptr);}
        else a.change();
        if(a.config.tones)sound(0);
        return 0;
    case testSaverMsg:a.startSaver();return 0;
    case previewMsg:if(a.mode==SaverCommand::Tray)a.preview(Metric(wp));return 0;
    case shuffleMsg:a.model.shuffleOnce(a.config.active());a.draw(true);return 0;
    case searchMsg:
        if(!a.cityTask.valid())
            a.cityTask=std::async(std::launch::async,searchPlaces,a.settings.lookup.query,a.config.language);
        return 0;
    case WM_ENDSESSION:if(wp)a.save();return 0;
    case WM_DESTROY:
        a.save();
        if(a.icon)Shell_NotifyIconW(NIM_DELETE,&a.tray);
        if(a.settings.window)DestroyWindow(a.settings.window);
        a.monitor.close();a.widget.reset();a.saver.close(a.model);
        if(a.hud)DestroyWindow(a.hud);
        PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

// Reuse the tray's live model on the same desktop only for this portable folder.
// Windows can also run a saver on a separate desktop with no tray process.
static bool useTray(const SaverCommand& command,const wstring& self){
    auto tray=FindWindowW(hostName,L"NORAD@home tray");
    DWORD pid=0;
    if(!tray || !GetWindowThreadProcessId(tray,&pid))return false;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
    if(!process)return false;
    wchar_t path[32768]{};DWORD size=DWORD(std::size(path));
    bool matched=QueryFullProcessImageNameW(process,0,path,&size)!=0;
    wstring folder=self.substr(0,self.find_last_of(L"\\/")+1);
    if(!matched || _wcsnicmp(path,folder.c_str(),folder.size()) || wcspbrk(path+folder.size(),L"\\/")){
        CloseHandle(process);return false;
    }
    AllowSetForegroundWindow(pid);
    DWORD_PTR reply=0;
    auto ok=SendMessageTimeoutW(tray,saverRequest,command.mode,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,3000,&reply);
    auto window=reinterpret_cast<HWND>(reply);
    // Control Panel waits for the .scr process, even when the widget hosts the view.
    DWORD owner=0;
    while(ok && window && GetWindowThreadProcessId(window,&owner) && owner==pid &&
          WaitForSingleObject(process,120)==WAIT_TIMEOUT){}
    CloseHandle(process);
    return ok && window;
}

static int run(HINSTANCE module,const SaverCommand& command,const wchar_t* args,const wchar_t* modulePath){
    if(command.mode==SaverCommand::Preview)return runPreview(module,command.parent);
    App a;
    a.mode=command.mode;
    const bool tray=a.mode==SaverCommand::Tray;
    const bool configure=a.mode==SaverCommand::Configure;
    if(tray){
        a.setup=SaverSetup::beside(modulePath);
        a.settings.startup=StartupShortcut::currentUser();
    }
    auto local=settingsPath(true);
    if(!local.empty())a.flightLedger=local.substr(0,local.find_last_of(L"\\/")+1)+L"norad-at-home.flight-budget";
    a.monitor.flightLedger=a.flightLedger;
    a.path=restorePreferences(settingsPath(false),local,a.config);
    if(!local.empty()){
        auto prefix=local.substr(0,local.find_last_of(L'.'));
        a.weatherPath=prefix+L".weather.json";
        a.orbitPath=prefix+L".satellites.csv";
    }
    if(tray)taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{};wc.hInstance=module;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpszClassName=tray?hostName:L"NORAD@home.SaverHost";wc.lpfnWndProc=hostProc;
    if(!RegisterClassW(&wc))return 1;
    if(!CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,tray?L"NORAD@home tray":L"",
                        WS_POPUP,0,0,0,0,nullptr,nullptr,module,&a))return 1;
    if(configure){
        a.settings.open(a.host,a.config,true,command.parent);
        if(!a.settings.window)return 1;
        a.settings.tab=Settings::SaverPage;
        a.settings.build();
    }else{
        const auto active=tray?a.config.active():a.config.saverView();
        if(tray){
            wc.lpszClassName=hudName;wc.lpfnWndProc=hudProc;
            if(!RegisterClassW(&wc))return 1;
            if(wcsstr(args,L"--marine") && active.on(Marine))a.model.showMarine(GetTickCount64());
            else if(wcsstr(args,L"--satellites") && active.on(Satellites))a.model.showSatellites(GetTickCount64());
            else if(active.mode==TrafficMode && active.on(Aircraft))a.model.showAircraft(GetTickCount64());
            a.place();
            if(!a.hud)return 1;
            a.addIcon();
        }else{
            auto list=screens();
            if(list.empty())return 1;
            auto target=list.front();
            for(const auto& item:list)if(item.id==active.monitor)target=item;
            a.displayId=target.id;
            a.workArea=target.work;
            if(!a.saver.open(a.host,a.workArea,a.model,false,active.saverStyle()))return 1;
            BOOL motion=TRUE;
            SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&motion,0);
            a.saver.liveMotion=motion && active.animate;
        }
        a.activeMask=active.mask;a.activeMusic=active.nowPlaying;a.activeMode=active.mode;
        a.worker.start(a.host);
        a.wasWindowed=a.config.windowed;
        if(!tray || (!a.config.windowed && !wcsstr(args,L"--map")) || !a.openMap()){
            a.worker.request(active,a.displayId);
            a.web(true);a.draw();
        }
        if(tray && (wcsstr(args,L"--settings")||!a.icon))a.settings.open(a.host,a.config);
    }
    SetTimer(a.host,OneSecond,1000,nullptr);
    if(tray)update::restarted(args);
    MSG msg{};
    while((!configure || a.settings.window) && GetMessageW(&msg,nullptr,0,0)>0){
        if(msg.message==WM_KEYDOWN && a.settings.readingList && IsChild(a.settings.readingList,msg.hwnd)){
            auto key=msg.wParam;
            if(key==VK_PRIOR || key==VK_NEXT || key==VK_HOME || key==VK_END){
                int move=key==VK_PRIOR?SB_PAGEUP:key==VK_NEXT?SB_PAGEDOWN:key==VK_HOME?SB_TOP:SB_BOTTOM;
                SendMessageW(a.settings.readingList,WM_VSCROLL,move,0);
                continue;
            }
        }
        if(a.packetWindow && IsDialogMessageW(a.packetWindow,&msg))continue;
        if(a.settings.window&&IsDialogMessageW(a.settings.window,&msg))continue;
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    if(IsWindow(a.host))DestroyWindow(a.host);
    return 0;
}
}
int WINAPI wWinMain(HINSTANCE module,HINSTANCE,LPWSTR args,int){
    wchar_t modulePath[32768]{};
    DWORD n=GetModuleFileNameW(nullptr,modulePath,DWORD(std::size(modulePath)));
    if(!n || n>=std::size(modulePath))return 1;
    hud::SaverCommand command;
    if(n>=4 && !_wcsicmp(modulePath+n-4,L".scr")){
        command=hud::SaverCommand::parse(args);
        if(command.mode==hud::SaverCommand::Invalid)return 1;
        if(command.mode!=hud::SaverCommand::Preview && hud::useTray(command,modulePath))return 0;
    }
    const bool tray=command.mode==hud::SaverCommand::Tray;
    if(tray && !wcscmp(args,L"--quit")){
        // Graceful local upgrade. Let the tray host save pending changes.
        auto tray=FindWindowW(hud::hostName,L"NORAD@home tray");
        if(!tray)return 0;
        DWORD pid=0;GetWindowThreadProcessId(tray,&pid);
        auto process=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if(!process)return 1;
        wchar_t path[32768]{},self[32768]{};DWORD size=DWORD(std::size(path));
        bool ok=GetModuleFileNameW(nullptr,self,DWORD(std::size(self))) &&
                QueryFullProcessImageNameW(process,0,path,&size) &&
                !_wcsicmp(path,self) && PostMessageW(tray,WM_CLOSE,0,0) &&
                WaitForSingleObject(process,60000)==WAIT_OBJECT_0;
        CloseHandle(process);
        return ok?0:1;
    }
    HANDLE single=tray?CreateMutexW(nullptr,FALSE,L"Local\\norad-at-home.Windshield.v1"):nullptr;
    if(single&&GetLastError()==ERROR_ALREADY_EXISTS){
        if(HWND other=FindWindowW(hud::hostName,nullptr);other && !wcsstr(args,L"--startup")){
            DWORD pid=0;GetWindowThreadProcessId(other,&pid);AllowSetForegroundWindow(pid);
            PostMessageW(other,hud::openSettings,wcsstr(args,L"--map")?hud::OpenMap:
                         wcsstr(args,L"--settings")?hud::SettingsItem:0u,0);
        }
        CloseHandle(single);return 0;
    }
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_BAR_CLASSES|ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token{};
    if(Gdiplus::GdiplusStartup(&token,&in,nullptr)!=Gdiplus::Ok)return 1;
    int code=hud::run(module,command,args,modulePath);
    Gdiplus::GdiplusShutdown(token);
    if(single)CloseHandle(single);
    return hud::update::finish(code);
}
