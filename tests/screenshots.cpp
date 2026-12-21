// Render only the HUD's own surfaces. No desktop pixels or user settings are read.
#include "hud.hpp"
#include "screensaver.hpp"
#include "instruments.hpp"
#include "crew-orbits.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <iostream>

using namespace hud;
namespace {
CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
bool capture(Settings& s,const wchar_t* file){
    // Combo boxes skip their selected text in WM_PRINT on a hidden parent.
    // Let the controls paint while keeping this test window off the desktop.
    if(!IsWindowVisible(s.window)){
        BOOL cloak=TRUE;
        if(FAILED(DwmSetWindowAttribute(s.window,DWMWA_CLOAK,&cloak,sizeof(cloak))))return false;
        if(!SetWindowPos(s.window,nullptr,0,0,0,0,SWP_NOACTIVATE|SWP_NOZORDER|
                         SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW))return false;
    }
    RECT bounds{};
    GetClientRect(s.window,&bounds);
    HDC client=GetDC(s.window);
    HDC dc=CreateCompatibleDC(client);
    HBITMAP bitmap=CreateCompatibleBitmap(client,bounds.right,bounds.bottom);
    auto old=SelectObject(dc,bitmap);
    // WM_PRINT positions its child windows relative to the non-client origin.
    RECT frame{};
    POINT origin{};
    GetWindowRect(s.window,&frame);
    ClientToScreen(s.window,&origin);
    RECT background=bounds;
    FillRect(dc,&background,s.background);
    SetViewportOrgEx(dc,frame.left-origin.x,frame.top-origin.y,nullptr);
    SendMessageW(s.window,WM_PRINT,WPARAM(dc),PRF_ERASEBKGND|PRF_CLIENT|PRF_CHILDREN);
    SelectObject(dc,old);
    bool ok;
    {
        Gdiplus::Bitmap image(bitmap,nullptr);
        ok=image.Save(file,&png,nullptr)==Gdiplus::Ok;
    }
    DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(s.window,client);
    return ok;
}
bool captureHud(const Model& model,const Config& c,const wchar_t* file){
    Surface hud;
    if(!hud.resize(Grid{320*c.scale/100,c.columns,c.rows,c.corner}))return false;
    hud.render(model,c);
    int w=hud.grid.width(),h=hud.grid.visibleHeight();
    Gdiplus::Bitmap overlay(w,h,w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(hud.pixels));
    Gdiplus::Bitmap image(w,h,PixelFormat32bppRGB);
    {
        Gdiplus::Graphics g(&image);
        // A neutral backdrop makes the transparent pixels legible in light or dark README themes.
        g.Clear(Gdiplus::Color(16,23,33));
        g.DrawImage(&overlay,0,0,w,h);
    }
    return image.Save(file,&png,nullptr)==Gdiplus::Ok;
}
// Synthetic sky and system readings, independent of the user's city or PC.
bool captureSatellites(){
    Config c;
    c.mask&=~(bit(Clock)|bit(LocalDate)|bit(Uptime));
    Model m;
    auto& l=m.layout;
    l.focus=Satellites;l.side={Ram,Gpu,Rx,Tx};l.meter=Cpu;l.graph=Cpu;
    m.sample[Cpu].shortName=L"CPU";m.sample[Cpu].unit=L"%";
    m.sample[Cpu].value=38;m.sample[Cpu].digits=L"38";m.sample[Cpu].percent=true;
    m.history[Cpu]={23,28,19,42,44,58,45,30,25,33,35,72,64,68,43,27,30,40,38,32,18,17,20,33,55,44,42,48,40,38};
    m.sample[Ram].sideTitle=L"MEMORY";m.sample[Ram].sideValue=L"42";m.sample[Ram].sideUnit=L"%";
    m.sample[Gpu].sideTitle=L"GPU LOAD";m.sample[Gpu].sideValue=L"16";m.sample[Gpu].sideUnit=L"%";
    traffic(m.sample[Rx],2730000,true);traffic(m.sample[Tx],81600,false);
    c.hideStarlink=true;
    m.satellites.sky={c.place,{
        {L"EOS-08",1,298,16,82},{L"SEDNA-2",2,311,96,73},
        {L"GNOMES-3",3,326,224,79},{L"FLOCK 4H-24",4,337,44,59},
        {L"ICEYE-X4",5,351,295,70},{L"KUIPER-00134",6,360,168,61},
        {L"FLOCK 4Q-16",7,365,344,65},{L"IRIDIUM 106",8,498,243,55},
        {L"LANDSAT 8",9,542,131,51},{L"ONEWEB-0621",10,953,311,48}
    },utcSeconds(),false,true};
    m.satellites.index=3;
    return captureHud(m,c,L"docs/satellites.png");
}
bool captureCooling(Model example,const Config& c){
    // Use illustrative values even on a machine without thermal sensors.
    example.showSong=false;example.showCooling=true;example.strip={};
    example.layout.bands=false;example.coolingStep=0;
    example.sample.cooling.temps={{L"CPU",54,Sensor::Celsius,Sensor::cpuWarning},
                                  {L"GPU",47,Sensor::Celsius,Sensor::gpuWarning()}};
    example.sample.cooling.fans={{L"GPU FAN",1230,Sensor::RPM}};
    if(!captureHud(example,c,L"docs/cooling.png"))return false;
    example.sample.cooling.temps.front().value=94;
    Config alert=c;alert.fahrenheit=true;
    return captureHud(example,alert,L"docs/heat-warning.png");
}
bool captureStacks(){
    Config c;c.columns=c.rows=2;c.fahrenheit=true;c.launchRadius=750;
    Model m;
    auto& l=m.layout;
    l.grid=Grid{400,2,2};l.focus=Cpu;l.sources={Cpu,Weather,Weekly,Ram};
    auto& cpu=m.sample[Cpu];
    cpu.title=L"CPU LOAD";cpu.unit=L"%";cpu.digits=L"24";
    cpu.value=24;cpu.percent=true;cpu.detail=L"30s PEAK";cpu.note=L"47%";
    m.history[Cpu]={12,34,47,16,24,21,24};
    auto& ram=m.sample[Ram];
    ram.title=L"MEMORY";ram.unit=L"%";ram.digits=L"42";
    ram.value=42;ram.percent=true;ram.capacityGiB=32;ram.detail=L"USED";ram.note=L"13.4 / 32.0 GiB";
    WeatherData w;w.temp=17;w.low=10;w.high=19;w.rain=0;w.sky=L"CLEAR";w.fetched=utcSeconds();
    for(int d=0;d<7;++d){
        ForecastDay row;row.date={2026,12,0,WORD(16+d),0,0,0,0};
        row.high=19-d;row.low=10-d;row.rain=d*10;row.code=d<4?d:61;
        w.days.push_back(row);
    }
    applyWeather(m.sample,w,c,w.fetched);
    c.mask&=~bit(Adapter); // Keep the time, launch, music and cooling strips in this example.
    m.sample.cooling.temps={{L"CPU",54,Sensor::Celsius,Sensor::cpuWarning},
                            {L"GPU",47,Sensor::Celsius,Sensor::gpuWarning()}};
    m.sample.cooling.fans={{L"GPU FAN",1230,Sensor::RPM}};
    m.sample.song={L"Neon Overpass",L"Midnight Signal",93,264,.36f};
    m.songSince=GetTickCount64();
    m.levels={.02f,.13f,.46f,.25f,.08f,.62f,.87f,.45f,.39f,.08f,.02f,.09f};
    m.strip={L"demo",L"JAXA",L"H3  /  Demo flight",L"Tanegashima  ·  650 MI",
             L"DEC 17  19:42",L"T−03:14:12",L"01/03   GO",false};
    m.arrange(c);
    if(!captureHud(m,c,L"docs/stacks.png"))return false;
    l.rng.seed(11);
    if(!l.moveStrip())return false;
    std::swap(l.order[0],l.order[1]);
    l.reversed[2]=true;
    m.sample.cooling.temps.front().value=94;
    m.arrange(c);
    return captureHud(m,c,L"docs/stacks-alert.png");
}
bool captureAdapter(Model example,Config config){
    config.publicIp=true;
    // Only use documentation addresses, even when the capture PC is online.
    example.strip={};example.showSong=false;example.showCooling=false;
    example.showNetwork=true;example.layout.bands=false;
    example.sample.adapter={L"Ethernet",L"192.168.1.42",L"2.5 Gbps",L"203.0.113.27"};
    return captureHud(example,config,L"docs/network.png");
}
bool captureMusic(Model& m,const Config& config){
    // Never use the PC's actual listening history in documentation.
    m.showSong=true;
    m.songSince=GetTickCount64();
    m.sample.song={L"Neon Overpass",L"Midnight Signal",93,264,.36f};
    m.levels={.02f,.13f,.46f,.25f,.08f,.62f,.87f,.39f,.08f,.02f,.19f,.36f};
    bool ok=captureHud(m,config,L"docs/now-playing.png");
    m.showSong=false;m.sample.song={};m.levels.clear();
    return ok;
}
void sampleAircraft(Model& m,const Config& config){
    // Synthetic snapshot keeps aircraft identifiers and the layout reproducible.
    AircraftFeed sample;
    sample.ok=true;
    sample.planes={{L"ANA242",6.4,51,58,12475,318,1152},{L"JAL516",9.4,238,325,8900,282,-832},{L"SKY108",11.7,340,252},
        {L"JJP431",13.6,126,150},{L"ADO28",15.2,293,35},{L"ANA81",17,28,332},
        {L"JAL37",18.6,216,217},{L"SFJ21",20.2,81,72},{L"APJ315",21.6,167,112},{L"UAL875",23.4,290,107}};
    m.air.select(config.place);
    m.air.accept(std::move(sample),config.place,GetTickCount64());
}
bool captureFlightGrid(Model& m,const Config& config){
    sampleAircraft(m,config);
    m.showAircraft(GetTickCount64());
    m.layout.flip=false;m.layout.bands=false;m.layout.meter=Cpu;
    m.arrange(config);
    return captureHud(m,config,L"docs/flight-grid.png");
}
// Examples use invented notices, AIS reports and radio messages. Never capture live traffic.
bool captureTrafficAndRadio(){
    Config c;c.selectMode(TrafficMode);c.place={L"Murrieta",33.55,-117.21};
    auto save=[&](Metric id,Instrument& v,const wchar_t* file){
        Model m;m.viewUtc=v.stamp;m.layout.grid=Grid{400,1,1};m.layout.focus=id;
        m.sample.extraViews={id};m.instruments[id]=v;m.arrange(c);
        return captureHud(m,c,file);
    };
    const Tick now=unixBase+1797433951;
    Instrument zones;zones.kind=Instrument::Map;zones.stamp=now;
    auto zone=[&](const wchar_t* name,double miles,double bearing,double radius,bool active){
        auto area=std::make_shared<FlightArea>();
        area->id=L"6/000"+std::to_wstring(zones.points.size()+1);
        area->altitude=L"SFC–8500";
        area->windows.push_back({active?now-3600:now+1800,now+6800});
        auto& ring=area->outlines.emplace_back();
        for(int i=0;i<=36;i++)ring.push_back({float(miles*sin(bearing*deg)+radius*cos(10*i*deg)),
                                              float(miles*cos(bearing*deg)+radius*sin(10*i*deg))});
        Contact p;p.name=name;p.subtitle=L"HAZARDS";p.restriction=area;p.miles=miles;p.bearing=bearing;
        zones.points.push_back(p);
    };
    zone(L"DEMO RIDGE",68,48,24,true);
    zone(L"SAMPLE BASIN",92,312,17,false);
    zone(L"DEMO VALLEY",121,115,27,false);
    zone(L"SAMPLE PEAK",140,14,15,true);
    zone(L"DEMO RANGE",176,67,14,false);
    updateRestrictions(zones,now);
    if(!save(FlightRestrictions,zones,L"docs/flight-restrictions.png"))return false;

    c.place={L"Miami",25.76,-80.19};
    {
        Model m;m.viewUtc=now;m.layout.grid=Grid{400,1,1};
        MarineFeed ships;ships.ok=true;
        auto sample=[&](unsigned id,const wchar_t* name,int type,double miles,double bearing,double course){
            Vessel v;v.mmsi=id;v.call=name;v.type=type;v.miles=miles;v.bearing=bearing;
            v.track=course;v.speed=16.5;v.length=type==60?299:110;ships.include(v);
        };
        sample(308457000,L"OCEAN AURORA",60,11,61,160);
        sample(123000001,L"TIDAL",80,23,122,28);
        sample(123000002,L"BLUE STAR",70,34,171,94);
        m.marine.select(c.place,false);m.marine.accept(std::move(ships),c.place,GetTickCount64());
        m.showMarine(GetTickCount64());m.arrange(c);
        if(!captureHud(m,c,L"docs/cruise-ships.png"))return false;
    }

    c.selectMode(RadioMode);c.place={L"Murrieta",33.55,-117.21};
    auto v=aprsPositions("TEST-7>APRS:!3342.00N/11705.40W>278/021Field team checking in from the north ridge. Clear skies and light winds. Next report at 21:00.\n"
                    "TEST-8>APRS:!3320.00N/11721.30W-Remote weather station. Temperature 18 C.\n"
                    "TEST-9>APRS:!3340.00N/11742.30W>123/018\n"
                    "TEST-2>APRS:!3331.50N/11710.90W>270/013\n",c,now);
    auto it=std::find_if(v.points.begin(),v.points.end(),[](auto& pt){return pt.name==L"TEST-7";});
    if(it==v.points.end())return false;
    std::iter_swap(v.points.begin(),it);v.stamp=now;
    return save(Aprs,v,L"docs/aprs-message.png");
}
bool captureLockedBars(){
    Config c;
    c.setAllReadings(false);c.fahrenheit=false;
    c.mask=bit(Weather)|bit(Audio)|bit(Cpu)|bit(Ram)|bit(Rx)|bit(Tx);
    c.meter=c.graph=true;
    c.enabled.set(Antipode);c.locks.set(Antipode);c.locks.set(Audio);c.locks.set(Weather);
    Model m;Sample sample;
    m.layout.grid=Grid{400,1,1};
    for(auto id:{Audio,Cpu,Ram}){
        auto& r=sample[id];r.value=id==Cpu?23:id==Ram?45:62;r.unit=r.sideUnit=L"%";r.percent=true;
        r.digits=r.sideValue=std::to_wstring(int(r.value));
        r.shortName=id==Audio?L"VOL":id==Cpu?L"CPU":L"RAM";r.sideTitle=r.title=names[id];
    }
    traffic(sample[Rx],752000,true);traffic(sample[Tx],54000,false);
    WeatherData wx;wx.temp=18;wx.low=10;wx.high=20;wx.rain=5;wx.sky=L"CLEAR";wx.fetched=utcSeconds();
    applyWeather(sample,wx,c,wx.fetched);
    auto& v=m.instruments[Antipode];v.headline=L"12437";v.unit=L"MI";v.caption=L"ANTIPODE";
    v.add(L"LAT",L"-35.6762°");v.add(L"LON",L"-40.3497°");
    m.update(c,sample,5000);
    return captureHud(m,c,L"docs/locked-bars.png");
}
bool captureMarine(){
    // Synthetic reports only. Never save identities from a live harbor feed.
    Config c;
    c.place={L"Long Beach",33.767,-118.193};
    Model m;
    m.layout.meter=Cpu;m.layout.graph=Cpu;
    m.sample[Cpu].shortName=L"CPU";m.sample[Cpu].unit=L"%";
    m.sample[Cpu].value=38;m.sample[Cpu].digits=L"38";m.sample[Cpu].percent=true;
    m.history[Cpu]={23,28,19,42,44,58,45,30,25,33,35,72,64,68,43,27,30,40,38,32,18,17,20,33,55,44,42,48,40,38};
    MarineFeed feed;
    feed.ok=true;
    feed.nearest={
        {1,L"WEST PIER",2.4,228,105,6.1,104,32,52},
        {2,L"KELP",4.8,140,255,8.4,254,17,36},
        {3,L"DAYBREAK",6.9,184,346,11.0,346,55,60},
        {4,L"PACIFIC DAWN",8.3,222,138,14.2,136,218,70},
        {5,L"ORCHID",9.5,126,115,9.3,116,82,30},
        {6,L"BAY RUNNER",10.5,156,324,16.1,324,34,40},
        {7,L"ASTRA",12.4,194,165,10.3,165,196,80},
        {8,L"TRIDENT",13.2,246,120,12.3,120,141,70},
        {9,L"BLUE HOUR",14.3,135,314,7.8,310,14,37},
        {10,L"SUNSET",14.8,172,190,13.2,190,88,70}
    };
    auto now=GetTickCount64();
    m.marine.select(c.place,false);
    m.marine.accept(std::move(feed),c.place,now);
    m.marine.index=3;
    m.showMarine(now);
    m.arrange(c,now);
    if(!captureHud(m,c,L"docs/marine.png"))return false;

    // Two maps, no horizontal strips and no second row of instruments.
    c.selectMode(TrafficMode);
    c=c.active();
    c.columns=c.rows=2;
    sampleAircraft(m,c);
    m.layout.rng.seed(43);
    m.layout.grid=Grid{400,2,2};
    m.layout.meter=m.layout.graph=Count;
    m.layout.flip=true;
    m.arrange(c,now);
    return captureHud(m,c,L"docs/compact-traffic.png");
}
bool captureWideRow(){
    Config c;c.selectMode(SpaceMode);c.columns=4;c.rows=1;
    Model m;auto& l=m.layout;
    m.viewUtc=parseLaunchTime(L"2026-12-16T15:14:08Z");
    l.grid=Grid{400,4,1,0};l.rng.seed(42);
    ephemeris(m.instruments,c.place,m.viewUtc);
    l.focus=Moon;l.sources={Moon,Sun,Planets,Daylight};
    for(auto& [id,view]:m.instruments)if(!view.empty()){
        if(!view.stamp)view.stamp=m.viewUtc;
        m.sample.extraViews.push_back(id);
    }
    m.arrange(c,GetTickCount64());
    if(!captureHud(m,c,L"docs/row-no-bars.png"))return false;
    m.strip={L"demo",L"SpaceX",L"Falcon 9  /  Demo flight",L"Vandenberg  ·  126 MI",L"DEC 16  16:32",L"T−01:17:52",L"01/03   GO"};
    c.nowPlaying=true;
    m.sample.song={L"Example track",L"Artist",34,227,.4f};
    m.arrange(c,GetTickCount64());
    if(l.grid.stacks.before[0][0]==l.grid.stacks.before[1][0])l.moveStrip();
    return captureHud(m,c,L"docs/row-mixed.png");
}
bool captureEnergy(){
    Config c;c.selectMode(InfrastructureMode);c.place={L"Los Angeles",34.052,-118.243};
    auto utc=parseLaunchTime(L"2026-12-16T20:10:00Z");
    auto cards=getViews(PowerGrid,c,utc,[](const wchar_t*,const wstring& path)->string{
        if(path.find(L"fuelsource.csv")!=wstring::npos)
            return "12:10,10120,2785,714,251,163,317,0,2248,4873,1784,320,3215,0\n";
        return {};
    });
    EnergyMeter meter;
    int gpu[]{25,28,32,29,32,47,68,82,71,45,40,37,43,39,34,30,
              32,34,35,44,60,92,99,117,109,89,73,58,54,62,67,71};
    for(unsigned i=0;i<std::size(gpu);++i)
        meter.update(cards,c,utc-64+2*i,19.6+gpu[i]*.32,gpu[i]+.3);
    for(auto id:{PcPower,GenerationMix}){
        Model single;single.viewUtc=utc;
        single.layout.grid=Grid{400,1,1};single.layout.focus=id;
        single.instruments.emplace(id,cards.at(id));
        single.instruments.at(id).stamp=utc;single.sample.extraViews={id};
        single.arrange(c);
        if(!captureHud(single,c,id==PcPower?L"docs/energy.png":L"docs/generation.png"))return false;
    }
    return true;
}
bool captureTracking(){
    Config c;c.selectMode(SpaceMode);c.columns=2;
    c.place={L"Tokyo",35.6895,139.6917};
    OrbitCatalog catalog;
    if(catalog.load(stationElements)!=2)return false;
    Model m;
    m.viewUtc=parseLaunchTime(L"2026-12-16T15:00:00Z");
    m.layout.grid=Grid{400,2,1};
    m.satellites.sky=catalog.predict(c.place,m.viewUtc,c.hideStarlink,c.hideNorad);
    m.instruments[CrewStations]=followStation(m.satellites.sky,m.viewUtc);
    m.instruments[StarChart]=starChart(c.place,m.viewUtc);
    m.layout.focus=CrewStations;
    m.layout.sources=m.sample.extraViews={CrewStations,StarChart};
    m.arrange(c);
    if(!captureHud(m,c,L"docs/stations-and-stars.png"))return false;
    c.columns=1;
    for(auto id:{CrewStations,StarChart}){
        Model single;
        single.layout.grid=Grid{400,1,1};
        single.layout.focus=id;
        single.viewUtc=m.viewUtc;
        single.instruments.emplace(id,m.instruments.at(id));
        single.sample.extraViews={id};
        single.arrange(c);
        if(!captureHud(single,c,id==CrewStations?L"docs/space-stations.png":L"docs/star-chart.png"))return false;
    }
    return true;
}
// Entirely synthetic screen. No window capture, network or user settings.
bool captureSaver(size_t style=Skin::Default){
    Config c;c.setAllReadings(true);c.fahrenheit=false;c.useUtc=true;
    c.place={L"Tokyo",35.6895,139.6917};
    c.mask&=~(bit(Clock)|bit(LocalDate)|bit(Uptime));
    const int w=1920,h=1080;
    Model m;auto& l=m.layout;
    l.grid=SaverFrame::gridFor(w,h);l.rng.seed(47);
    m.viewUtc=parseLaunchTime(L"2026-12-16T15:14:32Z");
    ephemeris(m.instruments,c.place,m.viewUtc);
    OrbitCatalog catalog;
    if(catalog.load(stationElements)!=2)return false;
    m.satellites.sky=catalog.predict(c.place,m.viewUtc,c.hideStarlink,c.hideNorad);
    m.instruments[CrewStations]=followStation(m.satellites.sky,m.viewUtc);
    m.instruments[StarChart]=starChart(c.place,m.viewUtc);
    sampleAircraft(m,c);
    if(style!=Skin::Default){c.skin=style;c.color=c.skinPrimary();m.air.stamp=m.viewUtc;m.marine.stamp=m.viewUtc;}
    MarineFeed fleet;fleet.ok=true;
    fleet.nearest={{1,L"DAWN",5,177,138,14.2,136,218,70},{2,L"KELP",7,112,23,4.1,32,83,52},
                   {3,L"BLUE HOUR",11,137,44,9,33,65,60},{4,L"ORCHID",13,164,92,6,91,102,70}};
    m.marine.select(c.place,false);m.marine.accept(std::move(fleet),c.place,GetTickCount64());
    m.satellites.sky={c.place,{{L"EOS-08",1,298,16,82},{L"SEDNA-2",2,311,96,73},
        {L"GNOMES-3",3,326,224,79},{L"FLOCK 4H-24",4,337,44,59},
        {L"ICEYE-X4",5,351,295,70},{L"KUIPER-00134",6,360,168,61}},utcSeconds(),false,true};
    auto& quakes=m.instruments[Quakes];quakes.kind=Instrument::Map;quakes.range=500;
    for(int i=0;i<9;i++){
        Contact p;p.name=format(L"M %.1f",4.6-i*.2);p.subtitle=L"JAPAN";p.strength=4.6-i*.2;
        p.miles=98+42*i;p.bearing=(53+i*41)%360;p.utc=m.viewUtc-1800-i*230;
        p.fields={{L"DEPTH",L"28",L"km"},{L"MAGNITUDE",L"4.6",L"M"}};
        quakes.points.push_back(p);
    }
    auto& dish=m.instruments[Dsn];dish.kind=Instrument::Dish;
    DsnLink link;link.station=L"GOLDSTONE";link.dish=L"DSS 14";link.craft=L"VGR 1";link.band=L"X";
    link.elevation=42;link.azimuth=127;link.receiving=true;link.rate=160;link.power=-148;
    dish.links.push_back(link);
    if(style==Skin::Quasar){
        c.brightness=100;
        m.instruments[AirQuality].aqi=42;
        m.marine.stamp=m.viewUtc;
    }
    auto& aq=m.instruments[AirQuality];aq.headline=L"42";aq.unit=L"AQI";aq.caption=L"GOOD";aq.legend=L"TOKYO";
    aq.add(L"PM 2.5",L"6.5");aq.add(L"PM 10",L"18");aq.add(L"OZONE",L"52");
    auto& sample=m.sample;
    WeatherData data;data.temp=17;data.low=11;data.high=21;data.rain=10;data.sky=L"CLEAR";data.fetched=m.viewUtc;
    applyWeather(sample,data,c,m.viewUtc);
    for(int i=0;i<7;i++){
        ForecastDay day;day.date.wYear=2026;day.date.wMonth=12;day.date.wDay=17+i;
        day.low=8+(i*3)%5;day.high=18-i%4;day.rain=5+i*4;day.code=i%3;
        sample.week.push_back(day);
    }
    for(auto id:{Cpu,Ram,Gpu}){
        auto& v=sample[id];v.value=id==Cpu?37:id==Ram?42:18;v.unit=v.sideUnit=L"%";v.percent=true;
        v.digits=v.sideValue=std::to_wstring(int(v.value));
        v.shortName=id==Cpu?L"CPU":id==Ram?L"RAM":L"GPU";v.sideTitle=v.title=names[id];
        m.history[id]={23,28,19,42,44,58,45,30,25,33,35,72,64,68,43,27,30,40,38,32,18,17,20,33,55,44,42,48,40,38};
    }
    traffic(sample[Rx],2730000,true);traffic(sample[Tx],81600,false);
    sample.cooling.temps={{L"CPU",54,Sensor::Celsius,Sensor::cpuWarning},{L"GPU",47,Sensor::Celsius,85}};
    m.strip={L"demo",L"JAXA",L"H3  /  Demo flight",L"Tanegashima",L"DEC 16  16:32",L"T−01:17:28",L"01/03   GO"};
    for(auto n:m.history[Cpu]){
        m.history[Rx].push_back(n*51000);m.history[Tx].push_back((84-n)*1700);
    }
    auto& zone=m.instruments[Zulu];
    zone.headline=L"15:14";zone.caption=L"UTC";zone.legend=L"2026-12-16";
    zone.add(L"JULIAN",L"2461391.13");zone.add(L"GPS WEEK",L"2449");zone.add(L"SIDEREAL",L"06:13");
    l.meter=Cpu;l.graph=Ram;
    auto& power=m.instruments[CpuWatts];power.kind=Instrument::Chart;power.headline=L"38.2";power.unit=L"W";power.trace={21,22,41,56,22,28,39,40,31,23,28,42,37,61,42,19,23,38};
    l.focus=Aircraft;
    l.sources={Aircraft,Moon,CrewStations,Weather,Marine,Sun,Quakes,StarChart,AirQuality,Planets,Daylight,Dsn,Satellites,Weekly,Zulu};
    sample.extraViews={Moon,CrewStations,Sun,Quakes,StarChart,AirQuality,Planets,Daylight,Dsn,CpuWatts,Zulu};
    m.arrange(c);
    SaverFrame frame;
    if(!frame.render(m,c,w,h,m.viewUtc))return false;
    Gdiplus::Bitmap image(frame.width,frame.height,frame.width*4,PixelFormat32bppRGB,
                           reinterpret_cast<BYTE*>(frame.pixels.data()));
    if(style==Skin::Quasar)return image.Save(L"docs/quasar.png",&png,nullptr)==Gdiplus::Ok;
    if(style==Skin::Default)return image.Save(L"docs/screensaver.png",&png,nullptr)==Gdiplus::Ok;
    if(image.Save(L"docs/evangelion-screensaver.png",&png,nullptr)!=Gdiplus::Ok)return false;
    c.columns=c.rows=2;c.scale=125;
    l.grid=Grid{400,2,2};l.sources={Aircraft,Weather,CrewStations,Planets};
    m.arrange(c);
    return captureHud(m,c,L"docs/evangelion.png");
}
bool captureCompactSky(){
    Config c;
    c.place={L"Tokyo",35.6895,139.6917};
    c.selectMode(SpaceMode);
    c=c.active();
    c.columns=c.rows=2;
    Model m;
    m.viewUtc=parseLaunchTime(L"2026-12-16T15:14:00Z");
    m.layout.grid=Grid{400,2,2};
    ephemeris(m.instruments,c.place,m.viewUtc);
    m.layout.focus=Moon;
    m.layout.sources={Moon,Sun,Planets,Daylight};
    for(auto& [id,view]:m.instruments)if(!view.empty()){
        if(!view.stamp)view.stamp=m.viewUtc;
        m.sample.extraViews.push_back(id);
    }
    m.arrange(c,GetTickCount64());
    if(!captureHud(m,c,L"docs/compact-sky.png"))return false;
    // Same sample eight seconds later, with Earth highlighted.
    Model single;
    single.layout.grid=Grid{400,1,1,0};
    single.layout.focus=Planets;
    single.viewUtc=m.viewUtc+8;
    single.instruments.emplace(Planets,m.instruments.at(Planets));
    single.sample.extraViews={Planets};
    c.columns=c.rows=1;
    single.arrange(c,GetTickCount64());
    return captureHud(single,c,L"docs/planets.png");
}
bool captureGrid(Model& m,Config config){
    config.columns=2;
    m.layout.grid=Grid{400,2,1};
    m.layout.focus=SystemInfo;
    m.layout.graph=Gpu;
    m.sample.song={L"Neon Overpass",L"Midnight Signal",93,264,.36f};
    m.songSince=GetTickCount64();
    m.levels={.02f,.13f,.46f,.25f,.08f,.62f,.87f,.39f,.08f,.02f,.19f,.36f};
    m.strip={L"demo",L"SpaceX",L"Falcon 9  /  Starlink",L"Vandenberg  ·  126 MI",
             L"MAY 05  19:42",L"T−03:14:12",L"01/03   GO",false};
    m.arrange(config);
    return captureHud(m,config,L"docs/expanded.png");
}
// Render simulated incident and AQI snapshots through the production readers.
bool captureEnvironment(){
    Config c;c.selectMode(EnvironmentMode);c.place={L"Murrieta",33.55,-117.21};
    auto card=[&](Metric id,const wchar_t* file,Load provider){
        Model m;
        c.setAllReadings(false);c.enabled.set(id);
        m.viewUtc=unixBase+1797433951;
        m.layout.grid=Grid{400,1,1,0};
        m.layout.focus=id;m.sample.extraViews={id};
        m.instruments=getViews(id,c,m.viewUtc,provider);
        if(!m.instruments.count(id) || m.instruments.at(id).offline)return false;
        m.instruments.at(id).stamp=m.viewUtc;
        m.arrange(c,GetTickCount64());
        return captureHud(m,c,file);
    };
    return card(Wildfires,L"docs/fire-alert.png",[](const wchar_t*,const wstring&)->string{
        return R"({"features":[
          {"attributes":{"IncidentName":"DEMO FIRE","POOState":"US-CA","IncidentTypeCategory":"WF","IncidentSize":640,"PercentContained":12,"ModifiedOnDateTime_dt":1797433951000,"FireDiscoveryDateTime":1797373700000},"geometry":{"y":33.69,"x":-117.35}},
          {"attributes":{"IncidentName":"SAMPLE RIDGE","POOState":"US-CA","IncidentTypeCategory":"WF","IncidentSize":82.5,"PercentContained":68,"ModifiedOnDateTime_dt":1797430011000,"FireDiscoveryDateTime":1797327500000},"geometry":{"y":33.35,"x":-117.12}}]})";
    }) && card(AirQuality,L"docs/air-good.png",[](const wchar_t*,const wstring&)->string{
        return R"({"current":{"time":1797433951,"us_aqi":42,"pm2_5":7.6,"pm10":18.6,"ozone":52,"carbon_monoxide":188}})";
    }) && card(AirQuality,L"docs/air-bad.png",[](const wchar_t*,const wstring&)->string{
        return R"({"current":{"time":1797433951,"us_aqi":164,"pm2_5":75.3,"pm10":87.1,"ozone":52,"carbon_monoxide":188}})";
    });
}
int render(){
    Config config;
    Settings s;
    s.open(nullptr,config,false);
    if(!s.window)return 1;
    bool ok=capture(s,L"docs/general.png");
    s.tab=Settings::WidgetPage;s.build();
    ok&=capture(s,L"docs/appearance.png");
    s.tab=Settings::ReadingsPage;s.build();
    config.locks.set(Audio);
    ok&=capture(s,L"docs/readings.png");
    config.locks.reset();
    s.scrollReadings(s.categoryOffsets.at(5));
    ok&=capture(s,L"docs/instrument-settings.png");
    auto original=config;
    config.selectMode(InfrastructureMode);s.build();s.scrollReadings(s.categoryOffsets.back());
    ok&=capture(s,L"docs/energy-settings.png");
    config.selectMode(TrafficMode);s.build();s.scrollReadings(s.categoryOffsets.at(3));
    ok&=capture(s,L"docs/traffic-mode.png");
    config=original;
    // The weather examples in the README use Tokyo regardless of install defaults.
    config.place={L"Tokyo",35.6895,139.6917};config.fahrenheit=false;
    auto report=forecast(config.place);
    if(!report.error.empty())return 2;
    GetLocalTime(&s.forecastTime);
    s.tab=Settings::GeneralPage;s.build();
    ok&=capture(s,L"docs/weather.png");
    config.hideStarlink=true;
    config.hideNorad=true;
    s.tab=Settings::ReadingsPage;s.build();
    s.scrollReadings(s.categoryOffsets.at(SpaceMode-1));
    ok&=capture(s,L"docs/launches.png");
    ok&=capture(s,L"docs/satellite-settings.png");
    s.scrollReadings(s.categoryOffsets.at(TrafficMode-1));
    ok&=capture(s,L"docs/aircraft.png");
    ok&=capture(s,L"docs/marine-settings.png");
    ok&=captureMarine();
    ok&=captureTrafficAndRadio();
    ok&=captureLockedBars();
    ok&=captureCompactSky();
    ok&=captureTracking();
    ok&=captureSaver();
    ok&=captureSaver(Skin::Evangelion);
    ok&=captureSaver(Skin::Quasar);
    ok&=captureEnergy();
    ok&=captureWideRow();
    ok&=captureEnvironment();
    config.hideStarlink=false;
    config.hideNorad=false;
    ok&=captureSatellites();
    DestroyWindow(s.window);
    std::cout<<"Captured Settings. Collecting 30 live readings..."<<std::endl;
    Sampler sampler;
    Model m;
    m.layout.held=true;
    const auto captureMask=config.mask&~bit(Adapter);
    sampler.poll(captureMask);
    for(int i=0;i<30;i++){
        Sleep(1000);
        auto data=sampler.poll(captureMask);
        const auto now=GetTickCount64();
        applyWeather(data,report.weather,config,utcSeconds());
        m.update(config,std::move(data),now);
    }
    m.layout.held=false;
    // Keep local volume labels out of published examples.
    auto& disk=m.sample[Disk];
    disk.volumeName=L"System";disk.sideTitle=disk.shortName+L" System";
    m.layout.focus=Cpu;
    ok&=captureHud(m,config,L"docs/windshield.png");
    ok&=captureCooling(m,config);
    ok&=captureAdapter(m,config);
    ok&=captureStacks();
    ok&=captureMusic(m,config);
    // Never include the owner's hardware inventory in public examples.
    m.sample.info={L"x64",{{L"OS",L"Windows 11 25H2"},{L"RES",L"2560 × 1440"},
        {L"CPU",L"Ryzen 7 7800X3D"},{L"GPU",L"GeForce RTX 4070"},
        {L"RAM",L"13.2 / 31.9 GiB"},{L"RATE",L"144 Hz"},{L"THR",L"16"},
        {L"BLD",L"26200"},{L"UP",L"04:18:34"}}};
    auto ram=m.sample[Ram].sideValue;
    m.sample[Ram].sideValue=L"13.2";
    m.showSystemInfo(GetTickCount64());
    m.showTime=true;
    ok&=captureHud(m,config,L"docs/system-info.png");
    m.showTime=false;
    m.sample[Ram].sideValue=ram;
    m.layout.focus=Cpu;
    // A simulated schedule keeps the two states reproducible without
    // waiting for an imminent real-world launch.
    m.strip={L"demo",L"SpaceX",L"Falcon 9  /  Starlink",L"Vandenberg  ·  126 MI",
             L"MAY 05  19:42",L"T−03:14:12",L"01/03   GO",false};
    ok&=captureHud(m,config,L"docs/launch-strip.png");
    m.strip.urgent=true;m.strip.countdown=L"T−00:08:24";
    m.layout.bands=true;
    ok&=captureHud(m,config,L"docs/launch-caution.png");
    m.strip={};
    m.layout.focus=Weather;m.layout.flip=true;m.layout.bands=true;
    m.layout.meter=Ram;
    ok&=captureHud(m,config,L"docs/tokyo.png");
    if(m.sample.week.size()!=7)return 5;
    m.layout.bands=false;
    m.showWeekly(GetTickCount64());
    ok&=captureHud(m,config,L"docs/weekly.png");
    ok&=captureFlightGrid(m,config);
    ok&=captureGrid(m,config);
    return ok?0:3;
}
}
int main(){
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_BAR_CLASSES|ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&common);
    Gdiplus::GdiplusStartupInput options;
    ULONG_PTR token{};
    if(Gdiplus::GdiplusStartup(&token,&options,nullptr)!=Gdiplus::Ok)return 1;
    int result=render();
    Gdiplus::GdiplusShutdown(token);
    return result;
}
