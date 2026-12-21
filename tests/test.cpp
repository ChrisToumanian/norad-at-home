#include "instruments.hpp"
#include "reading-sources.hpp"
#include "screensaver.hpp"
#include "map-window.hpp"
#include "windows-saver.hpp"
#include <objidl.h>
#include <shlobj.h>
#include <gdiplus.h>
#include "map-symbols.hpp"
#include <commctrl.h>
#include <set>
#include <iostream>

using namespace hud;
#define CHECK(test) do{if(!(test)){std::cerr<<"Failed at line "<<__LINE__<<": "<<#test<<std::endl;return 1;}}while(false)

#include "instruments.inc"
#include "regional.inc"

static int testSkins(){
    Skin custom;
    CHECK(parseSkin(R"({"version":1,"name":"Vector","colors":{"primary":"#5588ff"},
        "layouts":{"*":"levels","Flight grid":["vector","plate"]},
        "fields":{"number":{"font":"serif","ink":"paper","x":17}},
        "art":{"plot":[{"shape":"line","points":[0,6,30,12],"ink":"guide","motion":"pulse","offset":2}]}})",custom));
    CHECK(custom.colors[Skin::Primary]==RGB(85,136,255) && custom.number.x==17);
    CHECK(custom.screensaver.background==0 && custom.screensaver.clock.font==L"seven-segment");
    CHECK(custom.screensaver.clock.color==0xf42922 && custom.screensaver.utc.color==0xff342b);
    Skin night;
    CHECK(parseSkin(R"({"version":1,"name":"Night","screensaver":{"background":"#042448",
        "clock":{"font":"Consolas","size":1.3,"color":"#4bd1f0"},"utc":{"color":"#FAB072"},
        "labels":{"size":0.8,"font":"Segoe UI","color":"#9beaff"}}})",night));
    const auto& style=night.screensaver;
    CHECK(style.background==0x042448 && style.backdrop()==RGB(4,36,72));
    CHECK(style.clock.color==0x4bd1f0 && style.utc.color==0xfab072 && style.utc.size==1.3f);
    CHECK(style.clock.font==L"Consolas" && style.utc.font==style.clock.font);
    CHECK(style.labels.font==L"Segoe UI" && style.labels.color==0x9beaff && style.labels.size==.8f);
    CHECK(parseSkin(R"({"version":1,"name":"Day","screensaver":{"clock":{"color":"#000000"},
        "utc":{"font":"Arial","size":2},"labels":{"size":0.5},"background":"#ffffff"}})",night));
    CHECK(style.utc.color==0 && style.utc.size==2 && style.clock.size==1 && style.labels.size==.5f);
    CHECK(custom.layouts[Aircraft][0]==Skin::Vector && custom.layouts[Aircraft][1]==Skin::Plate);
    CHECK(custom.layouts[Moon][0]==Skin::Levels && custom.art[Skin::PlotArt][0].motion==Skin::Mark::Pulse);
    for(auto bad:{R"({"version":1,"name":"X","screensaver":false})",
                  R"({"version":1,"name":"X","screensaver":{"clock":null}})",
                  R"({"version":1,"name":"X","screensaver":{"background":"#ffa"}})",
                  R"({"version":1,"name":"X","screensaver":{"clock":{"color":"#crimson"}}})",
                  R"({"version":1,"name":"X","screensaver":{"clock":{"size":0.49}}})",
                  R"({"version":1,"name":"X","screensaver":{"utc":{"size":2.1}}})",
                  R"({"version":1,"name":"X","screensaver":{"utc":{"font":""}}})",
                  R"({"version":1,"name":"X","screensaver":{"clock":{"font":"x\ny"}}})",
                  R"({"version":1,"name":"X","screensaver":{"labels":{"size":"1"}}})",
                  R"({"version":1,"name":"Broken"}suffix)",R"({"version":1,"name":"X","art":2})",
                  R"({"version":1,"name":"X","fields":{"number":{"font":"body","ink":"guide","size":999}}})",
                  R"({"version":1,"name":"X","layouts":{"*":["orbit"]}})",
                  R"({"version":1,"name":"X","colors":{"primary":"#12345X"}})",
                  R"({"version":1,"name":"X","art":{"side":[{"shape":"line","points":[1,2,3],"ink":"guide"}]}})",
                  R"({"version":1,"name":"X","art":{"bar":[{"shape":"line","points":[1,2,3,4],"ink":"paper","period":0}]}})"})
        CHECK(!parseSkin(bad,custom));
    CHECK(!parseSkin(std::string(65537,' '),custom) && !parseSkin(std::string(1000,'['),custom));
    CHECK(custom.name==L"Vector");
    CHECK(skins().size()>=8);
    const auto& quasar=skins()[Skin::Quasar];
    CHECK(quasar.name==L"Quasar" && quasar.key==L"Quasar.json" && quasar.quasar);
    CHECK(quasar.colors[Skin::Primary]==RGB(0,136,169) && quasar.colors[Skin::Guide]==RGB(255,68,0));
    CHECK(quasar.screensaver.background==0x111111 && quasar.screensaver.utc.color==0x61d9f8);
    CHECK(quasar.layouts[Aircraft][0]==Skin::Track && quasar.layouts[Satellites][0]==Skin::Track);
    const auto& scope=skins()[Skin::Jet];
    CHECK(scope.name==L"Jet" && scope.key==L"Jet.json" && scope.scope);
    CHECK(scope.colors[Skin::Primary]==RGB(255,255,255));
    CHECK(scope.colors[Skin::Guide]==RGB(35,255,209));
    CHECK(scope.screensaver.clock.font==L"Consolas" && scope.screensaver.utc.color==0x23ffd1);
    CHECK(scope.layouts[Aircraft][0]==Skin::Track);
    const auto& amp=skins()[Skin::Amp];
    CHECK(amp.name==L"Amp" && amp.key==L"Amp.json" && amp.amp);
    CHECK(amp.layouts[Aircraft][0]==Skin::Track && amp.colors[Skin::Primary]==RGB(32,250,56));
    CHECK(amp.screensaver.background==0x090a12 && amp.screensaver.clock.color==0x27ff48);
    CHECK(amp.art[Skin::ReadoutArt].size()==4);
    CHECK(parseSkin(R"({"version":1,"name":"Mixer","style":"amp"})",custom) && custom.amp);
    const auto& glass=skins()[Skin::FrutigerAero];
    CHECK(glass.key==L"Frutiger Aero.json" && glass.name==L"Frutiger Aero");
    CHECK(glass.aero && !glass.terminal && glass.colors[Skin::Primary]==RGB(80,233,255));
    CHECK(glass.layouts[Aircraft][0]==Skin::Track && glass.layouts[Satellites][0]==Skin::Track);
    CHECK(glass.screensaver.background==0x022b5e);
    CHECK(parseSkin(R"({"version":1,"name":"My skin","style":"aero"})",custom) && custom.aero);
    auto& polar=skins()[Skin::Polar];
    auto& tek=skins()[Skin::Techtronic];
    CHECK(polar.key==L"Polar.json" && polar.colors[Skin::Primary]==RGB(91,231,208));
    CHECK(polar.screensaver.background==0x091629 && polar.screensaver.clock.font==L"Bahnschrift");
    CHECK(tek.name==L"Techtronic" && tek.key==L"Techtronic.json" && tek.terminal && !polar.terminal);
    CHECK(tek.colors[Skin::Primary]==RGB(88,198,147) && tek.screensaver.background==0x020e09);
    CHECK(tek.screensaver.clock.font==L"seven-segment" && tek.screensaver.clock.color==0xc77769);
    CHECK(skins()[Skin::Evangelion].screensaver.background==0 && !skins()[Skin::Evangelion].terminal);
    CHECK(!skins()[Skin::Evangelion].art[Skin::PanelArt].empty());
    CHECK(skins()[Skin::Evangelion].layouts[Aircraft][0]==Skin::Track);
    CHECK(skins()[Skin::Evangelion].blocks.at(Aircraft).cells.size()==4);
    CHECK(!parseSkin(R"({"version":1,"name":"Bad","blocks":{"Moon":{"cells":{"PHASE":null}}}})",custom));
    Config c;c.setAllReadings(false);c.setReading(Aircraft,true);
    c.aircraftMap=false;c.animate=false;
    Model m;m.viewUtc=1739000100;
    auto& l=m.layout;l.focus=Aircraft;l.grid=Grid{400,1,1};
    m.air.select(c.place);
    m.air.accept({{{L"SAMPLE",6.4,51,58,12475,318,1152}},true},c.place,GetTickCount64());
    Surface s;CHECK(s.resize(l.grid));
    auto paint=[&](){
        m.arrange(c);s.render(m,c);
        return vector<uint32_t>(s.pixels,s.pixels+s.pixelCount());
    };
    auto original=paint();
    CHECK(!l.widePlot && l.sideCount()==4 && !c.theme());
    c.skin=Skin::Techtronic;c.color=c.skinPrimary();
    auto tube=paint();
    CHECK(tube!=original && !l.widePlot && l.sideCount()==4);
    bool green=false,mutedRed=false;
    for(auto pixel:tube){
        unsigned a=pixel>>24,r=pixel>>16&255,g=pixel>>8&255,b=pixel&255;
        CHECK(std::max({r,g,b})<=a);
        if(g>140 && g>b && b>r)green=true;
        if(r>140 && r>g && g>b)mutedRed=true;
    }
    CHECK(green && mutedRed);
    // Frutiger Aero has a stationary dial. Neither the once-per-second
    // paint nor the screen saver's independent overlay should sweep an arc.
    c.skin=Skin::FrutigerAero;c.color=c.skinPrimary();c.animate=true;
    auto dial=paint();
    ++m.viewUtc;
    CHECK(dial==paint());
    s.motion.live=true;
    CHECK(dial==paint() && s.motion.tracks.empty());
    s.motion.live=false;c.animate=false;
    c.color=orange;
    c.skin=Skin::Evangelion;
    auto full=paint();
    CHECK(full!=original && l.widePlot && l.sideCount()==4 && l.mainLeft()==l.left());
    CHECK(l.details.front().value==L"12475");
    ++m.viewUtc;
    CHECK(full==paint());
    c.animate=true;
    auto motion=paint();++m.viewUtc;
    CHECK(motion!=paint());
    // A paint tick can advance the radar without sweeping the header.
    s.motion.live=true;
    auto still=paint();
    CHECK(!s.motion.tracks.empty());
    auto countKind=[&](MotionLayer::Kind kind){
        return std::count_if(s.motion.tracks.begin(),s.motion.tracks.end(),[&](auto& t){return t.kind==kind;});
    };
    CHECK(countKind(MotionLayer::Rotate)==3 && countKind(MotionLayer::Sweep)==0);
    CHECK(countKind(MotionLayer::Pulse)>=3 && countKind(MotionLayer::Blink)>=1);
    std::set<vector<uint32_t>> frames;
    for(Tick t=12000;t<12400;t+=40){
        s.motion.paint(s.pixels,s.grid.width(),s.grid.visibleHeight(),t);
        CHECK(!s.motion.saved.empty() && s.motion.saved.size()<s.pixelCount()/8);
        frames.emplace(s.pixels,s.pixels+s.pixelCount());
        s.motion.restore(s.pixels,s.grid.width());
        CHECK(std::equal(still.begin(),still.end(),s.pixels));
    }
    CHECK(frames.size()==10);
    // The built-in skin keeps independent sweeps along alternating wide bars.
    {
        Model bars;
        bars.layout.grid=Grid{320,4,1};
        for(auto metric:{Cpu,Ram,Tx,Rx})bars.layout.strips.emplace_back().graph=metric;
        Surface view;CHECK(view.resize(bars.layout.grid));
        view.motion.live=true;
        view.render(bars,c);
        std::set<unsigned> periods,delays;
        unsigned lines=0;
        for(auto& track:view.motion.tracks)if(track.kind==MotionLayer::Sweep){
            ++lines;periods.insert(track.periodMs);delays.insert(track.delayMs);
            CHECK(track.phase(9000)!=track.phase(9040));
        }
        CHECK(view.motion.candidates==4 && lines==2 && periods.size()==2 && delays.size()==2);
    }
    c.animate=false;CHECK(paint()==full && s.motion.tracks.empty());
    c.animate=true;
    l.flip=true;
    CHECK(paint()!=full && l.widePlot && l.mainLeft()==l.left());
    l.flip=false;
    c.skin=Skin::Default;
    CHECK(paint()==original && !l.widePlot && s.motion.tracks.empty());
    s.motion.live=false;
    c.skin=Skin::Evangelion;
    Panel p;p.focus=Quakes;m.instruments[Quakes].kind=Instrument::Map;
    CHECK(m.spanPlot(p,c));
    p.details.push_back({L"DEPTH",L"3.0",L"km"});
    CHECK(m.spanPlot(p,c));p.flip=true;CHECK(!m.spanPlot(p,c));
    p.flip=false;p.details[0].value=wstring(24,L'X');CHECK(!m.spanPlot(p,c));
    p.focus=Aprs;p.details.clear();p.details.push_back({L"AGE",L"4",L"min"});
    CHECK(!m.spanPlot(p,c));
    l.companions={{Cpu},{},{Tx}};
    CHECK(l.swapCompanions() && l.companions[0][0]==Tx && l.companions[2][0]==Cpu);
    CHECK(l.details.front().value==L"12475");
    l.companions={{Cpu}};CHECK(!l.swapCompanions());

    // On the narrow side of a map the complete frequency must still be visible.
    // Flipping the grid switches the side containing the frequency field.
    c.setAllReadings(false);c.setReading(Repeater,true);c.animate=false;
    c.place={L"Murrieta",33.5539,-117.2139};
    m.sample.extraViews={Repeater};l.focus=Repeater;
    auto& v=m.instruments[Repeater];v.kind=Instrument::Map;v.range=20;
    v.points.emplace_back();
    auto& pt=v.points.front();pt.name=L"W6GTR";pt.miles=10.5;pt.bearing=103;
    pt.fields={{L"FREQUENCY",L"146.8050",L"MHz"},{L"OFFSET",L"−0.600",L"MHz"},
               {L"TONE",L"100.0",L"Hz"},{L"MODE",L"FM",L""}};
    for(int cell:{320,400,480})for(bool flip:{false,true}){
        l.grid=Grid{cell,1,1};l.flip=flip;CHECK(s.resize(l.grid));
        pt.fields.front().value=L"146.8050";auto before=paint();
        CHECK(l.widePlot && l.sideCount()==4 && before==paint());
        pt.fields.front().value=L"146.8051";
        CHECK(before!=paint());
    }
    return 0;
}

static int testSaverSetup(){
    // Mock shell dispatch. This must never change the tester's selected saver.
    auto folder=settingsPath(false)+format(L".saver setup %lu",GetCurrentProcessId());
    CHECK(CreateDirectoryW(folder.c_str(),nullptr));
    auto setup=SaverSetup::beside(folder+L"\\widget.exe");
    CHECK(setup.saver==folder+L"\\NORAD@home.scr");
    static wstring requested;
    auto shell=+[](SHELLEXECUTEINFOW* info)->BOOL{
        requested=info->lpFile;
        return info->cbSize==sizeof(*info) && (info->fMask&SEE_MASK_CLASSNAME) &&
               !wcscmp(info->lpClass,L"scrfile") && !wcscmp(info->lpVerb,L"install") &&
               !info->lpParameters && info->nShow==SW_SHOWNORMAL;
    };
    auto fixture=[](const wstring& path,size_t size,char last){
        vector<char> bytes(size,'A');bytes.back()=last;
        HANDLE f=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return false;
        DWORD n=0;
        bool ok=WriteFile(f,bytes.data(),DWORD(size),&n,nullptr) && n==size;
        CloseHandle(f);
        return ok;
    };
    CHECK(fixture(setup.widget,65537,'B'));
    CHECK(!setup.available() && !setup.install(nullptr,shell));
    CHECK(fixture(setup.saver,10,'B') && !setup.install(nullptr,shell));
    CHECK(fixture(setup.saver,65537,'C') && !setup.install(nullptr,shell));
    CHECK(requested.empty());
    CHECK(fixture(setup.saver,65537,'B') && setup.available());
    CHECK(setup.install(nullptr,shell) && requested==setup.saver);
    CHECK(!setup.install(nullptr,+[](SHELLEXECUTEINFOW*)->BOOL{return FALSE;}));
    CHECK(DeleteFileW(setup.saver.c_str()) && DeleteFileW(setup.widget.c_str()));
    CHECK(RemoveDirectoryW(folder.c_str()));
    return 0;
}

static int testMapTracks(){
    const Tick utc=1800000000;
    auto ledger=settingsPath(false)+format(L".air-budget-%lu",GetCurrentProcessId());
    // Reopening on every attempt models separate launches of the .scr.
    for(int i=0;i<16;++i)CHECK(!flightAllowance(ledger,utc+i));
    CHECK(flightAllowance(ledger,utc+16)==3);
    CHECK(!flightAllowance(ledger,utc+19));
    flightAllowance(ledger,utc+210,900);
    CHECK(flightAllowance(ledger,utc+401)==709);
    CHECK(!flightAllowance(ledger,utc+1110));
    CHECK(DeleteFileW(ledger.c_str()));
    // Simulate two hours of continuous viewing with occasional pans.
    int checks=0;
    for(Tick t=0;t<7200;){
        auto wait=flightAllowance(ledger,utc+t);
        if(wait){CHECK(wait<=19);t+=wait;}
        else{++checks;t+=(checks%7?FlightGrid::windowPoll:FlightGrid::areaPoll)/1000;}
    }
    CHECK(checks>=360 && checks<400);
    for(Tick t=7200;t<86400;){
        auto wait=flightAllowance(ledger,utc+t);
        if(wait)t+=wait;
        else{++checks;t+=5;}
    }
    CHECK(checks<=480 && checks>400);
    CHECK(!flightAllowance(ledger,utc+86400));
    CHECK(DeleteFileW(ledger.c_str()));

    Config c;c.fullMap=true;c.setAllReadings(false);
    c.setReading(Aircraft,true);c.setReading(Marine,true);
    Model m;
    m.air.select(c.place);m.air.feed.ok=true;m.air.stamp=utc;
    m.air.feed.planes={{L"TEST",1,90,90},{L"TEST",2,90,90}};
    m.air.feed.planes[0].address=0x111111;m.air.feed.planes[1].address=0x222222;
    m.marine.select(c.place,false);m.marine.feed.ok=true;
    Vessel v{333333333,L"BOAT",3,90,90,10};
    v.seen=utc-50;m.marine.feed.mapShips.push_back(v);
    FullMapView map;map.resize(1280,720,0);
    map.collect(m,c,utc,1000);map.advance(1000);
    CHECK(map.targets.size()==3 && !map.tracking);
    m.air.stamp+=10;
    m.air.feed.planes[0].miles=2.2;m.air.feed.planes[1].miles=1.7;
    m.marine.feed.mapShips[0].seen=utc+10;m.marine.feed.mapShips[0].miles=3.2;
    map.collect(m,c,utc+10,11000);map.advance(11000);
    CHECK(map.tracking && map.targets[1].trail.size()==2 && map.targets[1].plotted.east==1);
    CHECK(map.targets[2].trail.size()==2 && map.targets[2].plotted.east==3);
    map.focusAt=60000;
    map.collect(m,c,utc+11,12000);map.advance(17000);
    CHECK(map.targets[1].trail.size()==2 && std::abs(map.targets[1].plotted.east-1.6)<.001);
    CHECK(map.targets[2].plotted.east==3); // inactive layer remains parked
    map.advance(27100);
    CHECK(!map.tracking && map.targets[1].plotted.east==2.2);
    m.air.feed.planes[0].miles=18;m.air.stamp+=10;
    map.collect(m,c,utc+20,28000);map.advance(28000);
    CHECK(map.targets.back().trail.size()==1); // impossible jump
    m.air.feed.planes[1].address=0x333333;
    map.collect(m,c,utc+21,29000);map.advance(29000);
    CHECK(map.targets.front().trail.size()==1); // same name, new aircraft
    c.setReading(Aircraft,false);
    map.collect(m,c,utc+22,30000);map.advance(30000);
    CHECK(map.targets.size()==1 && map.targets.front().type==Marine && map.featured!=Aircraft);
    map.collect(m,c,utc+320,330000);map.advance(330000);
    CHECK(map.targets.front().trail.empty());
    // Only the featured type moves. A fresh course starts a short lead-in
    // without adding a made-up point to the wake. Test a turn through north
    // and a second report arriving before the first glide has finished.
    {
        Config live;live.setAllReadings(false);
        live.setReading(Aircraft,true);live.setReading(Marine,true);live.fullMap=true;
        Model traffic;traffic.air.select(live.place);traffic.air.feed.ok=true;traffic.air.stamp=utc;
        Flight plane{L"FLY",1,90,358,2100,180};plane.address=0x123456;
        traffic.air.feed.planes.push_back(plane);
        traffic.marine.select(live.place,false);traffic.marine.feed.ok=true;traffic.marine.stamp=utc;
        traffic.marine.feed.mapShips.push_back({1234,L"FERRY",4,0,90,12});
        FullMapView test;test.resize(1920,1080,0);
        test.collect(traffic,live,utc,1000);test.advance(1000);
        CHECK(test.tracking && test.featured==Aircraft && test.targets[0].trail.size()==1);
        double y=test.targets[0].plotted.north;
        CHECK(y<-.5 && std::abs(test.targets[1].plotted.east)<1e-6);
        test.focusAt=60000;
        test.advance(10999);double last=test.targets[0].plotted.north;
        CHECK(last>y && last<0);
        traffic.air.stamp+=10;
        auto& next=traffic.air.feed.planes.front();next.track=2;next.bearing=58;next.miles=1.18;
        test.collect(traffic,live,utc+10,11000);test.advance(11000);
        CHECK(std::abs(last-test.targets[0].plotted.north)<.001 && test.targets[0].segment==0);
        // The initial glide lasts a full pass. A fresh pair of fixes then
        // follows the normal 12-second cadence, turning through north.
        test.advance(18000);
        CHECK(test.targets[0].plotted.heading>358 && test.targets[0].segment==1);
        auto turn=test.targets[0];
        CHECK(turn.interpolate(20143) && turn.plotted.heading<.1);
        double frozen=test.targets[0].plotted.north;
        test.radius=8;CHECK(test.beginLayer(Marine,18000));
        CHECK(test.targets[1].plotted.east<0);
        double boat=test.targets[1].plotted.east;
        test.advance(19500);
        CHECK(test.targets[1].plotted.east>boat && test.targets[0].plotted.north==frozen);
        CHECK(test.targets[1].trail.size()==1);
        test.focusAt=100000;test.advance(88000);
        CHECK(!test.tracking && test.targets[1].plotted.east==0);
        // The next visit may be well inside the 200-second refill window.
        // Feed the same report on every tick, as the desktop worker does.
        auto cached=parseAircraft(R"({"ac":[{"lat":35,"lon":139,"hex":"~123abc","dst":2,"dir":90,"seen_pos":1,"track":90,"gs":240}]})",true);
        CHECK(cached.ok && cached.mapPlanes.size()==1 && cached.mapPlanes[0].address==0x1123abc);
        traffic.air.feed=cached;traffic.air.stamp=utc;
        live.setReading(Marine,false);
        FullMapView replay;replay.widget=true;replay.resize(400,344,0,400);
        double previous=-100;
        for(int i=0;i<=30;i++){
            replay.collect(traffic,live,utc+150+i,1000+1000*i);
            replay.advance(1000+1000*i);
            auto& jet=replay.targets.front();
            CHECK(replay.featured==Aircraft && replay.tracking && jet.trail.size()==1);
            CHECK(jet.plotted.east>previous && jet.plotted.east<jet.east);
            previous=jet.plotted.east;
        }
        replay.collect(traffic,live,utc+302,160000);replay.advance(160000);
        CHECK(!replay.tracking && replay.targets.front().trail.empty());
        auto stale=test.targets[1];stale.start(90000,utc+130);CHECK(!stale.interpolate(90000));
        auto stopped=test.targets[1];stopped.item.speedKt=0;stopped.start(90000,utc);CHECK(!stopped.interpolate(90000));
    }
    return 0;
}

static int testMapAlerts(){
    const Tick utc=1800000000;
    Config c;
    CHECK(!c.alertsOnly && !c.on(Radar) && c.waterways && c.topography && MapWindow::supports(Alerts));
    MapWindow win;
    win.toggleGroup(c,EnvironmentMode);
    CHECK(!c.waterways && !c.topography && !c.on(Alerts));
    win.toggleGroup(c,EnvironmentMode);
    CHECK(c.waterways && c.topography && c.on(Alerts));
    c.setReading(Rail,true);c.setReading(Parks,true);
    CHECK(c.on(Rail) && c.on(Parks));
    c.topography=c.waterways=false;c.selectMode(AllMode);
    CHECK(c.topography && c.waterways && !c.on(Radar) && !c.on(Lightning));
    CHECK(!c.on(Rail) && !c.on(Parks));
    CHECK(streetVersion(R"({"tiles":["https://tiles.openfreemap.org/planet/v1/{z}/{x}/{y}.pbf"]})")==L"/planet/v1/");
    CHECK(streetVersion(R"({"tiles":["https://example.org/planet/v1/a.pbf"]})").empty());
    CHECK(streetVersion(R"({"tiles":["https://tiles.openfreemap.org/planet/../a.pbf"]})").empty());
    Contact p;p.name=L"Skywarn net";
    CHECK(alertObject(Repeater,p,utc) && alertObject(Aprs,p,100));
    CHECK(responseSymbol(L'/',L'P') && !responseSymbol(L'\\',L'P'));
    p.name=L"Weather";p.subtitle=L"Emergency test";p.utc=utc;
    CHECK(!alertObject(Aprs,p,utc));
    p.subtitle=L"Flash flood";
    CHECK(alertObject(Aprs,p,utc) && !alertObject(Aprs,p,utc+900));
    p.subtitle=L"NO DISTRESS";CHECK(!alertObject(Aprs,p,utc));
    CHECK(!alertObject(Alerts,p,utc) && alertObject(Alerts,p,utc-1));
    CHECK(!alertObject(Quakes,p,utc));p.strength=4.5;
    CHECK(alertObject(Quakes,p,utc) && alertObject(Wildfires,p,utc));
    p.name=L"Fire train";CHECK(alertObject(Rail,p,utc));
    p.name=L"Bridge";CHECK(!alertObject(Road,p,utc));
    p.name=L"TC - Collision";CHECK(alertObject(Road,p,utc));
    p.name=L"GOES";p.subtitle=L"weather satellite";
    CHECK(!alertObject(Satellites,p,utc));p.subtitle=L"COSPAS SARSAT";
    CHECK(alertObject(Satellites,p,utc));
    c.fullMap=true;c.setAllReadings(false);c.hideStationary=false;c.governmentAircraftOnly=false;
    for(auto id:{Aircraft,Marine,Repeater,Quakes})c.setReading(id,true);
    Model m;m.viewUtc=utc;
    m.air.select(c.place);m.air.feed.ok=true;m.air.stamp=utc;
    m.air.feed.planes={{L"ROUTINE",1,90,46,1200,130,500},{L"ALERT",2,90,46,1200,130,500}};
    m.air.feed.planes.back().squawk=L"7700";
    m.marine.select(c.place,false);m.marine.feed.ok=true;m.marine.stamp=utc;
    m.marine.feed.include({55,L"MARINE RESCUE",3,180,0,0,0,0,0,true});
    m.marine.feed.include({56,L"FERRY",5,180,0,0,0,0,0,true});
    auto& radio=m.instruments[Repeater];radio.kind=Instrument::Map;
    Contact rpt;rpt.name=L"Repeater";rpt.miles=4;rpt.bearing=90;
    radio.points.push_back(rpt);rpt.name=L"ARES";radio.mapExtras.push_back(rpt);
    c.alertsOnly=true;m.prepareCards(c);
    CHECK(m.cardFlights().size()==1 && m.cardShips().size()==1);
    CHECK(m.card(Repeater).points.size()==1 && m.card(Repeater).points[0].name==L"ARES");
    FullMapView map;map.windowed=true;
    map.collect(m,c,utc,1000);
    CHECK(map.targets.size()==3);
    for(auto& t:map.targets)CHECK(alertObject(t.type,t.item,utc));
    map.manual.selected=map.targets.front().key();
    CHECK(map.manual.selected.type==Aircraft);
    m.air.feed.planes.back().squawk.clear();
    map.collect(m,c,utc+1,1500);
    CHECK(map.targets.size()==2);
    c.alertsOnly=false;m.prepareCards(c);map.collect(m,c,utc,2000);
    CHECK(map.targets.size()==6 && m.cardFlights().size()==2 && m.card(Repeater).points[0].name==L"Repeater");
    return 0;
}

static int testFullMap(){
    Config c;
    CHECK(!c.fullMap && c.mapHighlights==8 && c.skin==Skin::Default);
    c.fullMap=true;c.setAllReadings(false);
    for(auto id:{Aircraft,Satellites,Marine,Repeater,FlightRestrictions})c.setReading(id,true);
    Model model;
    const Tick utc=1800000000;
    model.viewUtc=utc;
    model.air.select(c.place);model.air.feed.ok=true;
    model.air.feed.planes={{L"NEAR",1,90,46,1200,130,500}};
    model.marine.select(c.place,false);model.marine.feed.ok=true;
    model.marine.feed.include({55,L"UNKNOWN",3,180,0,0,0,0,0,true});
    auto& sky=model.satellites.sky;
    sky.center=c.place;sky.computed=utc;sky.hideStarlink=c.hideStarlink;
    for(int i=0;i<18;++i)
        sky.mapObjects.push_back({format(L"TEST-%d",i),unsigned(999000+i),370.+i*11,i*20.,60.-i*2});
    auto& list=model.instruments[Repeater];
    for(int i=0;i<55;++i){
        Contact p;p.lat=c.place.lat+.01*(55-i);p.lon=c.place.lon;p.name=format(L"STATION %02d",i);
        list.nearby(c.place,p);
    }
    CHECK(list.points.size()==10 && list.mapExtras.size()==30);
    CHECK(list.points.back().miles<list.mapExtras.front().miles);
    model.instruments[Quakes]=list; // A disabled cached feed must stay hidden.
    SaverFrame f;
    auto& map=f.survey;
    model.layout.grid=SaverFrame::gridFor(1280,720);
    CHECK(f.render(model,c,1280,720,utc,1000));
    CHECK(map.bars==0 && map.focus<map.targets.size() && map.targets.size()==60);
    int tall=map.mapHeight;
    float scale=map.unit;
    CHECK(map.targets[map.focus].type==Repeater);
    CHECK(std::none_of(map.targets.begin(),map.targets.end(),[](auto& t){return t.type==Quakes;}));
    float muted=map.opacity(Aircraft);
    CHECK(muted>0 && muted<.5f && map.opacity(Repeater)==1 && !map.animating());
    // Fit each stop to the nearest eight. Extra objects can share the view.
    auto visibleNames=[&](Metric type){
        std::set<wstring> result;
        for(auto& t:map.targets)if(t.type==type && map.inFrame(t))result.insert(t.item.name);
        return result;
    };
    Tick time=1000;
    auto firstRadius=map.radius;
    for(auto type:{Repeater,Aircraft,Marine,Satellites}){
        CHECK(!map.moving && map.featured==type && map.focus<map.targets.size());
        const auto radius=map.radius;
        auto waiting=visibleNames(type);
        vector<double> distances;
        for(auto& t:map.targets)if(t.type==type && map.inFrame(t))distances.push_back(t.item.miles);
        std::sort(distances.begin(),distances.end());
        CHECK(!waiting.empty());
        if(type==Repeater || type==Satellites)CHECK(waiting.size()>=8);
        if(type==Repeater)CHECK(waiting.size()<10);
        if(type==Aircraft){
            CHECK(map.animating() && map.opacity(Aircraft)==muted && map.opacity(Repeater)==1);
            map.advance(time+180);
            CHECK(map.opacity(Aircraft)>muted && map.opacity(Aircraft)==map.opacity(Repeater));
            map.advance(time+360);
            CHECK(!map.animating() && map.opacity(Aircraft)==1 && map.opacity(Repeater)==muted);
            map.config.animate=false;
        }
        if(type==Marine){
            CHECK(map.opacity(Marine)==1 && map.opacity(Aircraft)==muted);
            map.config.animate=true;
        }
        const size_t visits=std::min<size_t>(8,waiting.size());
        CHECK(1+size_t(std::count_if(map.targets.begin(),map.targets.end(),[](auto& t){return t.queued!=0;}))==visits);
        unsigned ordinal=0;
        while(ordinal<visits){
            CHECK(map.featured==type && map.position==++ordinal);
            CHECK(map.focus<map.targets.size() && map.targets[map.focus].type==type);
            auto name=map.targets[map.focus].item.name;
            CHECK(waiting.erase(name)==1);
            CHECK(map.targets[map.focus].item.miles==distances[ordinal-1]);
            if(type==Repeater && ordinal==2){
                // A new nearby report can be drawn but cannot extend this stop.
                Contact p;p.name=L"LATE";p.miles=.25;
                model.instruments[Repeater].points.push_back(p);
                CHECK(f.render(model,c,1280,720,utc+5,time+1000));
                CHECK(!map.targets.front().queued && map.targets.front().item.name==L"LATE");
            }
            Tick hold=visits==1?10000:visits==2?5000:4000;
            CHECK(map.focusAt==time+hold);
            map.advance(time+hold-1);
            CHECK(map.focus<map.targets.size() && map.targets[map.focus].item.name==name);
            CHECK(!map.moving && map.radius==radius && map.unit==scale);
            time+=hold;map.advance(time);
        }
        CHECK(map.moving==(type!=Satellites));
        auto finalFocus=map.focus;
        for(int i=0;i<150 && map.moving;++i){
            auto previous=map.radius;
            time+=100;map.advance(time);
            if(type==Repeater)CHECK(map.radius<=previous && map.radius>=map.to);
            else CHECK(map.radius>=previous && map.radius<=map.to);
            if(map.moving)CHECK(map.focus==finalFocus && map.featured==type);
        }
        CHECK(!map.moving);
        if(type==Satellites){
            // Refit home to include the new, closer report without a reverse zoom.
            double local=0;
            CHECK(map.nextType(local,ReadingSet{},firstRadius)==Repeater);
            CHECK(map.restarted && map.radius==local && map.radius<=firstRadius);
        }else if(type==Repeater)CHECK(map.radius<radius);
        else CHECK(map.radius>radius);
    }
    CHECK(map.featured==Repeater && map.position==1);
    CHECK(map.targets[map.focus].item.name==L"LATE");
    // Even a lone category keeps all 41 reports but frames the nearest eight.
    {
        Config solo=c;solo.setAllReadings(false);solo.setReading(Repeater,true);
        FullMapView one;one.resize(1280,720,0);
        one.collect(model,solo,utc,1000);one.advance(1000);
        CHECK(one.visible>=8 && one.visible<10 && one.targets.size()==41);
        CHECK(one.radius>one.targets[7].north && one.radius<one.targets[7].north*1.2);
        double fixed=one.radius;
        std::set<wstring> shown;
        for(unsigned n=0;n<8;n++){
            CHECK(!one.moving && one.radius==fixed && one.position==n+1 && one.focus==n);
            auto name=one.targets[one.focus].item.name;
            CHECK(shown.insert(name).second);
            one.advance(1000+4000*(n+1));
            CHECK(one.targets[one.focus].item.name!=name);
        }
        CHECK(shown.size()==8 && one.position==1 && one.focus==0);
        solo.setReading(Aircraft,true);
        one.collect(model,solo,utc+160,161000);
        CHECK(std::count_if(one.targets.begin(),one.targets.end(),[](auto& t){return t.queued>0;})==7);
    }
    // Apply a live change without losing context, including limits above the
    // compact panel cap, sparse feeds and settings shared by both surfaces.
    for(bool widget:{false,true}){
        Config solo;solo.fullMap=true;solo.setAllReadings(false);solo.setReading(Repeater,true);
        FullMapView v;v.widget=widget;v.resize(1280,720,0);
        Tick now=1000;
        for(int limit:{3,12,64,1,8}){
            solo.mapHighlights=limit;
            v.collect(model,solo,utc+now/1000,now);v.advance(now);
            unsigned count=std::min(41,limit);
            CHECK(v.position==1 && v.visible>=count && v.targets.size()==41);
            CHECK(v.radius>=v.targets[count-1].north && v.radius<=std::max(1.,v.targets[count-1].north*1.2));
            CHECK(1+std::count_if(v.targets.begin(),v.targets.end(),[](auto& t){return t.queued;})==count);
            for(unsigned n=0;n<count;++n){
                CHECK(v.position==n+1 && v.focus==n);
                now=v.focusAt;v.advance(now);
            }
            CHECK(v.position==1 && v.focus==0);
            ++now;
        }
    }
    // A distant report can be the only feed ready when a tour opens.
    // Then the camera must come back in for late traffic, just as tightly
    // as if that traffic had been the only feed available from the start.
    for(bool widget:{false,true})for(auto id:{Aircraft,Marine,Ocean}){
        Config options;options.fullMap=true;options.mapHighlights=4;options.setAllReadings(false);
        options.setReading(id,true);options.setReading(Quakes,true);
        Model sample;
        auto& remote=sample.instruments[Quakes];remote.kind=Instrument::Map;
        Contact event;event.name=L"REMOTE";event.miles=3000;event.bearing=0;
        remote.points.push_back(event);
        FullMapView v;v.widget=widget;
        if(widget)v.resize(1600,400,4,400);
        else v.resize(3440,1440,6);
        v.collect(sample,options,utc,1000);v.advance(1000);
        CHECK(v.featured==Quakes && v.radius>3000);
        sample.air.select(options.place);sample.air.feed.ok=true;
        sample.marine.select(options.place,false);sample.marine.feed.ok=true;
        auto& buoys=sample.instruments[Ocean];buoys.kind=Instrument::Map;
        const double step=id==Aircraft?2.:id==Marine?8.:16.;
        const double bearing=widget?90.:0.;
        for(unsigned i:{40u,4u,3u,2u,1u}){
            auto name=format(L"TARGET %u",i);
            if(id==Aircraft)sample.air.feed.mapPlanes.push_back({name,i*step,bearing,90});
            else if(id==Marine)sample.marine.feed.mapShips.push_back({1000+i,name,i*step,bearing,90,12});
            else{
                Contact pt;pt.name=name;pt.miles=i*step;pt.bearing=bearing;
                buoys.points.push_back(pt);
            }
        }
        v.collect(sample,options,utc+1,2000);v.advance(2000);
        CHECK(v.upcoming[0]==id && v.radius>3000);
        v.advance(v.focusAt);
        CHECK(v.moving && v.incoming==id && v.to<v.from);
        v.advance(v.phaseStart+v.duration/2);
        CHECK(v.radius<v.from && v.radius>v.to);
        v.advance(v.phaseStart+v.duration);
        CHECK(!v.moving && v.featured==id && v.visible==4 && v.targets.size()==6);
        double fit=v.radius;
        double edge=4*step*(widget?double(v.mapHeight)/v.mapWidth:1.);
        CHECK(edge/fit>.8 && edge/fit<.95);
        for(int n=1;n<=4;++n){
            CHECK(v.position==unsigned(n) && v.current() && v.current()->item.miles==n*step);
            CHECK(v.radius==fit && v.inFrame(*v.current()));
            v.advance(v.focusAt);
        }
        CHECK(v.restarted && v.featured==id && v.radius==fit);
        options.setReading(Quakes,false);
        FullMapView solo;solo.widget=widget;
        solo.resize(v.width,v.height,v.bars,widget?400:0);
        solo.collect(sample,options,utc,1000);solo.advance(1000);
        CHECK(solo.singleCategory() && solo.featured==id && solo.radius==fit);
        CHECK(solo.visible==4 && solo.targets.size()==5);
    }
    // The same per-reading value applies again after a zoom.
    {
        Config options;options.fullMap=true;options.mapHighlights=3;
        options.setAllReadings(false);options.setReading(Repeater,true);options.setReading(Satellites,true);
        FullMapView v;v.resize(1280,720,0);
        v.collect(model,options,utc,1000);v.advance(1000);
        for(auto id:{Repeater,Satellites}){
            for(unsigned n=1;n<=3;++n){
                CHECK(!v.moving && v.featured==id && v.position==n);
                v.advance(v.focusAt);
            }
            CHECK(v.moving==(id==Repeater));
            if(v.moving)v.advance(v.phaseStart+v.duration);
        }
        CHECK(v.featured==Repeater && v.position==1);
    }
    // Keep nearby extra markers in view without fitting the entire outer
    // cluster. The same framing applies to ground sites and planes.
    for(auto id:{Aircraft,Repeater}){
        Config options;options.setAllReadings(false);options.fullMap=true;
        options.setReading(id,true);options.setReading(Quakes,true);
        Model traffic;traffic.air.select(options.place);traffic.air.feed.ok=true;
        auto& sites=traffic.instruments[Repeater];sites.kind=Instrument::Map;
        for(int i=24;i>=1;--i){
            double miles=i<=10?double(i):10.+(i-10)*.55;
            auto name=format(L"ID-%02d",i);
            if(id==Aircraft)traffic.air.feed.mapPlanes.push_back({name,miles,0,90});
            else{
                Contact p;p.name=name;p.miles=miles;p.bearing=0;
                sites.points.push_back(p);
            }
        }
        auto& quakes=traffic.instruments[Quakes];quakes.kind=Instrument::Map;
        for(int i=0;i<2;++i){
            Contact p;p.name=format(L"M%d",i);p.miles=35+i;p.bearing=180;
            quakes.points.push_back(p);
        }
        FullMapView v;v.resize(1280,720,0);
        vector<uint32_t> pixels;
        v.collect(traffic,options,utc,1000);v.paint(pixels,1000);
        int localScale=v.base.range;
        CHECK(localScale>=v.radius);
        CHECK(!v.moving && v.featured==id && v.visible==9 && v.targets.size()==26);
        CHECK(v.radius>8 && v.radius<9.6);
        double localRadius=v.radius;
        std::set<wstring> seen;
        for(unsigned i=0;i<8;++i){
            CHECK(v.focus<v.targets.size() && v.targets[v.focus].item.miles==i+1);
            CHECK(seen.insert(v.targets[v.focus].item.name).second);
            CHECK(v.radius==localRadius && v.focusAt==1000+4000*(i+1));
            v.advance(v.focusAt);
        }
        CHECK(v.moving && v.incoming==Quakes);
        Tick settled=v.phaseStart+v.duration;
        v.paint(pixels,v.phaseStart+v.duration/2);
        CHECK(v.moving && v.base.range>localScale && v.base.range>=v.radius);
        v.paint(pixels,settled);
        CHECK(v.base.range>localScale && v.base.range>=v.radius);
        MapLayer reference;
        // Only the selected markers should be present. The old default
        // base included faint roads even after Clear all.
        CHECK(!options.on(Roads) && v.base.transport==MapLayer::HideRoads);
        CHECK(reference.prepare(options.place,v.base.range,320,false,0,nullptr,v.mapWidth,v.mapHeight,
                                false,false,false,MapLayer::HideRoads));
        CHECK(v.base.pixels==reference.pixels);
        double wideRadius=v.radius;
        CHECK(v.featured==Quakes && v.position==1 && v.focusAt==settled+5000);
        CHECK(v.targets[v.focus].item.miles==35);
        v.advance(settled+5000);CHECK(v.position==2 && v.focusAt==settled+10000);
        CHECK(v.targets[v.focus].item.miles==36);
        v.advance(settled+9999);CHECK(!v.moving && v.radius==wideRadius);
        v.advance(settled+10000);CHECK(!v.moving && v.restarted && v.radius<wideRadius);
    }
    // Renaming the center leaves the top left and the rest of the plot
    // untouched. These synthetic names cannot match a city in the atlas.
    {
        Config options;options.setAllReadings(false);options.fullMap=true;
        Model empty;
        FullMapView v;v.resize(1280,720,0);
        vector<uint32_t> a,b;
        options.place.name=L"HOME A";v.collect(empty,options,utc,1000);v.paint(a,1000);
        options.place.name=L"HOME B";v.collect(empty,options,utc,1000);v.paint(b,1000);
        int difference=0;
        for(int y=0;y<v.mapHeight;++y)for(int x=0;x<v.mapWidth;++x){
            size_t i=(v.top+y)*v.width+v.left+x;
            if(a[i]==b[i])continue;
            CHECK(std::abs(x-v.mapWidth/2)<75 && std::abs(y-v.mapHeight/2)<58);
            ++difference;
        }
        CHECK(difference>10);
    }
    // On the full map, changing the comment window must leave the station
    // and every telemetry row in place until the final line has been shown.
    {
        Config radio=c;radio.setAllReadings(false);radio.setReading(Aprs,true);
        Model beacon;
        auto& feed=beacon.instruments[Aprs];feed.kind=Instrument::Map;feed.stamp=utc;
        auto report=std::make_shared<AprsReport>(AprsReport::World,
            L"Mobile radio test from the harbor. Checking coverage on the coast road. "
            L"Using a roof mount antenna at five watts. Final stop at the marina.");
        CHECK(report->scrollSteps(true)>1 && report->wideLines.back().find(L"marina.")!=wstring::npos);
        for(int i=0;i<2;++i){
            Contact p;p.name=i?L"TEST-1":L"TEST-2";p.miles=i+1;p.bearing=90*i;
            p.aprs=report;p.utc=utc;p.subtitle=L"MOBILE";
            p.fields={{L"UPDATED",L"",L"",utc},{L"SPEED",L"23",L"kt"},
                      {L"COURSE",L"270",L"°"},{L"ALTITUDE",L"168",L"m"}};
            feed.points.push_back(p);
        }
        for(int width:{1280,2560}){
            FullMapView view;view.resize(width,720,4);
            vector<uint32_t> pixels;
            view.collect(beacon,radio,utc,1000);view.paint(pixels,1000);
            CHECK(view.featured==Aprs && view.position==1 && view.focus<2);
            auto first=pixels;
            auto selected=view.focus;
            Tick end=view.focusAt;
            CHECK(end==1000+1000*report->duration(true));
            view.collect(beacon,radio,utc+1,2000);
            view.paint(pixels,end-1);
            CHECK(view.focusAt==end && view.focus==selected && view.position==1);
            CHECK(size_t(report->firstLine(report->duration(true)-1,true))==report->scrollSteps(true));
            bool moved=false,stats=false;
            int left=view.left+view.mapWidth+int(16*view.unit);
            for(int y=0;y<view.mapHeight;++y)for(int x=left;x<width;++x){
                auto offset=(view.top+y)*width+x;
                if(y>=96*view.unit && y<178*view.unit){
                    if(x-left<165*view.unit)moved|=first[offset]!=pixels[offset];
                }else{
                    CHECK(first[offset]==pixels[offset]);
                    if(y>=190*view.unit && y<view.mapHeight-56*view.unit)
                        stats|=(pixels[offset]&0xffffff)!=0;
                }
            }
            CHECK(moved && stats);
            view.paint(pixels,end);
            CHECK(view.position==2 && view.focus!=selected);
            auto& active=feed.points[view.focus];
            active.aprs=std::make_shared<AprsReport>(AprsReport::Stream,L"");
            view.collect(beacon,radio,utc+end/1000,end+500);view.paint(pixels,end+500);
            CHECK(view.position==2 && view.focusAt==end+4500);
            active.aprs=report;
        }
    }
    // Flip the filter so the previous snapshot must be rejected.
    c.hideStationary=true;c.hideStarlink=!sky.hideStarlink;
    c.setReading(Repeater,false);
    model.layout.strips.resize(6);
    for(auto& bar:model.layout.strips)bar.graph=Cpu;
    model.history[Cpu]={10,20,50};
    CHECK(f.render(model,c,1280,720,utc,198000));
    CHECK(!map.bars && map.mapHeight==tall && map.featured!=Repeater);
    c.setReading(GraphBar,true);
    CHECK(f.render(model,c,1280,720,utc,199000));
    CHECK(!map.bars); // The graph is on but CPU is off.
    c.setReading(Cpu,true);
    CHECK(f.render(model,c,1280,720,utc,200000));
    CHECK(map.mapHeight<tall && map.unit==scale && map.bars>0 && map.bars<=4);
    CHECK(model.layout.strips.size()==6);
    CHECK(std::none_of(map.targets.begin(),map.targets.end(),[](auto& t){return t.type==Marine || t.type==Satellites;}));
    CHECK(std::any_of(map.header.begin()+size_t(720*.12)*1280,map.header.end(),[](unsigned px){return px&0xffffff;}));
    c.setAllReadings(false);
    model.layout.strips[0].launch=true;
    model.layout.strips[1].timeBar=true;
    model.layout.strips[2].auxiliary=Quakes;
    model.instruments[Radar].frames.emplace_back(256*256,0xffffffff);
    model.instruments[PollutionMap].airField=std::make_shared<AirField>();
    CHECK(f.render(model,c,640,360,utc,220000));
    CHECK(map.radar.empty() && !map.pollution && f.mapType==Count);
    CHECK(map.targets.empty() && map.bars==0 && map.focus>=map.targets.size());
    // The widget fills the chosen grid, crops out the saver clocks and
    // reflection, and keeps the header transparent outside its single lane.
    {
        Config desk;desk.fullMap=true;desk.setAllReadings(false);
        desk.setReading(Aircraft,true);desk.setReading(Clock,true);
        WidgetMap rotation;
        rotation.configure(desk);CHECK(rotation.showing);
        desk.shuffle=false;rotation.configure(desk);CHECK(rotation.showing);
        desk.shuffle=true;desk.setReading(Aircraft,false);
        rotation.configure(desk);CHECK(rotation.showing);
        desk.fullMap=false;rotation.configure(desk);CHECK(!rotation.showing);
        desk.fullMap=true;desk.setReading(Aircraft,true);
        Model demo;demo.air.select(desk.place);demo.air.feed.ok=true;
        demo.air.feed.planes.push_back({L"TKR23",2,50,86,3500,112,0});
        demo.air.feed.planes[0].identify(L"",L"DC-10",L"DC10",false);
        {
            // The Quasar sweep is a separate animation. Erasing it must
            // restore every pixel, even without a fresh sample.
            Config q=desk;q.skin=Skin::Quasar;q.color=q.skinPrimary();
            q.fullMap=false;q.animate=true;
            Model radar=demo;radar.layout.grid=SaverFrame::gridFor(1280,720);
            radar.layout.focus=Aircraft;radar.arrange(q);
            SaverFrame view;view.atlas.motion.live=true;
            CHECK(view.render(radar,q,1280,720,utc) && view.featured==Aircraft);
            CHECK(std::count_if(view.motion.tracks.begin(),view.motion.tracks.end(),
                                [](auto& t){return t.kind==MotionLayer::Rotate;})>=2);
            auto base=view.pixels;
            view.motion.paint(view.pixels.data(),view.width,view.height,5500,view.brightness);
            CHECK(view.pixels!=base);
            view.motion.restore(view.pixels.data(),view.width);
            CHECK(view.pixels==base);
            q.animate=false;
            CHECK(view.render(radar,q,1280,720,utc+1) && view.motion.tracks.empty());
        }
        {
            // Inject completed layers so the offline suite exercises exactly
            // the same binding path as a live widget, without fetching tiles.
            Config q=desk;q.skin=Skin::Quasar;q.setReading(Roads,true);
            q.topography=q.waterways=true;
            SaverFrame widget;widget.widget=true;
            auto& v=widget.survey;
            CHECK(widget.render(demo,q,800,450,utc,1000));
            CHECK(v.radius<=detailMapMiles && !v.streetView.source);
            auto mask=std::make_shared<StreetRaster>();
            mask->center=q.place;mask->width=v.mapWidth;mask->height=v.mapHeight;mask->radius=v.radius;
            mask->ink.resize(size_t(v.mapWidth)*v.mapHeight,50);
            auto shore=std::make_shared<StreetRaster>(*mask);
            shore->ink.assign(shore->ink.size(),1);
            mask->shore=shore;
            v.manual.streets=mask;v.manual.contours=shore;
            auto offline=widget.pixels;
            CHECK(widget.render(demo,q,800,450,utc,1000));
            CHECK(v.streetView.source==mask && v.shoreView.source==shore && v.contourView.source==shore);
            CHECK((v.base.transport&MapLayer::FineShore) && !(v.base.transport&MapLayer::Highways));
            CHECK(widget.pixels!=offline);
            CHECK(v.shoreView.shoreColor(0x111111,129,q.skin)==0x042e39);
            CHECK(v.shoreView.shoreColor(0x042e39,1,q.skin)==0x111111);
            CHECK(v.contourView.tint(0x042e39,160,q.skin)!=0x042e39);
            q.waterways=q.topography=false;
            CHECK(widget.render(demo,q,800,450,utc,1000));
            CHECK(v.streetView.source && !v.shoreView.source && !v.contourView.source);
            q.setReading(Roads,false);
            CHECK(widget.render(demo,q,800,450,utc,1000));
            CHECK(!v.streetView.source && !(v.base.transport&MapLayer::FineShore));
            q.waterways=q.topography=true;
            mask->center.lat+=10;shore->center.lat+=10;
            CHECK(widget.render(demo,q,800,450,utc,1000));
            CHECK(!v.streetView.source && !v.shoreView.source && !v.contourView.source);
        }
        for(auto grid:{Grid{240,1,1},Grid{400,1,1},Grid{400,2,1},Grid{400,2,2},Grid{320,4,1}}){
            demo.layout.grid=grid;
            demo.arrange(desk);
            auto w=grid.width(),h=grid.height();
            vector<uint32_t> plain;
            for(auto style:{Skin::Default,Skin::Evangelion,Skin::Polar,Skin::Techtronic,Skin::FrutigerAero,Skin::Amp,Skin::Jet,Skin::Quasar}){
                desk.skin=style;desk.color=desk.skinPrimary();
                SaverFrame widget;widget.widget=true;
                CHECK(widget.render(demo,desk,w,h,utc,1000));
                auto& v=widget.survey;
                CHECK(v.widget && v.bars==1 && v.top>v.left && v.top<h/4);
                CHECK(widget.atlas.size==grid.cell && v.top==grid.px(grid.rows==1?53:58));
                for(int row=0;row<v.top;row++){
                    auto p=v.header.begin()+size_t(row)*w;
                    CHECK(std::equal(p,p+grid.cell,widget.atlas.pixels+row*grid.cell));
                    CHECK(std::all_of(p+grid.cell,p+w,[](auto pixel){return !pixel;}));
                }
                CHECK(widget.pixels.size()==size_t(w)*h && widget.pixels.front()==0);
                CHECK(v.left+v.mapWidth+(v.sideGap+v.sideWidth)*v.unit<=w);
                CHECK(v.top+v.mapHeight>=h-v.left-1 && v.top+v.mapHeight<=h);
                CHECK(widget.mapType==Aircraft && v.targets[v.focus].item.airPriority==AirPriority::Fire);
                CHECK(std::any_of(v.header.begin(),v.header.end(),[](unsigned p){return p>>24;}));
                if(!style)plain=widget.pixels;
                else CHECK(widget.pixels!=plain);
                if(style==Skin::Evangelion)CHECK(desk.theme()->tacticalMap);
                if(style==Skin::Techtronic){
                    auto begin=widget.pixels.begin()+v.header.size();
                    CHECK(std::count(begin,widget.pixels.end(),0u)>(widget.pixels.end()-begin)/3);
                    for(auto it=begin;it!=widget.pixels.end();++it){
                        auto p=*it;
                        CHECK(std::max({p>>16&255,p>>8&255,p&255})<=p>>24);
                    }
                }
                desk.setReading(Clock,false);
                CHECK(widget.render(demo,desk,w,h,utc+1,2000));
                CHECK(!v.bars && v.top==v.left);
                desk.setReading(Clock,true);
            }
        }
    }
    // Only the single top row pages. Rotating extra bars, holding the row
    // and resuming it must leave the underlying tour intact.
    {
        Config opt;opt.setAllReadings(false);opt.fullMap=true;opt.switchSeconds=10;
        CHECK(!opt.shuffle);
        opt.setReading(Aircraft,true);
        Model m;m.layout.grid=Grid{400,1,1};m.air.select(opt.place);m.air.feed.ok=true;
        m.air.feed.planes.push_back({L"PLANE",4,90,40,2500,135,0});
        for(auto id:{Julian,GpsWeek}){
            opt.setReading(id,true);Panel p;p.auxiliary=id;m.layout.strips.push_back(p);
        }
        clocks(m.instruments,opt,utc);
        SaverFrame desktop;desktop.widget=true;
        auto time=utc-utc%20;
        CHECK(desktop.render(m,opt,400,344,time,1000));
        CHECK(desktop.survey.bars==1 && desktop.displayed[Julian]);
        auto first=desktop.survey.phaseStart;
        CHECK(desktop.render(m,opt,400,344,time+10,1200));
        CHECK(desktop.displayed[GpsWeek] && desktop.survey.phaseStart==first);
        CHECK(desktop.mapType==Aircraft && desktop.survey.position==1);
        m.layout.held=true;
        CHECK(desktop.render(m,opt,400,344,time+30,1300));
        auto paused=desktop.displayed;CHECK(paused[GpsWeek]);
        CHECK(desktop.render(m,opt,400,344,time+40,1400));
        CHECK(desktop.displayed==paused && desktop.mapType==Aircraft);
    }
    // A selected aircraft crossing a city's right-hand label must not
    // cause a replacement label to appear on the other side.
    {
        Config opt;opt.setAllReadings(false);opt.fullMap=true;opt.setReading(Aircraft,true);
        FullMapView v;v.widget=true;v.resize(800,344,0,400);v.config=opt;
        v.radius=v.home=20;v.focus=0;v.featured=Aircraft;v.position=1;v.focusAt=10000;
        Contact p;p.name=L"FLY";p.miles=3;
        v.targets.push_back({Aircraft,p,3.,0.,90.});
        v.targets[0].plotted={3,0,utc,90};
        vector<uint32_t> before,after;
        v.paint(before,1000);
        v.base.cities.clear();v.base.summits.clear();v.base.lookouts.clear();v.base.airports.clear();
        float zoom=float(v.base.range/v.radius);
        v.base.cities.push_back({122/zoom,62/zoom,99,L"ARCADIA"});
        v.paint(before,1100);
        double scale=v.mapHeight/(2*v.radius);
        v.targets[0].plotted={148/scale,-62/scale,utc,90};
        v.paint(after,1200);
        int x=v.left+v.mapWidth/2+122,y=v.top+v.mapHeight/2+62;
        for(int j=-11;j<=11;++j){
            int at=(y+j)*v.width+x;
            CHECK(std::equal(before.begin()+at-64,before.begin()+at,after.begin()+at-64));
        }
    }
    // The preview and actual visits share the same plan, including the
    // regional AQI stop and the wrap back to the local layer.
    {
        Config options;options.setAllReadings(false);options.fullMap=true;
        for(auto id:{Aircraft,PollutionMap,Radar,Wildfires,Fires,Quakes})options.setReading(id,true);
        Model local;local.air.select(options.place);local.air.feed.ok=true;
        for(int i=0;i<10;++i)
            local.air.feed.mapPlanes.push_back({format(L"FLT-%d",i),i<7?2.+i:24.,0.,90.});
        auto grid=std::make_shared<AirField>();grid->values.fill(88);
        local.layers.clouds=grid;local.layers.cloudsAt=local.layers.firesAt=utc;
        local.instruments[PollutionMap].airField=grid;local.instruments[PollutionMap].stamp=utc;
        local.instruments[Radar].frames.emplace_back(65536,0xff002244);
        local.instruments[Radar].range=40;
        auto lines=std::make_shared<RegionalLayers::Boundaries>();
        (*lines)[L"REGION"]={utc,{{{5,4},{9,4},{8,7},{5,4}}}};
        local.layers.fires=lines;
        for(auto id:{Fires,Wildfires,Quakes}){
            auto& item=local.instruments[id];item.kind=Instrument::Map;
            Contact pt;pt.name=readingName(id);pt.utc=utc;pt.bearing=40;
            pt.miles=id==Quakes?480:id==Wildfires?9:5;
            if(id==Wildfires)pt.incidentId=L"REGION";
            item.points.push_back(pt);
        }
        FullMapView view;view.resize(1280,720,2);
        vector<uint32_t> pixels;
        view.collect(local,options,utc,1000);view.paint(pixels,1000);
        CHECK(view.featured==Aircraft && !view.base.airField && view.clouds && view.boundaries);
        CHECK(std::count_if(view.targets.begin(),view.targets.end(),[&](const auto& t){
            return t.type==Aircraft && view.inFrame(t);})==10);
        CHECK(view.opacity(Fires)>view.opacity(Quakes) && view.opacity(Fires)<view.opacity(Wildfires));
        CHECK(view.opacity(Fires)<.7f && view.opacity(Wildfires)>.8f);
        CHECK(view.upcoming[0]==Fires && view.upcoming[1]==Wildfires && view.upcoming[2]==PollutionMap);
        bool aqi=false;
        for(int step=0;step<5;++step){
            auto previous=view.featured;
            auto next=view.upcoming;
            Tick t=0;
            for(int visits=0;visits<16 && view.featured==previous;++visits){
                t=view.moving?view.phaseStart+view.duration:view.focusAt;
                view.advance(t);
            }
            CHECK(view.featured==next[0] && view.upcoming[0]==next[1] && view.upcoming[1]==next[2]);
            CHECK(view.priorQueue==next && !view.moving);
            view.paint(pixels,t+180);
            CHECK(view.clouds && view.boundaries && !view.radar.empty());
            if(view.featured==PollutionMap){
                CHECK(view.base.airField==grid && view.focus>=view.targets.size() && view.radius==84);
                CHECK(view.focusAt>=t+10000);aqi=true;
            }else CHECK(!view.base.airField);
        }
        CHECK(aqi && view.featured==Aircraft);
        options.setAllReadings(false);options.setReading(PollutionMap,true);
        FullMapView only;only.resize(1280,720,0);
        only.collect(local,options,utc,1000);only.paint(pixels,1000);
        CHECK(only.featured==PollutionMap && only.singleCategory() && only.base.airField==grid);
        CHECK(!only.clouds && !only.boundaries && only.radar.empty() && only.upcoming[0]==Count);
        // Full maps blend the AQI honeycomb back into untouched geography
        // outside a centered circle. Neither aspect ratio stretches the mask.
        for(auto size:{std::pair{1200,400},std::pair{300,450}}){
            auto [w,h]=size;
            PollutionMask mask(w,h,84);
            float r=84.f*std::min(w,h)/h;
            CHECK(mask.opacity(0,0)==1 && mask.opacity(0,r*.7f)==1);
            CHECK(mask.opacity(r*.9f,0)>0 && mask.opacity(r*.9f,0)<1);
            CHECK(mask.opacity(0,r*.9f)==mask.opacity(r*.9f,0));
            CHECK(mask.opacity(r*1.01f,0)==0 && mask.opacity(r*.8f,r*.8f)==0);
            MapLayer clean,overlay;
            CHECK(clean.prepare(options.place,84,320,false,0,nullptr,w,h));
            CHECK(overlay.prepare(options.place,84,320,false,0,grid,w,h));
            auto middle=size_t(h/2)*w+w/2;
            CHECK(overlay.pixels[middle]!=clean.pixels[middle]);
            for(int y=0;y<h;y+=5)for(int x=0;x<w;x+=5){
                auto index=size_t(y)*w+x;
                if(std::hypot(x+.5-w/2,y+.5-h/2)>=std::min(w,h)/2+1)
                    CHECK(overlay.pixels[index]==clean.pixels[index]);
            }
        }
        CHECK(PollutionMask(1000,600,84).opacity(139,83)==1);
        options.setReading(PollutionMap,false);options.setReading(Radar,true);
        only.collect(local,options,utc+7300,7301000);only.paint(pixels,7301000);
        CHECK(!only.clouds && !only.pollution && !only.base.airField && only.featured==Count);
    }
    // The first visible grid edge can be horizontal or vertical. On both
    // surfaces the whole cloud layer should already be gone at that point.
    for(auto size:{std::pair{3440,1440},std::pair{1600,400},std::pair{400,700}}){
        FullMapView v;v.widget=size.first!=3440;v.resize(size.first,size.second,3,400);
        auto grid=std::make_shared<AirField>();grid->values.fill(100);
        v.clouds=grid;
        double edge=std::min(84.,140.*v.mapHeight/v.mapWidth);
        float prior=1;
        for(int step=1;step<=105;++step){
            v.radius=edge*step*.01;
            float opacity=v.cloudOpacity();
            CHECK(opacity<=prior && opacity>=0);
            if(step<=50)CHECK(opacity==.5f);
            if(step==76)CHECK(std::abs(opacity-.25f)<.001f);
            if(step>=97)CHECK(opacity==0);
            prior=opacity;
        }
    }
    {
        FullMapView v;v.resize(960,540,0);
        auto grid=std::make_shared<AirField>();grid->values.fill(100);
        vector<uint32_t> clean,weather;
        v.home=v.radius=110;
        v.paint(clean,1000);
        v.clouds=grid;v.paint(weather,1100);
        CHECK(clean==weather);
        // Even a fully painted rain tile leaves its sides and corners clear.
        v.radar.assign(256*256,0xff00aaff);v.radarRange=55;
        v.paint(weather,1200);
        int lit=0,half=v.mapHeight/4;
        for(int y=-half;y<half;++y)for(int x=-half;x<half;++x){
            size_t i=size_t(v.top+v.mapHeight/2+y)*v.width+v.left+v.mapWidth/2+x;
            if(x*x+y*y>=half*half)CHECK(clean[i]==weather[i]);
            if(x*x+y*y<half*half/4 && clean[i]!=weather[i])++lit;
        }
        CHECK(lit>half*half/3);
        v.radar.clear();v.radarRange=0;
        v.home=v.radius=12;
        v.paint(weather,1300);v.clouds.reset();v.paint(clean,1400);
        CHECK(clean!=weather);
    }
    // The equatorial guide follows Jupiter's axis. Synthetic moons sit
    // far outside the sampled box so the old range rings would stand out.
    {
        Config options;options.fullMap=true;options.setAllReadings(false);options.setReading(Juno,true);
        Model sky;auto& j=sky.instruments[Juno];j.kind=Instrument::Jovian;
        j.jovian=std::make_shared<JovianView>();
        auto& planet=*j.jovian;planet.radius=10;
        planet.moons={{{-110,-45},{-100,45},{100,-45},{110,45}}};
        FullMapView v;v.resize(1280,720,0);
        vector<uint32_t> pixels;
        for(float angle:{0.f,90.f}){
            planet.northAngle=angle;
            v.collect(sky,options,utc,1000);v.paint(pixels,1000);
            CHECK(v.featured==Juno);
            int reachX=0,reachY=0;
            for(int y=-120;y<=120;++y)for(int x=-120;x<=120;++x){
                size_t i=size_t(v.top+v.mapHeight/2+y)*v.width+v.left+v.mapWidth/2+x;
                if((pixels[i]&0xffffff)==0x02070e)continue;
                reachX=std::max(reachX,std::abs(x));reachY=std::max(reachY,std::abs(y));
            }
            if(angle==0)CHECK(reachX>1.9*reachY && reachY>20 && reachX<105);
            else CHECK(reachY>1.9*reachX && reachX>20 && reachY<105);
        }
    }
    // Do not poll hidden ordinary feeds. Reserve one upcoming card on
    // the same queue that Layout consumes, and keep alert sources live.
    {
        Config cfg;cfg.setAllReadings(false);cfg.priority=false;
        for(auto id:{Aircraft,Marine,Weather,Quakes,Lightning,Alerts,SpaceWx,Dsn,Juno,Planets,Orbitals,
                     Parks,GridCapacity,Radar,Latency,Adapter})cfg.setReading(id,true);
        Instruments plan;Model view;auto& layout=view.layout;
        layout.grid=Grid{400,1,1};layout.focus=Marine;layout.queue={GridCapacity,Dsn};
        layout.focusAt=11000;plan.now=utc;
        plan.plan(view,cfg,1000,false,nullptr);
        CHECK(plan.demand[Marine] && !plan.demand[Aircraft] && !plan.demand[Dsn] && !plan.demand[Weather]);
        for(auto id:{Quakes,Lightning,Alerts,SpaceWx})CHECK(plan.demand[id]);
        plan.plan(view,cfg,6100,false,nullptr);
        CHECK(plan.demand[Dsn] && layout.queue.back()==Dsn && !plan.demand[GridCapacity]);
        layout.held=true;plan.plan(view,cfg,9000,false,nullptr);
        CHECK(!plan.demand[Dsn] && plan.demand[Marine]);
        cfg.fullMap=true;ReadingSet wall;wall.set(Adapter);
        plan.plan(view,cfg,10000,false,&wall);
        CHECK(plan.demand[Aircraft] && plan.demand[Marine] && plan.demand[Radar] && plan.demand[Parks]);
        CHECK(!plan.demand[Dsn] && plan.demand[Juno] && plan.demand[Planets] && plan.demand[Orbitals] && !plan.demand[GridCapacity] && plan.demand[Adapter]);
        cfg.setReading(Quakes,false);cfg.setReading(Parks,false);cfg.setReading(Juno,false);
        plan.plan(view,cfg,11000,false,&wall);
        CHECK(!plan.demand[Quakes] && !plan.demand[Parks] && !plan.demand[Juno]);
        plan.plan(view,cfg,12000,true,nullptr);
        CHECK(plan.demand[Lightning] && !plan.demand[Adapter] && !plan.demand[Marine]);
        cfg.setAllReadings(false);cfg.fullMap=false;cfg.setReading(Dsn,true);cfg.setReading(Marine,true);
        layout.held=false;layout.queue.clear();layout.focusAt=18000;
        plan.plan(view,cfg,14000,false,nullptr);
        CHECK(plan.demand[Dsn] && layout.queue.size()==1 && layout.queue.back()==Dsn);
        cfg.setReading(Dsn,false);cfg.setReading(Latency,true);layout.nextBar=Latency;layout.stripAt=21000;
        plan.plan(view,cfg,15000,false,nullptr);
        CHECK(!plan.demand[Dsn] && !plan.demand[Latency]);
        plan.plan(view,cfg,16500,false,nullptr);
        CHECK(plan.demand[Latency]);
    }

    CHECK(map.opacity(Aircraft)==1 && map.opacity(Radar)==1 && !map.animating());
    return 0;
}

static int testSaver(){
    using Cmd=SaverCommand;
    CHECK(Cmd::parse(L"").mode==Cmd::Configure);
    CHECK(Cmd::parse(L" /S ").mode==Cmd::Run && Cmd::parse(L"-s").mode==Cmd::Run);
    CHECK(Cmd::parse(L"/c").mode==Cmd::Configure);
    auto settings=Cmd::parse(L"/C:123");
    CHECK(settings.mode==Cmd::Configure && UINT_PTR(settings.parent)==123);
    for(auto option:{L"/p 12345",L"/p:12345",L"-P  12345 "}){
        auto p=Cmd::parse(option);
        CHECK(p.mode==Cmd::Preview && UINT_PTR(p.parent)==12345);
    }
    for(auto bad:{L"/",L"/p",L"/p 0",L"/p -2",L"/p:555x",L"/p 18446744073709551616",
                  L"/s foo",L"/settings",L"--startup",L"/z"})
        CHECK(Cmd::parse(bad).mode==Cmd::Invalid);
    // Use only synthetic local values, even on a machine with no display sensors.
    Config c;c.setAllReadings(false);c.setReading(Weather,true);c.setReading(Moon,true);
    c.locks.set(Weather);
    c.scale=75; // A 480-pixel portrait preview fits the two-column feature at 75%.
    Tick utc=parseLaunchTime(L"2026-12-16T23:59:59Z");
    Model m;m.viewUtc=utc;
    m.sample[Weather].digits=L"18";m.sample[Weather].unit=L"°C";m.sample[Weather].title=L"WEATHER";
    ephemeris(m.instruments,c.place,utc);
    m.sample.extraViews={Moon};
    SaverFrame frame;
    for(auto size:{SIZE{960,540},SIZE{480,800},SIZE{1344,420}}){
        int w=size.cx,h=size.cy;
        m.layout.grid=SaverFrame::gridFor(w,h);m.arrange(c);
        CHECK(m.layout.shows(Weather) && m.layout.shows(Moon));
        CHECK(frame.render(m,c,w,h,utc) && frame.pixels.size()==size_t(w)*h);
        CHECK(frame.featured==Moon && frame.sides==vector<Metric>{Weather});
        auto& image=frame.pixels;
        CHECK(!image.front() && !image.back());
        auto red=[](uint32_t px){return (px>>16)>170 && ((px>>8)&255)<90;};
        CHECK(std::count_if(image.begin(),image.begin()+w*(h/6),red)>35);
        // Find the bottom of the bright instrument strokes before projection.
        // Reflections should be visibly separated and dimmer than the wall.
        int bottom=0;
        for(int y=h/2;y<h;y++)for(int x=0;x<w;x++)
            if(((frame.flat[y*w+x]>>16)&255)>175)bottom=y;
        CHECK(bottom>h/2);
        unsigned reflected=0;
        for(int y=bottom+h/75;y<h;y++)for(int x=w/4;x<3*w/4;x++)
            reflected=std::max(reflected,image[y*w+x]>>16);
        CHECK(reflected>48 && reflected<165);
        auto previous=image;
        CHECK(frame.render(m,c,w,h,utc+1));
        CHECK(!std::equal(image.begin(),image.begin()+w*(h/6),previous.begin()));
        CHECK(std::equal(image.begin()+w*(h/4),image.end(),previous.begin()+w*(h/4)));
    }
    {
        Config eva=c;eva.skin=Skin::Evangelion;eva.animate=true;
        m.layout.grid=SaverFrame::gridFor(960,540);m.arrange(eva);
        frame.atlas.motion.live=true;
        CHECK(frame.render(m,eva,960,540,utc));
        CHECK(frame.atlas.motion.candidates==0);
        auto& layer=frame.motion;
        CHECK(std::none_of(layer.tracks.begin(),layer.tracks.end(),[](auto& t){return t.kind==MotionLayer::Sweep;}));
        auto base=frame.pixels;
        Surface out;CHECK(out.resize(Grid{320,3,3}) && out.pixelCount()>=base.size());
        std::copy(base.begin(),base.end(),out.pixels);
        for(Tick t=1000;t<1300;t+=40){
            if(t==1000 || t==1160)frame.present(out.dc,{0,0,960,540},t);
            else frame.animate(out.dc,{0,0,960,540},t);
            GdiFlush();
            CHECK(frame.pixels==base);
            layer.paint(frame.pixels.data(),960,540,t,frame.brightness);
            CHECK(frame.pixels!=base);
            CHECK(std::equal(frame.pixels.begin(),frame.pixels.end(),out.pixels,
                  [](unsigned a,unsigned b){return !((a^b)&0xffffff);}));
            layer.restore(frame.pixels.data(),960);
        }
        frame.atlas.motion.live=false;
    }
    // The centered visualization takes both rows. Banks stay horizontal
    // even when more map readings are enabled than can fit beside it.
    {
        Config space;space.selectMode(SpaceMode);space.shuffle=true;
        space.scale=175; // Six columns and a launch strip at 3440 x 1440.
        Model sky;sky.viewUtc=utc;ephemeris(sky.instruments,space.place,utc);
        sky.sample.extraViews={Moon,Sun,Daylight,Planets,Meteors,StarChart,Dsn,Juno,SpaceWx,Iss};
        sky.instruments[StarChart]=starChart(space.place,utc);
        projectJuno(sky.instruments[Juno],space.place,utc);
        auto& solar=sky.instruments[SpaceWx];solar.kind=Instrument::Chart;
        solar.trace={1,5,2,4,3};solar.headline=L"5";
        sky.instruments[Iss].kind=Instrument::Table;
        sky.instruments[Dsn].kind=Instrument::Table;
        sky.strip={L"demo",L"JAXA",L"Demo flight",L"Japan",L"12:00",L"T-1h",L"GO"};
        auto& layout=sky.layout;
        layout.grid=SaverFrame::gridFor(3440,1440);
        layout.focus=Moon;layout.stripAt=1000;sky.arrange(space);
        CHECK(layout.strips.size()==1 && layout.strips.front().launch);
        SaverFrame wall;
        // In the Space layout the launch strip should sit closer to UTC
        // than the lower panels do to their reflections.
        auto spacing=[&]{
            int w=wall.width,h=wall.height;
            auto lit=[&](int y,int threshold){
                auto row=wall.pixels.begin()+y*w;
                return std::any_of(row+w/3,row+2*w/3,[=](auto p){return int(p>>16)>threshold;});
            };
            int clock=h*13/100,first=clock,last=h-1;
            while(clock>0 && !lit(clock,160))--clock;
            while(first<h && !lit(first,160))++first;
            while(last>0 && !lit(last,160))--last;
            int reflection=last+h/50;
            while(reflection<h && !lit(reflection,45))++reflection;
            return clock>h/10 && first-clock>h/100 && first<last && reflection<h &&
                   first-clock<reflection-last;
        };
        CHECK(wall.render(sky,space,3440,1440,utc));
        CHECK(spacing());
        CHECK(wall.width==3440 && wall.height==1440 && wall.bandSlot==0);
        CHECK(wall.featured==Moon && wall.sides.size()==8);
        {
            Config q=space;q.skin=Skin::Quasar;q.color=q.skinPrimary();
            q.scale=125;
            SaverFrame flat;
            CHECK(flat.render(sky,q,1920,1080,utc));
            CHECK(flat.featured==Moon && flat.sides.size()>4 && flat.sides.size()<=12);
            CHECK(flat.panelWidth==400 && flat.stripSlots.size()==1);
            for(auto id:flat.sides)CHECK(flat.displayed[id] && id!=Moon);
            CHECK(std::set<Metric>(flat.sides.begin(),flat.sides.end()).size()==flat.sides.size());
            // UI scale changes the number of slots, never the clock raster.
            auto clocks=vector<uint32_t>(flat.pixels.begin(),flat.pixels.begin()+1920*132);
            q.scale=150;
            CHECK(flat.render(sky,q,1920,1080,utc));
            CHECK(flat.panelWidth==480 && flat.wingColumns==1 && flat.sides.size()==4);
            CHECK(std::equal(clocks.begin(),clocks.end(),flat.pixels.begin()));
            auto sparse=sky;
            sparse.layout.panels.resize(2);sparse.layout.strips.clear();
            CHECK(flat.render(sparse,q,1920,1080,utc));
            CHECK(flat.panelWidth==480 && flat.sides.size()<=2 && flat.stripSlots.empty());
            CHECK(std::equal(clocks.begin(),clocks.end(),flat.pixels.begin()));
            // The ultrawide wall has room for three regular columns on
            // either side, but the outer one belongs to Quasar's meters.
            auto busy=sky;
            busy.layout.strips.resize(14,busy.layout.strips.front());
            busy.layout.strips.back()=Panel{};
            busy.layout.strips.back().graph=Cpu;
            busy.history[Cpu]={1,3,4,7,6,4,3,2};
            q.shuffle=false;q.mask|=bit(Cpu);
            CHECK(flat.render(busy,q,3440,1440,utc));
            CHECK(flat.wingColumns==1 && flat.rowColumns()==4 && flat.displayed[Cpu]);
            CHECK(flat.stripSlots.size()==8 && flat.bankMeters.size()==1);
            auto first=flat.stripSlots;
            busy.layout.held=true;
            flat.chooseSides(busy.layout,q,utc+q.switchSeconds);
            CHECK(flat.stripSlots==first);
            busy.layout.held=false;
            std::set<size_t> seen(first.begin(),first.end());
            for(int turn=1;turn<=3;++turn){
                auto old=flat.stripSlots;
                flat.chooseSides(busy.layout,q,utc+turn*q.switchSeconds);
                CHECK(flat.stripSlots.size()==8);
                size_t changed=0;
                for(size_t i=0;i<old.size();++i)changed+=old[i]!=flat.stripSlots[i];
                CHECK(changed==2);
                seen.insert(flat.stripSlots.begin(),flat.stripSlots.end());
            }
            CHECK(seen.size()==14);
            // With no narrow instruments there can be two regular columns.
            // A partly filled third band never adds height below the feature.
            busy.history[Cpu].clear();
            q.scale=100;
            CHECK(flat.render(busy,q,3440,1440,utc));
            CHECK(flat.wingColumns==2 && flat.rowColumns()==6 && flat.stripSlots.size()==12);
            busy.layout.strips.resize(8);
            flat.chooseSides(busy.layout,q,utc);
            CHECK(flat.stripSlots.size()==6);
            q.scale=150;
            q.fullMap=true;
            CHECK(flat.render(sky,q,1920,1080,utc));
            CHECK(flat.survey.bars==1 && flat.survey.stripHeight==75);
        }
        CHECK(std::find(wall.sides.begin(),wall.sides.end(),wall.featured)==wall.sides.end());
        CHECK(std::set<Metric>(wall.sides.begin(),wall.sides.end()).size()==8);
        {
            Config eva=space;eva.skin=Skin::Evangelion;eva.animate=true;
            SaverFrame lit;lit.atlas.motion.live=true;
            CHECK(lit.render(sky,eva,3440,1440,utc));
            // Only the launch bar sweeps, even with nine panel headers.
            CHECK(lit.atlas.motion.candidates==1);
            CHECK(std::count_if(lit.motion.tracks.begin(),lit.motion.tracks.end(),
                                [](auto& t){return t.kind==MotionLayer::Sweep;})==1);
        }
        space.locks.set(Iss);
        space.scale=100; // Four columns on a 1280-pixel display.
        CHECK(wall.render(sky,space,1280,720,utc+1) && wall.sides.size()==4);
        CHECK(spacing());
        CHECK(std::find(wall.sides.begin(),wall.sides.end(),Iss)!=wall.sides.end());
        auto before=wall.sides;
        layout.held=true;
        layout.moveAt+=5000;
        CHECK(wall.render(sky,space,1280,720,wall.changeAt+1));
        CHECK(wall.sides==before && wall.featured==Moon);
        layout.held=false;
        space.shuffle=false;
        CHECK(wall.render(sky,space,1280,720,wall.changeAt+2) && wall.featured!=Moon);
        space.shuffle=true;
        std::set<Metric> plots;
        for(int i=0;i<12;i++){
            plots.insert(wall.chooseFeature(sky,space,wall.changeAt).focus);
            wall.chooseSides(layout,space,utc);
            CHECK(wall.sides.size()==4 && std::find(wall.sides.begin(),wall.sides.end(),wall.featured)==wall.sides.end());
        }
        for(auto id:{Daylight,Planets,Juno,Sun,Moon,StarChart,SpaceWx})CHECK(plots.count(id));
        CHECK(!plots.count(Meteors) && !plots.count(Iss));
        // With only plain readings, the original moving strip layout applies.
        sky.sample.extraViews.clear();
        layout.grid=SaverFrame::gridFor(800,800);
        layout.panels.assign(4,Panel{});
        int idx=0;
        for(auto id:{Weather,Cpu,Ram,Gpu})layout.panels[idx++].focus=id;
        CHECK(wall.render(sky,space,800,800,utc+1) && wall.bandSlot==0 && wall.featured==Count);
        layout.stripAt+=1000;
        CHECK(wall.render(sky,space,800,800,utc+2) && wall.bandSlot>0);
        int previous=wall.bandSlot;
        layout.held=true;layout.stripAt+=1000;
        CHECK(wall.render(sky,space,800,800,utc+3) && wall.bandSlot==previous);
        layout.held=false;space.shuffle=false;
        CHECK(wall.render(sky,space,800,800,utc+4) && wall.bandSlot==0);
        CHECK(layout.strips.size()==1 && layout.strips.front().launch);
    }
    // A history strip can supply the entire feature without any large panels.
    {
        Model graph;Config pc;pc.setAllReadings(false);pc.setReading(Cpu,true);pc.graph=true;
        pc.scale=90;
        graph.layout.grid=SaverFrame::gridFor(960,540);
        graph.layout.strips.emplace_back().graph=Cpu;graph.history[Cpu]={20,55,12,60};
        graph.sample[Cpu].digits=L"60";graph.sample[Cpu].title=L"CPU";
        SaverFrame wall;
        CHECK(wall.render(graph,pc,960,540,utc) && wall.featured==Cpu && wall.sides.empty());
        CHECK(std::none_of(wall.atlas.pixels,wall.atlas.pixels+wall.atlas.pixelCount(),[](auto pixel){return pixel!=0;}));
        CHECK(std::any_of(wall.pixels.begin()+960*200,wall.pixels.begin()+960*400,[](auto p){return p!=0;}));
    }
    {
        // Quasar reflects the lower edge of the wall and map. The reflection
        // fades back to charcoal before the bottom edge.
        Config q;q.setAllReadings(false);q.skin=Skin::Quasar;q.color=q.skinPrimary();
        q.setReading(PollutionMap,true);
        Model demo;demo.viewUtc=utc;demo.layout.grid=SaverFrame::gridFor(1280,720);
        auto field=std::make_shared<AirField>();
        field->values.fill(32);field->peak=31;field->values[field->peak]=116;
        auto& air=demo.instruments[PollutionMap];air.kind=Instrument::AirMap;air.airField=field;
        air.aqi=32;air.unit=L"US AQI";air.stamp=utc;
        demo.sample.extraViews={PollutionMap};demo.arrange(q);
        SaverFrame frame;
        CHECK(frame.render(demo,q,1280,720,utc));
        CHECK(frame.featured==PollutionMap && frame.displayed[PollutionMap]);
        auto lit=[](unsigned pixel){return (pixel&0xffffff)!=0x111111;};
        CHECK(std::none_of(frame.flat.begin()+1280*646,frame.flat.end(),lit));
        CHECK(std::any_of(frame.pixels.begin()+1280*646,frame.pixels.begin()+1280*708,lit));
        CHECK((frame.pixels.back()&0xffffff)==0x111111);
        auto first=frame.pixels;
        field->values[field->peak]=190;
        CHECK(frame.render(demo,q,1280,720,utc));
        CHECK(!std::equal(first.begin()+1280*220,first.begin()+1280*570,frame.pixels.begin()+1280*220));
        q.fullMap=true;
        CHECK(frame.render(demo,q,1280,720,utc));
        int edge=frame.survey.mapHeight+frame.survey.top;
        CHECK(edge>635 && edge<660);
        CHECK(std::any_of(frame.pixels.begin()+1280*(edge+16),frame.pixels.end(),
                          [](unsigned p){return (p&0xffffff)!=0x111111;}));
        CHECK((frame.pixels.back()&0xffffff)==0x111111);
    }
    // A black background and ticking clock remain with all readings disabled.
    c.setAllReadings(false);
    m.layout.grid=SaverFrame::gridFor(960,540);m.update(c,{},1000);
    CHECK(frame.render(m,c,960,540,utc));
    CHECK(std::any_of(frame.pixels.begin(),frame.pixels.end(),[](auto p){return p!=0;}));
    CHECK(std::none_of(frame.pixels.begin(),frame.pixels.begin()+960*100,[](auto p){return p!=0;}));
    CHECK(std::none_of(frame.pixels.end()-960*100,frame.pixels.end(),[](auto p){return p!=0;}));

    // Check the real input procedure with hidden windows. No cursor motion,
    // foreground changes or screen covering during automated tests.
    ScreenSaver saver;
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpfnWndProc=ScreenSaver::proc;wc.lpszClassName=L"NORAD@home.SaverTest";
    CHECK(RegisterClassW(&wc));
    saver.owner=CreateWindowExW(0,L"STATIC",nullptr,WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,nullptr);
    auto window=CreateWindowExW(0,wc.lpszClassName,nullptr,WS_POPUP,0,0,100,100,nullptr,nullptr,wc.hInstance,&saver);
    CHECK(window && saver.owner);
    POINT p{30,20};CHECK(ClientToScreen(window,&p));saver.mouse=p;
    MSG msg{};
    SendMessageW(window,WM_MOUSEMOVE,0,MAKELPARAM(30,20));
    CHECK(!PeekMessageW(&msg,saver.owner,exitSaverMsg,exitSaverMsg,PM_REMOVE));
    for(UINT event:{WM_MOUSEMOVE,WM_KEYDOWN,WM_LBUTTONDOWN,WM_ACTIVATE,WM_CLOSE}){
        saver.leaving=false;
        SendMessageW(window,event,event==WM_KEYDOWN?VK_ESCAPE:0,MAKELPARAM(31,20));
        CHECK(saver.leaving && PeekMessageW(&msg,saver.owner,exitSaverMsg,exitSaverMsg,PM_REMOVE));
    }
    // Render into a hidden window. The UI keeps its previous wall until
    // a complete replacement arrives, and waiting samples coalesce.
    saver.window=window;saver.leaving=false;saver.display={0,0,640,360};
    saver.liveMotion=true;saver.desktop=m.layout;
    c.skin=Skin::Evangelion;c.animate=true;c.brightness=65;c.setReading(Weather,true);
    m.sample[Weather].digits=L"18";m.sample[Weather].unit=L"°C";m.sample[Weather].title=L"WEATHER";
    m.layout.focus=Weather;m.layout.grid=SaverFrame::gridFor(640,360);m.arrange(c);
    auto pumpUntil=[&](auto done){
        Tick limit=GetTickCount64()+5000;
        while(!done() && GetTickCount64()<limit){
            if(PeekMessageW(&msg,window,0,0,PM_REMOVE))DispatchMessageW(&msg);
            else MsgWaitForMultipleObjects(0,nullptr,FALSE,5,QS_ALLINPUT);
        }
        return done();
    };
    saver.update(m,c);
    CHECK(saver.image.pixels.empty());
    CHECK(pumpUntil([&]{return saver.ticking;}));
    CHECK(saver.image.brightness==65 && !saver.image.motion.tracks.empty());
    auto original=saver.image.pixels;
    for(int level=70;level<=80;++level){c.brightness=level;saver.update(m,c);}
    CHECK(saver.image.pixels==original);
    CHECK(pumpUntil([&]{return saver.ready;}));
    CHECK(saver.image.pixels==original && saver.ticking);
    CHECK(pumpUntil([&]{return saver.image.brightness==80;}));
    CHECK(saver.ticking && saver.image.pixels!=original);
    c.animate=false;saver.update(m,c);
    CHECK(pumpUntil([&]{return !saver.ticking;}));
    CHECK(saver.image.motion.tracks.empty());
    // The wall fades only on a real reading change, and its timer stops
    // again when the transition ends on a static clock-only wall.
    c.setAllReadings(false);c.animate=true;c.skin=Skin::Default;
    m.layout.focus=Count;m.arrange(c);saver.update(m,c);
    CHECK(pumpUntil([&]{return saver.ticking && saver.image.displayed.none();}));
    CHECK(pumpUntil([&]{return !saver.ticking;}));
    // One submission must produce multiple intermediate frames without
    // additional feed samples, and closing mid-zoom must wake the worker.
    c.fullMap=true;c.skin=Skin::Default;c.setAllReadings(false);c.setReading(Quakes,true);
    auto& quake=m.instruments[Quakes];quake.kind=Instrument::Map;quake.points.resize(1);
    quake.points[0].name=L"TEST";quake.points[0].miles=160;
    // Two remote groups require camera travel. A single group starts
    // directly at the scale that fits every object.
    c.setReading(Stations,true);
    auto& remote=m.instruments[Stations];remote.kind=Instrument::Map;
    remote.points=quake.points;remote.points[0].miles=310;
    c.brightness=95;saver.update(m,c);
    CHECK(pumpUntil([&]{return saver.image.brightness==95;}));
    original=saver.image.pixels;
    CHECK(pumpUntil([&]{return saver.image.pixels!=original;}));
    // Close with a request in flight and release both full-size images.
    c.animate=true;saver.update(m,c);
    saver.close(m);
    CHECK(!saver.window && !saver.renderer && saver.image.pixels.empty());
    DestroyWindow(saver.owner);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    return 0;
}

static int testObjectDetails(){
    // The UI requests one registry record. Neither an anonymous transponder
    // nor a mismatched response may donate data to another object.
    auto fake=[](const wchar_t* host,const wstring& path)->std::string{
        if(wstring(host)==L"api.adsbdb.com")
            return R"({"response":{"aircraft":{"mode_s":"ABC123","manufacturer":"Example","type":"Prop","registration":"N42"}}})";
        if(wstring(host)==L"ais.openwaters.io")
            return R"({"properties":{"mmsi":123456789,"particulars":{"ship_type":"cruise ship","operator":"ACME","builder":"Other"},"provenance":{"ship_type":"wikidata","operator":"wikidata","builder":"third party"},"sources":{"wikidata":{"license":"CC0-1.0","url":"https://www.wikidata.org/wiki/Q42"}}}})";
        if(wstring(host)==L"www.wikidata.org" && path.find(L"ids=Q42&")!=wstring::npos)
            return R"({"entities":{"Q42":{"claims":{"P1083":[
              {"mainsnak":{"datavalue":{"value":{"amount":"+2500","unit":"http://www.wikidata.org/entity/Q319604"}}}},
              {"mainsnak":{"datavalue":{"value":{"amount":"+7000","unit":"1"}}}},
              {"rank":"deprecated","mainsnak":{"datavalue":{"value":{"amount":"+4500","unit":"http://www.wikidata.org/entity/Q319604"}}}},
              {"qualifiers":{"P518":[{"datavalue":{"value":{"id":"Q99"}}}]},"mainsnak":{"datavalue":{"value":{"amount":"+6200","unit":"1"}}}}
            ]}}}})";
        return {};
    };
    CHECK(lookupFacts(Aircraft,0xabc123,fake).fields.size()==3);
    CHECK(lookupFacts(Aircraft,0xabc125,fake).fields.empty());
    CHECK(lookupFacts(Aircraft,0x1abc123,fake).fields.empty());
    auto vessel=lookupFacts(Marine,123456789,fake);
    CHECK(vessel.fields.size()==3 && vessel.fields.back().title==L"Passenger capacity");
    CHECK(vessel.fields.back().value==L"2500" && vessel.source.find(L"Wikidata")!=wstring::npos);
    CHECK(lookupFacts(Marine,987654321,fake).fields.empty());
    CHECK(lookupFacts(Rail,123456789,fake).fields.empty());
    CHECK(MapWindow::sources(Aircraft)==L"adsb.lol" && MapWindow::sources(Marine)==L"Open Waters AIS");
    for(int i=0;i<ReadingEnd;++i)
        if(MapWindow::supports(Metric(i)))CHECK(!MapWindow::sources(Metric(i)).empty());
    auto report=parseAircraft(R"({"ac":[{"lat":35,"lon":139,"dst":1,"dir":50,"seen_pos":2,"hex":"abc123","t":"C172","squawk":"0430","r":"N42","tas":93,"nav_altitude_mcp":8000}]})",true);
    CHECK(report.ok && report.mapPlanes.size()==1);
    Flight plane=report.mapPlanes.front();
    CHECK(plane.glyph==Glyph::Prop && plane.squawk==L"0430" && plane.registration==L"N42" && plane.airspeed==93 && plane.selectedAltitude==8000);
    plane.identify({}, {}, L"B738",false);CHECK(plane.glyph==Glyph::Airliner);
    plane.identify({}, {}, L"GLF4",false);CHECK(plane.glyph==Glyph::Jet);
    plane.identify({}, {}, L"Z",false);CHECK(plane.glyph==Glyph::Generic);
    plane.category=L"A7";plane.classify();CHECK(plane.glyph==Glyph::Rotor);
    Vessel boat;CHECK(boat.glyph()==Glyph::Generic);
    boat.type=80;CHECK(boat.glyph()==Glyph::Tanker);
    boat.type=36;CHECK(boat.glyph()==Glyph::Sail);
    boat.type=52;CHECK(boat.glyph()==Glyph::Tug);
    boat.type=30;CHECK(boat.glyph()==Glyph::Fishing);
    Config local;local.place={L"San Diego",32.716,-117.16};local.setReading(Rail,true);
    auto train=getViews(Rail,local,parseLaunchTime(L"2026-12-16T10:00:00Z"),
        [](const wchar_t*,const wstring&)->std::string{
            return R"({"5":[{"trainNum":"5","trainState":"Active","lat":32.7,"lon":-117.17,"updatedAt":"2026-12-16T09:59:30Z","heading":"SW","origName":"Origin","stations":[{"name":"Old","status":"Departed"},{"name":"Next","status":"Enroute","schArr":"2026-12-16T10:17:00Z"}]}]})";
        });
    CHECK(train[Rail].points.size()==1);
    auto& pt=train[Rail].points.front();
    CHECK(pt.glyph==Glyph::Train && pt.course==225 && pt.extraFields.size()==3);
    CHECK(pt.extraFields[1].value==L"Next" && pt.extraFields[2].instant);
    CHECK(wstring(readingName(Rail))==L"Trains");
    local.place={L"Helsinki",60.17,24.94};
    auto fin=getViews(Rail,local,parseLaunchTime(L"2026-12-16T10:00:00Z"),
        [](const wchar_t* host,const wstring& path)->std::string{
            if(wstring(host)!=L"rata.digitraffic.fi" || path!=L"/api/v2/graphql/graphql")return {};
            return R"({"data":{"currentlyRunningTrains":[
              {"trainNumber":102,"departureDate":"2026-12-16","operator":{"shortCode":"vr"},
               "trainType":{"name":"T","trainCategory":{"name":"Cargo"}},
               "trainLocations":[{"speed":34,"timestamp":"2026-12-16T09:59:50Z","location":[24.95,60.17]},
                                 {"speed":33,"timestamp":"2026-12-16T09:59:20Z","location":[24.94,60.17]}]},
              {"trainNumber":111,"departureDate":"2026-12-16","trainLocations":[]}
            ]}})";
        });
    CHECK(fin[Rail].points.size()==1);
    auto cargo=fin[Rail].points.front();
    CHECK(cargo.subtitle==L"Cargo" && cargo.trackId && cargo.glyph==Glyph::Train && std::abs(cargo.course-90)<.1);
    CHECK(cargo.trackId!=pt.trackId && cargo.trackId!=railId(L"FI/vr/2026-12-17/102"));
    FullMapView::Target track{Rail,cargo,0,0,-1};
    Tick start=cargo.utc;
    for(unsigned i=0;i<5;i++){
        track.east=2*i;track.item.utc=start+300*i;
        track.record(1234+300000*i,track.item.utc,true,true);
        track.interpolate(1234+300000*i);
        CHECK(track.segment==i && !track.buffered && track.plotted.east==2*i);
    }
    CHECK(track.trail.size()==5 && track.plotted.heading==90);
    track.east=100;track.item.utc+=45;
    track.record(1300000,track.item.utc,true,true);
    CHECK(track.trail.size()==1);
    const auto csv=settingsPath(false)+format(L".rail-test-%lu",GetCurrentProcessId());
    auto file=_wfopen(csv.c_str(),L"wb");CHECK(file);
    fputs("id,name,utc,latitude,longitude,type,course,speed\n"
          "metro-03,Blue,2026-12-16T09:59:50Z,60.17,24.95,Metro,113,45\n"
          "old,Green,2026-12-16T08:15:50Z,60.18,24.95,Metro,113,38\n",file);
    fclose(file);
    auto custom=parseTelemetry(csv,Rail,local,start);
    CHECK(DeleteFileW(csv.c_str()));
    CHECK(custom[Rail].points.size()==1 && custom[Rail].points[0].course==113);
    CHECK(custom[Rail].points[0].trackId==railId(L"CSV/metro-03"));
    // Reuse the same feature tile across subjects with every feed enabled.
    // The card must not pick up the combined map's transport or landmarks.
    Config allLayers;allLayers.setAllReadings(true);
    CHECK(MapLayer::layers(allLayers)==(MapLayer::RailLines|MapLayer::Highways|MapLayer::Shipping));
    allLayers.setReading(Road,false);
    CHECK((MapLayer::layers(allLayers)&MapLayer::Highways)!=0);
    allLayers.setReading(Road,true);allLayers.setReading(Roads,false);
    CHECK((MapLayer::layers(allLayers)&MapLayer::HideRoads)!=0 && allLayers.on(RoadCameras));
    MapLayer card;
    auto drawCard=[&](Metric id){
        return card.prepare({L"Long Beach",33.77,-118.1937},35,400,true,0,{},0,0,false,false,false,MapLayer::panelLayers(id));
    };
    CHECK(drawCard(Marine) && !card.cities.empty() && card.airports.empty());
    auto sea=card.pixels;
    CHECK(drawCard(Satellites) && !card.cities.empty() && card.regions.empty());
    CHECK(card.airports.empty() && card.lookouts.empty() && card.summits.empty());
    CHECK(std::all_of(card.pixels.begin(),card.pixels.end(),[](auto p){return !p;}));
    CHECK(drawCard(CrewStations) && card.pixels!=sea);
    auto coast=card.pixels;
    CHECK(drawCard(Radar) && card.pixels==coast);
    CHECK(drawCard(Rail) && card.pixels!=coast && card.pixels!=sea);
    CHECK(drawCard(Road) && card.pixels!=coast && card.pixels!=sea);
    CHECK(drawCard(Aircraft) && !card.airports.empty() && card.pixels==coast);
    CHECK(drawCard(Marine) && card.airports.empty() && card.pixels==sea);
    // Same center, range and size. Only switching the layer invalidates the tile.
    MapLayer map;
    auto render=[&](Place city,unsigned layers){
        return map.prepare(city,35,320,false,0,{},840,560,false,false,false,layers);
    };
    for(Place city:std::array<Place,2>{{{L"Long Beach",33.77,-118.1937},{L"Tokyo",35.68,139.69}}}){
        CHECK(render(city,MapLayer::HideRoads));
        const auto plain=map.pixels;
        CHECK(render(city,MapLayer::RailLines|MapLayer::HideRoads) && map.pixels!=plain);
        CHECK(render(city,MapLayer::Highways) && map.pixels!=plain);
        if(city.name==L"Long Beach")CHECK(render(city,MapLayer::Shipping|MapLayer::HideRoads) && map.pixels!=plain);
        CHECK(render(city,MapLayer::HideRoads) && map.pixels==plain);
    }
    Place japan{L"Japan",35.75,135.425};
    for(int radius:{268,451,1153,2000}){
        CHECK(map.prepare(japan,radius,320,false,0,{},840,560,false,false,false,MapLayer::HideRoads));
        auto blank=map.pixels;
        CHECK(map.prepare(japan,radius,320,false,0,{},840,560,false,false,false,MapLayer::Shipping|MapLayer::HideRoads));
        CHECK(blank!=map.pixels);
    }
    CHECK(marineRadius(japan,268)==268 && marineQueries(japan,268).size()==1);
    CHECK(marineRadius(japan,2000)>268 && marineRadius(japan,10)==50);
    std::cout<<"Freight, local train observations, trail gaps, US and international overlay switches passed."<<std::endl;
    std::cout<<"Directional marks, optional ship and aircraft records, capacity qualifiers and next train stops passed."<<std::endl;
    return 0;
}

static int testReadingWindow(){
    MapWindow window;
    Config prefs;CHECK(!prefs.shuffle);
    prefs.shuffle=true;
    prefs.setAllReadings(false);
    prefs.setReading(Planets,true);
    prefs.setReading(Satellites,true);
    prefs.locks.set(Satellites);
    window.focus=Satellites;
    window.toggleGroup(prefs,SpaceMode);
    CHECK(!prefs.on(Satellites) && !prefs.locks[Satellites] && window.focus==Count);
    CHECK(prefs.on(Planets) && !prefs.launches);
    window.toggleGroup(prefs,SpaceMode);
    CHECK(prefs.on(Satellites) && prefs.on(CrewStations) && prefs.launches && !prefs.on(Juno));
    window.readings=true;
    window.toggleGroup(prefs,SpaceMode);
    CHECK(!prefs.anyReading());
    for(int i=1;i<ModeCount;++i)window.toggleGroup(prefs,Mode(i));
    for(int i=0;i<ReadingEnd;++i)
        if(i!=Count && i!=EndMetric)CHECK(prefs.readingOn(Metric(i))==!mapOnly(Metric(i)));
    window.readings=false;
    CHECK(MapWindow::supports(RoadCameras) && MapWindow::supports(Roads));
    window.readings=true;
    for(int i=1;i<ModeCount;++i)window.toggleGroup(prefs,Mode(i));
    CHECK(!prefs.anyReading());

    // One extra panel spills onto a second row. Even the last bar must
    // be above the first panel, including when the bar row is incomplete.
    Model m;
    Sample sample;
    for(auto id:{Aircraft,Marine,Satellites,Outages,TopApps,Vram,GpuWatts,DiskIO,Latency,Connectivity,
                 Clock,Adapter,MeterBar,GraphBar,Cpu,Ram,Gpu,Rx,Tx,Processes})prefs.setReading(id,true);
    for(auto id:{Outages,TopApps,Vram,GpuWatts,DiskIO,Latency,Connectivity})m.instruments[id].headline=L"10";
    for(auto id:{Cpu,Ram,Gpu,Rx,Tx,Processes}){
        sample[id].digits=L"10";sample[id].percent=id==Cpu || id==Ram || id==Gpu;
    }
    sample.adapter={L"Ethernet",L"192.0.2.1",L"1 Gbps",L""};
    auto c=window.selection(prefs);
    CHECK(!c.shuffle && prefs.shuffle);
    auto& layout=m.layout;
    layout.rng.seed(213);
    layout.grid=MapWindow::fitReadings(1380,990,96,maxDensity,prefs);
    m.update(c,sample,1000);
    Grid grid=layout.grid;
    grid.pack(m,c);
    CHECK(grid.columns==4 && grid.bodyRows()==2 && grid.usedBars==13 && !layout.overflow);
    CHECK(grid.stripRows()==4 && grid.visibleHeight()<=grid.height());
    for(int col=0;col<grid.columns;++col){
        for(int i=0;i<grid.stripRows();++i)CHECK(grid.laneTop(i,col)==8+50*i);
        CHECK(grid.bodyTop(0,col)==grid.laneBottom(3,col));
        CHECK(grid.bodyTop(1,col)==grid.bodyTop(0,col)+176);
    }
    auto snapshot=[&](){
        vector<int> positions;
        for(const auto& p:layout.panels)positions.push_back(p.focus*2+p.flip);
        for(const auto& p:layout.strips)
            positions.push_back(p.graph!=Count?1000+p.graph:p.meter!=Count?2000+p.meter:
                                p.network?3000:p.timeBar?4000:5000+p.auxiliary);
        return positions;
    };
    auto original=snapshot();
    m.shuffleOnce(prefs);
    CHECK(original==snapshot());
    for(Tick t=2000;t<182000;t+=1000){
        m.update(c,sample,t);
        CHECK(original==snapshot());
    }
    // A narrow window must still rotate readings that cannot fit. When
    // it grows again, there is no backlog and the positions settle.
    layout.grid=MapWindow::fitReadings(580,417,96,40,prefs);
    m.update(c,sample,182000);
    CHECK(layout.grid.capacity()==1 && layout.overflow);
    auto previous=snapshot();
    bool newPanel=false,newStrip=false;
    for(Tick t=183000;t<300000;t+=1000){
        m.update(c,sample,t);
        auto current=snapshot();
        CHECK(current.size()==previous.size());
        newPanel|=previous.front()!=current.front();
        int changed=0;
        for(size_t i=1;i<current.size();++i)changed+=current[i]!=previous[i];
        CHECK(changed<=1);
        newStrip|=changed==1;
        previous=current;
    }
    CHECK(newPanel && newStrip);
    layout.grid=MapWindow::fitReadings(1380,990,96,maxDensity,prefs);
    m.update(c,sample,301000);
    CHECK(!layout.overflow && layout.panels.size()==5 && layout.strips.size()==13);
    original=snapshot();
    for(Tick t=302000;t<402000;t+=1000){
        m.update(c,sample,t);
        CHECK(original==snapshot());
    }

    // With only bars on a narrow screen, reclaim the entire panel row.
    prefs.setAllReadings(false);
    for(auto id:{Clock,Adapter,Vram,GpuWatts,DiskIO,Latency,Connectivity})prefs.setReading(id,true);
    c=window.selection(prefs);
    layout.grid=MapWindow::fitReadings(580,417,96,40,prefs);
    m.update(c,sample,403000);
    grid=layout.grid;grid.pack(m,c);
    CHECK(!grid.bodyRows() && grid.stripRows()==7 && !layout.overflow);
    CHECK(grid.visibleHeight()<=grid.height() && grid.height()<=417);
    return 0;
}

static int testMapSearch(){
    Config c;c.place={L"Tokyo",35.6895,139.6917};
    c.setAllReadings(false);
    CHECK(c.hideStarlink);
    CHECK(search::lookup(L"Princess",c).type==Count && search::lookup(L"UAL123",c).type==Count);
    CHECK(search::catalog(L"Princess",c).empty() && c.reportAge()==86400);
    c.windowMinutes=60; // Exercise a shorter filter and its independent search horizon.
    CHECK(search::fold(L"São-Paulo")==search::fold(L"sao paulo"));
    search::Atlas atlas;
    search::addPlaces(atlas,c.place);
    CHECK(atlas.size()>=34294);
    {
        Place rural{L"map",37.485,-119.966};
        MapLayer base;
        auto labelled=[&](const wchar_t* name){
            return std::any_of(base.cities.begin(),base.cities.end(),[&](auto& item){return item.name==name;});
        };
        CHECK(detailMapMiles==30 && ManualMap::homeRadius==25);
        CHECK(base.prepare(rural,31,320,false,0,{},850,600));
        CHECK(!labelled(L"MARIPOSA"));
        CHECK(base.prepare(rural,30,320,false,0,{},850,600));
        CHECK(labelled(L"MARIPOSA") && labelled(L"MIDPINES") && labelled(L"BOOTJACK"));
        search::Atlas nearby;
        search::addPlaces(nearby,rural);
        CHECK(!search::localPlaces(nearby,rural,L"Mariposa, CA").empty());
        // The same atlas covers towns outside the US.
        CHECK(base.prepare({L"UK",51.85,-1.35},25,320,false,0,{},850,600));
        CHECK(labelled(L"WOODSTOCK"));
    }
    auto islands=search::localPlaces(atlas,{L"Long Beach",33.766,-118.18},L"catalina island");
    CHECK(std::any_of(islands.begin(),islands.end(),[](auto& p){
        return p.place.name==L"Santa Catalina Island" && p.miles<50;
    }));
    auto cities=search::localPlaces(atlas,c.place,L"tokyo");
    CHECK(!cities.empty() && cities.front().kind==search::City && cities.front().miles<1);
    // Online place results work even when every live reading is disabled.
    CHECK(search::cityQuery(L"  Mariposa CA ")==L"Mariposa, CA");
    CHECK(search::cityQuery(L"Paris, TX")==L"Paris, TX");
    CHECK(search::cityQuery(L"São Paulo, Brazil")==L"São Paulo, Brazil");
    CHECK(search::cityQuery(L"95338")==L"95338");
    CHECK(search::cityQuery(L"UAL123").empty() && search::cityQuery(L"310661000").empty());
    CHECK(search::cityQuery(L"33.5, -117.2").empty() && search::cityQuery(L"https://example.org").empty());
    CHECK(search::cityQuery(L"Mariposa, ").empty() && search::cityQuery(L"M").empty());
    {
        const string json=R"({"results":[
            {"name":"Mariposa","admin1":"California","country_code":"US","latitude":37.48494,"longitude":-119.96628,"feature_code":"PPLA2"},
            {"name":"Mariposa Peak","latitude":37.6,"longitude":-120,"feature_code":"MT"},
            {"name":"Mariposa","longitude":-120,"feature_code":"PPL"}
        ]})";
        auto reply=search::decodeCities(json,L"Mariposa, CA");
        CHECK(!reply.failed && reply.results.size()==1 && reply.results.front().rank==0);
        CHECK(parsePlaces(json).matches.size()==2);
        CHECK(search::decodeCities("",L"Mariposa").failed);
        auto rows=reply.results;
        search::combine(rows,{{{L"Mariposa",37.485,-119.966},search::City}});
        CHECK(rows.size()==1 && rows.front().place.region==L", California, US");
        ManualMap view;
        Place pin;
        view.miles=2;
        search::center(view,pin,rows.front(),{});
        CHECK(view.miles==25);
        CHECK(view.namedPin.valid() && pin.name==L"Mariposa" && std::abs(pin.lat-37.48494)<.00001);
        CHECK(std::abs(pin.lon+119.96628)<.00001 && view.selected.type==Count);
        search::Result vessel{{L"Mariposa",33,-118},search::Report};
        vessel.key.type=Marine;
        search::combine(rows,{vessel});
        CHECK(rows.size()==2 && rows.front().key.type==Marine && rows.back().kind==search::City);
    }
    auto airports=search::localPlaces(atlas,c.place,L"KLAX");
    CHECK(std::any_of(airports.begin(),airports.end(),[](auto& p){return p.kind==search::Airport;}));
    search::Atlas parks;
    search::addParks(parks,c.language);
    auto yosemite=search::localPlaces(parks,c.place,L"Yosemite");
    CHECK(!yosemite.empty() && yosemite.front().key.type==Parks && yosemite.front().place.valid());
    Model m;
    auto utc=m.viewUtc=utcSeconds();
    m.marine.center=c.place;m.marine.feed.ok=true;
    Vessel ship{310661000,L"ROYAL PRINCESS",1200,80,180,8};
    ship.type=60;ship.seen=utc;ship.callsign=L"AB-234";
    m.marine.feed.distantLiners.push_back(ship);
    CHECK(search::reports(m,c,L"Princess").empty());
    c.setReading(Marine,true);
    auto princess=search::lookup(L"Princess",c);
    CHECK(princess.path.find(L"mmsi=")!=wstring::npos && !princess.more.empty());
    CHECK(std::count(princess.path.begin(),princess.path.end(),L',')==9);
    CHECK(std::count(princess.more.begin(),princess.more.end(),L',')<10);
    CHECK(search::lookup(L"Open harbor",c).path.find(L"Open%20harbor")!=wstring::npos);
    CHECK(search::lookup(L"foo&bar",c).type==Count);
    CHECK(princess.path.find(L"max_age=172800")!=wstring::npos);
    auto liners=search::catalog(L"Princess",c);
    CHECK(std::any_of(liners.begin(),liners.end(),[&](auto& r){return r.key.track==ship.mmsi;}));
    CHECK(search::catalog(L"310661000",c).size()==1);
    search::Results mix=airports;
    search::combine(mix,cities);
    search::combine(mix,liners);
    CHECK(mix.front().kind==search::Catalog);
    bool reachedCity=false,reachedOther=false;
    for(auto& hit:mix){
        if(hit.kind==search::City){CHECK(!reachedOther);reachedCity=true;}
        else if(hit.kind==search::Catalog){CHECK(!reachedCity && !reachedOther);}
        else reachedOther=true;
    }
    CHECK(reachedCity && reachedOther);
    auto catalogHit=search::catalog(L"royal princess",c);
    CHECK(catalogHit.size()==1 && catalogHit.front().key.track==ship.mmsi);
    Place here=c.place;ManualMap unlocated;unlocated.miles=133;
    search::center(unlocated,here,catalogHit.front(),{});
    CHECK(unlocated.miles==133 && !unlocated.catalogShip.empty() && !unlocated.searchReport && here.lat==c.place.lat && here.lon==c.place.lon);
    const auto sampleTime=parseLaunchTime(L"2026-12-19T08:00:00Z");
    auto ferry=R"({"type":"FeatureCollection","features":[{"geometry":{"type":"Point","coordinates":[139.71,35.7]},"properties":{"kind":"vessel","source":"station:ed25519:test","mmsi":123450001,"name":"GARDEN FERRY","type":60,"sog":8,"seen":"2026-12-19T08:00:00Z"}}]})";
    auto searchWindow=c;searchWindow.windowMinutes=48*60;
    CHECK(search::decode(Marine,ferry,c,sampleTime+172800).results.empty());
    auto dated=search::decode(Marine,ferry,searchWindow,sampleTime+172800);
    CHECK(dated.results.size()==1 && dated.results[0].report->shipSource==ShipSource::Volunteer);
    CHECK(search::decode(Marine,ferry,searchWindow,sampleTime+172801).results.empty());
    CHECK(parseMarine(ferry,c.place,sampleTime+1).mapShips.empty());
    auto hits=search::reports(m,c,L"Princess");
    CHECK(hits.size()==1 && hits[0].key.track==ship.mmsi && hits[0].place.valid());
    CHECK(search::reports(m,c,L"ab234").size()==1 && search::reports(m,c,L"310661000").size()==1);
    search::combine(hits,search::reports(m,c,L"Royal"));
    CHECK(hits.size()==1);
    auto merged=hits;search::combine(merged,liners);
    CHECK(merged.size()==liners.size() && merged.front().kind==search::Report);
    {
        Model sample=m;
        search::History history;
        ManualMap screen;screen.miles=1500;
        sample.marine.stamp=utc;
        history.refresh(sample,c,screen,utc);
        sample.marine.feed.distantLiners.clear();sample.marine.stamp+=10;
        history.refresh(sample,c,screen,utc+10);
        CHECK(screen.recent && screen.recent->size()==1);
        FullMapView board;board.windowed=true;board.manual=screen;
        board.collect(sample,c,utc+3600,2000);
        CHECK(board.targets.size()==1 && board.targets.front().cachedPin);
        board.collect(sample,c,utc+3601,3000);
        CHECK(board.targets.empty());
        auto wide=c;wide.windowMinutes=180;
        board.collect(sample,wide,utc+3601,4000);
        CHECK(board.targets.size()==1);
        sample.viewUtc=utc+172800;
        CHECK(search::reports(sample,c,L"Princess",screen.recent).empty());
        c.windowMinutes=48*60;
        CHECK(search::reports(sample,c,L"Princess",screen.recent).size()==1);
        sample.viewUtc++;
        CHECK(search::reports(sample,c,L"Princess",screen.recent).empty());
        auto disabled=c;disabled.setReading(Marine,false);
        history.refresh(sample,disabled,screen,utc+100);
        CHECK(!history.saved.empty() && screen.recent->empty());
        history.refresh(sample,c,screen,utc+101);
        CHECK(screen.recent->size()==1);
        history.refresh(sample,c,screen,utc+mapLifetime+1);
        CHECK(history.saved.empty() && screen.recent->empty());
    }
    {
        Config timed=c;timed.windowMinutes=60;
        timed.setReading(Aprs,true);timed.setReading(Quakes,true);
        Model sample;sample.viewUtc=utc;
        for(auto id:{Aprs,Quakes}){
            auto& feed=sample.instruments[id];feed.kind=Instrument::Map;
            Contact fix;fix.name=L"SAMPLE";fix.utc=utc-(id==Aprs?901:7200);
            feed.points.push_back(fix);
        }
        FullMapView v;v.windowed=true;v.collect(sample,timed,utc,0);
        CHECK(v.targets.empty());
        auto found=search::reports(sample,timed,L"Sample");
        CHECK(found.empty());
        timed.windowMinutes=1440;v.collect(sample,timed,utc,0);
        found=search::reports(sample,timed,L"Sample");
        CHECK(found.size()==1 && found[0].key.type==Quakes);
        CHECK(v.targets.size()==1 && v.targets.front().type==Quakes);
        sample.instruments[Aprs].points[0].utc=utc-899;
        timed.windowMinutes=5;v.collect(sample,timed,utc,0);
        CHECK(v.targets.empty());
        sample.instruments[Aprs].points[0].utc=utc-240;v.collect(sample,timed,utc,0);
        CHECK(v.targets.size()==1 && v.targets.front().type==Aprs);
    }
    auto initial=c.place;
    Place center;ManualMap manual;manual.miles=100;
    search::center(manual,center,hits.front(),{});
    CHECK(manual.selected.track==ship.mmsi && std::abs(distanceMiles(center.lat,center.lon,c.place.lat,c.place.lon)-1200)<.01);
    CHECK(c.place.lat==initial.lat && manual.miles==25);
    FullMapView v;v.windowed=true;v.manual=manual;
    Config moved=c;moved.place=center;
    m.marine.feed.distantLiners.clear();
    v.collect(m,moved,utc,1000);v.resize(940,600,0);v.advance(1000);
    CHECK(v.current() && v.current()->cachedPin && v.current()->item.miles<.01);
    ship.miles+=10;m.marine.feed.distantLiners.push_back(ship);
    v.collect(m,moved,utc+10,11000);v.advance(11000);
    CHECK(v.current() && !v.current()->cachedPin && v.current()->item.miles>9 && v.config.place.lat==center.lat);
    search::center(manual,center,cities.front(),{});
    CHECK(manual.namedPin.valid() && !manual.searchReport && manual.selected.type==Count);
    c.setReading(Aircraft,true);
    CHECK(search::lookup(L"UAL 123",c).path==L"/v2/callsign/UAL123");
    CHECK(search::lookup(L"N31114",c).path==L"/v2/reg/N31114");
    auto flight=R"({"ac":[{"flight":"UAL123","hex":"abc123","lat":33.5,"lon":-118.1,"seen_pos":1,"r":"N1234","alt_baro":12300}]})";
    auto reply=search::decode(Aircraft,flight,c,utc);
    CHECK(reply.results.size()==1 && reply.results[0].key.track==0xabc123);
    CHECK(std::abs(reply.results[0].place.lat-33.5)<.001 && std::abs(reply.results[0].place.lon+118.1)<.001);
    c.governmentAircraftOnly=true;
    CHECK(search::decode(Aircraft,flight,c,utc).results.empty());
    c.setReading(Aircraft,false);
    CHECK(search::decode(Aircraft,flight,c,utc).results.empty());
    auto mock=[](const wchar_t*,const wstring& path)->std::string{
        if(path.find(L"Q25271")!=wstring::npos)
            return R"({"entities":{"Q25271":{"id":"Q25271","labels":{"en":{"value":"International Space Station"}},"descriptions":{"en":{"value":"modular space station"}},"claims":{"P619":[{"mainsnak":{"datavalue":{"value":{"time":"+1998-11-20T00:00:00Z","precision":11}}}}]}}}})";
        if(path.find(L"haswbstatement")!=wstring::npos)return R"({"query":{"search":[{"title":"Q123"}]}})";
        if(path.find(L"Q123")!=wstring::npos)
            return R"({"entities":{"Q123":{"id":"Q123","descriptions":{"en":{"value":"communications satellite"}},"claims":{"P377":[{"mainsnak":{"datavalue":{"value":"32323"}}}]}}}})";
        if(path.find(L"wbsearchentities")!=wstring::npos)
            return R"({"search":[{"label":"Example Park","id":"Q456"}]})";
        return R"({"entities":{"Q456":{"id":"Q456","labels":{"en":{"value":"Example Park"}},"descriptions":{"en":{"value":"nature preserve"}},"claims":{"P625":[{"mainsnak":{"datavalue":{"value":{"latitude":37.5,"longitude":-120}}}}]}}}})";
    };
    auto station=objectFacts({CrewStations,25544,{L"ISS"},{}},mock);
    CHECK(station.source==L"Wikidata" && station.fields.size()==3 && station.fields.back().value==L"1998-11-20");
    CHECK(!objectFacts({Satellites,32323,{L"Orbiter"},{}},mock).fields.empty());
    CHECK(objectFacts({Satellites,32324,{L"Orbiter"},{}},mock).fields.empty());
    CHECK(!objectFacts({Parks,0,{L"Example Park",37.5,-120},{}},mock).fields.empty());
    CHECK(objectFacts({Parks,0,{L"Example Park",45,-120},{}},mock).fields.empty());
    CHECK(objectFacts({Aprs,0,{L"Example Park",37.5,-120},{}},mock).fields.empty());
    std::cout<<"Map search, enabled layers, place index, fixed camera and Wikidata checks passed."<<std::endl;
    return 0;
}

static int testReadingLinks(){
    Config c;c.setAllReadings(false);c.setReading(LocalNews,true);
    Model m;auto& l=m.layout;auto& news=m.instruments[LocalNews];
    news.kind=Instrument::Table;news.stamp=m.viewUtc=1000;
    Contact story;story.utc=980;story.name=L"City opens a new park";
    story.sources={{L"FairGazette",L"https://fairgazette.com/s/42"},
                   {L"City Paper",L"https://paper.example/park"}};
    news.points.push_back(story);
    story.name=L"Rail service returns";story.sources={{L"Other",L"https://other.example/trains"}};
    news.points.push_back(story);
    l.focus=LocalNews;
    Surface s;
    for(int corner=0;corner<4;++corner){
        l.grid=Grid{400,2,2,corner};l.panels.resize(3);
        l.panels[0].focus=LocalNews;l.panels[0].widePlot=corner%2;
        l.panels[1].focus=Cpu;l.panels[2].focus=Ram;
        CHECK(s.resize(l.grid));
        s.render(m,c);
        CHECK(s.readingLinks.size()==1);
        auto& link=s.readingLinks.front();
        CHECK(link.source.url==L"https://paper.example/park" && link.source.title.find(L"City Paper")==0);
        auto origin=s.grid.origin(0);
        CHECK(s.linkAt({origin.x+200,origin.y+150})==&link);
        auto footer=link.footer();
        CHECK(footer.bottom==link.bounds.bottom && footer.top>link.bounds.top);
        CHECK(s.linkAt({footer.left+1,footer.bottom-1})==&link);
        CHECK(!s.linkAt({footer.left-1,footer.bottom-1}));
    }
    l.grid=Grid{340,2,1};l.grid.dashboardHeight=240;
    l.panels.resize(1);l.panels.front().widePlot=false;
    l.strips.resize(1);l.strips.front().meter=Cpu;
    CHECK(s.resize(l.grid));
    m.viewUtc+=18;
    s.render(m,c,nullptr,false);
    CHECK(s.readingLinks.size()==1 && s.readingLinks[0].source.url==L"https://other.example/trains");
    CHECK(!s.linkAt({150,32}) && s.linkAt({170,133}));
    news.points[1].sources={{L"Invalid",L"file:///example"}};
    s.render(m,c,nullptr,false);
    CHECK(s.readingLinks.empty());
    // A chart and a strip have no individual report. Each should still
    // offer the right public page, including when both share a provider.
    auto& mix=m.instruments[GenerationMix];mix.kind=Instrument::Mix;
    mix.trace={42,10,6,32,5,5};mix.stamp=m.viewUtc;
    l.panels[0].focus=GenerationMix;
    l.strips[0].meter=Count;l.strips[0].auxiliary=PowerGrid;
    auto& load=m.instruments[PowerGrid];load.stamp=m.viewUtc;load.headline=L"42";
    s.render(m,c,nullptr,false);
    const wstring supply=L"https://www.caiso.com/todays-outlook/supply";
    CHECK(s.readingLinks.size()==2);
    auto* chart=s.linkAt({170,133});auto* strip=s.linkAt({150,32});
    CHECK(chart && chart->source.url==supply && chart->source.title==L"California ISO · caiso.com");
    CHECK(strip && strip->source.url==L"https://www.caiso.com/todays-outlook/demand");
    CHECK(readingSource(Renewables,m).url==supply);
    CHECK(readingSource(Cpu,m).url.empty());
    Contact quake;
    quake.sources={{L"USGS",L"https://earthquake.usgs.gov/earthquakes/eventpage/example"}};
    CHECK(readingSource(Quakes,m,&quake).url==quake.sources[0].url);
    quake.sources.front().url=L"file:///example";
    CHECK(readingSource(Quakes,m,&quake).url==L"https://earthquake.usgs.gov/earthquakes/map/");
    CHECK(readingSource(Weekly,m).url==L"https://open-meteo.com/");
    CHECK(readingSource(LaunchBar,m).url==L"https://thespacedevs.com/llapi");
    story.localOnly=true;
    CHECK(readingSource(Rail,m,&story).url.empty());
    for(int i=0;i<ReadingEnd;++i){
        auto page=readingSource(Metric(i),m);
        CHECK(page.url.empty() || (reportUrl(page.url) && !page.title.empty()));
    }
    // The 1x1 desktop uses the layout itself instead of the panels array.
    l.panels.clear();l.strips.clear();l.grid=Grid{320};m.viewUtc=1000;
    CHECK(s.resize(l.grid));s.render(m,c);
    CHECK(s.linkAt({160,90}) && !s.linkAt({12,90}));
    l.focus=GenerationMix;s.render(m,c);
    auto* desktop=s.linkAt({160,90});
    CHECK(desktop && desktop->source.url==supply);
    s.render(m,c,nullptr,false);
    CHECK(s.readingLinks.empty());
    std::cout<<"Reading sources, rotations, packed panels and desktop corners passed.\n";
    return 0;
}

static int testMapWindow(){
    MapWindow map;
    Config source;
    CHECK(source.windowed && !source.fullMap && source.windowDensity==512);
    CHECK(FlightGrid::regionalReach(source.windowDensity)==250);
    CHECK(FlightGrid::regionalReach(40)==75 && FlightGrid::regionalReach(100)==105);
    auto smallGrid=MapWindow::fitReadings(600,445,96,40,source);
    auto largeGrid=MapWindow::fitReadings(1605,1077,96,40,source);
    auto denseGrid=MapWindow::fitReadings(1605,1077,96,maxDensity,source);
    CHECK(smallGrid.capacity()==1 && largeGrid.capacity()>smallGrid.capacity());
    CHECK(largeGrid.cell>=370 && largeGrid.cell<=400 && denseGrid.cell==365);
    CHECK(denseGrid.capacity()>=largeGrid.capacity() && denseGrid.cell<largeGrid.cell);
    CHECK(denseGrid.width()<=1605 && denseGrid.height()<=1077 && denseGrid.corner==0);
    CHECK(MapWindow::fitReadings(3210,2154,192,maxDensity,source).cell==730);
    Flight airUnit;airUnit.call=L"MEDIC3";airUnit.identify(L"",L"",L"",false);
    CHECK(airUnit.emergencyService() && !airUnit.government);
    airUnit.call=L"N123";airUnit.identify(L"City Police Department",L"",L"",false);
    CHECK(airUnit.emergencyService() && airUnit.government);
    airUnit.identify(L"NOAA",L"",L"",false);CHECK(!airUnit.emergencyService());
    airUnit.call=L"TKR42";airUnit.identify(L"",L"",L"",false);CHECK(airUnit.emergencyService());
    Vessel boat;
    for(auto code:{51,55,58}){boat.type=code;CHECK(boat.emergencyService() && boat.category());}
    boat.type=0;boat.call=L"Fireboat 8";CHECK(boat.emergencyService());
    boat.call=L"FIREFLY";CHECK(!boat.emergencyService());
    CHECK(source.windowDisplay.empty() && !source.windowGroups);
    CHECK(MapWindow::estimate(source,1090,1000)==L"Next check  ~1:30");
    CHECK(MapWindow::estimate(source,1000,1000)==L"Queued");
    CHECK(MapWindow::estimate(source,4661,1000)==L"Next check  ~1:01:01");
    Place origin{L"Pacific",30,179.98};
    auto across=offsetPlace(origin,15,0);
    CHECK(across.valid() && across.lon<0 && std::abs(distanceMiles(origin.lat,origin.lon,across.lat,across.lon)-15)<.001);
    double range=15,course=90;
    relocateReport(origin,across,range,course);
    CHECK(range<.001);
    CHECK(offsetPlace({L"Arctic",89.99,120},5,15).valid());
    source.setAllReadings(true);
    source.skin=Skin::Jet;source.color=RGB(22,200,251);
    // One minute at 360 knots covers six nautical miles. A 20-second
    // arrival interval must not be compressed into the tour's 12 seconds.
    for(auto type:{Aircraft,AirEmergency}){
        FullMapView::Target jet{};
        jet.type=type;jet.heading=90;jet.item.trackId=121;jet.item.speedKt=360;
        double perSecond=360*1.150779448/3600;
        for(unsigned check=0;check<3;++check){
            auto ms=1000+20000*check;
            jet.east=check*20*perSecond;jet.item.utc=40000+check*20;
            jet.record(ms,jet.item.utc,true,true);
            for(int i=0;i<=20;++i){
                CHECK(jet.interpolate(ms+1000*i));
                CHECK(std::abs(jet.plotted.east-(20*check+i)*perSecond)<1e-6);
            }
        }
        double before=jet.plotted.east;
        jet.item.utc+=20;jet.east=before+.05;jet.heading=88;
        jet.record(61000,jet.item.utc,true,true);
        CHECK(jet.interpolate(61000) && std::abs(jet.plotted.east-before)<1e-6);
        CHECK(jet.interpolate(66000) && jet.plotted.east>before);
        CHECK(!jet.interpolate(107000));
        auto held=jet.plotted.east;
        CHECK(!jet.interpolate(157000) && jet.plotted.east==held && jet.trail.size()==4);
        jet.item.utc+=120;jet.item.speedKt=0;
        jet.record(181000,jet.item.utc,true,true);
        CHECK(!jet.interpolate(183000) && !jet.projecting());
    }
    // A regular cruise interval and a quiet flight feed can both span
    // five minutes. Keep real movements, ignore repeats and reject jumps.
    for(auto id:{Aircraft,Marine}){
        FullMapView::Target t{};
        t.type=id;t.item.trackId=17;t.heading=90;t.item.speedKt=id==Aircraft?120:12;
        for(int i=0;i<3;++i){
            t.item.utc=10000+i*300;t.east=i*(id==Aircraft?10.:1.);
            t.record(1000+300000*i,t.item.utc,true,true);
            t.record(1000+300000*i,t.item.utc,true,true);
        }
        t.interpolate(680000);
        CHECK(t.trail.size()==3 && t.segment==2 && t.trail.back().east==t.east);
        CHECK(std::abs(t.plotted.east-t.east-(id==Aircraft?45*120*1.150779448/3600:0))<1e-6);
        t.east+=200;t.item.utc+=10;t.record(690000,t.item.utc,true,true);
        CHECK(t.trail.size()==1);
    }
    auto active=map.selection(source);
    CHECK(active.skin==Skin::Default && active.color==orange && source.skin==Skin::Jet);
    CHECK(active.fullMap && active.browsingMap && !source.browsingMap && !source.fullMap && source.on(Cpu));
    for(int i=0;i<ReadingEnd;++i){
        auto id=Metric(i);
        if(id==Count || id==EndMetric)continue;
        CHECK(active.readingOn(id)==(id==LaunchBar || (mapSource(id) && !FullMapView::isScene(id))));
    }
    CHECK(active.launches && !active.on(Planets) && !active.on(Juno) && !active.on(Orbitals));
    {
        Instruments board;
        Config radio=active;
        radio.setAllReadings(false);radio.setReading(Aprs,true);
        board.lastRequest[Aprs]=1000;board.due[Aprs]=1300;board.now=1010;
        board.requestCenters[Aprs]={radio.place.lat,radio.place.lon};
        board.refreshMapFeeds(radio,1010,false);
        CHECK(board.due[Aprs]==1300 && !board.waitingOnMap(radio)[Aprs]);
        radio.place=across;
        board.refreshMapFeeds(radio,1020,true);
        CHECK(board.due[Aprs]==1002 && board.waitingOnMap(radio)[Aprs]);
        board.refreshMapFeeds(radio,1040,true);
        CHECK(board.due[Aprs]==1002);
        board.mapFeeds.reset();board.due[Aprs]=1300;
        board.requestCenters[Aprs]={radio.place.lat,radio.place.lon};
        board.refreshMapFeeds(radio,1150,false);
        CHECK(board.due[Aprs]<=1150);
        radio.setReading(Aprs,false);board.refreshMapFeeds(radio,1151,false);
        CHECK(!board.manualChecks[Aprs]);
        board.lastRequest[Aprs]=1150;board.due[Aprs]=1450;
        radio.setReading(Aprs,true);board.refreshMapFeeds(radio,1152,false);
        CHECK(board.due[Aprs]==1152 && board.waitingOnMap(radio)[Aprs]);
        radio.setReading(Aprs,false);board.refreshMapFeeds(radio,1153,false);
        board.due[Aprs]=1450;board.failedRequests.set(Aprs);
        radio.setReading(Aprs,true);board.refreshMapFeeds(radio,1154,false);
        CHECK(board.due[Aprs]==1450);
    }
    CHECK(active.on(CrewStations) && active.on(Satellites) && !active.on(Clock));
    CHECK(source.on(Planets) && source.on(Orbitals));
    map.focus=Aircraft;
    active=map.selection(source);
    CHECK(active.on(Aircraft) && !active.on(Marine) && !active.launches && source.on(Marine));
    // Exercise the actual offscreen renderer at odd sizes and on a resize.
    auto frame=std::make_unique<SaverFrame>();
    frame->survey.windowed=true;
    frame->survey.manual.layer=Aircraft;
    Model model;
    model.air.select(source.place,false);
    model.air.feed.ok=true;
    Flight plane;plane.call=L"TEST";plane.miles=16;plane.bearing=28;plane.address=4242;plane.glyph=Glyph::Twin;
    model.air.feed.planes.push_back(plane);
    model.air.stamp=utcSeconds();
    for(auto size:{std::pair{1031,615},std::pair{552,427}}){
        CHECK(frame->render(model,active,size.first,size.second,model.air.stamp,GetTickCount64()));
        const auto& v=frame->survey;
        CHECK(frame->width==size.first && frame->height==size.second && frame->mapType==Aircraft);
        CHECK(!v.bars && v.top<12 && v.mapHeight>size.second-25);
        CHECK(v.left+v.mapWidth+(v.sideWidth+v.sideGap)*v.unit<=size.first);
        CHECK(frame->pixels.size()==size_t(size.first)*size.second);
        auto border=v.top*frame->width+v.left;
        CHECK(v.left==0 && (frame->pixels[border]&0xffffff)==0x181818);
        CHECK((frame->pixels[border+v.mapWidth/2]&0xffffff)==fieldBorder);
        CHECK((frame->pixels[border+frame->width*16]&0xffffff)==fieldBorder);
        CHECK((frame->pixels[border+frame->width*16+1]&0xffffff)!=fieldBorder);
        const auto& preview=frame->picks;
        CHECK(preview.band>0 && preview.underlay.size()==size_t(preview.band)*2*v.mapWidth);
        CHECK(preview.vicinity && preview.vicinity->range>=3*v.radius);
        CHECK(preview.vicinity->pixels.size()<=1800000 && preview.lat==active.place.lat);
    }
    auto& v=frame->survey;
    CHECK(v.radius==25 && !v.current() && !v.moving && frame->picks.marks.size()==1);
    auto mark=frame->picks.marks.front();
    auto hit=frame->picks.nearest(mark.x+1,mark.y-1,9);
    CHECK(hit && hit->glyph==Glyph::Twin && hit->key.track==4242 && !frame->picks.nearest(0,0,10));
    v.manual.selected=hit->key;
    v.manual.layer=Count;
    // Reorder the reports and change the callsign. The address, not
    // the list index, identifies the pinned plane.
    model.air.feed.planes[0].call=L"UPDATED";
    for(unsigned i=0;i<25;i++){
        plane.address=100+i;plane.miles=3+i*.3;plane.bearing=i*14;
        model.air.feed.planes.push_back(plane);
    }
    auto now=GetTickCount64();
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now));
    CHECK(v.current() && v.current()->item.name==L"UPDATED" && frame->picks.marks.size()==26);
    CHECK(!IsRectEmpty(&frame->picks.inspector) && !frame->picks.maxScroll);
    // Arriving registry fields automatically extend the selected report.
    for(int i=0;i<15;++i)v.manual.registry.push_back({L"Extra "+std::to_wstring(i),L"A long value to wrap across multiple lines",L""});
    CHECK(frame->render(model,active,700,427,model.air.stamp,now+10));
    CHECK(frame->picks.maxScroll>0 && frame->picks.inspector.left>=frame->picks.plot.right);
    const auto scrollTrack=frame->picks.scrollTrack;
    CHECK(!IsRectEmpty(&scrollTrack) && frame->picks.scrollThumb.top==scrollTrack.top);
    v.manual.scroll=frame->picks.maxScroll;
    double pinnedZoom=v.radius;
    CHECK(frame->render(model,active,700,427,model.air.stamp,now+20));
    CHECK(std::abs(frame->picks.scrollThumb.bottom-scrollTrack.bottom)<=1 && v.radius==pinnedZoom);
    auto scrolled=v.manual.scroll;
    v.manual.registry.push_back({L"Reported destination",L"A new destination",L""});
    CHECK(frame->render(model,active,700,427,model.air.stamp,now+30));
    CHECK(frame->picks.maxScroll>scrolled && v.manual.scroll==scrolled);
    v.manual.setSelection(v.manual.selected);
    CHECK(v.manual.scroll==0 && v.manual.registry.empty());
    auto home=active.place;
    active.place=offsetPlace(home,9,-6);
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now+100));
    CHECK(v.current() && v.current()->item.trackId==4242 && !v.current()->cachedPin);
    CHECK(frame->picks.marks.size()==26 && frame->picks.maxScroll==0);
    model.air.feed.ok=false;
    active.place=offsetPlace(home,85,20);
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now+200));
    CHECK(v.current() && v.current()->cachedPin && v.current()->item.trackId==4242);
    model.air.feed.ok=true;active.place=home;
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now+300));
    CHECK(v.current() && !v.current()->cachedPin && v.current()->item.trackId==4242);
    v.advance(now+300000);
    CHECK(v.radius==25 && !v.moving && v.current() && v.current()->item.trackId==4242);
    v.manual.zoom(1);v.advance(now+310000);
    CHECK(v.radius==20 && v.current() && !v.moving);
    v.manual.zoom(-100);v.advance(now+320000);
    CHECK(v.radius==2000 && v.worldFade()==0 && !v.globeActive);
    CHECK(ManualMap::limit(3000,1000)==2000 && ManualMap::limit(8000,1000)<2000);
    // Zoom around the same place. Thin roads and water must keep their
    // coverage and color, with no stretched edge outside the old image.
    StreetRaster tile{9,5,vector<unsigned char>(45),4.};
    tile.ink[2*9+4]=128+60;tile.ink[2*9+5]=100;
    CHECK(tile.preview(4,2,9,5,2)==188);
    CHECK(tile.preview(6,2,9,5,2)==100 && tile.preview(5,2,9,5,2)==50);
    CHECK(tile.preview(3,2,9,5,2)==158);
    CHECK(tile.preview(8,2,9,5,1)==100);
    CHECK(tile.preview(9,4,15,9,3.6)==100);
    tile.ink[2*9+8]=77;
    CHECK(tile.preview(8,2,9,5,8)==0 && tile.preview(6,2,9,5,8)==77);
    // A one-mile eastward pan shifts the same road one pixel left.
    // The border of the old mask supplies the new right-hand edge.
    tile.center={L"Test",0,179.995};tile.padX=1;tile.radius=2.5;
    RasterView projected;
    auto original=std::make_shared<StreetRaster>(tile);
    projected.bind(original,tile.center,7,5,2.5);
    CHECK(projected.sample(3,2)==188 && projected.sample(7,2)==77);
    auto east=offsetPlace(tile.center,1,0);
    CHECK(tile.overlaps(east,2.5) && !tile.overlaps(Place{L"Far",40.,20.},2.5));
    projected.bind(original,east,7,5,2.5);
    CHECK(projected.sample(2,2)==188 && projected.sample(3,2)==100);
    CHECK(projected.sample(6,2)==77 && !projected.sample(7,2));
    projected.bind(original,tile.center,7,5,20);
    auto faint=projected.streetColor(0,60),water=projected.streetColor(0,188);
    projected.bind(original,tile.center,7,5,4);
    CHECK(faint && faint<projected.streetColor(0,60) && water==projected.streetColor(0,188));
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now+320000));
    CHECK(v.radius==2000 && !v.globeActive && !v.moving && v.worldFade()==0);
    v.manual.zoom(200);v.advance(now+330000);CHECK(v.radius==1);
    v.manual={};
    v.advance(now+340000);
    CHECK(!v.current() && v.radius==25 && v.featured==Count && v.visible==26);
    // A dense snapshot can be thinned and expanded again without a fetch.
    active.windowDensity=40;
    for(unsigned i=0;i<550;i++){
        plane.address=1000+i;plane.miles=5+.01*i;plane.bearing=i*137%360;
        model.air.feed.planes.push_back(plane);
    }
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now));
    CHECK(frame->picks.marks.size()==40);
    auto geography=frame->picks.vicinity;
    active.windowDensity=512;
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now));
    CHECK(frame->picks.marks.size()==512 && v.visible==512);
    CHECK(frame->picks.vicinity==geography);
    // Pan beyond the visible frame but stay inside the neighboring marker buffer.
    active.place=offsetPlace(source.place,v.radius*2.56,0);
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now));
    CHECK(frame->picks.marks.empty() && v.radius==25 && !v.moving);
    CHECK(frame->picks.vicinity!=geography && !frame->picks.neighbors.empty());
    source.setReading(Aircraft,false);
    active=map.selection(source);
    CHECK(!active.on(Aircraft) && active.on(Marine));
    // The windowed grid uses all shared switches, even with Full size map
    // enabled for the desktop. Its skin and geometry are local to this view.
    source.setReading(Cpu,true);
    source.setReading(Planets,true);
    source.fullMap=true;source.corner=3;source.columns=7;
    map.readings=true;
    auto readings=map.selection(source);
    CHECK(!readings.fullMap && !readings.browsingMap && readings.corner==0);
    CHECK(readings.on(Cpu) && readings.on(Planets) && readings.on(Marine) && !readings.on(Aircraft));
    CHECK(readings.skin==Skin::Default && readings.columns==1 && source.columns==7 && source.corner==3);
    map.readings=false;
    CHECK(!map.selection(source).on(Planets) && !map.selection(source).on(Cpu));
    source.setAllReadings(false);
    active=map.selection(source);
    CHECK(active.fullMap && !active.anyReading());
    CHECK(frame->render(model,active,801,442,utcSeconds(),GetTickCount64()));
    CHECK(frame->mapType==Count && frame->survey.targets.empty());
    // Identical names still select the correct fixed site after a pan.
    active.setReading(Repeater,true);
    auto& sites=model.instruments[Repeater];sites.kind=Instrument::Map;
    Contact site;site.name=L"Tower";site.bearing=90;site.miles=10;
    sites.points.push_back(site);site.miles=12;sites.points.push_back(site);
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now));
    CHECK(frame->picks.marks.size()==2);
    v.manual.selected=frame->picks.marks.back().key;
    auto prior=active.place;active.place=offsetPlace(prior,6,2);
    for(auto& p:sites.points)relocateReport(prior,active.place,p.miles,p.bearing);
    CHECK(frame->render(model,active,1101,650,model.air.stamp,now+1000));
    CHECK(v.current() && !v.current()->cachedPin && v.current()->item.miles==sites.points.back().miles);
    return 0;
}

static int testMapComments(){
    auto frame=std::make_unique<SaverFrame>();
    auto& v=frame->survey;
    v.windowed=true;
    // Test the short gap deterministically. The full pause and overlapping
    // cards are exercised with a range of seeds in regional.inc.
    v.cueRandom.seed(51);
    // Keep these fixtures near the bottom edge to exercise card placement.
    v.manual.miles=20;
    Model model;
    Config config;
    config.setAllReadings(false);
    config.setReading(Aprs,true);
    config.fullMap=true;
    auto& feed=model.instruments[Aprs];
    feed.kind=Instrument::Map;
    Tick now=1000000,utc=utcSeconds();
    auto report=[](wstring name,Tick time,double miles,double bearing,wstring text){
        Contact p;
        p.name=name;p.utc=time;p.miles=miles;p.bearing=bearing;
        p.aprs=std::make_shared<AprsReport>(AprsReport::World,text);
        return p;
    };
    feed.points={report(L"TEST-1",utc-30,12,308,L"Monitoring")};
    auto render=[&]{
        feed.stamp=utc;
        return frame->render(model,config,1100,630,utc,now);
    };
    CHECK(render() && v.comments.empty());
    now+=900;
    CHECK(render() && v.comments.size()==1 && !v.current());
    CHECK(v.targets[v.comments.front().target].item.name==L"TEST-1");
    Tick opened=now;
    feed.mapExtras={report(L"TEST-2",utc-6,16,165,L"Harbor report"),
                     report(L"TEST-3",utc-1,32,180,L"Outside view"),
                     report(L"TEST-4",utc-2,10,90,L"    ")};
    now+=9000;
    CHECK(render() && v.comments.size()==1 && v.comments[0].opened==opened);
    now+=3200;
    CHECK(render() && v.comments.size()==1 && v.targets[v.comments[0].target].item.name==L"TEST-2");
    Tick finalClose=v.comments[0].until;
    auto& station=v.targets[v.comments[0].target];
    CHECK(v.comments[0].top+v.comments[0].height<v.mapHeight*.5*(1-station.plotted.north/v.radius));
    now+=13000;feed.points[0].utc=utc;
    CHECK(render() && v.comments.empty()); // Repeated beacon, unchanged text.
    config.place.lat+=.01;
    CHECK(render() && v.comments.empty());
    now+=950;
    CHECK(render() && v.comments.empty()); // Panning cannot replay a station.
    v.manual.miles=21;now+=4000;
    CHECK(render() && v.comments.empty());
    now+=1000;
    CHECK(render() && v.comments.empty());
    feed.mapExtras.clear();
    // TEST-1's individual cooldown would have elapsed. TEST-2 finished
    // later, and its close starts the pause for the entire rotation.
    now=finalClose+29000;utc+=30;feed.points[0].utc=utc;
    CHECK(render() && v.comments.empty());
    now+=1100;
    CHECK(render() && v.comments.size()==1 && v.targets[v.comments[0].target].item.name==L"TEST-1");
    config.setReading(Aprs,false);
    CHECK(render() && v.comments.empty());
    return 0;
}

static int testHiddenSettings(){
    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES|ICC_STANDARD_CLASSES};
    CHECK(InitCommonControlsEx(&cc));
    Config config;
    Settings dialog;
    for(int cycle=0;cycle<2;++cycle){
        dialog.open(nullptr,config,false);
        CHECK(dialog.window && !IsWindowVisible(dialog.window));
        CHECK(dialog.tab==Settings::GeneralPage && config.windowed);
        if(!cycle){
            CHECK(config.skin==Skin::Default && config.screenSaver.skin==Skin::Quasar);
            CHECK(config.screenSaver.color==skins()[Skin::Quasar].colors[Skin::Primary]);
        }
        auto button=[&](const wchar_t* name){return FindWindowExW(dialog.window,nullptr,L"BUTTON",name);};
        CHECK(button(L"Run at startup") && button(L"°C") && !button(L"Windowed mode") && !button(L"Widget mode"));
        CHECK(!button(L"Reset") && !button(L"Full size map"));
        CHECK(button(L"Check for updates") && !button(L"Automatically check for updates"));
        CHECK(Settings::PageCount==4 && button(L"Screen Saver") && button(L"General") && button(L"Readings") && button(L"Widget"));
        CHECK(!button(L"Location") && !button(L"Launches") && !button(L"Aircraft") && !button(L"Marine") && !button(L"Satellites"));
        CHECK(button(L"Search") && FindWindowExW(dialog.window,nullptr,L"EDIT",nullptr));
        auto utc=FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Use UTC (Zulu)");
        CHECK(utc && !config.useUtc);
        SendMessageW(utc,BM_CLICK,0,0);
        CHECK(config.useUtc && dialog.checked(GetDlgCtrlID(utc)));
        SendMessageW(utc,BM_CLICK,0,0);
        CHECK(!config.useUtc);
        SendMessageW(button(L"Widget"),BM_CLICK,0,0);
        CHECK(dialog.tab==Settings::WidgetPage && !button(L"Run at startup") && !button(L"°C"));
        HWND selector=nullptr;
        do{
            selector=FindWindowExW(dialog.window,selector,L"COMBOBOX",nullptr);
            CHECK(selector);
        }while(SendMessageW(selector,CB_FINDSTRINGEXACT,-1,LPARAM(L"Quasar"))!=1);
        CHECK(SendMessageW(selector,CB_FINDSTRINGEXACT,-1,LPARAM(L"Default"))==0);
        CHECK(SendMessageW(selector,CB_FINDSTRINGEXACT,-1,LPARAM(L"Evangelion"))==2);
        auto resetColor=FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Reset");
        CHECK(resetColor);
        for(size_t i:{Skin::Quasar,Skin::Evangelion,Skin::Polar,Skin::Techtronic,Skin::FrutigerAero,Skin::Amp,Skin::Jet,Skin::Default}){
            config.color=RGB(42,151,161);
            auto row=SendMessageW(selector,CB_FINDSTRINGEXACT,-1,LPARAM(skins()[i].name.c_str()));
            CHECK(row>=0);
            SendMessageW(selector,CB_SETCURSEL,row,0);
            dialog.action(GetDlgCtrlID(selector),CBN_SELCHANGE);
            CHECK(config.skin==size_t(i) && config.color==skins()[i].colors[Skin::Primary]);
            config.color=RGB(42,151,161);
            dialog.action(GetDlgCtrlID(resetColor),BN_CLICKED);
            CHECK(config.color==config.skinPrimary());
            config.color=RGB(42,151,161);
            dialog.action(GetDlgCtrlID(selector),CBN_SELENDOK);
            CHECK(config.color==config.skinPrimary());
        }
        SendMessageW(button(L"Screen Saver"),BM_CLICK,0,0);
        CHECK(dialog.tab==Settings::SaverPage && button(L"Test") && !button(L"Widget mode"));
        CHECK(!FindWindowExW(dialog.window,nullptr,L"STATIC",L"Anchor corner"));
        CHECK(!FindWindowExW(dialog.window,nullptr,L"STATIC",L"Width"));
        CHECK(!FindWindowExW(dialog.window,nullptr,L"STATIC",L"Height"));
        auto findSkin=[&]{
            HWND box=nullptr;
            while((box=FindWindowExW(dialog.window,box,L"COMBOBOX",nullptr))){
                if(SendMessageW(box,CB_FINDSTRINGEXACT,-1,LPARAM(L"Quasar"))==1)return box;
            }
            return HWND(nullptr);
        };
        auto picker=findSkin();
        CHECK(picker);
        SendMessageW(picker,CB_SETCURSEL,1,0);
        dialog.action(GetDlgCtrlID(picker),CBN_SELCHANGE);
        CHECK(config.screenSaver.skin==Skin::Quasar && config.screenSaver.color==skins()[Skin::Quasar].colors[Skin::Primary]);
        auto scaleControl=[&]{
            HWND box=nullptr;
            while((box=FindWindowExW(dialog.window,box,L"COMBOBOX",nullptr))){
                if(SendMessageW(box,CB_FINDSTRING,-1,LPARAM(L"150%"))>=0)return box;
            }
            return HWND(nullptr);
        };
        CHECK(FindWindowExW(dialog.window,nullptr,L"STATIC",L"UI scale") && scaleControl());
        auto selectedScale=[&]{
            auto index=SendMessageW(scaleControl(),CB_GETCURSEL,0,0);
            return size_t(index)<std::size(scales)?scales[index]:0;
        };
        CHECK(selectedScale()==(cycle?100:150));
        SendMessageW(scaleControl(),CB_SETCURSEL,2,0);
        dialog.action(GetDlgCtrlID(scaleControl()),CBN_SELCHANGE);
        CHECK(config.screenSaver.scale==100 && config.scale==125);
        CHECK(config.skin==Skin::Default && config.color==config.skinPrimary());
        auto oldMap=config.screenSaver.fullMap;
        SendMessageW(button(L"Full size map"),BM_CLICK,0,0);
        CHECK(config.screenSaver.fullMap!=oldMap && !config.fullMap);
        SendMessageW(button(L"Widget"),BM_CLICK,0,0);
        CHECK(findSkin() && SendMessageW(findSkin(),CB_GETCURSEL,0,0)==0);
        CHECK(FindWindowExW(dialog.window,nullptr,L"STATIC",L"UI scale") && scaleControl());
        CHECK(selectedScale()==125);
        SendMessageW(button(L"Screen Saver"),BM_CLICK,0,0);
        CHECK(findSkin() && SendMessageW(findSkin(),CB_GETCURSEL,0,0)==1);
        SendMessageW(button(L"Widget"),BM_CLICK,0,0);
        CHECK(!FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Let clicks pass through the HUD"));
        auto shuffle=FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Shuffle sections");
        auto automatic=FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Automatic shuffle");
        CHECK(shuffle && automatic && !config.shuffle);
        RECT bar{},switchRect{};
        CHECK(GetWindowRect(shuffle,&bar) && GetWindowRect(automatic,&switchRect));
        CHECK(bar.right<=switchRect.left && bar.top==switchRect.top && switchRect.right-switchRect.left>=dialog.px(58));
        // Count the distinct commands without launching a second tray app.
        struct Commands {int once=0,changed=0;} events;
        SUBCLASSPROC probe=[](HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR ref)->LRESULT{
            auto& events=*reinterpret_cast<Commands*>(ref);
            if(msg==shuffleMsg){++events.once;return 0;}
            if(msg==changedMsg){++events.changed;return 0;}
            return DefSubclassProc(w,msg,wp,lp);
        };
        CHECK(SetWindowSubclass(dialog.window,probe,1,reinterpret_cast<DWORD_PTR>(&events)));
        dialog.owner=dialog.window;
        SendMessageW(shuffle,BM_CLICK,0,0);
        CHECK(!config.shuffle && events.once==1 && events.changed==0);
        SendMessageW(automatic,BM_CLICK,0,0);
        CHECK(config.shuffle && events.once==1 && events.changed==1);
        SendMessageW(shuffle,BM_CLICK,0,0);
        CHECK(config.shuffle && events.once==2 && events.changed==1);
        SendMessageW(automatic,BM_CLICK,0,0);
        CHECK(!config.shuffle && events.once==2 && events.changed==2);
        dialog.owner=nullptr;
        CHECK(RemoveWindowSubclass(dialog.window,probe,1));
        auto map=FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Full size map");
        CHECK(map && !config.fullMap);
        auto widget=button(L"Widget mode");
        CHECK(widget && !dialog.checked(GetDlgCtrlID(widget)));
        SendMessageW(widget,BM_CLICK,0,0);
        CHECK(!config.windowed && !config.fullMap && dialog.checked(GetDlgCtrlID(widget)));
        SendMessageW(widget,BM_CLICK,0,0);
        CHECK(config.windowed && !config.fullMap && !dialog.checked(GetDlgCtrlID(widget)));
        auto count=FindWindowExW(dialog.window,nullptr,L"EDIT",nullptr);
        RECT field{},mapRect{};
        CHECK(count && (GetWindowLongPtrW(count,GWL_STYLE)&ES_NUMBER));
        CHECK(GetWindowRect(count,&field) && GetWindowRect(map,&mapRect));
        CHECK(mapRect.right<=field.left && field.top>=mapRect.top && field.bottom<=mapRect.bottom+1);
        int countId=GetDlgCtrlID(count);
        auto editCount=[&](const wchar_t* input,int expected){
            SetWindowTextW(count,input);
            dialog.action(countId,EN_KILLFOCUS);
            return config.mapHighlights==expected && int(GetDlgItemInt(dialog.window,countId,nullptr,FALSE))==expected;
        };
        CHECK(editCount(L"12",12) && editCount(L"",12) && editCount(L"4a",12));
        CHECK(editCount(L"99",64) && editCount(L"0",1) && editCount(L"8",8));
        CHECK(!config.fullMap);
        SendMessageW(map,BM_CLICK,0,0);
        CHECK(config.fullMap && dialog.checked(GetDlgCtrlID(map)));
        SendMessageW(map,BM_CLICK,0,0);
        CHECK(!config.fullMap);
        auto brightness=FindWindowExW(dialog.window,nullptr,TRACKBAR_CLASSW,nullptr);
        CHECK(brightness && SendMessageW(brightness,TBM_GETRANGEMIN,0,0)==20);
        auto key=[&](WPARAM vk){
            SendMessageW(brightness,WM_KEYDOWN,vk,0);
            SendMessageW(brightness,WM_KEYUP,vk,0);
        };
        key(VK_HOME);CHECK(config.brightness==20);
        key(VK_RIGHT);CHECK(config.brightness==21);
        key(VK_END);CHECK(config.brightness==100);
        auto width=FindWindowExW(dialog.window,nullptr,TRACKBAR_CLASSW,L"Width");
        auto height=FindWindowExW(dialog.window,nullptr,TRACKBAR_CLASSW,L"Height");
        CHECK(width && height);
        for(auto control:{width,height}){
            CHECK(SendMessageW(control,TBM_GETRANGEMIN,0,0)==1);
            CHECK(SendMessageW(control,TBM_GETRANGEMAX,0,0)==10);
        }
        SendMessageW(width,TBM_SETPOS,TRUE,2);
        SendMessageW(dialog.window,WM_HSCROLL,TB_THUMBTRACK,LPARAM(width));
        CHECK(config.columns==2 && config.rows==(cycle?10:1));
        SendMessageW(height,TBM_SETPOS,TRUE,10);
        SendMessageW(dialog.window,WM_HSCROLL,TB_THUMBTRACK,LPARAM(height));
        CHECK(config.rows==10 && config.columns==2 && config.scale==defaultScale);
        for(int tab=0;tab<Settings::PageCount;++tab){
            dialog.tab=tab;
            dialog.build();
            CHECK(!IsWindowVisible(dialog.window));
            CHECK(GetWindow(dialog.window,GW_CHILD));
            auto celsius=FindWindowExW(dialog.window,nullptr,L"BUTTON",L"°C");
            auto fahrenheit=FindWindowExW(dialog.window,nullptr,L"BUTTON",L"°F");
            CHECK(bool(button(L"Widget mode"))==(tab==Settings::WidgetPage));
            CHECK(bool(button(L"Test"))==(tab==Settings::SaverPage));
            CHECK(!button(L"Windowed mode"));
            if(tab!=Settings::GeneralPage){CHECK(!celsius && !fahrenheit);continue;}
            CHECK(celsius && fahrenheit);
            CHECK(dialog.checked(GetDlgCtrlID(celsius))==!config.fahrenheit);
            CHECK(dialog.checked(GetDlgCtrlID(fahrenheit))==config.fahrenheit);
            SendMessageW(fahrenheit,BM_CLICK,0,0);
            CHECK(config.fahrenheit && !dialog.checked(GetDlgCtrlID(celsius)));
        }
        dialog.tab=Settings::ReadingsPage;dialog.build();
        CHECK(!FindWindowExW(dialog.window,nullptr,L"BUTTON",L"More"));
        CHECK(dialog.readingList && dialog.categoryOffsets.size()==ModeCount-1);
        auto row=[&](const wchar_t* label){return FindWindowExW(dialog.readingList,nullptr,L"BUTTON",label);};
        auto reading=[&](const wchar_t* label){
            auto first=row(label);
            auto toggle=FindWindowExW(dialog.readingList,first,L"BUTTON",label);
            return toggle?toggle:first;
        };
        CHECK(!row(L"Show"));
        for(auto id:{Antipode,Weather,Audio,Clock,LaunchBar,MusicBar,MeterBar,GraphBar}){
            const auto* label=readingName(id);
            auto name=row(label),power=reading(label);
            CHECK(name && power && name!=power);
            bool old=config.readingOn(id);
            config.setReading(id,false);
            dialog.owner=dialog.window;
            SendMessageW(name,BM_CLICK,0,0);
            MSG message{};
            CHECK(PeekMessageW(&message,dialog.window,previewMsg,previewMsg,PM_REMOVE) && message.wParam==WPARAM(id));
            CHECK(config.readingOn(id) && !config.locks[id]);
            dialog.owner=nullptr;
            SendMessageW(name,BM_CLICK,0,0);
            CHECK(config.readingOn(id) && config.locks[id]);
            SendMessageW(name,BM_CLICK,0,0);
            CHECK(config.readingOn(id) && !config.locks[id]);
            SendMessageW(name,BM_CLICK,0,0);
            SendMessageW(power,BM_CLICK,0,0);
            CHECK(!config.readingOn(id) && !config.locks[id]);
            config.setReading(id,old);
        }
        auto mode=FindWindowExW(dialog.window,nullptr,L"COMBOBOX",nullptr);
        CHECK(mode && SendMessageW(mode,CB_GETCOUNT,0,0)==ModeCount);
        CHECK(!button(L"Global") && !button(L"Local") && !button(L"Energy"));
        CHECK(button(L"Infrastructure") && reading(L"Reservoirs"));
        const auto saved=config;
        SendMessageW(FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Infrastructure"),BM_CLICK,0,0);
        CHECK(dialog.readingScroll==dialog.categoryOffsets.at(InfrastructureMode-1));
        CHECK(button(L"News") && reading(L"Local news"));
        SendMessageW(button(L"News"),BM_CLICK,0,0);
        CHECK(dialog.readingScroll==dialog.categoryOffsets.back());
        CHECK(!FindWindowExW(dialog.readingList,nullptr,L"EDIT",nullptr));
        CHECK(reading(L"PC power") && reading(L"Energy consumption"));
        CHECK(!reading(L"Apply") && !reading(L"Smart plug") && !reading(L"Electricity cost"));
        for(int i=0;i<ModeCount;++i){
            CHECK(SendMessageW(mode,CB_SETCURSEL,i,0)==i);
            dialog.action(GetDlgCtrlID(mode),CBN_SELCHANGE);
            CHECK(config.mode==i);
            if(i==AllMode)continue;
            for(int j=0;j<Count;j++)
                CHECK(dialog.checked(GetDlgCtrlID(reading(names[j])))==inMode(Mode(i),Metric(j)));
            for(auto& ch:channels)
                CHECK(dialog.checked(GetDlgCtrlID(reading(ch.name)))==inMode(Mode(i),ch.id));
            if(i==TrafficMode){
                SendMessageW(reading(channel(Moon).name),BM_CLICK,0,0);
                CHECK(config.mode==TrafficMode && config.active().on(Moon));
                dialog.action(GetDlgCtrlID(mode),CBN_SELENDCANCEL);
                CHECK(config.active().on(Moon));
                SendMessageW(dialog.window,WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(mode),CBN_SELENDOK),LPARAM(mode));
                CHECK(!config.on(Moon) && config.on(Marine) && config.on(Aircraft));
                SendMessageW(reading(channel(Moon).name),BM_CLICK,0,0);
                CHECK(config.on(Moon));
            }
        }
        for(Mode next:{TrafficMode,AllMode,TimeMode}){
            SendMessageW(mode,CB_SETCURSEL,next,0);
            dialog.action(GetDlgCtrlID(mode),CBN_SELCHANGE);
            CHECK(dialog.checked(GetDlgCtrlID(reading(channel(Moon).name)))==(next==AllMode));
            CHECK(config.on(Cpu)==(next==AllMode));
            CHECK(dialog.checked(GetDlgCtrlID(reading(L"Flight map")))==(next!=TimeMode));
            if(next==AllMode)CHECK(config.on(Latency) && config.on(Battery) && !config.publicIp);
        }
        auto all=FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Clear all");
        CHECK(all);
        SendMessageW(all,BM_CLICK,0,0);
        CHECK(!config.anyReading() && !config.publicIp && config.mode==TimeMode);
        CHECK(!config.mask && !config.timeEnabled() && config.enabled.none());
        CHECK(!config.nowPlaying && !config.launches && !config.graph && !config.meter);
        CHECK(FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Turn all on")==all);
        CHECK(!IsWindowEnabled(reading(L"Public IP")));
        SendMessageW(reading(L"Local clock"),BM_CLICK,0,0);
        CHECK(config.mask==bit(Clock) && FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Clear all")==all);
        SendMessageW(reading(L"Local clock"),BM_CLICK,0,0);
        CHECK(!config.anyReading());
        SendMessageW(all,BM_CLICK,0,0);
        CHECK(config.mode==TimeMode && config.publicIp && config.nowPlaying && config.launches && config.graph && config.meter);
        CHECK(config.enabled.count()==std::size(channels));
        for(int i=0;i<Count;++i)CHECK(config.on(Metric(i)));
        for(auto& ch:channels)CHECK(config.on(ch.id));
        CHECK(config.fahrenheit==saved.fahrenheit && config.columns==saved.columns && config.radioBands==saved.radioBands);
        config=saved;dialog.build();
        for(int id=0;id<Count;++id)CHECK(reading(names[id]));
        for(auto& ch:channels){
            auto control=reading(ch.name);
            CHECK(control && dialog.checked(GetDlgCtrlID(control))==config.on(ch.id));
            bool prev=config.on(ch.id);SendMessageW(control,BM_CLICK,0,0);
            CHECK(config.on(ch.id)!=prev);SendMessageW(control,BM_CLICK,0,0);
            CHECK(config.on(ch.id)==prev);
        }
        SendMessageW(FindWindowExW(dialog.window,nullptr,L"BUTTON",L"Space"),BM_CLICK,0,0);
        CHECK(dialog.readingScroll==dialog.categoryOffsets[5]);
        SendMessageW(dialog.readingList,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),0);
        CHECK(dialog.readingScroll>dialog.categoryOffsets[5]);
        SendMessageW(dialog.readingList,WM_VSCROLL,SB_BOTTOM,0);
        CHECK(dialog.readingScroll>=dialog.categoryOffsets.back());
        SendMessageW(dialog.readingList,WM_VSCROLL,SB_TOP,0);
        CHECK(!dialog.readingScroll);
        auto combo=FindWindowExW(dialog.readingList,nullptr,L"COMBOBOX",nullptr);
        CHECK(combo && IsWindowEnabled(combo) && SendMessageW(combo,CB_GETCOUNT,0,0)==LRESULT(std::size(launchRadii)));
        auto originalRadius=config.launchRadius;
        auto choice=(SendMessageW(combo,CB_GETCURSEL,0,0)+1)%std::size(launchRadii);
        SendMessageW(combo,CB_SETCURSEL,choice,0);
        SendMessageW(dialog.readingList,WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(combo),CBN_SELCHANGE),LPARAM(combo));
        CHECK(config.launchRadius==launchRadii[choice] && config.launchRadius!=originalRadius);
        SendMessageW(reading(L"Rocket launches"),BM_CLICK,0,0);
        CHECK(!IsWindowEnabled(combo) && !IsWindowEnabled(reading(L"SpaceX only")));
        SendMessageW(reading(L"Rocket launches"),BM_CLICK,0,0);
        CHECK(IsWindowEnabled(combo) && config.launchRadius==launchRadii[choice]);
        CHECK(reading(L"Rocket launches") && reading(L"SpaceX only") && reading(L"Hide strip when no launches match"));
        CHECK(reading(L"Flight map") && reading(L"Marine map") && reading(L"Ground map with cities"));
        CHECK(reading(L"Segment meter") && reading(L"History graph") && !reading(L"Decorative Japanese text"));
        auto airMap=reading(L"Flight map");
        auto agencies=reading(L"Government aircraft only");
        CHECK(agencies && !dialog.checked(GetDlgCtrlID(agencies)));
        SendMessageW(agencies,BM_CLICK,0,0);CHECK(config.governmentAircraftOnly);
        CHECK(airMap && dialog.checked(GetDlgCtrlID(airMap)));
        SendMessageW(airMap,BM_CLICK,0,0);
        CHECK(!config.aircraftMap && config.satelliteMap);
        SendMessageW(airMap,BM_CLICK,0,0);
        agencies=reading(L"Government aircraft only");
        CHECK(agencies && dialog.checked(GetDlgCtrlID(agencies)));
        SendMessageW(agencies,BM_CLICK,0,0);CHECK(!config.governmentAircraftOnly);
        auto toggle=reading(L"Flight grid");
        CHECK(toggle && dialog.checked(GetDlgCtrlID(toggle)));
        SendMessageW(toggle,BM_CLICK,0,0);
        CHECK(!config.on(Aircraft));
        CHECK(!FindWindowExW(dialog.window,nullptr,L"EDIT",nullptr));
        dialog.tab=Settings::GeneralPage;dialog.build();
        CHECK(!IsWindowVisible(dialog.window) && config.fahrenheit);
        SendMessageW(button(L"°C"),BM_CLICK,0,0);
        CHECK(!config.fahrenheit);
        dialog.tab=Settings::ReadingsPage;dialog.build();
        // The subcontrols are enabled only while the reading is on.
        if(!config.on(Satellites))SendMessageW(reading(L"Satellite grid"),BM_CLICK,0,0);
        CHECK(config.on(Satellites));
        auto satMap=reading(L"Ground map with cities");
        CHECK(satMap && dialog.checked(GetDlgCtrlID(satMap)));
        SendMessageW(satMap,BM_CLICK,0,0);
        CHECK(config.aircraftMap && !config.satelliteMap);
        SendMessageW(satMap,BM_CLICK,0,0);
        toggle=reading(L"Satellite grid");
        CHECK(toggle && dialog.checked(GetDlgCtrlID(toggle)));
        SendMessageW(toggle,BM_CLICK,0,0);
        CHECK(!config.on(Satellites));
        auto starlink=reading(L"Hide Starlink");
        CHECK(starlink && !IsWindowEnabled(starlink) && !dialog.checked(GetDlgCtrlID(starlink)) && config.hideStarlink);
        SendMessageW(toggle,BM_CLICK,0,0);
        CHECK(config.on(Satellites) && IsWindowEnabled(starlink) && dialog.checked(GetDlgCtrlID(starlink)));
        SendMessageW(starlink,BM_CLICK,0,0);
        CHECK(!config.hideStarlink);
        auto norad=reading(L"Hide NORAD-only satellites");
        CHECK(norad && !dialog.checked(GetDlgCtrlID(norad)));
        SendMessageW(norad,BM_CLICK,0,0);
        CHECK(config.hideNorad && !config.hideStarlink && dialog.checked(GetDlgCtrlID(norad)));
        SendMessageW(starlink,BM_CLICK,0,0);
        CHECK(config.hideNorad && config.hideStarlink);
        SendMessageW(norad,BM_CLICK,0,0);
        CHECK(!config.hideNorad);
        SendMessageW(toggle,BM_CLICK,0,0);
        CHECK(!config.on(Satellites));
        auto marineMap=reading(L"Marine map");
        auto moving=reading(L"Hide stationary vessels");
        CHECK(marineMap && moving);
        SendMessageW(marineMap,BM_CLICK,0,0);
        SendMessageW(moving,BM_CLICK,0,0);
        CHECK(config.hideStationary && !config.marineMap && config.aircraftMap);
        SendMessageW(marineMap,BM_CLICK,0,0);
        toggle=reading(L"Marine traffic");
        CHECK(toggle && dialog.checked(GetDlgCtrlID(toggle)));
        SendMessageW(toggle,BM_CLICK,0,0);
        CHECK(!config.on(Marine) && config.marineMap);
        SendMessageW(button(L"General"),BM_CLICK,0,0);
        CHECK(dialog.tab==Settings::GeneralPage && FindWindowExW(dialog.window,nullptr,L"EDIT",nullptr));
        Report cities;
        cities.matches.push_back({L"Osaka",34.69,135.50,L", JP"});
        dialog.found(cities);
        auto language=FindWindowExW(dialog.window,nullptr,L"COMBOBOX",nullptr);
        auto results=FindWindowExW(dialog.window,language,L"COMBOBOX",nullptr);
        CHECK(results && SendMessageW(results,CB_SETCURSEL,1,0)==1);
        dialog.action(GetDlgCtrlID(results),CBN_SELCHANGE);
        CHECK(config.place.name==L"Osaka" && !config.on(Aircraft) && !config.on(Satellites));
        CHECK(FindWindowExW(dialog.window,nullptr,L"STATIC",L"Osaka, JP") && config.language==Language::English);
        dialog.tab=Settings::ReadingsPage;dialog.build();
        auto adapter=reading(L"Network adapter");
        auto ip=reading(L"Public IP");
        CHECK(adapter && ip && !dialog.checked(GetDlgCtrlID(ip)));
        SendMessageW(ip,BM_CLICK,0,0);
        CHECK(config.publicIp && config.on(Adapter));
        SendMessageW(ip,BM_CLICK,0,0);
        CHECK(!config.publicIp && config.on(Adapter));
        SendMessageW(adapter,BM_CLICK,0,0);
        CHECK(!config.on(Adapter) && !IsWindowEnabled(ip));
        SendMessageW(adapter,BM_CLICK,0,0);
        CHECK(config.on(Adapter) && IsWindowEnabled(ip) && !config.publicIp);
        for(auto key:{L"Flight grid",L"Satellite grid",L"Marine traffic",L"Hide stationary vessels"})
            SendMessageW(reading(key),BM_CLICK,0,0);
        CHECK(config.on(Marine) && !config.hideStationary);
        for(auto id:{Temperatures,Fans}){
            auto sensor=reading(names[id]);
            CHECK(sensor && config.on(id));
            SendMessageW(sensor,BM_CLICK,0,0);CHECK(!config.on(id));
            SendMessageW(sensor,BM_CLICK,0,0);CHECK(config.on(id));
        }
        auto date=reading(L"Date");
        CHECK(date && dialog.checked(GetDlgCtrlID(date)));
        SendMessageW(date,BM_CLICK,0,0);
        CHECK(!config.on(LocalDate) && config.timeEnabled());
        SendMessageW(date,BM_CLICK,0,0);
        toggle=reading(L"Flight grid");
        CHECK(toggle && dialog.checked(GetDlgCtrlID(toggle)));
        auto music=reading(L"Now playing");
        CHECK(music && dialog.checked(GetDlgCtrlID(music)));
        SendMessageW(music,BM_CLICK,0,0);
        CHECK(!config.nowPlaying && config.launches && config.graph);
        SendMessageW(music,BM_CLICK,0,0);
        CHECK(config.nowPlaying);
        SendMessageW(dialog.window,WM_CLOSE,0,0);
        CHECK(!dialog.window);
    }
    return 0;
}

static int testRename(){
    auto base=settingsPath(false)+format(L".migration-%lu",GetCurrentProcessId());
    CHECK(CreateDirectoryW(base.c_str(),nullptr));
    auto old=base+L"\\EvangelionHUD",now=base+L"\\norad-at-home";
    auto oldFile=old+L".json",newFile=now+L".json";
    Config original,imported;
    original.selectMode(InfrastructureMode);original.columns=4;
    CHECK(saveConfig(oldFile,original));
    CHECK(saveConfig(old+L".energy.json",original));
    CHECK(restorePreferences(newFile,newFile,imported)==newFile);
    CHECK(imported.mode==InfrastructureMode && imported.columns==4);
    CHECK(loadConfig(now+L".energy.json",imported) && imported.columns==4);
    imported.columns=5;
    CHECK(saveConfig(newFile,imported));
    Config newer;
    CHECK(restorePreferences(newFile,L"",newer)==newFile && newer.columns==5);
    CHECK(loadConfig(oldFile,newer) && newer.columns==4);
    for(auto file:{oldFile,newFile,old+L".energy.json",now+L".energy.json"})CHECK(DeleteFileW(file.c_str()));

    // These shell links are test fixtures in an isolated directory, never in Startup.
    StartupShortcut before{base+L"\\Evangelion HUD.lnk",old+L".exe"};
    StartupShortcut after{base+L"\\NORAD@home.lnk",now+L".exe"};
    CHECK(!after.upgradeLegacyLink(before) && !after.enabled());
    CHECK(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    IShellLinkW* shell=nullptr;IPersistFile* link=nullptr;
    CHECK(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&shell))));
    CHECK(SUCCEEDED(shell->QueryInterface(IID_PPV_ARGS(&link))));
    CHECK(SUCCEEDED(shell->SetPath(before.executable.c_str())));
    CHECK(SUCCEEDED(shell->SetArguments(L"--startup")));
    CHECK(SUCCEEDED(shell->SetDescription(L"Evangelion HUD")));
    CHECK(SUCCEEDED(link->Save(before.path.c_str(),TRUE)));
    link->Release();shell->Release();CoUninitialize();
    auto other=before;other.executable=after.executable;
    CHECK(!after.upgradeLegacyLink(other) && !after.enabled());
    CHECK(after.upgradeLegacyLink(before) && after.enabled());
    CHECK(GetFileAttributesW(before.path.c_str())==INVALID_FILE_ATTRIBUTES);
    CHECK(after.setEnabled(false) && RemoveDirectoryW(base.c_str()));
    return 0;
}

static int testStartup(){
    // Isolate shortcut operations beside the tests, never in a Startup folder.
    wchar_t exe[MAX_PATH]{};
    CHECK(GetModuleFileNameW(nullptr,exe,MAX_PATH));
    StartupShortcut shortcut{settingsPath(false)+format(L".startup test %lu.lnk",GetCurrentProcessId()),exe};
    CHECK(GetFileAttributesW(shortcut.path.c_str())==INVALID_FILE_ATTRIBUTES);
    CHECK(!shortcut.enabled() && shortcut.setEnabled(true));
    CHECK(shortcut.enabled() && shortcut.setEnabled(true));
    auto moved=shortcut;
    moved.executable=wstring(exe).substr(0,wstring(exe).find_last_of(L"\\")+1)+L"norad-at-home.exe";
    CHECK(!moved.enabled() && !moved.setEnabled(false));
    CHECK(shortcut.enabled() && moved.setEnabled(true) && moved.enabled());
    CHECK(!shortcut.enabled() && moved.setEnabled(false) && !moved.enabled());
    CHECK(moved.setEnabled(false));
    auto foreign=CreateFileW(shortcut.path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    CHECK(foreign!=INVALID_HANDLE_VALUE);
    CloseHandle(foreign);
    CHECK(!shortcut.setEnabled(true) && !shortcut.setEnabled(false));
    CHECK(DeleteFileW(shortcut.path.c_str()));
    return 0;
}

static int testSummary(){
    CHECK(compactDeviceName(L"13th Gen Intel(R) Core(TM) i9-13900K")==L"Core i9-13900K");
    CHECK(compactDeviceName(L"Intel(R) Core(TM) i7-8700 CPU @ 3.20GHz")==L"Core i7-8700");
    CHECK(compactDeviceName(L"AMD Ryzen 7 7800X3D 8-Core Processor")==L"Ryzen 7 7800X3D");
    CHECK(compactDeviceName(L"NVIDIA GeForce RTX 4070 Laptop GPU")==L"GeForce RTX 4070");
    Config cfg;cfg.mask=bit(SystemInfo);
    Sampler sampler;
    auto sample=sampler.poll(cfg.mask);
    CHECK(sample.info.rows.size()>SystemSummary::visible && !sample.info.architecture.empty());
    for(auto& row:sample.info.rows){
        if(row.key==L"RAM")CHECK(row.value.find(L"GiB")!=wstring::npos);
        if(row.key==L"OS")CHECK(row.value.find(L"Windows")==0);
        CHECK(row.key!=L"UP");
    }
    CHECK(sample[Ram].digits.empty());
    CHECK(sampler.poll(bit(Ram)).info.rows.empty());
    Model model;
    model.update(cfg,sample,1000);
    CHECK(model.layout.focus==SystemInfo && model.layout.side.empty());
    CHECK(model.layout.graph==Count && model.layout.meter==Count && model.history[SystemInfo].empty());
    model.update(cfg,sample,4999);
    CHECK(model.firstRow==0);
    for(size_t i=1;i<=sample.info.rows.size();++i){
        auto now=5000+(i-1)*3000;
        model.update(cfg,sample,now);
        CHECK(model.firstRow==i%sample.info.rows.size());
        model.update(cfg,sample,now+2999);
        CHECK(model.firstRow==i%sample.info.rows.size());
    }
    model.showSystemInfo(50000);
    CHECK(model.firstRow==0 && model.nextRowAt==54000);
    sample.info.rows.resize(SystemSummary::visible);
    model.update(cfg,sample,54000);model.update(cfg,sample,62000);
    CHECK(model.firstRow==0);
    cfg.mask|=bit(Rx);
    traffic(sample[Rx],200,true);
    model.update(cfg,sample,63000,true,true);
    CHECK(model.layout.focus==SystemInfo && model.layout.graph==Rx && model.layout.side==vector<Metric>{Rx});
    model.showSystemInfo(64000);
    CHECK(model.layout.focus==SystemInfo);
    cfg.mask=bit(Rx);model.update(cfg,sample,65000);
    CHECK(model.layout.focus==Count && model.layout.graph==Rx && model.sample.info.rows.empty());
    return 0;
}

static int testMusic(){
    CHECK(playbackTime(-1).empty() && playbackTime(0)==L"00:00" && playbackTime(93.7)==L"01:33");
    CHECK(playbackTime(3601)==L"1:00:01");
    using Band=LaunchTracker::Band;
    Config c;
    c.launches=false;
    LaunchTracker strip;
    const Tick t=100000,dwell=20000,utc=utcSeconds();
    auto choose=[&](Tick now,bool music,bool graph=true,bool held=false){
        auto launch=strip.display(c,now,utc,graph,held,music);
        return launch.visible()?Band::Launch:strip.band;
    };
    CHECK(choose(t,false)==Band::Graph);
    CHECK(choose(t+10,true,true,true)==Band::Graph);
    CHECK(choose(t+dwell+10,true)==Band::Music);
    CHECK(choose(t+2*dwell+10,true)==Band::Graph);
    CHECK(choose(t+3*dwell+10,true)==Band::Music);
    CHECK(choose(t+3*dwell+11,false)==Band::Graph);
    CHECK(choose(t+4*dwell,true,false)==Band::Music);
    c.nowPlaying=false;
    CHECK(choose(t+4*dwell+1,true)==Band::Graph);
    c.nowPlaying=true;c.launches=true;
    Launch event;event.utc=utc+3600;event.precision=L"MIN";event.status=L"Go";
    event.lat=c.place.lat;event.lon=c.place.lon;
    strip.accept({{event},true},t);
    CHECK(choose(t,true)==Band::Music);
    CHECK(choose(t+dwell,true)==Band::Launch);
    CHECK(choose(t+2*dwell,true)==Band::Graph);
    CHECK(choose(t+3*dwell,true)==Band::Music);
    auto warning=strip.display(c,t+3*dwell+500,event.utc-15,true,true,true);
    CHECK(warning.urgent && strip.band==Band::Launch);
    Model m;
    Sample data;
    data.song={L"Neon Overpass",L"Midnight Signal",93,264,.3f};
    for(int i=0;i<16;++i)m.update(c,data,t+i*1000);
    CHECK(m.levels.size()==12 && m.songSince==t);
    data.song.title=L"Second track";m.update(c,data,t+20000);
    CHECK(m.levels.size()==1 && m.songSince==t+20000);
    c.nowPlaying=false;m.update(c,data,t+21000);
    CHECK(m.levels.empty() && !m.sample.song.available());
    return 0;
}

static int testFlightGrid(){
    CHECK(!parseAircraft("not json").ok && !parseAircraft(R"({"ac":null})").ok);
    auto empty=parseAircraft(R"({"ac":[]})");
    CHECK(empty.ok && empty.planes.empty());
    auto mixed=parseAircraft(R"({"ac":[
        {"dst":2,"dir":0,"lat":35,"lon":139,"seen_pos":0.1,"flight":"  ANA242 ","track":43.2,"hex":"a012bc",
         "alt_baro":12475,"alt_geom":12600,"gs":318.4,"baro_rate":1152,"geom_rate":512},
        {"dst":1,"dir":90,"lat":35,"lon":139,"seen_pos":59},
        {"dst":0,"dir":18,"lat":35,"lon":139,"seen_pos":3,"alt_baro":"ground"},
        {"dst":0,"dir":50,"lat":35,"lon":139,"seen_pos":80},
        {"dst":22,"dir":75,"lat":35,"lon":139,"seen_pos":0},
        {"dst":1,"dir":5,"seen_pos":0}, {"lat":54,"lon":23},null
    ]})");
    CHECK(mixed.ok && mixed.planes.size()==2);
    CHECK(mixed.planes[0].call==L"—" && mixed.planes[0].track<0 && mixed.planes[0].bearing==90);
    CHECK(mixed.planes[1].call==L"ANA242" && mixed.planes[1].track==43.2);
    CHECK(std::abs(mixed.planes[1].miles-2.30156)<0.001);
    CHECK(!mixed.planes[0].altitudeFt && !mixed.planes[0].groundSpeedKt && !mixed.planes[0].verticalFpm);
    CHECK(mixed.planes[1].address==0xa012bc && !mixed.planes[0].address);
    CHECK(mixed.planes[1].altitudeFt==12475 && mixed.planes[1].groundSpeedKt==318 && mixed.planes[1].verticalFpm==1152);
    auto other=parseAircraft(R"({"ac":[
        {"dst":1,"dir":0,"lat":35,"lon":139,"seen_pos":1,"alt_geom":-100,"gs":0,"geom_rate":-640,"track":359.8},
        {"dst":2,"dir":0,"lat":35,"lon":139,"seen_pos":1,"alt_baro":"unknown","gs":-1,"baro_rate":1e20},
        {"dst":3,"dir":0,"lat":35,"lon":139,"seen_pos":1,"alt_baro":0,"baro_rate":0,"geom_rate":960}
    ]})");
    CHECK(other.planes.size()==3 && other.planes[0].altitudeFt==-100 && other.planes[0].groundSpeedKt==0);
    CHECK(other.planes[0].verticalFpm==-640 && other.planes[2].altitudeFt==0 && other.planes[2].verticalFpm==0);
    CHECK(!other.planes[1].altitudeFt && !other.planes[1].groundSpeedKt && !other.planes[1].verticalFpm);
    std::string many=R"({"ac":[)";
    for(int i=18;i>0;--i){
        if(i!=18)many+=",";
        many+=R"({"lat":35,"lon":139,"seen_pos":2,"dir":42,"dst":)"+std::to_string(i)+"}";
    }
    std::string sparse=R"({"ac":[)";
    for(int i=15;i>=1;--i){
        if(i<15)sparse+=",";
        sparse+=R"({"lat":35,"lon":139,"seen_pos":1,"dir":30,"dst":)"+std::to_string(5*i)+"}";
    }
    sparse+="]}";
    auto widened=parseAircraft(sparse,true);
    CHECK(widened.planes.size()==4 && widened.mapPlanes.size()==13);
    CHECK(widened.mapPlanes.back().miles>50 && widened.mapPlanes.back().miles<=FlightGrid::regionalRadius);
    CHECK(parseAircraft(sparse).mapPlanes.size()==4);
    CHECK(parseAircraft(many+"]}",true).mapPlanes.size()==18);
    // The separate Air Traffic panel still prioritizes a remote tanker.
    // The full map retains and visits the nearest aircraft in distance order.
    {
        std::string busy=R"({"ac":[)";
        for(int i=1;i<=70;++i)busy+=R"({"lat":35,"lon":139,"seen_pos":1,"dir":45,"dst":)"+
            std::to_string(i/10.)+R"(,"flight":"JET)"+std::to_string(i)+R"("},)";
        busy+=R"({"lat":35,"lon":139,"seen_pos":1,"dir":22,"dst":17,"flight":"TKR413","t":"DC10","desc":"DC-10"},
            {"lat":35,"lon":139,"seen_pos":1,"dir":0,"dst":13,"flight":"N165","ownOp":"County Fire Department"},
            {"lat":35,"lon":139,"seen_pos":1,"dir":0,"dst":10,"flight":"TEST","dbFlags":3},
            {"lat":35,"lon":139,"seen_pos":1,"dir":0,"dst":1,"flight":"TKRX","dbFlags":2},
            {"lat":35,"lon":139,"seen_pos":1,"dir":0,"dst":14,"flight":"NOAA43"}]})";
        auto priority=parseAircraft(busy,true);
        auto dense=parseAircraft(busy,true,512);
        CHECK(dense.mapPlanes.size()==75 && dense.planes.size()==8);
        auto farPlane=R"({"ac":[{"lat":35,"lon":139,"seen_pos":1,"dir":45,"dst":165,"flight":"FAR"}]})";
        CHECK(parseAircraft(farPlane,true,40).mapPlanes.empty() && parseAircraft(farPlane,true,512).mapPlanes.size()==1);
        // Filtering works before the highlight and map limits, even when
        // toggled while a request is in flight. No refresh is required.
        {
            Config opt;CHECK(!opt.governmentAircraftOnly);
            opt.setAllReadings(false);opt.setReading(Aircraft,true);opt.fullMap=true;
            Model data;auto& grid=data.air;
            grid.select(opt.place);
            grid.accept(priority,opt.place,1000);
            auto deadline=grid.refreshAt;
            opt.governmentAircraftOnly=true;grid.select(opt.place,true);
            CHECK(grid.refreshAt==deadline && grid.feed.planes.size()==3 && grid.feed.mapPlanes.size()==3);
            CHECK(grid.feed.planes.front().call==L"N165" && !priority.planes.front().government);
            CHECK(grid.feed.planes[1].call==L"TEST" && grid.feed.planes[2].call==L"NOAA43");
            FullMapView map;map.resize(1280,720,0);
            map.collect(data,opt,grid.stamp,1100);map.advance(1100);
            CHECK(map.targets.size()==3 && map.targets[map.focus].item.name==L"TEST");
            grid.accept(priority,opt.place,2000);
            CHECK(grid.feed.planes.size()==3 && grid.feed.mapPlanes.size()==3);
            grid.select(opt.place,false);
            CHECK(grid.feed.planes.size()==8 && grid.feed.mapPlanes.size()==64);
            grid.select(opt.place,true);
            grid.accept(parseAircraft(R"({"ac":[{"lat":35,"lon":139,"seen_pos":1,"dir":22,"dst":3,"flight":"TKR413","ownOp":"Private tanker company"}]})"),opt.place,3000);
            CHECK(grid.feed.planes.empty() && grid.feed.mapPlanes.empty() && grid.status(3001));
            grid.select(opt.place,false);CHECK(grid.feed.planes.size()==1);
        }
        CHECK(priority.mapPlanes.size()==64 && priority.planes.size()==8);
        CHECK(priority.planes[0].role==L"FIRE TANKER" && priority.planes[1].role==L"FIRE SERVICE");
        CHECK(priority.planes[2].role==L"MILITARY" && priority.planes[3].role==L"NOAA");
        CHECK(priority.planes[4].priority==AirPriority::Routine);
        Config view;view.setAllReadings(false);view.setReading(Aircraft,true);view.fullMap=true;
        CHECK(priority.planes[0].description(view,true)==L"FIRE TANKER · DC10");
        Model data;data.air.select(view.place);data.air.accept(priority,view.place,1000);
        for(int i=1;i<=3;++i){data.air.advance(1000+i*3000,false);CHECK(data.air.index==size_t(i));}
        FullMapView v;v.resize(1280,720,0);
        v.collect(data,view,1000,1000);v.advance(1000);
        CHECK(v.focus<v.targets.size() && v.targets[v.focus].item.name==L"JET1");
        CHECK(priority.mapPlanes.back().call==L"JET63");
        auto another=priority.planes.front();another.call=L"TKR199";another.miles=.05;
        data.air.feed.mapPlanes.push_back(another);
        v.collect(data,view,1001,2000);v.advance(5000);
        CHECK(v.position==2 && v.targets[v.focus].item.name==L"JET2");
        CHECK(std::count_if(v.targets.begin(),v.targets.end(),[](auto& t){return t.queued;})==6);
        for(int i=3;i<=8;++i){
            v.advance(v.focusAt);
            CHECK(v.targets[v.focus].item.name==format(L"JET%d",i));
        }
        v.advance(v.focusAt);
        CHECK(v.position==1 && v.targets[v.focus].item.name==L"TKR199");
        CHECK(v.targets[v.focus].item.subtitle==L"FIRE TANKER · DC-10");
    }
    auto eight=parseAircraft(many+"]}");
    CHECK(eight.ok && eight.planes.size()==8 && eight.mapPlanes.size()==18);
    for(size_t i=0;i<eight.planes.size();++i)
        CHECK(std::abs(eight.planes[i].miles-(i+1)*1.150779448)<.001);
    Config c;
    FlightGrid grid;
    const Tick t=10000;
    grid.select(c.place);
    CHECK(!grid.due(t,false) && grid.due(t,true));
    grid.accept(eight,c.place,t);
    CHECK(!grid.due(t+9999,true,true) && grid.due(t+10000,true,true));
    CHECK(!grid.due(t+10000,false,true));
    CHECK(!grid.status(t) && !grid.due(t+299999,true) && !grid.due(t+300000,false));
    CHECK(grid.due(t+300000,true) && grid.status(t+300000));
    grid.advance(t+2999,false);CHECK(grid.index==0);
    for(int pass=0;pass<4;++pass){
        std::set<size_t> seen;
        for(int i=1;i<=8;++i){
            auto previous=grid.index;
            CHECK(seen.insert(previous).second);
            grid.advance(t+3000*(8*pass+i),false);
            CHECK(grid.index!=previous && grid.index<eight.planes.size());
        }
    }
    Place next{L"Paris",48.85,2.35};
    grid.select(next);
    grid.accept(eight,c.place,t);
    CHECK(grid.feed.planes.empty() && grid.due(t,true));
    grid.accept({},next,t);
    CHECK(grid.status(t) && !grid.due(t+299999,true));
    AircraftFeed limited;limited.retrySeconds=900;
    grid.accept(limited,next,t);
    grid.select(c.place);
    CHECK(!grid.due(t+899999,true) && grid.due(t+900000,true));
    c.mask=bit(Aircraft);
    Model model;model.update(c,{},t);
    CHECK(model.layout.focus==Aircraft && model.layout.side.empty() && model.layout.meter==Count && model.layout.graph==Count);
    model.air.accept(eight,c.place,t);
    model.layout.held=true;
    model.update(c,{},t+3000);
    CHECK(model.layout.focus==Aircraft && model.air.index!=0);
    c.mask=bit(Clock);model.update(c,{},t+4000);
    CHECK(model.layout.focus==Count);
    mixed.planes[0]=other.planes[0];
    for(auto dims:{Grid{400,1,1},Grid{400,2,1},Grid{400,1,2},Grid{400,3,2}}){
        Config view;
        Model live;
        live.layout.grid=dims;
        live.layout.held=true;
        live.showAircraft(t);
        live.air.select(view.place);
        live.air.accept(mixed,view.place,t);
        Sample data;
        for(auto id:{Cpu,Ram,Disk,Rx,Tx,Gpu,Idle,Audio})data[id].digits=L"1";
        auto flightPanel=[&]()->const Panel*{
            if(dims.capacity()==1)return &live.layout;
            for(auto& p:live.layout.panels)if(p.focus==Aircraft)return &p;
            return nullptr;
        };
        live.update(view,data,t);
        auto p=flightPanel();
        CHECK(p && p->side.empty() && p->details.size()==4);
        CHECK(p->details[0].value==L"-100" && p->details[1].value==L"0");
        CHECK(p->details[2].value==L"-640" && p->details[3].value==L"000");
        live.update(view,data,t+3000);
        p=flightPanel();
        CHECK(live.air.index==1 && p && p->details.size()==4 && p->side.empty());
        CHECK(p->details[0].value==L"12475" && p->details[1].value==L"318");
        CHECK(p->details[2].value==L"+1152" && p->details[3].value==L"043");
        live.update(view,data,t+FlightGrid::interval);
        CHECK(flightPanel() && flightPanel()->details.empty());
    }
    return 0;
}

static int testMarine(){
    const Place port{L"Test",0,0};
    const auto utc=parseLaunchTime(L"2026-12-16T10:00:00Z");
    CHECK(marineQueries({}).empty() && marineQueries(port).size()==1);
    CHECK(marineQueries({L"Dateline",0,179.9}).size()==2);
    CHECK(marineQueries({L"Polar",89.8,-35}).size()>1);
    CHECK(!parseMarine("{}",port,utc).ok);
    const std::string body=R"({"type":"FeatureCollection","features":[
      {"geometry":{"type":"Point","coordinates":[0.1,0]},"properties":{"kind":"vessel","source":"aishub","mmsi":111111111,"name":"  DAWN@@ ","callsign":"ALPHA","destination":"  PORT@ ","eta":"12-17 18:00","draught":9.8,"beam":31,"sog":12.4,"cog":359.9,"heading":3,"type":74,"length":218,"seen":"2026-12-16T09:58:20.8Z"}},
      {"geometry":{"type":"Point","coordinates":[0,0.2]},"properties":{"kind":"vessel","source":"aishub","mmsi":222222222,"name":"@@","callsign":" TEST ","sog":0,"cog":360,"heading":29,"type":52,"seen":"2026-12-16T09:45:00Z"}},
      {"geometry":{"type":"Point","coordinates":[0.3,0]},"properties":{"kind":"vessel","source":"aishub","mmsi":333333333,"sog":102.3,"cog":360,"heading":511,"type":0,"seen":"2026-12-16T09:59:50Z"}},
      {"geometry":{"type":"Point","coordinates":[0.4,0]},"properties":{"kind":"vessel","source":"aishub","mmsi":444444444,"sog":2.5,"nav_status":5,"seen":"2026-12-16T09:59:50Z"}},
      {"geometry":{"type":"Point","coordinates":[0,0]},"properties":{"kind":"vessel","source":"aishub","mmsi":501,"seen":"2026-12-16T08:59:59Z"}},
      {"geometry":{"type":"Point","coordinates":[0,0]},"properties":{"kind":"vessel","source":"other","mmsi":502,"seen":"2026-12-16T10:00:00Z"}},
      {"geometry":{"type":"Point","coordinates":[0,0]},"properties":{"kind":"station","source":"aishub","mmsi":503,"seen":"2026-12-16T10:00:00Z"}},
      {"geometry":{"type":"Point","coordinates":[0.65,0.65]},"properties":{"kind":"vessel","source":"aishub","mmsi":504,"seen":"2026-12-16T10:00:00Z"}}
    ]})";
    auto feed=parseMarine(body,port,utc);
    CHECK(feed.ok && feed.nearest.size()==4 && feed.moving.size()==1);
    const auto& ship=feed.moving.front();
    CHECK(ship.destination==L"PORT" && ship.callsign==L"ALPHA" && ship.draught==9.8 && ship.beam==31);
    Contact selected;shipDetails(selected,ship);
    CHECK(selected.glyph==Glyph::Cargo && selected.extraFields.size()>=4);
    CHECK(selected.extraFields[1].title==L"Reported ETA" && selected.extraFields[1].unit==L"UTC");
    CHECK(ship.call==L"DAWN" && ship.speed==12.4 && ship.length==218 && wstring(ship.category())==L"CARGO");
    CHECK(ship.miles>6.8 && ship.miles<7 && std::abs(ship.bearing-90)<.01);
    CHECK(feed.nearest[1].stationary && feed.nearest[1].call==L"TEST" && feed.nearest[1].track<0);
    const auto& unknown=feed.nearest[2];
    CHECK(unknown.call==L"333333333" && !unknown.category() && unknown.speed<0 && unknown.heading<0 && unknown.track<0);
    CHECK(feed.nearest[3].stationary);
    MarineFeed harbor;
    harbor.ok=true;
    for(unsigned i=25;i>0;--i){
        Vessel v{i,L"SHIP",double(i),30,40,i<=12?0.:3.,-1,35,30,i<=12};
        harbor.include(v);
        harbor.include(v);
    }
    CHECK(harbor.mapShips.size()==25 && harbor.mapMoving.size()==13);
    CHECK(harbor.nearest.size()==8 && harbor.nearest.front().mmsi==1 && harbor.nearest.back().mmsi==8);
    CHECK(harbor.moving.size()==8 && harbor.moving.front().mmsi==13 && harbor.moving.back().mmsi==20);
    MarineGrid sea;
    const Tick t=10000;
    sea.select(port,false);
    CHECK(!sea.due(t,false) && sea.due(t,true));
    sea.accept(harbor,port,t);
    sea.select(port,true);
    CHECK(sea.ships().front().mmsi==13 && !sea.due(t+299999,true) && !sea.due(t+300000,false));
    CHECK(!sea.due(t+59999,true,true) && sea.due(t+60000,true,true));
    CHECK(!sea.due(t+60000,false,true));
    CHECK(sea.due(t+300000,true) && sea.status(t+300000));
    Place next{L"Elsewhere",22,12};
    sea.select(next,true);
    sea.accept(feed,port,t);
    CHECK(sea.ships().empty() && sea.due(t,true));
    auto empty=parseMarine(R"({"type":"FeatureCollection","features":[]})",port,utc);
    CHECK(empty.ok);
    sea.accept(empty,next,t);
    CHECK(wstring(sea.status(t))==L"No moving vessels");
    sea.select(next,false);
    CHECK(wstring(sea.status(t))==L"No recent vessels");
    MarineFeed limited;limited.retrySeconds=900;
    sea.accept(limited,next,t);
    sea.select(port,false);
    CHECK(!sea.due(t+899999,true) && sea.due(t+900000,true));
    for(auto dims:{Grid{400,1,1},Grid{400,2,2}}){
        Config c;c.place=port;c.mask=bit(Marine)|bit(Cpu);
        Model m;
        m.layout.grid=dims;m.layout.held=true;
        m.showMarine(t);m.marine.select(port,false);m.marine.accept(feed,port,t);
        auto panel=[&]()->const Panel&{return dims.capacity()==1?m.layout:m.layout.panels.front();};
        Sample data;data[Cpu].digits=L"10";
        m.update(c,data,t);
        CHECK(m.layout.shows(Marine) && panel().focus==Marine && panel().side.empty());
        CHECK(panel().details.size()==4 && panel().details[0].value==L"12.4" && panel().details[1].value==L"000");
        CHECK(panel().details[2].value==L"218" && panel().details[3].value==L"CARGO");
        m.update(c,data,t+4000);
        CHECK(m.marine.index==1 && panel().details.size()==3 && panel().details[0].value==L"0.0");
        CHECK(panel().details[1].title==L"HEADING" && panel().details[2].value==L"TUG");
        m.update(c,data,t+8000);
        CHECK(m.marine.index==2 && panel().details.empty());
        c.hideStationary=true;m.update(c,data,t+9000);
        CHECK(m.marine.index==0 && panel().details.size()==4 && !m.marine.due(t+9000,true));
        m.update(c,data,t+MarineGrid::interval);
        CHECK(panel().details.empty());
        c.mask=bit(Cpu);m.update(c,data,t+MarineGrid::interval+1000);
        CHECK(!m.layout.shows(Marine));
    }
    return 0;
}

static int testWeeklyForecast(){
    const std::string response=R"({
        "current":{"temperature_2m":-4.2,"weather_code":3},
        "daily":{
            "time":["2028-02-27","2028-02-28","2028-02-29","2028-03-01","2028-03-02","2028-03-03","2028-03-04"],
            "temperature_2m_min":[-7,-10,-2,1,1,2,4],
            "temperature_2m_max":[3,4,7,8,9,10,11],
            "weather_code":[0,2,3,61,71,95,45],
            "precipitation_probability_max":[0,5,15,80,100,65,null]}})";
    auto report=parseWeather(response);
    CHECK(report.error.empty() && report.weather.days.size()==7);
    const auto& days=report.weather.days;
    CHECK(days[0].date.wDayOfWeek==0 && days[2].date.wDay==29 && days[3].date.wMonth==3);
    CHECK(days[0].rain==0 && days[4].rain==100 && days[6].rain==-1 && days[5].code==95);
    CHECK(days[1].low==-10 && days[1].high==4);
    std::string partial=response;
    partial.replace(partial.find("2028-02-29"),10,"2028-02-30");
    partial.replace(partial.find("7,8,9"),5,"7,null,9");
    auto clipped=parseWeather(partial);
    CHECK(clipped.weather.days.size()==5 && clipped.weather.days[2].date.wDay==2);
    Config cfg;
    CHECK(cfg.on(Weekly) && cfg.wantsWeather() && cfg.degrees(0)==32);
    cfg.fahrenheit=false;
    CHECK(cfg.degrees(-7)==-7);
    cfg.fahrenheit=true;
    CHECK(cfg.degrees(-7)==19 && cfg.degrees(40)==104);
    const Tick t=utcSeconds(),hour=WeatherCache::hour;
    CHECK(hour==3600);
    WeatherCache feed;
    CHECK(feed.due(t));
    feed.accept(report.weather,t);
    CHECK(!feed.failed() && !feed.due(t+3599) && feed.due(t+3600));
    auto path=settingsPath(false)+format(L".test-weather-%lu",GetCurrentProcessId());
    CHECK(feed.save(path,cfg.place));
    WeatherCache restart;
    CHECK(!restart.load(path,Place{L"Paris",48.85,2.35},t+10));
    CHECK(restart.load(path,cfg.place,t+40) && !restart.due(t+3599));
    CHECK(restart.data.days.size()==7 && restart.data.fetched==t);
    Sample s;
    applyWeather(s,restart.data,cfg,t+3500);
    CHECK(s.week.size()==7 && !s.cachedWeek && s[Weather].detail==L"CLOUDY" && s[Weather].digits==L"24");
    restart.accept({},t+hour);
    CHECK(restart.failed() && !restart.due(t+2*hour-1) && restart.due(t+2*hour));
    CHECK(restart.save(path,cfg.place));
    WeatherCache offline;
    CHECK(offline.load(path,cfg.place,t+hour+1) && offline.failed() && !offline.due(t+hour+1));
    applyWeather(s,offline.data,cfg,t+2*hour);
    CHECK(s[Weather].digits.empty() && s.cachedWeek && s.week.size()==7);
    applyWeather(s,offline.data,cfg,t+24*hour);
    CHECK(s[Weather].digits.empty() && s.week.empty());
    WeatherCache outage;
    outage.accept({},t);
    CHECK(outage.save(path,cfg.place) && offline.load(path,cfg.place,t+10));
    CHECK(!offline.due(t+59) && offline.failed() && !offline.data.fetched);
    CHECK(DeleteFileW(path.c_str()));
    cfg.mask=bit(Weekly);CHECK(cfg.wantsWeather());
    applyWeather(s,feed.data,cfg,t);
    CHECK(s.week.size()==7 && s[Weather].digits.empty());
    Model model;
    model.update(cfg,s,1000);
    CHECK(model.layout.focus==Weekly && model.layout.side.empty());
    CHECK(model.layout.graph==Count && model.layout.meter==Count && model.history[Weekly].empty());
    cfg.mask=bit(Weather);
    applyWeather(s,feed.data,cfg,t);
    CHECK(s.week.empty() && !s[Weather].digits.empty());
    cfg.mask=bit(Cpu);CHECK(!cfg.wantsWeather());
    applyWeather(s,feed.data,cfg,t);
    CHECK(s.week.empty() && s[Weather].digits.empty());
    return 0;
}

static int testLaunches(){
    const Tick t=parseLaunchTime(L"2030-05-05T14:00:00Z");
    CHECK(t!=0 && parseLaunchTime(L"2030-05-05T14:00:00.100+00:00")==t);
    CHECK(!parseLaunchTime(L"2030-02-31T00:00:00Z")&&!parseLaunchTime(L"no date"));
    CHECK(distanceMiles(0,0,0,7)<500 && distanceMiles(0,0,0,8)>500);
    CHECK(distanceMiles(0,-179,0,179)<140);
    CHECK(!parseLaunches("{}").ok && !parseLaunches("<html>").ok);
    auto feed=parseLaunches(R"({"results":[
        {"name":"Falcon 9 | Starlink","net":"2030-05-05T14:00:00Z","status":{"abbrev":"Go"},
         "launch_service_provider":{"name":"SpaceX"},"net_precision":{"abbrev":"MIN"},
         "pad":{"latitude":0,"longitude":7,"location":{"name":"Sample site, US"}}},
        {"name":"Demo | Flight 1","net":"2030-05-05T13:59:00Z","status":{"abbrev":"TBC"},
         "launch_service_provider":{"name":"Another"},"net_precision":{"abbrev":"MIN"},
         "pad":{"latitude":1,"longitude":0,"name":"Another site"}},
        {"net":"2030-05-05T13:59:00Z","status":{"abbrev":"Go"},"net_precision":{"abbrev":"MIN"},"pad":{}},
        {"net":"2030-05-05T13:59:00Z","status":{"abbrev":"Success"},"net_precision":{"abbrev":"MIN"},
         "pad":{"latitude":0,"longitude":0,"name":"Past"}}
    ]})");
    CHECK(feed.ok && feed.items.size()==2 && feed.items[0].provider==L"Another");
    LaunchTracker tr;
    tr.accept(feed,100);
    CHECK(tr.refreshAt==3600100);
    Config c;
    c.place={L"Example",0,0};
    c.launches=false;
    CHECK(!tr.display(c,100,t-601,true,false).visible());
    c.launches=true;
    auto first=tr.display(c,100,t-900,true,false);
    CHECK(tr.nearby==2 && !first.urgent && first.countdown==L"TENTATIVE");
    c.place={L"Other city",-45,120};
    CHECK(!tr.display(c,200,t-899,true,false).visible() && tr.nearby==0);
    c.place={L"Example",0,0};
    CHECK(tr.display(c,300,t-899,true,false).key==first.key && tr.nearby==2);
    CHECK(tr.display(c,20300,t-880,true,false).provider==L"SpaceX");
    CHECK(!tr.display(c,40300,t-860,true,false).visible());
    auto warning=tr.display(c,50000,t-600,true,true);
    CHECK(warning.urgent && warning.countdown==L"T−00:10:00" && warning.site.find(L"Sample site")==0);
    c.useUtc=true;
    auto zulu=tr.display(c,50000,t-600,true,true);
    CHECK(zulu.when.find(c.timeLabel(t))!=wstring::npos && zulu.countdown==warning.countdown);
    c.useUtc=false;
    CHECK(warning.when.find(c.timeLabel(t))!=wstring::npos);
    for(auto& locale:locales){
        c.language=languageFromCode(locale.code);
        auto translated=tr.display(c,50001,t-599,true,true);
        CHECK(translated.urgent && translated.provider==L"SpaceX" && !translated.when.empty());
        CHECK(translated.description==warning.description && translated.site.find(L"Sample site")==0);
        CHECK(translated.status.find(c.tr(L"GO"))!=wstring::npos);
    }
    c.language=Language::English;
    CHECK(!tr.display(c,51000,t,true,false).visible());
    c.spaceXOnly=true;
    CHECK(tr.display(c,52000,t-601,false,false).provider==L"SpaceX" && tr.nearby==1);
    c.launchRadius=250;
    CHECK(!tr.display(c,53000,t-59,true,false).visible());
    c.launchRadius=500;
    tr.feed.items[1].status=L"Hold";
    CHECK(tr.display(c,54000,t-30,true,false).countdown==L"ON HOLD");
    tr.feed.items[1].status=L"Go";tr.feed.items[1].precision=L"DAY";
    auto day=tr.display(c,55000,t-30,true,false);
    CHECK(!day.urgent && day.countdown==L"TIME TBD" && day.when==L"MAY 05 UTC");
    tr.feed.items[1].precision=L"MIN";
    tr.accept({},LaunchTracker::hour+200);
    auto cached=tr.display(c,LaunchTracker::hour+201,t-30,false,false);
    CHECK(!cached.urgent && cached.countdown==L"CACHED");
    CHECK(!tr.display(c,2*LaunchTracker::hour+200,t-30,false,false).visible());
    c.hideEmptyLaunches=false;
    CHECK(tr.display(c,2*LaunchTracker::hour+205,t-30,false,false).description==L"SCHEDULE OFFLINE");
    return 0;
}

static int testDrivesAndRates(){
    Reading full;full.value=99.9;
    CHECK(!full.lowSpace());
    full.volumeName=L"Backup";
    CHECK(full.lowSpace());
    full.value=95;CHECK(!full.lowSpace());
    full.value=95.01;CHECK(full.lowSpace());
    for(bool receive:{false,true}){
        Reading r;
        for(auto bytes:{0.,1.,999.,999.5,1000.,1234.,9995.,99950.,999500.,1e9,1e12}){
            traffic(r,bytes,receive);
            CHECK(std::count_if(r.digits.begin(),r.digits.end(),[](auto x){return x>=L'0'&&x<=L'9';})==3);
            CHECK(r.sideValue==r.digits && r.sideUnit==r.unit);
            if(bytes==1.)CHECK(r.digits==L"001");
            if(bytes==1234.)CHECK(r.digits==L"1.23");
            if(bytes==999500.)CHECK(r.digits==L"1.00" && r.unit==L"MB/s");
        }
    }
    Config c;c.mask=bit(Disk);c.shuffle=false;
    Sample sample{};
    for(auto key:{L"C:",L"D:",L"Z:"}){
        Reading r;r.shortName=key;r.volumeName=r.shortName+L" volume";r.digits=L"50";r.percent=true;
        sample.drives.push_back(r);
    }
    Model model;
    for(int i=0;i<7;i++){
        model.update(c,sample,1000+i*5000);
        CHECK(model.sample[Disk].volumeName==sample.drives[i%3].volumeName);
        model.update(c,sample,5999+i*5000);
        CHECK(model.sample[Disk].volumeName==sample.drives[i%3].volumeName);
    }
    model.layout.held=true;
    model.update(c,sample,150000);
    CHECK(model.sample[Disk].shortName==L"C:");
    sample.drives.erase(sample.drives.begin());
    model.update(c,sample,151000);
    CHECK(model.sample[Disk].shortName==L"D:");
    return 0;
}

static int testSatellites(){
    // Vallado SGP4 verification case 00005. At epoch the subpoint is
    // 149.9557 E on the equator, 486.25 miles below the spacecraft.
    const std::string header="OBJECT_NAME,OBJECT_ID,EPOCH,MEAN_MOTION,ECCENTRICITY,INCLINATION,RA_OF_ASC_NODE,ARG_OF_PERICENTER,MEAN_ANOMALY,EPHEMERIS_TYPE,CLASSIFICATION_TYPE,NORAD_CAT_ID,ELEMENT_SET_NO,REV_AT_EPOCH,BSTAR,MEAN_MOTION_DOT,MEAN_MOTION_DDOT\r\n";
    const std::string orbit=",1958-002B,2000-06-27T18:50:19.733568,10.82419157,.1859667,34.2682,348.7242,331.7664,19.3264,0,U,";
    const std::string end=",999,1,.28098E-4,0,0\r\n";
    OrbitCatalog catalog;
    auto utc=parseLaunchTime(L"2000-06-27T18:50:20Z");
    Place observer{L"Observer",0,149.9557},opposite{L"Opposite",0,-30};
    CHECK(catalog.load(header+"\"TEST, OBJECT\""+orbit+"5"+end)==1);
    CHECK(!catalog.load("error") && !catalog.load(header+"junk\n"));
    auto sky=catalog.predict(observer,utc);
    CHECK(sky.computed==utc && sky.objects.size()==1);
    const auto& sat=sky.objects[0];
    CHECK(sat.name==L"TEST, OBJECT" && sat.id==5 && !sat.purpose());
    auto unidentified=catalog.predict(observer,utc,false,true);
    CHECK(unidentified.computed==utc && unidentified.objects.empty() && unidentified.hideNorad);
    CHECK(std::abs(sat.miles-486.25)<1 && sat.elevation>89.7);
    CHECK(catalog.predict(opposite,utc).objects.empty());
    CHECK(!catalog.predict(observer,utc+8*86400).computed);
    auto many=header;
    for(int i=0;i<14;++i){
        auto line=orbit;
        line.replace(line.find("19.3264"),7,std::to_string(26.-i*.5));
        many+="STARLINK-1234"+line+std::to_string(100000+i)+end;
    }
    CHECK(catalog.load(many)==14);
    sky=catalog.predict(observer,utc);
    CHECK(sky.objects.size()==8 && sky.mapObjects.size()==14 && sky.objects.front().id==100013);
    CHECK(wstring(sky.objects[0].purpose())==L"BROADBAND");
    for(size_t i=1;i<8;++i)CHECK(sky.objects[i].miles>=sky.objects[i-1].miles);
    CHECK(catalog.predict(observer,utc+5).objects.size()==8);
    SatelliteGrid grid;
    grid.select(observer);
    grid.accept(sky,1000);
    CHECK(!grid.status(utc) && grid.status(utc+31));
    grid.advance(3999);CHECK(grid.index==0);
    grid.advance(4000);CHECK(grid.index==1);
    std::swap(sky.objects[0],sky.objects[1]);
    grid.accept(sky,6000);
    CHECK(grid.index==0 && grid.nextAt==utc+5);
    auto empty=catalog.predict(observer,utc,true);
    CHECK(empty.objects.empty() && empty.computed==utc);
    auto mixed=many;
    auto distant=orbit;
    distant.replace(distant.find("19.3264"),7,"30.0000");
    for(int i=0;i<12;++i)mixed+="FLOCK TEST"+distant+std::to_string(200000+i)+end;
    CHECK(catalog.load(mixed)==26);
    auto filtered=catalog.predict(observer,utc,true);
    CHECK(filtered.hideStarlink && filtered.objects.size()==8);
    for(auto& item:filtered.objects)CHECK(item.id>=200000 && wstring(item.purpose())==L"EARTH IMAGING");
    auto unfiltered=catalog.predict(observer,utc);
    CHECK(std::any_of(unfiltered.objects.begin(),unfiltered.objects.end(),[](auto& item){return item.id<200000;}));
    grid.select(observer,true);
    grid.accept(unfiltered,6100);
    CHECK(grid.sky.objects.empty());
    grid.accept(filtered,6200);
    CHECK(grid.sky.objects.size()==8);
    // Closer unknown objects should never displace identified satellites.
    for(int i=0;i<12;++i)mixed+="UNKNOWN"+orbit+std::to_string(300000+i)+end;
    CHECK(catalog.load(mixed)==38);
    CHECK(!catalog.predict(observer,utc,true).objects.front().purpose());
    auto identified=catalog.predict(observer,utc,true,true);
    CHECK(identified.objects.size()==8 && identified.hideNorad && identified.hideStarlink);
    for(const auto& item:identified.objects)CHECK(item.purpose() && item.id>=200000 && item.id<300000);
    auto withStarlink=catalog.predict(observer,utc,false,true);
    CHECK(withStarlink.objects.size()==8 && withStarlink.objects.front().id<200000);
    grid.select(observer,true,true);
    grid.accept(filtered,6300);
    CHECK(grid.sky.objects.empty() && !grid.nextAt);
    grid.accept(identified,6400);
    CHECK(grid.sky.objects.size()==8 && grid.sky.hideNorad);
    grid.select(opposite);
    grid.accept(sky,6500);
    CHECK(!grid.sky.computed && grid.sky.objects.empty() && !grid.nextAt);
    // A city or filter change, including after a restart, must reuse the
    // global catalog. Never call the live service from the offline tests.
    static int attempts=0;
    static std::string response;
    auto fake=[](){++attempts;return response;};
    auto path=settingsPath(false)+format(L".test-sky-%lu.csv",GetCurrentProcessId());
    SYSTEMTIME now{};
    GetSystemTime(&now);
    auto current=orbit;
    char iso[64]{};
    snprintf(iso,sizeof(iso),"%04u-%02u-%02uT%02u:%02u:%02u",now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond);
    current.replace(current.find("2000-"),19,iso);
    response=header+"TEST"+current+"123456"+end;
    OrbitCatalog first(fake);
    CHECK(first.poll(observer,path).computed && attempts==1);
    CHECK(first.poll(opposite,path,true).computed && attempts==1);
    CHECK(first.poll(observer,path,true,true).computed && attempts==1);
    OrbitCatalog restart(fake);
    CHECK(restart.poll(opposite,path).computed && attempts==1);
    CHECK(DeleteFileW(path.c_str()) && DeleteFileW((path+L".retry").c_str()));
    response.clear();
    OrbitCatalog offline(fake);
    CHECK(!offline.poll(observer,path).computed && attempts==2);
    OrbitCatalog retry(fake);
    CHECK(!retry.poll(opposite,path,true).computed && attempts==2);
    CHECK(DeleteFileW((path+L".retry").c_str()));

    Config config;
    config.mask=bit(Satellites);
    Model model;
    model.update(config,{},1000);
    CHECK(model.layout.focus==Satellites && model.layout.side.empty() && model.layout.graph==Count);
    config.mask=bit(Aircraft)|bit(Satellites);
    model.layout.grid=Grid{400,2};
    model.update(config,{},2000);
    CHECK(model.layout.shows(Satellites) && model.layout.shows(Aircraft));
    return 0;
}

static int testNetwork(){
    CHECK(parseAddress("203.0.113.42\r\n",false)==L"203.0.113.42");
    CHECK(parseAddress("2001:db8::a",true)==L"2001:db8::a");
    CHECK(parseAddress("2001:db8::1",false).empty() && parseAddress("123.1.1.256",false).empty());
    CHECK(parseAddress("<html>",true).empty() && parseAddress(std::string("1.1.1.1\0x",9),false).empty());
    AdapterInfo lan{L"Ethernet",L"192.168.1.2",L"1 Gbps",L"203.0.113.9",42};
    PublicAddress ip;
    CHECK(ip.select(lan,1000) && ip.due==1000);
    ip.accept(lan.publicIp,1100);
    CHECK(!ip.select(lan,2000) && ip.due==1801100 && ip.address==lan.publicIp);
    ++lan.id;
    CHECK(ip.select(lan,3000) && ip.address.empty() && ip.due==3000);
    ip.accept(L"",3100);
    CHECK(ip.due==303100);
    lan.localIp=L"192.168.1.3";
    CHECK(ip.select(lan,4000) && ip.select({},4100) && ip.local.empty());
    Config c;
    c.launches=false;
    LaunchTracker tracker;
    using Band=LaunchTracker::Band;
    auto choose=[&](Tick t,bool network,bool hold=false){
        tracker.display(c,t,utcSeconds(),true,hold,false,true,network);
        return tracker.band;
    };
    CHECK(choose(1000,true)==Band::Cooling && choose(21000,true)==Band::Network);
    CHECK(choose(42000,true,true)==Band::Network && choose(62000,true)==Band::Graph);
    CHECK(choose(82000,true)==Band::Cooling && choose(102000,true)==Band::Network);
    CHECK(choose(102001,false,true)==Band::Cooling);
    CHECK(!c.publicIp);
    c.mask=bit(Adapter);c.publicIp=true;
    Sample sample;sample.adapter=lan;
    Model m;m.update(c,sample,1000);m.showNetwork=true;
    Surface frame;
    CHECK(frame.resize(Grid{400,1,1,0}));
    frame.render(m,c);
    vector<uint32_t> original(frame.pixels,frame.pixels+frame.pixelCount());
    c.publicIp=false;m.update(c,sample,2000);
    CHECK(m.sample.adapter.publicIp.empty() && m.sample.adapter.localIp==lan.localIp);
    frame.render(m,c);
    CHECK(!std::equal(original.begin(),original.end(),frame.pixels));
    c.mask=bit(Clock);m.update(c,sample,3000);
    CHECK(!m.sample.adapter.available());
    return 0;
}
static int testCooling(){
    Cooling sensors;
    CHECK(!sensors.available() && sensors.visible(0).empty());
    sensors.temps={{L"GPU",48},{L"C:",37},{L"F:",42}};
    sensors.fans={{L"GPU F1",0,Sensor::RPM},{L"GPU F2",1230,Sensor::RPM}};
    auto shown=sensors.visible(0);
    CHECK(shown.size()==3 && shown[0].label==L"GPU" && shown[1].label==L"C:");
    CHECK(shown[2].value==0 && shown[2].unit==Sensor::RPM);
    shown=sensors.visible(1);
    CHECK(shown[0].label==L"GPU" && shown[1].label==L"F:" && shown[2].value==1230);
    Config units;units.fahrenheit=false;
    CHECK(shown[0].displayValue(units)==48 && wstring(shown[0].displayUnit(units))==L"°C");
    units.fahrenheit=true;
    CHECK(shown[0].displayValue(units)==118 && wstring(shown[0].displayUnit(units))==L"°F");
    CHECK(shown[1].displayValue(units)==108 && shown[1].value==42);
    CHECK(shown[2].displayValue(units)==1230 && wstring(shown[2].displayUnit(units))==L"RPM");
    Sensor fanSet{L"GPU SET",65,Sensor::Percent};
    CHECK(fanSet.displayValue(units)==65 && wstring(fanSet.displayUnit(units))==L"%");
    CHECK(sensors.fans[0].displayValue(units)==0);
    CHECK(Sensor::gpuWarning(92)==92 && Sensor::gpuWarning(0)==85);
    CHECK(Sensor::driveWarning(75,79,true)==75 && Sensor::driveWarning(77,68,true)==68);
    CHECK(Sensor::driveWarning(-32768,0,true)==70 && Sensor::driveWarning(0,32767,false)==60);
    for(int limit:{Sensor::cpuWarning,Sensor::gpuWarning(),Sensor::driveWarning(0,0,false)}){
        Sensor temp{L"Test",limit-1,Sensor::Celsius,limit};
        CHECK(!temp.highTemp());
        ++temp.value;
        CHECK(temp.highTemp() && temp.displayValue(units)==units.degrees(limit));
        temp.unit=Sensor::RPM;
        CHECK(!temp.highTemp());
    }
    auto hotDrive=sensors;
    hotDrive.temps.back().warningC=42;
    hotDrive.filter(defaults);
    CHECK(hotDrive.visible(0)[0].highTemp() && hotDrive.visible(1)[0].label==L"F:");
    auto fans=sensors;
    fans.filter(bit(Fans));
    CHECK(fans.temps.empty() && fans.visible(4).size()==2);
    auto temps=sensors;
    temps.filter(bit(Temperatures));
    CHECK(temps.fans.empty() && temps.visible(1).size()==3);

    using Band=LaunchTracker::Band;
    Config c;
    LaunchTracker tracker;
    const Tick t=100000,utc=utcSeconds();
    Launch event;event.lat=c.place.lat;event.lon=c.place.lon;
    event.utc=utc+3600;event.precision=L"MIN";event.status=L"Go";
    tracker.accept({{event},true},t);
    auto band=[&](Tick elapsed,bool held=false){
        tracker.display(c,t+elapsed,utc,true,held,true,true);
        return tracker.band;
    };
    CHECK(band(0)==Band::Music);
    CHECK(band(20000)==Band::Launch);
    CHECK(band(40000)==Band::Graph);
    CHECK(band(60000)==Band::Cooling && band(80000,true)==Band::Cooling);
    CHECK(tracker.display(c,t+80001,event.utc-20,true,true,true,true).urgent);
    CHECK(tracker.band==Band::Launch);
    LaunchTracker standalone;
    c.launches=false;
    standalone.display(c,t,utc,true,false,false,true);
    CHECK(standalone.band==Band::Cooling);
    standalone.display(c,t+1000,utc,true,true,false,false);
    CHECK(standalone.band==Band::Graph);
    c.launches=true;

    Sample data;
    data.cooling=sensors;
    data.adapter={L"Ethernet",L"192.168.1.2",L"1 Gbps",L"203.0.113.9"};
    data.song={L"Song",L"Artist",1,120,.2f};
    data.info.rows.resize(5);data.week.resize(7);
    for(auto id:{Cpu,Ram,Gpu,Rx,Tx,Audio}){
        data[id].digits=L"45";data[id].percent=id!=Rx && id!=Tx;
    }
    for(auto grid:{Grid{400,1,2},Grid{400,2,1},Grid{400,2,2},Grid{400,5,2}}){
        Model m;m.layout.grid=grid;
        m.strip.key=L"Example";m.strip.urgent=true;
        m.update(c,data,t);
        auto count=[&](bool Panel::*flag){
            return std::count_if(m.layout.strips.begin(),m.layout.strips.end(),[&](const auto& p){return p.*flag;});
        };
        const int capacity=grid.columns*grid.lanes();
        for(bool urgent:{false,true}){
            m.strip.urgent=urgent;
            int seen[5]={};
            vector<int> previous;
            for(unsigned step=0;step<21;++step){
                m.layout.overflowStep=step;
                m.arrange(c,t);
                int i=0,total=0;
                for(auto flag:{&Panel::launch,&Panel::cooling,&Panel::music,&Panel::network,&Panel::timeBar}){
                    int n=int(count(flag));CHECK(n<=1);
                    total+=n;seen[i++]+=n;
                }
                CHECK(total==std::min(5,capacity));
                if(urgent)CHECK(count(&Panel::launch)==1);
                if(capacity==4){
                    vector<int> current;
                    for(auto& p:m.layout.strips)
                        current.push_back(p.launch?1:p.cooling?2:p.music?3:p.network?4:5);
                    if(step){
                        int changes=0;
                        for(int j=0;j<capacity;++j)changes+=current[j]!=previous[j];
                        CHECK(changes==1);
                    }
                    previous=current;
                }
            }
            for(int n:seen)CHECK(n>0);
        }
        CHECK(int(m.layout.strips.size())<=grid.columns*grid.lanes());
        CHECK(m.coolingStep==0);
        m.update(c,data,t+5000);CHECK(m.coolingStep==1);
        Surface frame;
        CHECK(frame.resize(grid));
        frame.render(m,c);
        c.mask&=~(bit(Temperatures)|bit(Fans));
        m.update(c,data,t+6000);
        CHECK(!m.sample.cooling.available() && !count(&Panel::cooling));
        c.mask=defaults;
    }
    for(bool top:{false,true}){
        Model m;m.layout.bands=top;m.showCooling=true;m.sample.cooling=sensors;
        Config only;only.mask=bit(Temperatures)|bit(Fans);
        Surface surface;CHECK(surface.resize(Grid{400,1,1,0}));
        surface.render(m,only);
        CHECK(!surface.grid.bodyRows() && surface.grid.stripRows()==1);
        auto start=surface.pixels+surface.grid.px(surface.grid.laneTop(0))*400;
        auto end=surface.pixels+surface.grid.px(surface.grid.laneBottom(0))*400;
        CHECK(std::any_of(start,end,[](auto p){return p!=0;}));
        m.sample.cooling=hotDrive;
        only.fahrenheit=top;
        surface.render(m,only);
        int warningPixels=0;
        for(auto pixel=start;pixel!=end;++pixel){
            if((*pixel&0xffffff)!=0xff4127)continue;
            CHECK((pixel-surface.pixels)%400<140);
            ++warningPixels;
        }
        CHECK(warningPixels>12);
    }
    return 0;
}

static int testMaps(){
    MapLayer map;
    Config c;c.place={L"Tokyo",35.6895,139.6917};
    CHECK(!map.prepare({},25,400,false));
    CHECK(map.prepare(c.place,25,400,false));
    CHECK(map.width==215 && map.height==135 && map.cities.size()<=48);
    auto city=std::find_if(map.cities.begin(),map.cities.end(),[](const auto& p){return p.name==L"YOKOHAMA";});
    CHECK(city!=map.cities.end() && city->y>20 && city->x<10);
    auto center=[&](){return map.pixels[map.width*(map.height/2)+map.width/2];};
    // Roads and relief can now be visible over land. Check the ocean
    // separately and exercise landmarks from both embedded catalogs.
    auto tokyo=center();
    auto has=[](const auto& places,const wchar_t* name){
        return std::any_of(places.begin(),places.end(),[&](auto& site){return site.name==name;});
    };
    auto roads=[&](){return std::count_if(map.pixels.begin(),map.pixels.end(),
        [](uint32_t p){return ((p>>16)&255)>(p&255);});};
    CHECK(roads()>100 && has(map.airports,L"RJAA"));
    CHECK(std::any_of(map.pixels.begin(),map.pixels.end(),[](auto p){return (p>>24)>100;}));
    auto original=map.pixels;
    CHECK(map.prepare(c.place,25,400,false) && map.pixels==original);
    CHECK(map.prepare(c.place,25,400,false,0,{},0,0,false,false,true));
    CHECK(map.scope && map.pixels!=original);
    CHECK(map.prepare(c.place,25,400,false) && !map.scope && map.pixels==original);
    CHECK(map.prepare(c.place,5,400,false) && map.pixels!=original);
    Place ocean{L"Pacific",0,179.99};
    CHECK(map.prepare(ocean,25,400,false) && center()!=0 && map.cities.empty());
    auto water=center();
    CHECK(tokyo!=water && !roads() && map.airports.empty() && map.lookouts.empty() && map.summits.empty());
    CHECK(map.prepare({L"Madrid",40.4168,-3.7038},25,400,false) && center()!=water && roads()>100);
    CHECK(map.prepare({L"Fuji",35.355,138.727},25,400,false) && has(map.summits,L"FUJI"));
    CHECK(map.lookouts.empty() && map.summits.front().priority>3700);
    auto summit=center();
    CHECK((summit>>24)>0 && (summit>>24)<=26 && (summit&255)>((summit>>16)&255));
    // A 13-mile view of the San Gabriels uses a 17-mile cached patch.
    // The highest summits cluster at its east end. Other ridges still fit.
    {
        using namespace Gdiplus;
        MapLayer peaks;
        constexpr int w=1540,h=1136;
        CHECK(peaks.prepare({L"San Gabriels",34.291,-118.161},17,320,false,0,{},w,h));
        CHECK(peaks.summits.size()<=96);
        peaks.lookouts.clear();peaks.airports.clear();
        auto quiet=geography::windowSummits(w,h,1.06f,1,8);
        auto busy=geography::windowSummits(w,h,1.06f,1,300);
        CHECK(quiet.limit>9 && busy.limit<quiet.limit && busy.opacity<quiet.opacity);
        Bitmap img(w,h);
        Graphics g(&img);
        vector<wstring> quietNames;
        for(auto style:{quiet,busy}){
            vector<RectF> occupied;
            std::set<int> columns;
            vector<wstring> names;
            auto clear=[&](const RectF& r){
                if(r.X<3 || r.Y<3 || r.GetRight()>w-3 || r.GetBottom()>h-3)return false;
                for(auto& taken:occupied)if(taken.IntersectsWith(r))return false;
                return true;
            };
            geography::landmarks(g,peaks,w/2,h/2,17.f/13,1.06f,true,9,occupied,clear,
                [&](float x,float y,const wstring& name,Color ink){
                    if(ink.GetA()!=style.opacity)return false;
                    float len=6*name.size()+8;
                    RectF text(x+6,y-8,len,16);
                    if(!clear(text))text.X=x-6-len;
                    if(!clear(text))return false;
                    occupied.push_back(text);
                    columns.insert(int(x*4/w));names.push_back(name);
                    return true;
                },style);
            CHECK(!names.empty() && names.front().find(L"WILLIAMSON")!=wstring::npos);
            CHECK(names.size()<=size_t(style.limit));
            if(style.limit==quiet.limit){
                CHECK(columns.size()==4 && names.size()>9);
                quietNames=names;
            }else{
                CHECK(names.size()<quietNames.size());
                CHECK(std::equal(names.begin(),names.end(),quietNames.begin()));
            }
        }
    }
    Place inland{L"Murrieta",33.55,-117.21};
    CHECK(map.prepare(inland,25,400,false) && has(map.lookouts,L"MARGARITA LOOKOUT TOWER"));
    CHECK(has(map.airports,L"KRIV") && has(map.summits,L"SAN JACINTO PEAK"));
    auto before=map.pixels;
    CHECK(map.prepare(inland,25,400,false) && map.pixels==before && map.lookouts.size()==1);
    CHECK(map.prepare(inland,25,400,false,0,std::make_shared<AirField>()));
    CHECK(map.summits.empty() && map.airports.empty() && map.lookouts.empty());
    CHECK(map.prepare(inland,25,400,false) && map.pixels==before);
    CHECK(map.prepare(inland,55,320,false,0,{},1024,540));
    CHECK(!map.airports.empty() && !map.summits.empty() && !map.lookouts.empty() && roads()>100);
    CHECK(map.prepare({L"Fiji",-16.65,180},400,400,true));
    CHECK(!map.cities.empty());
    auto east=map.cities;
    CHECK(map.prepare({L"Fiji",-16.65,-180},400,400,true));
    CHECK(map.cities.size()==east.size() && map.cities.front().name==east.front().name);
    CHECK(std::abs(map.cities.front().x-east.front().x)<.01f);
    // Geographic labels keep the city list separate. The upper bit
    // distinguishes a country from a similarly named region.
    MapLayer atlas;
    CHECK(atlas.prepare({L"Southwest",33.55,-117.21},1250,400,false,0,{},1280,720));
    auto includesArea=[&](const wchar_t* text,bool country){
        return std::any_of(atlas.regions.begin(),atlas.regions.end(),[&](const auto& p){
            return p.name==text && (p.rank>=128)==country;
        });
    };
    CHECK(includesArea(L"CALIFORNIA",false) && includesArea(L"MEXICO",true));
    // The 37th parallel marks Colorado's edge and the 49th marks Canada.
    // Look for faint lines near each known crossing on a transparent map.
    auto lineAlpha=[&](double lat,double lon){
        if(!atlas.prepare({L"Border",lat,lon},50,400,false,0,{},960,480,false,true))return 0u;
        unsigned peak=0;
        for(int y=236;y<=244;++y)peak=std::max(peak,atlas.pixels[y*960+480]>>24);
        return peak;
    };
    auto state=lineAlpha(37.,-106.);
    auto nation=lineAlpha(49.,-109.045);
    CHECK(state>0 && state<=76 && nation>state && nation<=114);
    // Compare each transport overlay against the same coast, even when a skin
    // changes with no movement. Counting changed pixels alone misses faint lines.
    for(size_t style=Skin::Default;style<=Skin::Quasar;++style){
        const auto& skin=skins()[style];
        Place harbor{L"Long Beach",33.764,-118.2};
        auto draw=[&](unsigned layers){
            return atlas.prepare(harbor,30,480,false,0,{},560,200,false,skin.terminal,skin.scope,layers,style);
        };
        CHECK(draw(MapLayer::HideRoads));
        auto baseline=atlas.pixels;
        for(unsigned layer:{MapLayer::Highways,MapLayer::RailLines,MapLayer::Shipping}){
            CHECK(draw(layer==MapLayer::Highways?layer:layer|MapLayer::HideRoads));
            size_t visible=0;
            for(size_t k=0;k<baseline.size();++k){
                for(int shift:{0,8,16}){
                    int a=(atlas.pixels[k]>>shift)&255,b=(baseline[k]>>shift)&255;
                    if(std::abs(a-b)>=35){++visible;break;}
                }
            }
            CHECK(visible>1000);
        }
    }
    CHECK(lineAlpha(37.,-102.5)>0); // Admin-1 statistical boundary
    CHECK(atlas.prepare(ocean,25,400,false) && atlas.regions.empty());
    CHECK(map.prepare({L"Polar",89.99,-167},300,640,true));
    CHECK(map.width==344 && map.height==188);
    Satellite sat{L"Demo",1,500,90,90};
    CHECK(std::abs(sat.groundMiles())<.0001);
    sat.elevation=30;
    CHECK(sat.groundMiles()>400 && sat.groundMiles()<410);
    Surface screen;
    CHECK(screen.resize(400));
    Model m;
    m.layout.focus=Aircraft;
    c.aircraftMap=false;
    screen.render(m,c);
    CHECK(screen.airMap.pixels.empty() && screen.satMap.pixels.empty());
    c.aircraftMap=true;
    screen.render(m,c);
    CHECK(screen.airMap.range==25 && screen.satMap.pixels.empty());
    m.layout.focus=Satellites;
    c.satelliteMap=false;
    screen.render(m,c);
    CHECK(screen.satMap.pixels.empty());
    c.satelliteMap=true;
    screen.render(m,c);
    CHECK(screen.satMap.range==500);
    CHECK((screen.airMap.pixels.size()+screen.satMap.pixels.size())*4<220000);
    return 0;
}

static int testClockAlignment(){
    // The world clocks show minutes. Only the rightmost UTC seconds
    // may change in this pair of renders, before bloom or projection.
    for(auto style:{Skin::Default,Skin::Evangelion,Skin::Polar,Skin::Techtronic,Skin::FrutigerAero,Skin::Amp,Skin::Jet,Skin::Quasar}){
        Config c;c.setAllReadings(false);c.skin=style;c.animate=false;
        c.setReading(Weather,true);
        Model m;m.layout.grid=SaverFrame::gridFor(1280,720);
        m.sample[Weather].digits=L"18";m.sample[Weather].unit=L"°C";m.sample[Weather].title=L"WEATHER";
        Tick now=parseLaunchTime(L"2026-12-16T18:35:11Z");
        m.viewUtc=now;m.arrange(c);
        SaverFrame wall;CHECK(wall.render(m,c,1280,720,now));
        auto before=wall.flat;
        if(style==Skin::Amp){
            // On both sides of the UTC digits the backdrop must stay clear.
            for(int x:{565,715})for(int y=62;y<84;++y)
                CHECK((before[y*1280+x]&0xffffff)==c.saverStyle().background);
        }
        CHECK(wall.render(m,c,1280,720,now+37));
        int changed=0;
        for(int y=0;y<90;++y)for(int x=0;x<1280;++x){
            if(before[y*1280+x]==wall.flat[y*1280+x])continue;
            CHECK(x>646 && x<783);
            ++changed;
        }
        CHECK(changed>0);
    }
    for(auto style:{Skin::Default,Skin::Evangelion,Skin::Polar,Skin::Techtronic,Skin::FrutigerAero,Skin::Amp,Skin::Jet,Skin::Quasar})
    for(bool zulu:{false,true})for(bool combined:{false,true}){
        Config c;c.setAllReadings(false);c.skin=style;c.animate=false;c.useUtc=zulu;
        c.mask=bit(Clock)|(combined?bit(LocalDate)|bit(Uptime):0);
        Model m;auto& grid=m.layout.grid;grid=Grid{400};
        m.update(c,{},1000);m.showTime=true;
        Surface frame;CHECK(frame.resize(grid));
        auto capture=[&](int offset){
            m.viewUtc=parseLaunchTime(L"2026-12-16T18:35:00Z")+offset;
            frame.render(m,c,nullptr,false);
            return vector<uint32_t>(frame.pixels,frame.pixels+frame.pixelCount());
        };
        auto initial=capture(9);
        for(int t:{10,11,18,59,60}){
            auto next=capture(t);
            CHECK(next!=initial);
            // Some skins center the clock, others set it flush right.
            // Keep the hours steady, even on a minute rollover.
            bool centered=style==Skin::Default || style==Skin::FrutigerAero || style==Skin::Amp || style==Skin::Jet || style==Skin::Quasar;
            int mid=centered?(combined?257:160):255;
            int left=frame.grid.px(combined?219:centered?94:180);
            int end=frame.grid.px(mid-(t==60?8:0));
            for(int y=0;y<frame.grid.visibleHeight();++y){
                auto i=y*frame.grid.width();
                CHECK(std::equal(initial.begin()+i+left,initial.begin()+i+end,next.begin()+i+left));
            }
        }
    }
    // Compare unchanged pixels of a proportional countdown and player.
    // The 1 and 8 have particularly different widths in Impact.
    for(auto style:{Skin::Default,Skin::Evangelion,Skin::Polar,Skin::Techtronic,Skin::FrutigerAero,Skin::Amp,Skin::Jet,Skin::Quasar})
    for(bool music:{false,true}){
        Config c;c.setAllReadings(false);c.skin=style;c.animate=false;
        Model m;m.layout.grid=Grid{400};
        if(music){
            m.showSong=true;
            m.sample.song={L"Track",L"Artist",71,3600,-1};
        }else m.strip={L"demo",L"JAXA",L"H3",L"Japan",L"10:00",L"T−01:17:11",L"GO"};
        Surface frame;CHECK(frame.resize(m.layout.grid));
        frame.render(m,c,nullptr,false);
        vector<uint32_t> initial(frame.pixels,frame.pixels+frame.pixelCount());
        if(music)m.sample.song.position=108;
        else m.strip.countdown=L"T−01:17:48";
        frame.render(m,c,nullptr,false);
        int changed=0;
        for(int y=0;y<frame.grid.height();++y)for(int x=0;x<frame.grid.width();++x){
            int pos=y*frame.grid.width()+x;
            if(initial[pos]==frame.pixels[pos])continue;
            ++changed;
            // Exclude the player's progress track, which should advance.
            if(!music || y<frame.grid.origin(0).y+frame.grid.px(265))
                CHECK(x>=frame.grid.px(music?268:258));
        }
        CHECK(changed>0);
    }
    return 0;
}

static int testTimeStrip(){
    CHECK(testClockAlignment()==0);
    Config c;c.setAllReadings(false);
    Surface frame;
    for(int size:{1,2})for(int corner=0;corner<4;++corner)for(int fields=0;fields<8;fields++){
        c.mask=(fields&1?bit(LocalDate):0)|(fields&2?bit(Uptime):0)|(fields&4?bit(Clock):0);
        c.columns=c.rows=size;c.corner=corner;
        auto grid=fitGrid({L"",{0,0,2560,1440},96,true},c);
        Model m;m.layout.grid=grid;m.update(c,{},1000);m.showTime=c.timeEnabled();
        CHECK(frame.resize(grid));frame.render(m,c);
        auto& g=frame.grid;
        CHECK(!g.bodyRows() && g.stripRows()==int(fields!=0));
        CHECK(g.visibleHeight()<=g.px(58));
        if(size>1)CHECK(m.layout.strips.size()==size_t(fields!=0));
        auto lit=[](uint32_t p){return (p&0xffffff)!=0;};
        CHECK(std::any_of(frame.pixels,frame.pixels+frame.pixelCount(),lit)==(fields!=0));
        CHECK(std::none_of(frame.pixels+g.visibleHeight()*g.width(),frame.pixels+frame.pixelCount(),lit));
        auto box=anchor({0,0,2560,1440},g.width(),g.visibleHeight(),corner,20);
        CHECK((corner&2)?box.bottom==1420:box.top==20);
        vector<uint32_t> blank(frame.pixelCount());
        for(auto& part:frame.changes(m.layout,blank))frame.reveal(part,blank);
        CHECK(std::equal(blank.begin(),blank.end(),frame.pixels));
    }
    LaunchTracker tracker;c.switchSeconds=20;
    auto band=[&](Tick t,bool hold=false){
        tracker.display(c,t,utcSeconds(),true,hold,false,false,false,true);
        return tracker.band;
    };
    CHECK(band(1000)==LaunchTracker::Band::Time);
    CHECK(band(22000,true)==LaunchTracker::Band::Time);
    CHECK(band(43000)==LaunchTracker::Band::Graph);
    CHECK(band(64000)==LaunchTracker::Band::Time);
    c.mask=0;
    CHECK(band(64500)==LaunchTracker::Band::Graph);
    return 0;
}

static int testCompactLayout(){
    // A partial horizontal rail must not push the other three columns down.
    // Exercise changes in both directions, including when clock data is enabled.
    for(int corner=0;corner<4;++corner)for(bool footer:{false,true}){
        Config c;c.setAllReadings(false);c.mask=bit(Marine)|(footer?bit(Clock):0);
        Model m;auto& l=m.layout;l.grid=Grid{321,4,1,corner};
        l.rng.seed(49);
        Surface screen;CHECK(screen.resize(l.grid));
        vector<uint32_t> next(screen.pixelCount());
        for(int count:{4,2,4})for(int bars:{0,1,3,4,5,7,8,6,2,0}){
            l.panels.resize(count);
            for(auto& p:l.panels)p.focus=Marine;
            l.strips.resize(bars);
            for(auto& bar:l.strips)bar.graph=Cpu;
            l.arrangeStacks(true);
            auto previous=l.grid.stacks.before;
            l.arrangeStacks(true);
            CHECK(l.grid.stacks.before==previous);
            CHECK(l.moveStrip()==(bars>0 && bars<8));
            screen.render(m,c,next.data());
            const auto& g=screen.grid;
            CHECK(g.bodyRows()==1 && g.visibleHeight()<=g.height());
            for(int col=0;col<4;col++){
                int top=g.bodyTop(0,col);
                int n=(bars+3-col)/4;
                CHECK(g.stripRows(col)==n);
                CHECK(top==((n==2 || (n==1 && !g.beforeLane(0,col)))?53:8));
                CHECK(g.origin(corner&1?3-col:col).y==g.px(top-53));
                if(top==53)CHECK(g.laneBottom(0,col)==top);
                if(n && (top==8 || n==2))CHECK(g.laneTop(n-1,col)==top+176);
                CHECK(g.columnEnd(col)<=g.contentBottom());
            }
            for(auto& part:screen.changes(l,next))screen.reveal(part,next);
            CHECK(std::equal(next.begin(),next.end(),screen.pixels));
        }
    }
    // The selected grid is a ceiling. Every displayed row must meet the next
    // row, including after a bar is removed from an independently moving stack.
    for(int cols=1;cols<=maxGrid;++cols)for(int rows=1;rows<=maxGrid;++rows){
        if(cols*rows==1)continue;
        Config cfg;cfg.selectMode(TrafficMode);
        Model m;
        auto& layout=m.layout;
        layout.grid=Grid{321,cols,rows};
        for(int count:{1,cols*rows}){
            layout.panels.resize(count);
            layout.panels.front().focus=Marine;
            for(int bars=0;bars<=std::min(6,cols*layout.grid.lanes());++bars){
                layout.strips.resize(bars);
                for(bool shuffle:{false,true}){
                    layout.arrangeStacks(shuffle);
                    Grid g=layout.grid;
                    g.pack(m,cfg.active());
                    CHECK(g.bodyRows()==(count+cols-1)/cols);
                    CHECK(g.stripRows()==(bars+cols-1)/cols);
                    CHECK(g.visibleHeight()<=g.height());
                    int deepest=0;
                    for(int x=0;x<cols;x++){
                        vector<std::pair<int,int>> spans;
                        for(int y=0;y<g.bodyRows();++y)
                            spans.emplace_back(g.bodyTop(y,x),g.bodyTop(y,x)+176);
                        for(int i=0;i<g.stripRows(x);++i)
                            spans.emplace_back(g.laneTop(i,x),g.laneBottom(i,x));
                        std::sort(spans.begin(),spans.end());
                        CHECK(spans.front().first<=8);
                        for(size_t k=1;k<spans.size();++k)CHECK(spans[k-1].second==spans[k].first);
                        deepest=std::max(deepest,spans.back().second);
                    }
                    CHECK(deepest==g.contentBottom());
                }
            }
        }
    }
    // Simulate the same music strip coming and going on both sides of the
    // main panel, using the real renderer and staggered frame updates.
    for(int corner=0;corner<4;corner++)for(bool footer:{false,true}){
        Config c;c.mask=bit(Marine)|(footer?bit(Clock):0);
        Model m;
        auto& l=m.layout;
        l.grid=Grid{321,1,1,corner};l.focus=Marine;
        Surface screen;CHECK(screen.resize(l.grid));
        m.sample.song={L"Example song title long enough for a scrolling marquee",L"Artist",27,148,.5f};
        m.sample[Cpu].digits=L"28";m.sample[Cpu].percent=true;
        vector<uint32_t> next(screen.pixelCount());
        const auto original=screen.pixels;
        for(bool swapped:{false,true})for(int flags:{0,1,3,2,0}){
            l.bands=swapped;
            l.meter=(flags&1)?Cpu:Count;
            m.showSong=flags&2;
            screen.render(m,c,next.data());
            const auto& g=screen.grid;
            CHECK(screen.pixels==original && g.bodyRows()==1);
            CHECK(g.stripRows()==int(l.meter!=Count)+int(m.showSong));
            CHECK(g.bodyTop(0)==((swapped?m.showSong:l.meter!=Count)?53:8));
            CHECK(g.contentBottom()==g.bodyTop(0)+176+((swapped?l.meter!=Count:m.showSong)?46:0));
            CHECK(g.visibleHeight()==g.px(g.contentBottom()));
            if(m.showSong){
                CHECK(!screen.titles.empty());
                for(auto& title:screen.titles){
                    int lane=swapped?0:g.stripRows()-1;
                    CHECK(title.area.top>=g.px(g.laneTop(lane)) && title.area.bottom<=g.px(g.laneBottom(lane)));
                }
            }
            auto box=anchor({0,0,1200,900},g.width(),g.visibleHeight(),corner,20);
            CHECK((corner&2)?box.bottom==880:box.top==20);
            for(auto& part:screen.changes(l,next))screen.reveal(part,next);
            CHECK(std::equal(next.begin(),next.end(),screen.pixels));
            CHECK(std::all_of(next.begin()+g.width()*g.visibleHeight(),next.end(),[](auto px){return !px;}));
        }
    }
    return 0;
}

static int testStacks(){
    // Test both axes, independent side columns and the clip regions used
    // for delayed updates. Use sample addresses only.
    Config c;c.shuffle=true;c.mask=bit(Cpu)|bit(Ram)|bit(Gpu)|bit(Audio)|bit(Adapter)|bit(Temperatures);
    c.graph=c.meter=false; // Exercise large fallback readings without equivalent stats bars.
    Sample data;
    for(auto id:{Cpu,Ram,Gpu,Audio}){
        data[id].digits=L"40";data[id].value=40;data[id].percent=true;
        data[id].title=names[id];data[id].unit=L"%";
    }
    data[Ram].capacityGiB=32;
    data.cooling.temps={{L"GPU",88,Sensor::Celsius,85}};
    data.adapter={L"Wi-Fi",L"192.168.1.42",L"100 Mbps",L"203.0.113.27"};
    data.song={L"A long scrolling title for the movement check",L"Artist",1,200,.4f};
    for(bool automatic:{false,true})for(int size:{1,2}){
        Config opts=c;opts.shuffle=automatic;
        Model m;auto& l=m.layout;l.rng.seed(52);
        l.grid=Grid{400,size,size};m.strip.key=L"launch";
        // History-based side columns appear on the second sample. Start
        // with all sections present so the grid footprint stays constant.
        m.update(opts,data,1000);m.update(opts,data,2000);
        l.held=true;
        for(int pass=0;pass<4;pass++){
            const auto order=l.order,stripOrder=l.stripOrder;
            const auto side=l.side,sources=l.sources;
            const bool flip=l.flip;
            const auto focus=l.focus;
            const Tick moveAt=l.moveAt,focusAt=l.focusAt;
            m.shuffleOnce(opts);
            CHECK(l.held && opts.shuffle==automatic && l.focus==focus && l.sources==sources);
            CHECK(l.moveAt==moveAt && l.focusAt==focusAt);
            if(size==1)CHECK(side!=l.side && l.flip!=flip);
            else CHECK(l.order!=order && l.stripOrder!=stripOrder);
            const auto placed=l.order,bars=l.stripOrder;
            const auto companions=l.side;
            const auto stacks=l.grid.stacks.before;
            m.update(opts,data,3000+pass*1000);
            CHECK(l.order==placed && l.stripOrder==bars && l.side==companions && l.grid.stacks.before==stacks);
        }
        if(!automatic){
            const auto placed=l.order,bars=l.stripOrder;
            bool flip=l.flip;
            l.held=false;
            for(Tick tick=7000;tick<45000;tick+=1000)m.update(opts,data,tick);
            CHECK(l.order==placed && l.stripOrder==bars && l.flip==flip);
        }
    }
    for(int corner=0;corner<4;++corner){
        Model m;auto& l=m.layout;l.rng.seed(57);
        l.grid=Grid{321,2,2,corner};m.strip.key=L"launch";
        m.update(c,data,1000);m.update(c,data,2000);
        CHECK(l.grid.stacks.strips==4 && l.panels.size()==4 && l.strips.size()==4);
        Surface frame;CHECK(frame.resize(l.grid));
        frame.render(m,c);
        vector<uint32_t> image(frame.pixelCount());
        const auto order=l.order,stripOrder=l.stripOrder;
        auto starts=l.grid.stacks.before;
        CHECK(m.update(c,data,6000));
        CHECK(l.order==order && l.stripOrder==stripOrder && l.grid.stacks.before==starts);
        CHECK(std::count(l.reversed.begin(),l.reversed.end(),true)==1);
        frame.render(m,c,image.data());
        auto changes=frame.changes(l,image);
        CHECK(std::count_if(changes.begin(),changes.end(),[](const auto& p){return p.moving;})==1);
        for(const auto& p:changes)frame.reveal(p,image);
        CHECK(std::equal(image.begin(),image.end(),frame.pixels));
        CHECK(m.update(c,data,11000) && l.order!=order);
        frame.render(m,c);
        CHECK(m.update(c,data,16000));
        int moved=0;
        for(int x=0;x<2;++x)for(int i=0;i<2;++i)moved+=l.grid.beforeLane(i,x)!=starts[x][i];
        CHECK(moved==1);
        frame.render(m,c,image.data());
        changes=frame.changes(l,image);
        CHECK(std::count_if(changes.begin(),changes.end(),[](const auto& p){return p.moving;})==2);
        for(const auto& p:changes)frame.reveal(p,image);
        CHECK(std::equal(image.begin(),image.end(),frame.pixels));
        const auto frozen=l.grid.stacks.before;
        const auto sides=l.reversed;
        l.held=true;m.update(c,data,90000);
        CHECK(l.grid.stacks.before==frozen && l.reversed==sides);
        l.held=false;
        int horizontal=0,vertical=0;
        for(Tick t=91000;t<=1891000;t+=1000){
            auto before=l.order;
            m.update(c,data,t);
            if(before==l.order)continue;
            vector<int> changed;
            for(int i=0;i<4;++i)if(l.order[i]!=before[i])changed.push_back(i);
            CHECK(changed.size()==2);
            if(changed[0]/2==changed[1]/2)++horizontal;
            else {CHECK(changed[0]%2==changed[1]%2);++vertical;}
        }
        CHECK(horizontal>vertical && vertical>0);
        c.shuffle=false;
        m.update(c,data,1892000);
        CHECK(!l.grid.stacks.strips && std::count(l.reversed.begin(),l.reversed.end(),true)==0);
        c.shuffle=true;
    }
    for(int cols=1;cols<=maxGrid;++cols)for(int rows=2;rows<=maxGrid;++rows){
        Layout l;l.rng.seed(23);l.grid=Grid{400,cols,rows};
        l.panels.resize(l.grid.capacity());
        l.strips.resize(std::min(cols*l.grid.lanes(),std::max(4,cols)));
        l.arrangeStacks(true);
        for(int n=0;n<30;++n){
            l.moveStrip();
            for(int x=0;x<cols;++x){
                int body=0,lane=0,y=8;
                while(body<rows || lane<l.grid.lanes()){
                    if(lane<l.grid.lanes() && l.grid.beforeLane(lane,x)==body){
                        CHECK(l.grid.laneTop(lane,x)==y);
                        y+=50;++lane;
                    }else{
                        CHECK(body<rows && l.grid.bodyTop(body,x)==y);
                        y+=176;++body;
                    }
                }
                CHECK(y==l.grid.contentBottom());
            }
        }
    }
    return 0;
}
static int testLocks(){
    Config c;c.setAllReadings(false);
    c.graph=c.meter=true;
    c.mask=bit(Audio)|bit(Cpu)|bit(Rx)|bit(Weather)|bit(Ram)|bit(Marine)|bit(Aircraft);
    Sample s;
    for(auto id:{Audio,Cpu,Ram,Rx,Weather}){
        s[id].digits=L"50";s[id].percent=id!=Weather && id!=Rx;
    }
    for(auto id:{Antipode,Position,Locator,Connectivity,Vram,Julian,GpsWeek,Sidereal,DiskIO,Latency,GpuWatts,CpuWatts})
        c.enabled.set(id);
    CHECK(c.toggleLock(Weather,1,2) && c.toggleLock(Antipode,1,2) && c.toggleLock(Audio,1,2));
    CHECK(!c.toggleLock(Aircraft,1,2) && !c.toggleLock(Position,1,2));
    CHECK(!c.wideReading(Weather) && c.wideReading(Audio));
    auto path=settingsPath(false)+format(L".locks-test-%lu",GetCurrentProcessId());
    c.alertsOnly=true;c.topography=c.waterways=false;
    CHECK(saveConfig(path,c));
    Config restored;CHECK(loadConfig(path,restored) && restored.locks==c.locks && restored.alertsOnly);
    CHECK(!restored.topography && !restored.waterways);
    c.alertsOnly=false;c.topography=c.waterways=true;
    DeleteFileW(path.c_str());
    for(int cols:{1,2,4}){
        Model m;auto& l=m.layout;l.grid=Grid{400,cols,1};l.rng.seed(7);
        for(auto& spec:channels)if(c.on(spec.id))m.instruments[spec.id].headline=L"TEST";
        for(Tick t=1000;t<200000;t+=1000){
            m.update(c,s,t,true,t%11000==0);
            if(t%5000==0)m.shuffleOnce(c);
            CHECK(l.shows(Weather) && l.shows(Antipode) && l.shows(Audio));
            CHECK(std::any_of(l.strips.begin(),l.strips.end(),[](auto& b){return b.meter==Audio;}));
            for(auto& panel:l.panels)CHECK(!c.wideReading(panel.focus));
            CHECK(!c.wideReading(l.focus));
        }
        // Direct previews can briefly occupy a full grid. Locks survive.
        l.reveal(Position,201000);
        m.update(c,s,201000);
        CHECK(l.shows(Position) && c.locks[Antipode]);
        m.update(c,s,233000);
        CHECK(l.shows(Audio) && l.shows(Antipode));
    }
    c.setReading(Audio,false);CHECK(!c.locks[Audio]);
    c.selectMode(TimeMode);CHECK(c.locks.none());
    c.setAllReadings(false);c.enabled.set(Antipode);c.enabled.set(Position);
    Model m;m.layout.grid=Grid{400,1,1};
    m.instruments[Antipode].headline=L"12437";
    m.instruments[Position].headline=L"+35.0";
    m.update(c,{},1000);
    Grid g=m.layout.grid;g.pack(m,c);
    CHECK(g.bodyRows()==0 && g.stripRows()==2 && g.contentBottom()==99);
    CHECK(m.layout.shows(Antipode) && m.layout.shows(Position));
    return 0;
}
static int testGrid(){
    Config c;c.shuffle=true;c.setReading(Satellites,true); // Exercise all six large views.
    // Large-to-small, small-to-small and large-to-large gaps must match
    // across column boundaries, including after a flip or corner change.
    for(int columns=1;columns<=maxGrid;++columns)for(int corner=0;corner<4;++corner)for(bool flip:{false,true}){
        Model m;
        m.layout.grid=Grid{400,columns,1,corner};m.layout.flip=flip;
        m.layout.focus=SystemInfo;m.sample.info.rows.resize(6);
        m.sample.week.resize(7);
        for(auto id:{Cpu,Ram,Rx,Tx,Disk,Gpu,Processes,Audio,Idle,Weather})m.sample[id].digits=L"1";
        Config fallback=c;fallback.graph=fallback.meter=false;
        m.arrange(fallback);
        CHECK(columns==1 || int(m.layout.panels.size())==columns);
        for(int i=0;i<columns;++i){
            Panel p=columns==1?static_cast<const Panel&>(m.layout):m.layout.panels[i];
            p.side={Cpu};
            float gap=p.flip?p.sideLeft()-p.mainLeft()-188:p.mainLeft()-p.sideLeft()-p.sideWidth();
            CHECK(gap==13);
            int physicalX=(corner&1)?columns-i-1:i;
            CHECK(p.left()==(physicalX?6.5f:14.f));
            CHECK(p.right()==(physicalX+1<columns?313.5f:306.f));
            CHECK(320-313.5f+6.5f==gap);
        }
    }
    c.columns=c.rows=10;
    Screen screen{L"",{-1920,-100,0,960},96,true};
    auto fitted=fitGrid(screen,c);
    CHECK(fitted.cell==400 && fitted.columns==4 && fitted.rows==3);
    screen.dpi=144;
    fitted=fitGrid(screen,c);
    CHECK(fitted.cell==600 && fitted.columns==3 && fitted.rows==2);
    CHECK(c.columns==10 && c.rows==10);
    CHECK(fitGrid({L"",{0,0,4000,4000},96,true},c).capacity()==100);
    Sample s{};
    for(auto id:{Cpu,Ram,Rx,Tx,Disk,Gpu,Processes,Audio,Idle,Weather}){
        s[id].digits=s[id].sideValue=L"35";
        s[id].percent=id==Cpu || id==Ram || id==Disk || id==Gpu || id==Audio;
    }
    s.info.rows.resize(8);s.week.resize(7);
    s.song={L"A title that is long enough to move across the entire music strip",L"Artist",3,155,.4f};
    Surface frame;
    // Regression case for the five-column desktop. All sources are shared
    // between the body and the five compact horizontal slots.
    {
        Model grouped;
        auto& l=grouped.layout;
        l.grid=Grid{400,5,2};
        CHECK(l.grid.width()==2000 && l.grid.height()==513 && l.grid.lanes()==1);
        l.rng.seed(11);
        auto data=s;
        data[Ram].capacityGiB=32;
        data[Disk].capacityGiB=1024;
        data.info.rows={{L"RATE",L"120 Hz"},{L"THR",L"8"},{L"BLD",L"26000"}};
        // Keep enough detailed readings to fill the ten-panel shuffle test.
        for(auto id:{Moon,Sun,Planets,Dsn,StarChart,Juno}){
            grouped.instruments[id].headline=L"TEST";
            grouped.instruments[id].add(L"TEST",L"42");
        }
        grouped.strip.key=L"test";
        auto t=GetTickCount64();
        grouped.update(c,data,t);
        grouped.air.accept({{{L"A123",1,2,3},{L"B234",2,3,4}},true},c.place,t);
        MarineFeed ships;
        ships.ok=true;
        ships.include({123456789,L"SHIP",4,5,30,12,31,125,70});
        grouped.marine.accept(ships,c.place,t);
        grouped.satellites.accept({c.place,{{L"TEST 1",1,300,60,75},{L"TEST 2",2,400,120,45}},utcSeconds(),false},t);
        grouped.update(c,data,t+1000);
        CHECK(l.panels.size()==10 && l.strips.size()==5);
        for(auto& p:l.panels)CHECK(p.sideCount()>0 && p.sideCount()<=4);
        auto original=l.order;
        auto originalStrips=l.stripOrder;
        auto sources=l.sources;
        auto countDifferences=[](const auto& a,const auto& b){
            size_t changes=0;
            for(size_t i=0;i<a.size() && i<b.size();++i)changes+=a[i]!=b[i];
            return changes;
        };
        CHECK(frame.resize(l.grid));
        frame.render(grouped,c);
        CHECK(l.moveAt==t+10000);
        CHECK(grouped.update(c,data,t+10000));
        CHECK(l.order!=original && l.moveAt>=t+20000 && l.moveAt<=t+25000);
        CHECK(countDifferences(l.order,original)==2 && l.sources==sources && l.stripOrder==originalStrips);
        vector<uint32_t> nextFrame(frame.pixelCount());
        frame.render(grouped,c,nextFrame.data());
        auto parts=frame.changes(l,nextFrame);
        CHECK(std::count_if(parts.begin(),parts.end(),[](const auto& p){return p.moving;})==2);
        // Deliberately collide the three deadlines, including samples
        // spaced less than a second apart. Only one event may fire at once.
        l.stripAt=l.focusAt=l.moveAt=t+20000;
        original=l.order;
        CHECK(grouped.update(c,data,t+20000));
        CHECK(countDifferences(l.sources,sources)==1 && l.order==original && l.stripOrder==originalStrips);
        sources=l.sources;
        CHECK(!grouped.update(c,data,t+20500));
        CHECK(!grouped.update(c,data,t+22000));
        CHECK(grouped.update(c,data,t+23000));
        CHECK(countDifferences(l.stripOrder,originalStrips)==2 && l.sources==sources && l.order==original);
        originalStrips=l.stripOrder;
        CHECK(!grouped.update(c,data,t+25000));
        CHECK(grouped.update(c,data,t+26000));
        CHECK(countDifferences(l.order,original)==2 && l.sources==sources && l.stripOrder==originalStrips);
        l.held=true;
        original=l.order;
        grouped.update(c,data,t+60000);
        CHECK(l.order==original && l.sources==sources && l.stripOrder==originalStrips);
        l.held=false;c.shuffle=false;
        grouped.update(c,data,t+61000);
        CHECK(std::is_sorted(l.order.begin(),l.order.end()));
        c.shuffle=true;
        // With no detail or history sources, close frames up to one gutter.
        for(int corner=0;corner<4;++corner){
            Config minimal;
            minimal.mask=bit(Cpu)|bit(Gpu)|bit(Audio)|bit(Idle);
            minimal.meter=minimal.graph=false;
            Model bare;
            auto& layout=bare.layout;
            layout.grid=Grid{400,5,2,corner};
            bare.update(minimal,s,t);
            CHECK(layout.panels.size()==4);
            for(int i=1;i<4;++i){
                auto x=[&](int j){return layout.grid.origin(j).x*320.f/400+layout.panels[j].mainLeft();};
                CHECK(std::abs(x(i)-x(i-1))==201);
            }
            CHECK(frame.resize(layout.grid));
            frame.render(bare,minimal);
            vector<uint32_t> blank(frame.pixelCount());
            for(auto& part:frame.changes(layout,blank)){
                CHECK(part.area.left>=0 && part.area.left<part.area.right && part.area.right<=2000);
                frame.reveal(part,blank);
            }
            CHECK(std::equal(blank.begin(),blank.end(),frame.pixels));
        }
    }
    for(int corner=0;corner<4;++corner){
        auto rect=anchor(screen.work,800,400,corner,20);
        CHECK(rect.left==((corner&1)?-820:-1900) && rect.top==((corner&2)?540:-80));
        for(auto dimensions:{Grid{240,2,1,corner},Grid{240,1,2,corner},Grid{240,3,2,corner},Grid{240,10,10,corner}}){
            Model m;
            auto& l=m.layout;
            l.grid=dimensions;
            m.strip.key=L"launch";
            l.rng.seed(42);
            for(int k=0;k<32;++k){
                m.update(c,s,1000+3000*k,true,k>0);
                std::set<Metric> unique;
                auto claim=[&](Metric id){return id==Count || (c.on(id) && unique.insert(id).second);};
                int launches=0,music=0;
                for(auto& p:l.panels){
                    CHECK(claim(p.focus) && claim(p.meter) && claim(p.graph));
                    CHECK(p.side.size()<=4);
                    for(auto id:p.side)CHECK(claim(id));
                    launches+=p.launch;music+=p.music;
                }
                for(const auto& bar:l.strips){
                    CHECK(claim(bar.graph) && claim(bar.meter));
                    launches+=bar.launch;music+=bar.music;
                }
                CHECK(launches==1 && music==1 && (l.shows(Aircraft)||l.shows(Satellites)||l.shows(Marine)));
                CHECK(l.panels.size()<=size_t(dimensions.capacity()));
                if(dimensions.capacity()>=6){
                    // At six slots a promoted number can displace one of the six large-only views.
                    size_t large=0;
                    for(auto id:{SystemInfo,Weekly,Weather,Aircraft,Satellites,Marine})large+=l.shows(id);
                    CHECK(large>=(dimensions.capacity()==6?5u:6u) && unique.size()==9+large);
                    CHECK(l.shows(Aircraft) && l.shows(Satellites) && l.shows(Marine));
                }
            }
            if(dimensions.capacity()==100)continue;
            CHECK(frame.resize(dimensions));
            frame.render(m,c);
            CHECK(frame.titles.size()==1);
            int slot=int(std::find_if(l.strips.begin(),l.strips.end(),[](const Panel& p){return p.music;})-l.strips.begin());
            POINT pos{(slot%dimensions.columns)*240,dimensions.px(frame.grid.laneTop(slot/dimensions.columns,slot%dimensions.columns))};
            auto r=frame.titles.front().area;
            CHECK(r.left>=pos.x && r.top>=pos.y && r.right<=pos.x+240 && r.bottom<=pos.y+43);
            CHECK(frame.scrollTitles(m.songSince+7000));
            vector<uint32_t> after(frame.pixelCount(),0xffec6014);
            size_t area=0;
            for(auto& p:frame.changes(l,after)){
                CHECK(p.area.top>=0 && p.area.bottom<=dimensions.height());
                CHECK(p.area.left>=0 && p.area.right<=dimensions.width() && p.delayMs<800);
                area+=(p.area.right-p.area.left)*(p.area.bottom-p.area.top);
                frame.reveal(p,after);
            }
            CHECK(area==frame.pixelCount() && std::equal(after.begin(),after.end(),frame.pixels));
            if(dimensions.rows==1){
                m.strip={};
                auto quiet=s;quiet.song={};
                m.update(c,quiet,99000);
                // The spare lane can now carry an additional compact PC reading.
                CHECK(l.strips.size()==4);
                frame.render(m,c);
                auto changes=frame.changes(l,after);
                int bars=0;
                for(auto& p:changes)if(p.area.right-p.area.left==dimensions.width())++bars;
                CHECK(bars<=1); // Only clearing unused space may span columns.
            }
            // With no time fields there is no reserved line. Time alone
            // occupies a single wide bar no matter how many columns fit.
            Config sparse;sparse.setAllReadings(false);sparse.mask=bit(Cpu);
            m.strip={};
            Sample cpu{};cpu[Cpu]=s[Cpu];
            m.update(sparse,cpu,101000);
            CHECK(l.panels.size()==1 && l.panels[0].focus==Cpu && l.strips.empty());
            frame.render(m,sparse);
            CHECK(frame.grid.contentBottom()==184);
            sparse.mask=bit(Clock);
            m.update(sparse,{},102000);frame.render(m,sparse);
            CHECK(l.strips.size()==1 && l.strips.front().timeBar);
            CHECK(!frame.grid.bodyRows() && frame.grid.contentBottom()<=58);
            sparse.mask=0;
            m.update(sparse,{},103000);frame.render(m,sparse);
            CHECK(frame.grid.contentBottom()==8);
            CHECK(std::all_of(frame.pixels,frame.pixels+frame.pixelCount(),[](auto px){return px==0;}));
        }
    }
    std::cout<<"Expanded grids, unique readings, transparent cells and single time strip passed."<<std::endl;
    return 0;
}
int main(int argc,char** argv){
    Gdiplus::GdiplusStartupInput in;ULONG_PTR token;
    CHECK(Gdiplus::GdiplusStartup(&token,&in,nullptr)==Gdiplus::Ok);
    CHECK(testRegionalFeeds()==0);
    CHECK(testMapSearch()==0);
    CHECK(testMapWindow()==0);
    CHECK(testReadingLinks()==0);
    CHECK(testReadingWindow()==0);
    CHECK(testObjectDetails()==0);
    CHECK(testMapComments()==0);
    std::cout<<"Manual zoom, selection, windowed layers and APRS comment cards passed."<<std::endl;
    CHECK(testHiddenSettings()==0);
    CHECK(testSkins()==0);
    std::cout<<"Skin parsing, map overlays, independent side cells and rendering passed."<<std::endl;
    CHECK(testSaverSetup()==0);
    CHECK(testMapTracks()==0);
    CHECK(testMapAlerts()==0);
    CHECK(testFullMap()==0);
    std::cout<<"Full map sampling, solo tours, demand, budget, interpolation, trails and strip layout passed."<<std::endl;
    CHECK(testSaver()==0);
    std::cout<<"Screensaver clock, sparse layouts, aspect ratios and input dismissal passed."<<std::endl;
    std::cout<<"Settings creation and tab rebuilds stayed hidden until requested."<<std::endl;
    CHECK(testMusic()==0);
    std::cout<<"Now playing, graph and launch rotation, pause fallback and caution priority passed."<<std::endl;
    CHECK(testSatellites()==0);
    std::cout<<"SGP4 reference position, horizon, nearest eight, Starlink filtering, shared location and cache backoff passed."<<std::endl;
    CHECK(testFlightGrid()==0);
    CHECK(testMarine()==0);
    std::cout<<"Marine reports, distance, moving filter, synchronized details, visibility and backoff passed."<<std::endl;
    std::cout<<"Flight grid, nearest eight, locations, five-minute refresh and provider backoff passed."<<std::endl;
    CHECK(testWeeklyForecast()==0);
    std::cout<<"Seven-day forecast, hourly retries, cache expiry, restarts and weekly-only mode passed."<<std::endl;
    CHECK(testSummary()==0);
    std::cout<<"System info, compact device names, focus-only rotation and overflow checks passed."<<std::endl;
    CHECK(testRename()==0);
    CHECK(testStartup()==0);
    std::cout<<"Startup shortcut creation, relocation, removal and conflict checks passed."<<std::endl;
    CHECK(testLaunches()==0 && testDrivesAndRates()==0);
    std::cout<<"Launch filtering, countdowns, alerts, drive rotation and network digits passed."<<std::endl;
    Config c;
    CHECK(c.launches && !c.spaceXOnly && c.launchRadius==500 && c.hideEmptyLaunches);
    for(int i=0;i<Count;i++)CHECK(c.on(Metric(i)));
    CHECK(!c.tones);
    c.launches=true;c.spaceXOnly=true;c.launchRadius=750;c.hideEmptyLaunches=false;
    CHECK(320*c.scale/100==400 && c.color==orange && c.place.name==L"Tokyo" && c.on(Weather));
    CHECK(c.place.region==L", JP" && c.fahrenheit);
    CHECK(distanceMiles(c.place.lat,c.place.lon,35.6895,139.6917)<.1);
    CHECK(c.switchSeconds==20);
    auto path=settingsPath(false)+format(L".test-%lu",GetCurrentProcessId());
    {
        Config saved,restored;
        saved.place={L"Los Angeles",34.0522,-118.2437,L", California, US"};
        saved.windowDensity=40;
        saved.setReading(Satellites,false);
        CHECK(saveConfig(path,saved) && loadConfig(path,restored));
        CHECK(restored.place.name==L"Los Angeles" && restored.windowDensity==40 && !restored.on(Satellites));
        restored.selectMode(AllMode);
        CHECK(restored.place.name==L"Los Angeles" && restored.windowDensity==40 && restored.on(Satellites));
    }
    {
        auto f=_wfopen(path.c_str(),L"wb");CHECK(f);
        fputs(R"({"skin":"Quasar.json","monitor":"screen A","brightness":91,"fullMap":true,"mapHighlights":7})",f);
        fclose(f);
        Config original,restored;
        CHECK(loadConfig(path,original));
        CHECK(original.screenSaver.skin==Skin::Quasar && original.screenSaver.color==original.skinPrimary());
        CHECK(original.screenSaver.scale==150 && original.scale==125);
        original.screenSaver.skin=Skin::Default;original.screenSaver.color=original.screenSaver.skinPrimary();
        CHECK(saveConfig(path,original) && loadConfig(path,restored));
        CHECK(restored.screenSaver.skin==Skin::Default && restored.skin==Skin::Quasar);
        CHECK(original.screenSaver.fullMap && original.screenSaver.brightness==91 && original.screenSaver.monitor==L"screen A");
        auto& saver=original.screenSaver;
        saver.skin=Skin::Polar;saver.color=RGB(7,8,9);saver.monitor=L"screen B";saver.brightness=67;
        saver.shuffle=true;saver.animate=false;saver.fullMap=false;saver.mapHighlights=4;saver.switchSeconds=45;saver.scale=100;
        CHECK(saveConfig(path,original) && loadConfig(path,restored));
        auto view=restored.saverView();
        CHECK(view.skin==Skin::Polar && view.color==RGB(7,8,9) && view.monitor==L"screen B" && view.brightness==67);
        CHECK(view.shuffle && !view.animate && !view.fullMap && view.mapHighlights==4 && view.switchSeconds==45 && view.scale==100);
        CHECK(restored.skin==Skin::Quasar && restored.fullMap && restored.mapHighlights==7 && restored.monitor==L"screen A");
        CHECK(view.place.name==restored.place.name && view.mask==restored.mask && view.enabled==restored.enabled);
    }
    for(auto value:{24*60,48*60,72*60}){
        Config age,restored;age.windowMinutes=value;
        CHECK(saveConfig(path,age) && loadConfig(path,restored));
        CHECK(restored.windowMinutes==value && restored.reportAge()==60ull*value);
    }
    {
        constexpr Mode legacy[]{AllMode,SystemMode,SpaceMode,AllMode,EnvironmentMode,TrafficMode,
            TrafficMode,RadioMode,TrafficMode,EnvironmentMode,SpaceMode,NetworkMode,HardwareMode,AllMode,TimeMode};
        for(unsigned i=0;i<std::size(legacy);++i){
            auto f=_wfopen(path.c_str(),L"wb");CHECK(f);
            fprintf(f,R"({"operationMode":%u,"instruments":{"UTC clock":false}})",i);fclose(f);
            Config before;
            CHECK(loadConfig(path,before) && before.windowed && before.mode==legacy[i] && !before.on(Zulu) && !before.useUtc);
        }
        Config selection,restored;
        {
            auto f=_wfopen(path.c_str(),L"wb");CHECK(f);
            fputs(R"({"mask":0,"explicitReadings":true,"instruments":{"Cruise ships":true},"lockedReadings":{"Cruise ships":true}})",f);
            fclose(f);
            CHECK(loadConfig(path,restored) && restored.on(Marine) && restored.locks[Marine] && !restored.on(Parks));
            restored.setReading(Marine,false);CHECK(saveConfig(path,restored) && loadConfig(path,restored) && !restored.on(Marine));
        }
        // Keep custom switches and locks when the old Local or Global
        // category disappears. Bit 11 still identifies Infrastructure.
        for(int id:{3,13}){
            auto f=_wfopen(path.c_str(),L"wb");CHECK(f);
            fprintf(f,R"({"operationMode":%d,"windowed":false,"windowGroups":%d,)",id,2048+(id==3?512:256));
            fputs(R"("explicitReadings":true,"instruments":{"Passenger trains":true,"Airport weather":false,"Reservoirs":true,"Quake count":false},"lockedReadings":{"Passenger trains":true,"Reservoirs":true}})",f);
            fclose(f);
            Config migrated;
            CHECK(loadConfig(path,migrated) && migrated.mode==AllMode && !migrated.windowed);
            CHECK(migrated.on(Rail) && !migrated.on(Metar) && migrated.on(Water) && !migrated.on(TotalQuakes));
            CHECK(migrated.locks[Rail] && migrated.locks[Water] && (migrated.windowGroups&(1u<<InfrastructureMode)));
            CHECK(migrated.windowGroups&(1u<<(id==3?TrafficMode:NetworkMode)));
            CHECK(saveConfig(path,migrated) && loadConfig(path,restored) && !restored.windowed);
            CHECK(restored.windowGroups==migrated.windowGroups && restored.locks==migrated.locks);
        }
        {
            auto f=_wfopen(path.c_str(),L"wb");CHECK(f);
            fprintf(f,R"({"operationMode":13,"readingCount":%d,"readings":0,"explicitReadings":true,)",Count);
            fprintf(f,R"("graph":false,"meter":false,"launches":false,"nowPlaying":false,"instruments":{)");
            bool comma=false;
            for(auto& ch:channels)if(ch.id<PcPower){
                bool on=ch.id==TotalPlanes || ch.id==TotalSats || ch.id==TotalQuakes ||
                        ch.id==Cables || ch.id==Water || ch.id==PowerGrid || ch.id==Renewables || ch.id==Outages;
                fprintf(f,"%s\"%ls\":%s",comma?",":"",ch.name,on?"true":"false");comma=true;
            }
            fprintf(f,"}}");fclose(f);
            CHECK(loadConfig(path,restored) && restored.mode==AllMode);
            CHECK(!restored.on(Outages) && !restored.on(PowerGrid) && !restored.on(Renewables) && restored.on(Cables));
        }
        selection.selectMode(InfrastructureMode);
        CHECK(saveConfig(path,selection) && loadConfig(path,restored));
        CHECK(restored.mode==InfrastructureMode && restored.on(PcPower) && restored.on(EnergyUse));
        // Simulate a reader briefly preventing atomic replacement on Windows.
        auto previous=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        CHECK(previous!=INVALID_HANDLE_VALUE);
        auto release=std::async(std::launch::async,[previous]{Sleep(12);CloseHandle(previous);});
        selection.setAllReadings(false);
        CHECK(saveConfig(path,selection));
        release.get();
        for(int i=0;i<ModeCount;++i){
            selection.mode=Mode(i);
            CHECK(saveConfig(path,selection) && loadConfig(path,restored));
            CHECK(restored.mode==i && !restored.anyReading() && !restored.publicIp);
        }
        selection.enabled.set(Moon);
        CHECK(saveConfig(path,selection) && loadConfig(path,restored));
        CHECK(restored.mask==0 && restored.enabled==selection.enabled);
        selection.setAllReadings(true);
        CHECK(saveConfig(path,selection) && loadConfig(path,restored));
        CHECK(restored.enabled==selection.enabled && restored.mask==selection.mask && restored.publicIp);
        Config first;first.selectMode(TrafficMode);
        first.enabled.set(Moon);first.mask&=~bit(Marine);first.mask|=bit(Clock);
        first.selectMode(SpaceMode);first.mask|=bit(Cpu);
        CHECK(saveConfig(path,first) && loadConfig(path,restored));
        CHECK(restored.mode==SpaceMode && restored.on(Cpu) && restored.on(Dsn));
        restored.selectMode(TrafficMode);
        CHECK(!restored.on(Moon) && restored.on(Aircraft) && restored.on(Marine) && !restored.timeEnabled());
        CHECK(restored.on(FlightRestrictions) && restored.on(Marine));
        restored.setReading(Marine,false);
        CHECK(saveConfig(path,restored) && loadConfig(path,restored));
        CHECK(restored.on(FlightRestrictions) && !restored.on(Marine));
        restored.setAllReadings(false);
        CHECK(saveConfig(path,restored) && loadConfig(path,restored));
        CHECK(!restored.on(FlightRestrictions) && !restored.on(Marine));
        restored.selectMode(AllMode);
        CHECK(restored.enabled==defaultChannels() && restored.mask==defaults && !restored.publicIp);
        CHECK(!restored.on(Fires) && restored.on(Wildfires));
        restored.setReading(Fires,true);
        CHECK(saveConfig(path,restored) && loadConfig(path,restored) && restored.on(Fires));
        restored.selectMode(SpaceMode);
        CHECK(!restored.on(Cpu) && !restored.on(Marine) && restored.launches);
        for(int i=0;i<ModeCount;i++){
            Config defaults;defaults.selectMode(Mode(i));
            restored.selectMode(Mode(i));
            restored.setAllReadings(false);
            restored.selectMode(Mode(i));
            CHECK(restored.enabled==defaults.enabled && restored.mask==defaults.mask && restored.publicIp==defaults.publicIp);
            CHECK(restored.launches==defaults.launches && restored.nowPlaying==defaults.nowPlaying);
        }
        // v1.5.0 saved additional profiles. Keep the current mix on startup,
        // and ignore previously edited profiles on all explicit selections.
        auto f=_wfopen(path.c_str(),L"wb");CHECK(f);
        fputs(R"({"operationMode":6,"readingCount":22,"readings":1,"modeReadings":{"2":{"CPU":true}}})",f);
        fclose(f);
        restored.fullMap=true;restored.mapHighlights=14;
        CHECK(loadConfig(path,restored) && restored.mode==TrafficMode && restored.on(Cpu));
        CHECK(!restored.fullMap && restored.mapHighlights==8);
        restored.selectMode(SpaceMode);
        CHECK(!restored.on(Cpu) && restored.on(Satellites) && restored.launches);
    }
    {
        Config custom,restored;
        custom.launches=false;custom.nowPlaying=false;custom.mask=bit(Battery)|bit(Cpu);
        custom.fahrenheit=true;
        custom.publicIp=false;
        custom.enabled.flip(Moon);custom.enabled.set(Latency);custom.mode=SpaceMode;custom.useUtc=true;custom.fullMap=true;
        custom.radioModes=6;custom.radioBands=2;custom.priority=false;custom.tones=true;
        custom.governmentAircraftOnly=true;custom.mapHighlights=24;
        CHECK(saveConfig(path,custom) && loadConfig(path,restored));
        CHECK(restored.enabled==custom.enabled && restored.mode==SpaceMode && restored.useUtc && restored.fullMap && !restored.priority && restored.tones);
        CHECK(restored.radioModes==6 && restored.radioBands==2);
        CHECK(restored.governmentAircraftOnly && restored.mapHighlights==24);
        CHECK(restored.fahrenheit && !restored.publicIp && !restored.on(Adapter));
        custom.fahrenheit=false;
        CHECK(!restored.launches && !restored.nowPlaying && restored.mask==custom.mask);
        custom.mask=defaults & ~bit(Fans);
        CHECK(saveConfig(path,custom) && loadConfig(path,restored) && restored.mask==custom.mask);
        CHECK(!restored.fahrenheit);
        custom.mask=defaults & ~bit(SystemInfo);
        CHECK(saveConfig(path,custom) && loadConfig(path,restored) && !restored.on(SystemInfo));
        custom.mask=defaults & ~bit(Weekly);
        CHECK(saveConfig(path,custom) && loadConfig(path,restored) && restored.mask==custom.mask);
        custom.mask=defaults & ~(bit(Satellites)|bit(LocalDate)|bit(Marine));
        custom.marineMap=false;custom.hideStationary=true;
        custom.place={L"Paris",48.85,2.35};custom.hideStarlink=true;custom.hideNorad=true;
        custom.aircraftMap=false;
        CHECK(saveConfig(path,custom) && loadConfig(path,restored) && restored.mask==custom.mask);
        CHECK(restored.place.name==L"Paris" && restored.hideStarlink && restored.hideNorad);
        CHECK(!restored.aircraftMap && restored.satelliteMap);
        CHECK(!restored.on(Marine) && !restored.marineMap && restored.hideStationary);
        custom.aircraftMap=true;custom.satelliteMap=false;
        custom.mask=defaults & ~bit(Aircraft);
        custom.place={L"Berlin",52.52,13.405,L", DE"};
        CHECK(saveConfig(path,custom) && loadConfig(path,restored) && !restored.on(Aircraft));
        CHECK(restored.aircraftMap && !restored.satelliteMap);
        CHECK(restored.place.name==L"Berlin" && restored.place.region==L", DE" &&
              restored.place.lon==13.405);
        auto f=_wfopen(path.c_str(),L"wb");
        CHECK(f);
        fputs(R"({"readings":8127})",f);
        fclose(f);
        CHECK(loadConfig(path,restored) && restored.mask==((defaults | bit(Satellites)) & ~bit(Battery)));
        f=_wfopen(path.c_str(),L"wb");
        CHECK(f);
        fputs(R"({"readings":1})",f);
        fclose(f);
        CHECK(loadConfig(path,restored) && !restored.wantsWeather());
    }
    CHECK(c.skin==Skin::Default && c.language==Language::English);
    {
        Config prefs,saved;
        auto oldTerminal=_wfopen(path.c_str(),L"wb");CHECK(oldTerminal);
        fputs(R"({"skin":"Tektronix.json","primaryBGR":123456,"useSkinPrimary":false})",oldTerminal);
        fclose(oldTerminal);
        CHECK(loadConfig(path,saved) && saved.skin==Skin::Techtronic && saved.color==123456);
        CHECK(saved.selectedSkin().key==L"Techtronic.json");
        auto oldJet=_wfopen(path.c_str(),L"wb");CHECK(oldJet);
        fputs(R"({"skin":"Scope.json","primaryBGR":238941,"useSkinPrimary":false})",oldJet);
        fclose(oldJet);
        CHECK(loadConfig(path,saved) && saved.skin==Skin::Jet && saved.color==238941);
        CHECK(saved.selectedSkin().key==L"Jet.json");
        Skin legacy;
        CHECK(parseSkin(R"({"version":1,"name":"Retro","style":"scope"})",legacy) && legacy.scope);
        for(auto idx:{Skin::Polar,Skin::Techtronic,Skin::FrutigerAero,Skin::Amp,Skin::Jet,Skin::Quasar}){
            prefs.skin=idx;prefs.color=prefs.skinPrimary();
            CHECK(saveConfig(path,prefs) && loadConfig(path,saved));
            CHECK(saved.skin==idx && saved.color==prefs.color);
        }
        prefs.skin=Skin::Evangelion;
        for(auto color:{prefs.skinPrimary(),orange,RGB(36,129,215)}){
            prefs.color=color;
            CHECK(saveConfig(path,prefs) && loadConfig(path,saved));
            CHECK(saved.skin==prefs.skin && saved.color==color);
        }
        // Old settings used orange for the skin default. Automatic swatches
        // should follow edits to a skin file even after a previous save.
        for(bool legacy:{true,false}){
            auto file=_wfopen(path.c_str(),L"wb");CHECK(file);
            fprintf(file,R"({"skin":"evangelion","primaryBGR":%lu%s})",legacy?orange:RGB(45,123,65),
                    legacy?"":R"(,"useSkinPrimary":true)");
            fclose(file);
            CHECK(loadConfig(path,saved) && saved.color==prefs.skinPrimary());
        }
    }
    CHECK(languageFromCode(L"unsupported")==Language::English);
    for(auto& locale:locales){
        Config prefs;
        prefs.language=languageFromCode(locale.code);
        CHECK(wstring(prefs.locale().code)==locale.code);
        for(auto skin:{Skin::Default,Skin::Evangelion}){
            prefs.skin=skin;
            Config saved;
            CHECK(saveConfig(path,prefs) && loadConfig(path,saved));
            CHECK(saved.skin==prefs.skin && saved.language==prefs.language);
            Sample data{};
            traffic(data[Rx],1234,true);
            data[Weather].title=L"WEATHER";data[Weather].detail=L"CLOUDY";data[Weather].digits=L"10";
            Model display;
            display.update(saved,data,1000);
            CHECK(display.sample[Rx].title==saved.tr(L"RECEIVE") && display.sample[Rx].digits==L"1.23");
            CHECK(display.sample[Weather].detail==saved.tr(L"CLOUDY"));
            if(saved.language!=Language::English){
                CHECK(display.sample[Rx].title!=L"RECEIVE" && wstring(saved.tr(L"Settings"))!=L"Settings");
                CHECK(wstring(saved.tr(L"CAUTION"))!=L"CAUTION");
            }
        }
    }
    std::cout<<"Seven languages, localized labels and persisted preferences passed."<<std::endl;
    c.scale=150;c.mask|=bit(Audio);c.shuffle=false;c.place.name=L"東京";c.color=RGB(62,194,235);c.switchSeconds=120;
    c.columns=10;c.rows=3;c.windowed=true;
    c.windowMaximized=true;c.windowWidth=997;c.windowHeight=701;c.windowDensity=320;c.windowMinutes=180;
    c.windowDisplay=L"Display 2";c.windowLeft=152;c.windowTop=54;
    c.windowGroups=(1u<<TrafficMode)|(1u<<InfrastructureMode);
    CHECK(saveConfig(path,c));
    Config read;
    CHECK(loadConfig(path,read));
    CHECK(read.columns==10 && read.rows==3 && read.windowed);
    CHECK(read.windowMaximized && read.windowWidth==997 && read.windowHeight==701 && read.windowDensity==320 && read.windowMinutes==180);
    CHECK(read.windowDisplay==c.windowDisplay && read.windowLeft==152 && read.windowTop==54);
    CHECK(read.windowGroups==c.windowGroups);
    CHECK(read.launches && read.spaceXOnly && read.launchRadius==750 && !read.hideEmptyLaunches);
    CHECK(read.scale==150 && read.on(Audio) && !read.shuffle && read.place.name==L"東京" && read.color==c.color);
    CHECK(read.switchSeconds==120);
    {
        auto f=_wfopen(path.c_str(),L"wb");
        CHECK(f);
        fputs(R"({"clickThrough":false,"behindIcons":false,"readingCount":16,"readings":65471,"name":"Previous city","latitude":25.1,"longitude":-75.2,"aircraftLocation":{"name":"Other","latitude":3,"longitude":4}})",f);
        fclose(f);
        CHECK(loadConfig(path,read) && read.place.name==L"Previous city");
        CHECK(read.columns==1 && read.rows==1);
        CHECK(read.place.lat==25.1 && read.on(Aircraft) && read.on(Satellites) && read.on(LocalDate));
        read.place.name=L"New weather city";
        CHECK(saveConfig(path,read) && loadConfig(path,read));
        CHECK(read.place.name==L"New weather city");
        // Retire the two desktop toggles without losing other saved preferences.
        f=_wfopen(path.c_str(),L"rb");CHECK(f);
        std::string saved(65536,0);
        auto bytes=fread(saved.data(),1,saved.size(),f);fclose(f);
        CHECK(bytes>0 && bytes<saved.size());
        saved.resize(bytes);
        CHECK(saved.find("clickThrough")==std::string::npos && saved.find("behindIcons")==std::string::npos);
    }
    for(auto json:{"{}",R"({"scale":127})",R"({"scale":0})"}){
        auto f=_wfopen(path.c_str(),L"wb");
        CHECK(f);
        fputs(json,f);
        fclose(f);
        CHECK(loadConfig(path,read) && read.scale==125);
    }
    for(auto json:{R"({"scale":150})",R"({"scale":150,"switchSeconds":-1})",R"({"scale":150,"switchSeconds":4.5})"}){
        auto f=_wfopen(path.c_str(),L"wb");
        CHECK(f);
        fputs(json,f);
        fclose(f);
        read=Config{};
        CHECK(loadConfig(path,read) && read.scale==150 && read.switchSeconds==20);
    }
    DeleteFileW(path.c_str());
    c=Config{};
    auto bad=parseWeather("{}");
    CHECK(!bad.error.empty());
    auto places=parsePlaces(R"({"results":[{"name":"Tokyo","latitude":35.6895,"longitude":139.6917,"country_code":"JP"}]})");
    CHECK(places.matches.size()==1 && places.matches.front().valid());
    auto good=parseWeather(R"({"current":{"temperature_2m":-4.2,"weather_code":3},"daily":{"temperature_2m_min":[-7],"temperature_2m_max":[12],"precipitation_probability_max":[63]}})");
    CHECK(good.error.empty()&&good.weather.sky==L"CLOUDY");
    auto w=good.weather;
    Sample input{};
    c.fahrenheit=false;
    applyWeather(input,w,c,w.fetched);
    CHECK(input.weatherCode==3);
    CHECK(input[Weather].digits==L"-4" && input[Weather].note.find(L"63%")!=wstring::npos);
    c.fahrenheit=true;c.place.name=L"Osaka";
    applyWeather(input,w,c,w.fetched);
    CHECK(input[Weather].digits==L"24" && input[Weather].unit==L"°F");
    CHECK(input[Weather].note.find(L"19° / 54°")!=wstring::npos);
    applyWeather(input,w,c,w.fetched+2*WeatherCache::hour);
    CHECK(input[Weather].digits.empty() && input.weatherCode==-1);
    c=Config{};
    for(int corner=0;corner<4;corner++){
        RECT work{-1920,-100,0,960};auto p=anchor(work,320*c.scale/100,corner,20);
        CHECK(p.left==((corner&1)?-420:-1900));CHECK(p.top==((corner&2)?540:-80));
    }
    {
        Sampler collector;
        auto mask=(1u<<Count)-1;
        auto first=collector.poll(mask);
        CHECK(first[Cpu].digits.empty() && first[Rx].digits.empty());
        Sleep(1050);
        input=collector.poll(mask);
        CHECK(input[Cpu].percent&&input[Ram].percent&&input[Disk].percent);
        for(auto& d:input.drives)CHECK(!d.volumeName.empty() && d.sideTitle.find(d.shortName)==0);
        std::cout<<"Detected "<<input.drives.size()<<" readable local volumes."<<std::endl;
        CHECK(!input[Processes].digits.empty()&&input[Idle].value>=0);
        std::cout<<"Live CPU "<<input[Cpu].value<<"%, memory "<<input[Ram].value<<"%, drive "<<input[Disk].value<<"%"<<std::endl;
        std::cout<<"Live temperature readings: "<<input.cooling.temps.size()<<", fan readings: "<<input.cooling.fans.size()<<std::endl;
        auto onlyRam=collector.poll(bit(Ram));
        CHECK(!onlyRam.cooling.available());
        for(int i=0;i<Count;i++)CHECK((i==Ram)==!onlyRam[i].digits.empty());
    }
    applyWeather(input,w,c,w.fetched);
    {
        Layout fixed;
        CHECK(!c.shuffle);
        fixed.rng.seed(42);
        fixed.update(c,input,1000);
        auto first=fixed.focus;
        CHECK(!fixed.update(c,input,fixed.moveAt));
        CHECK(fixed.update(c,input,fixed.focusAt));
        CHECK(first!=fixed.focus && !fixed.flip && !fixed.bands);
        // Opt into automatic placement changes to test their own timers.
        c.shuffle=true;
        Layout timed;
        timed.rng.seed(42);
        Tick now=1000;
        for(int seconds:switchIntervals){
            c.switchSeconds=seconds;
            CHECK(!timed.update(c,input,now));
            Tick unit=1000ULL*seconds/4;
            CHECK(timed.moveAt==now+3*unit && timed.focusAt==now+5*unit);
            CHECK(timed.meterAt==now+8*unit && timed.graphAt==now+10*unit);
            CHECK(!timed.update(c,input,now+3*unit-1));
            CHECK(timed.update(c,input,now+3*unit));
            CHECK(timed.moveAt>=now+6*unit && timed.moveAt<=now+8*unit);
            CHECK(timed.focusAt==now+5*unit);
            auto moveAt=timed.moveAt;
            CHECK(timed.update(c,input,now+5*unit));
            CHECK(timed.focusAt>=now+10*unit && timed.focusAt<=now+12*unit);
            CHECK(timed.moveAt==moveAt && timed.meterAt==now+8*unit && timed.graphAt==now+10*unit);
            timed.held=true;
            CHECK(!timed.update(c,input,now+11*unit));
            CHECK(timed.update(c,input,now+11*unit,true));
            CHECK(timed.moveAt==moveAt && timed.meterAt==now+8*unit && timed.graphAt==now+10*unit);
            timed.held=false;
            now+=12*unit;
        }
        c=Config{};c.shuffle=true;
    }
    Model m;
    m.layout.rng.seed(123);
    bool flip=false,bands=false,weather=false;
    for(unsigned i=1;i<501;i++){
        m.update(c,input,i*1000);
        const auto& l=m.layout;
        CHECK(l.focus!=Count && c.on(l.focus));
        CHECK(l.side.size()<=4 && std::set<Metric>(l.side.begin(),l.side.end()).size()==l.side.size());
        for(auto id:l.side)CHECK(c.on(id));
        flip|=l.flip;bands|=l.bands;weather|=l.focus==Weather;
    }
    CHECK(flip&&bands&&weather&&m.history[Cpu].size()==30);
    m.layout.held=true;
    auto old=m.layout;
    m.update(c,input,700000);
    CHECK(m.layout.focus==old.focus && m.layout.side==old.side);
    c.mask=bit(Ram);m.update(c,input,701000);
    CHECK(m.layout.focus==Count && m.layout.meter==Ram && m.layout.graph==Ram && m.history[Cpu].empty());
    c.mask=bit(Clock);m.update(c,input,702000);
    CHECK(m.layout.focus==Count && m.layout.graph==Count && m.layout.meter==Count && m.layout.side.empty());
    c=Config{};
    CHECK(testInstruments()==0);
    std::cout<<"All nine reading categories, Infrastructure, Default, DSN, Juno, local/UTC clocks, ephemerides, feeds and event history passed."<<std::endl;
    CHECK(testMaps()==0);
    std::cout<<"Map tiles, relief, roads, landmarks, city projection, date line, satellite scale and cache footprint passed."<<std::endl;
    CHECK(testNetwork()==0);
    std::cout<<"Adapter rotation, address parsing, privacy switches and cache invalidation passed."<<std::endl;
    CHECK(testCooling()==0);
    std::cout<<"Temperature and fan rotation, sensor toggles, full lanes and launch priority passed."<<std::endl;
    CHECK(testTimeStrip()==0);
    std::cout<<"Independent time strip controls, compact height and corner anchoring passed."<<std::endl;
    CHECK(testStacks()==0);
    CHECK(testCompactLayout()==0);
    std::cout<<"Compact rows, moving strips, music transitions and all four anchors passed."<<std::endl;
    std::cout<<"Independent side swaps, both movement axes and column alignment passed."<<std::endl;
    CHECK(testLocks()==0);
    std::cout<<"Reading previews, saved locks, shuffle protection and compact bars passed."<<std::endl;
    CHECK(testGrid()==0);
    {
        Surface frame;
        // The marquee may only touch long text, including after a row swap.
        for(int width:{240,400,640,832})for(bool top:{true,false}){
            CHECK(frame.resize(width));
            Model player;
            player.layout.bands=top;player.showSong=true;
            player.sample.song={L"Long track name with enough characters to scroll past the edge",
                                L"Artist with a second long name for this test",75,257,.48f};
            player.songSince=GetTickCount64();frame.render(player,c);
            CHECK(frame.titles.size()==2);
            vector<uint32_t> before(frame.pixels,frame.pixels+int(frame.pixelCount()));
            CHECK(frame.scrollTitles(player.songSince+4500));
            int changed=0;
            for(int y=0;y<frame.grid.height();y++)for(int x=0;x<width;x++)if(before[y*width+x]!=frame.pixels[y*width+x]){
                ++changed;
                CHECK(x>=MulDiv(77,width,320)&&x<MulDiv(238,width,320));
                int offset=frame.grid.origin(0).y;
                CHECK(y>=offset+MulDiv(top?12:233,width,320)&&y<offset+MulDiv(top?44:265,width,320));
            }
            CHECK(changed>0);
            player.showSong=false;frame.render(player,c);
            CHECK(frame.titles.empty()&&!frame.scrollTitles(player.songSince+4600));
        }
        // A row slide must leave the heading, palette, frame and other instruments alone.
        for(int width:{240,400,416,640,832}){
            CHECK(frame.resize(width));
            vector<uint32_t> before(int(frame.pixelCount()),0xff112233),after(int(frame.pixelCount()),0xff345678);
            for(int flags=0;flags<4;++flags){
                Layout l;
                if(flags&1)l.side={Cpu};
                l.flip=flags&2;
                auto px=[&](int v){return MulDiv(v,width,320);};
                for(double progress:{0.,.5,1.}){
                    std::copy(before.begin(),before.end(),frame.pixels);
                    frame.scrollRows(l,before,after,progress);
                    int moved=0;
                    for(int y=0;y<frame.grid.height();++y)for(int x=0;x<width;++x){
                        bool inside=x>=px(l.mainLeft()+7)&&x<px(l.mainLeft()+181)&&y>=px(99)&&y<px(199);
                        auto i=y*width+x;
                        if(!inside||progress==0.)CHECK(frame.pixels[i]==before[i]);
                        if(inside&&progress==1.)CHECK(frame.pixels[i]==after[i]);
                        moved+=frame.pixels[i]!=before[i];
                    }
                    if(progress==.5)CHECK(moved>0 && moved<px(20)*px(180));
                }
            }
        }
        // A red frame must be local to a full volume or an imminent launch.
        CHECK(frame.resize(400));
        Model alert;
        alert.layout.focus=Disk;alert.layout.meter=Disk;alert.layout.side={Disk};
        auto& d=alert.sample[Disk];
        d=input[Disk];d.volumeName=L"Example";d.value=95;d.digits=L"95";
        auto redCount=[&](int first,int last){
            return std::count_if(frame.pixels+first*400,frame.pixels+last*400,[](uint32_t px){
                return (px&0xffffff)==0xff4127;
            });
        };
        frame.render(alert,c);
        CHECK(redCount(0,frame.grid.height())==0);
        d.value=96;d.digits=L"96";
        frame.render(alert,c);
        CHECK(redCount(0,65)>0 && redCount(70,280)>0);
        d.value=85;
        alert.strip.key=L"demo";alert.strip.urgent=true;
        frame.render(alert,c);
        CHECK(redCount(0,280)==0 && redCount(290,342)>0);
        for(int width:{240,320,400,416,640,832}){
            CHECK(frame.resize(width));
            // Each layout must partition the entire surface without holes
            // or overlaps, then become idle once all regions are current.
            vector<uint32_t> target(int(frame.pixelCount()),0xff112233);
            for(int n=0;n<=4;++n)for(int flags=0;flags<4;++flags){
                Layout layout;
                layout.side.resize(n);
                layout.flip=flags&1;layout.bands=flags&2;
                std::fill_n(frame.pixels,int(frame.pixelCount()),0);
                auto parts=frame.changes(layout,target);
                CHECK(parts.size()==size_t(3+n));
                int area=0;
                for(size_t i=0;i<parts.size();++i){
                    const auto& p=parts[i];
                    CHECK(p.delayMs<800 && (i==0 || parts[i-1].delayMs<p.delayMs));
                    area+=(p.area.right-p.area.left)*(p.area.bottom-p.area.top);
                    frame.reveal(p,target);
                }
                CHECK(area==int(frame.pixelCount()) && std::equal(target.begin(),target.end(),frame.pixels));
                CHECK(frame.changes(layout,target).empty());
                frame.pixels[width/2]=0;
                auto single=frame.changes(layout,target);
                CHECK(single.size()==1 && single.front().delayMs==(layout.bands?535u:305u));
            }
            for(int i=0;i<6;i++){
                m.update(c,input,710000+i*1000,true,true);
                frame.render(m,c);
                int transparent=0,lit=0;
                for(int k=0;k<int(frame.pixelCount());k++){
                    auto px=frame.pixels[k];
                    if(!px)transparent++;
                    if((px&0xffffff)!=0)lit++;
                    CHECK((px>>24)>=(px&255) && (px>>24)>=((px>>8)&255) && (px>>24)>=((px>>16)&255));
                }
                CHECK(transparent>int(frame.pixelCount())/4 && lit>int(frame.pixelCount())/60);
            }
        }
    }
    Gdiplus::GdiplusShutdown(token);
    if(argc>1 && std::string(argv[1])=="--network"){
        auto adapter=activeAdapter();
        CHECK(adapter.available() && !adapter.name.empty());
        std::cout<<"Active adapter and local address available."<<std::endl;
        CHECK(!fetchAddress(adapter.localIp.find(L':')!=wstring::npos).empty());
        std::cout<<"Public address validated. Addresses omitted."<<std::endl;
    }
    if(argc>1 && std::string(argv[1])=="--launches"){
        auto feed=fetchLaunches(true);
        CHECK(feed.ok && !feed.items.empty());
        std::cout<<"Development schedule parsed "<<feed.items.size()<<" dated launches."<<std::endl;
    }
    if(argc>1 && std::string(argv[1])=="--marine"){
        auto live=fetchMarine({L"Long Beach",33.767,-118.193});
        CHECK(live.ok && live.nearest.size()<=MarineGrid::limit && live.moving.size()<=MarineGrid::limit);
        unsigned speeds=0,types=0,lengths=0;
        for(auto& v:live.moving){
            speeds+=v.speed>=0;types+=v.category()!=nullptr;lengths+=v.length>0;
        }
        std::cout<<"Long Beach: "<<live.nearest.size()<<" nearest vessels, "<<live.moving.size()
                 <<" moving. Moving reports with speed/type/length: "<<speeds<<"/"<<types<<"/"<<lengths<<std::endl;
    }
    if(argc>1 && std::string(argv[1])=="--aircraft"){
        auto live=fetchAircraft(Place{L"Tokyo",35.6895,139.6917});
        CHECK(live.ok && live.planes.size()<=FlightGrid::limit);
        std::cout<<"Tokyo aircraft endpoint returned "<<live.planes.size()<<" qualifying flights."<<std::endl;
    }
    if(argc>1 && std::string(argv[1])=="--weather"){
        auto cities=searchPlaces(L"Tokyo");
        CHECK(!cities.matches.empty()&&cities.matches.front().valid());
        auto live=forecast(cities.matches.front());
        CHECK(live.error.empty()&&live.weather.fetched>0&&live.weather.days.size()==7);
        std::cout<<"Tokyo lookup, current conditions and seven-day forecast passed."<<std::endl;
    }
    std::cout<<"Settings, independent timers, monitors, live sampling, staggered updates, shuffled layouts, weather and transparency passed."<<std::endl;
}
