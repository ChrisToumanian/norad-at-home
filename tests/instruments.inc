#include "crew-orbits.hpp"
// Check positions, caching and frame timing against the real SGP4 and
// star-chart transforms. No network or wall clock enters this fixture.
static int testOrbitMap(){
    Tick t=parseLaunchTime(L"2026-12-16T02:52:00Z");
    OrbitCatalog catalog;
    CHECK(catalog.load(stationElements)==2);
    Config c;c.fullMap=true;c.setAllReadings(false);
    c.place={L"Tokyo",35.6895,139.6917};
    c.setReading(Satellites,true);c.setReading(StarChart,true);
    Model m;
    auto& sky=m.satellites.sky;
    sky=catalog.predict(c.place,t,c.hideStarlink,c.hideNorad);
    CHECK(!sky.mapObjects.empty() && sky.mapObjects[0].id==25544 && sky.mapObjects[0].ahead);
    FullMapView map;
    map.resize(1720,720,0);
    map.collect(m,c,t,1000);map.advance(1000);map.prepareSpace();
    CHECK(map.featured==Satellites && map.stations.empty() && !map.chartAt && map.orbitInterval>0);
    CHECK(map.targets.front().item.trackId==25544 && map.targets.front().trail.empty());
    auto first=map.targets.front().plotted;
    map.advance(1250);
    auto second=map.targets.front().plotted;
    CHECK(second.east>first.east && second.north<first.north);
    CHECK(std::hypot(second.east-first.east,second.north-first.north)<2.);
    map.collect(m,c,t+1,2000);map.advance(2000);
    CHECK(map.targets.front().moveStart==1000);
    CHECK(std::abs(map.targets.front().plotted.east-first.east-4*(second.east-first.east))<1e-6);
    map.advance(6000);
    auto last=map.targets.front().plotted;
    sky=catalog.predict(c.place,t+5,c.hideStarlink,c.hideNorad);
    map.collect(m,c,t+5,6000);map.advance(6000);
    CHECK(std::abs(map.targets.front().plotted.east-last.east)<1.e-6);
    map.advance(12000);
    auto end=map.targets.front().plotted;
    map.collect(m,c,t+12,13000);map.advance(13000);
    CHECK(!map.orbitInterval && end.east==map.targets.front().plotted.east);
    c.setReading(CrewStations,true);
    map.radius=1000;map.moving=false;map.collect(m,c,t+12,13000);
    CHECK(map.targets.size()==2 && map.stations.size()==2 && map.stations.front().path.empty());
    map.radius=3600;map.prepareSpace();CHECK(!map.chartAt && map.worldFade()==0);
    map.radius=4500;CHECK(std::abs(map.worldFade()-.5f)<.001f);
    c.setReading(Orbitals,true);
    map.radius=9000;map.collect(m,c,t+13,14000);map.prepareSpace();
    CHECK(map.chartAt==t+13 && map.opacity(Satellites)==0 && map.opacity(CrewStations)==1);
    for(auto& pass:map.stations){
        CHECK(pass.path.size()==193 && pass.contact.fields.size()==4);
        auto mid=pass.path[pass.path.size()/2];
        CHECK(std::abs(std::hypot(mid.east,mid.north)-pass.contact.miles)<.001);
    }
    auto& chart=map.skyChart;
    CHECK(chart.bodies.size()==9 && chart.stars.size()>700 && chart.figures.size()>=88);
    CHECK(wstring(chart.bodies[0].name)==L"Sun" && wstring(chart.bodies[1].name)==L"Moon");
    for(auto& v:chart.bodies)CHECK(std::abs(v.point.x)<=1 && std::abs(v.point.y)<=1);
    for(auto& figure:chart.figures)for(auto& line:figure.lines)
        CHECK(std::abs(line.first.x-line.second.x)<=1.001);
    map.utc+=59;map.prepareSpace();CHECK(map.chartAt==t+13);
    ++map.utc;map.prepareSpace();CHECK(map.chartAt==t+73);
    // The hemisphere and SGP4 ground positions must use the same camera.
    // Independently project the reported lat/lon, without a map bearing.
    map.featured=CrewStations;map.moving=false;map.focus=0;
    map.prepareGlobe();CHECK(!map.globeActive);
    map.featured=Orbitals;map.position=1;
    map.prepareGlobe();CHECK(map.globeActive);
    auto center=map.globe.center;
    auto& globe=map.globe;
    for(auto& pass:map.stations){
        auto mid=pass.path[pass.path.size()/2];
        auto xyz=globe.project(mid.east,mid.north);
        double d=(pass.contact.lon-center.lon)*deg;
        double p=pass.contact.lat*deg,q=center.lat*deg;
        CHECK(xyz.z>0 && std::abs(xyz.x-std::cos(p)*std::sin(d))<1e-6);
        CHECK(std::abs(xyz.y-(std::cos(q)*std::sin(p)-std::sin(q)*std::cos(p)*std::cos(d)))<1e-6);
        CHECK(std::abs(xyz.z-(std::sin(q)*std::sin(p)+std::cos(q)*std::cos(p)*std::cos(d)))<1e-6);
        auto rear=globe.project(pass.path.front().east,pass.path.front().north);
        CHECK(rear.z<0);
    }
    map.position=2;map.prepareGlobe();
    CHECK(map.globe.center.lat==center.lat && map.globe.center.lon==center.lon);
    map.featured=Outages;map.prepareGlobe();CHECK(!map.globeActive);
    c.setReading(StarChart,false);c.setReading(CrewStations,false);c.setReading(Orbitals,false);
    map.collect(m,c,t+73,74000);map.prepareSpace();
    CHECK(!map.chartAt && map.skyChart.stars.empty() && map.stations.empty());
    CHECK(stationPasses(sky,c.place,t+3700,true).empty());

    // Ordinary stations keep the home projection. The separate space
    // views follow all map stops and return straight to the local scale.
    {
        Config cfg=c;cfg.mapHighlights=1;cfg.animate=true;cfg.setAllReadings(false);
        for(auto id:{Repeater,CrewStations,Orbitals,Juno,Planets})cfg.setReading(id,true);
        Model sample;sample.satellites.sky=catalog.predict(cfg.place,t,cfg.hideStarlink,cfg.hideNorad);
        ephemeris(sample.instruments,cfg.place,t);
        projectJuno(sample.instruments[Juno],cfg.place,t);
        auto& local=sample.instruments[Repeater];local.kind=Instrument::World;
        Contact p;p.name=L"LOCAL";p.lat=cfg.place.lat+.005;p.lon=cfg.place.lon;
        local.points.push_back(p);
        FullMapView v;v.widget=true;v.resize(800,344,0,400);
        vector<uint32_t> pixels;
        Tick now=1000;
        v.collect(sample,cfg,t,now);v.paint(pixels,now);
        CHECK(v.featured==Repeater && v.orbitals.size()==2 && v.planets.size()==8 && v.jupiter.size()==1);
        auto initial=v.radius;
        for(auto next:{CrewStations,Orbitals,Juno,Planets,Repeater}){
            now=v.focusAt;v.paint(pixels,now);
            if(v.moving){
                CHECK(next==CrewStations && v.to>v.from && v.frameInterval()==16667);
                now+=v.duration;v.paint(pixels,now);
            }
            CHECK(!v.moving && v.featured==next && v.current() && v.current()->type==next);
            CHECK(v.globeActive==(next==Orbitals));
            if(next!=CrewStations)CHECK(v.priorMap.size()==pixels.size());
            if(next==Orbitals){
                CHECK(v.upcoming[0]==Juno && v.upcoming[1]==Planets);
                // A delayed report can't split an already-started space sequence.
                auto done=v.completed;done.set(Orbitals);done.reset(Repeater);
                double goal=v.radius;
                CHECK(v.nextType(goal,done,goal)==Juno);
            }
            if(next==Repeater)CHECK(v.restarted && std::abs(v.radius-initial)<.001);
            v.paint(pixels,now+700);
            CHECK(v.priorMap.empty());
        }
        cfg.setReading(Orbitals,false);cfg.setReading(Juno,false);
        v.collect(sample,cfg,t,now+800);
        CHECK(v.orbitals.empty() && v.jupiter.empty() && !v.stations.empty());
        cfg.setReading(CrewStations,false);cfg.setReading(Repeater,false);
        v.collect(sample,cfg,t,now+900);v.advance(now+900);
        CHECK(v.featured==Planets && v.singleCategory() && !v.moving);
        cfg.setReading(Planets,false);cfg.setReading(Orbitals,true);
        v.collect(sample,cfg,t,now+1000);v.advance(now+1000);
        CHECK(v.featured==Orbitals && v.targets.empty() && v.current());
    }

    // In the inward-facing panorama the altitude and east component
    // must agree with the independent upward-facing chart at the same time.
    auto night=parseLaunchTime(L"2026-12-16T15:00:00Z");
    auto local=starChart(c.place,night);
    auto world=worldSky(c.place,night);
    bool matched=false;
    for(auto& s:world.bright)if(wstring(s.name)==L"Sirius"){
        for(auto& star:local.points)if(star.name==s.name){
            double a=s.point.x*180*deg,b=-s.point.y*90*deg;
            CHECK(std::abs(-std::cos(a)*std::cos(b)-std::sin(star.lat*deg))<.005);
            CHECK(std::abs(std::sin(a)*std::cos(b)-std::cos(star.lat*deg)*std::sin(star.lon*deg))<.005);
            matched=true;
        }
    }
    CHECK(matched);
    return 0;
}

// Deterministic tests use small provider-shaped records, never live services.
static int testSpaceViews(){
    Place tokyo{L"Tokyo",35.6895,139.6917};
    Tick day=parseLaunchTime(L"2026-12-16T00:00:00Z");
    OrbitCatalog catalog;
    CHECK(catalog.load(stationElements)==2);
    auto t=day+10320;
    auto sky=catalog.predict(tokyo,t,true,true);
    auto iss=followStation(sky,t);
    CHECK(iss.station && iss.station->id==25544 && iss.fields.size()==4);
    auto& ground=iss.station->center;
    CHECK(std::abs(ground.lat-35.16)<.02 && std::abs(ground.lon-138.21)<.02);
    CHECK(std::abs(iss.station->altitudeKm-414.8)<1 && std::abs(iss.station->speedKmS-7.67)<.02);
    auto& trail=iss.station->track;
    CHECK(trail[16].east==0 && trail[16].north==0);
    CHECK(trail[15].east<0 && trail[17].east>0 && trail[17].north<0);
    CHECK(followStation(sky,t+14).station->id==25544);
    auto css=followStation(sky,t+15);
    CHECK(css.station && css.station->id==48274);
    CHECK(!followStation({},t).station && !followStation(sky,t+3601).station);
    CHECK(!followStation(catalog.predict(tokyo,t+9*86400),t+9*86400).station);
    auto cross=day+23310;
    auto wrap=followStation(catalog.predict(tokyo,cross),cross);
    CHECK(wrap.station && std::abs(wrap.station->center.lon)>179);
    for(auto& xy:wrap.station->track)CHECK(std::hypot(xy.east,xy.north)<1400);
    auto single=string(stationElements);
    CHECK(catalog.load(single.substr(0,single.find("CSS (TIANHE)")))==1);
    auto only=catalog.predict({L"Sydney",-33.8688,151.2093},t);
    CHECK(followStation(only,t+15).station->id==25544 && followStation(sky,t+15).station->id==48274);
    auto night=starChart(tokyo,day+15*3600);
    CHECK(night.sky && night.sky->sunAltitude<-60 && night.sky->stars.size()>90);
    CHECK(night.headline==L"NIGHT" && night.points.size()>=4);
    bool sirius=false,orion=false;
    for(auto& star:night.points){
        CHECK(star.lat>0 && star.lat<=90 && star.lon>=0 && star.lon<360 && star.fields.size()==4);
        if(star.name==L"Sirius"){
            sirius=true;
            CHECK(std::abs(star.lat-36.44)<.2 && std::abs(star.lon-166.12)<.2);
        }
    }
    std::set<wstring> groups;
    for(auto& figure:night.sky->figures){
        CHECK(groups.insert(figure.name).second);
        if(figure.name==L"Orion")orion=true;
        for(auto& [a,b]:figure.lines)CHECK(std::hypot(a.x,a.y)<=1.001 && std::hypot(b.x,b.y)<=1.001);
    }
    CHECK(sirius && orion);
    auto noon=starChart(tokyo,day+3*3600);
    CHECK(noon.headline==L"DAY" && noon.sky && noon.sky->sunAltitude>30);
    CHECK(!noon.points.empty() && noon.points.front().name==L"Sun");
    for(auto& pt:noon.points)CHECK(pt.name==L"Sun" || pt.name==L"Moon");
    CHECK(!starChart({},day).sky);
    Config c;c.setAllReadings(false);
    c.enabled.set(CrewStations);c.enabled.set(StarChart);
    Model m;m.layout.grid=Grid{400,2,1};m.layout.focus=CrewStations;m.viewUtc=t;
    m.layout.sources=m.sample.extraViews={CrewStations,StarChart};
    m.instruments[CrewStations]=iss;m.instruments[StarChart]=night;
    Surface screen;CHECK(screen.resize(m.layout.grid));
    for(unsigned i=0;i<std::size(locales);++i){
        c.language=Language(i);
        m.arrange(c);screen.render(m,c);
        CHECK(m.layout.panels.size()==2 && !screen.regionalMaps[CrewStations].cities.empty());
        auto& map=screen.regionalMaps[CrewStations];
        CHECK(map.lat==ground.lat && map.lon==ground.lon && map.range==500);
    }
    m.instruments[CrewStations]=followStation(sky,t+1);
    m.arrange(c);screen.render(m,c);
    CHECK(screen.regionalMaps[CrewStations].lon>ground.lon);
    c.setReading(Orbitals,true);c.setReading(CrewStations,false);
    m.satellites.sky=sky;m.layout.focus=Orbitals;
    m.layout.sources=m.sample.extraViews={Orbitals,StarChart};
    m.instruments[Orbitals]=iss;
    m.arrange(c);screen.render(m,c);
    CHECK(screen.orbitalPanel && screen.orbitalPanel->globeActive);
    return 0;
}
static string recordedFeed(const wchar_t* host,const wstring& path){
    if(!wcscmp(host,L"earthquake.usgs.gov"))
        return R"({"features":[{"geometry":{"coordinates":[-118.24,34.05,7.5]},"properties":{"mag":4.9,"time":1797433951000,"type":"earthquake","place":"Test"}},{"geometry":{"coordinates":[140,35,2]},"properties":{"mag":2.1,"time":1797433500000,"type":"earthquake"}},{"properties":{"time":0,"mag":7}}]})";
    if(!wcscmp(host,L"api.wxalerts.org"))return R"({"flashes":[[1797433951000,34.06,-118.245,2e-12],[1,34.06,-118.245,0],[]]})";
    if(!wcscmp(host,L"www.adsb.lol"))return "aircraft tracked and aircraft on the ground right now\"><dd>12400 · 900</dd>";
    if(!wcscmp(host,L"api.rainviewer.com"))return R"({"radar":{"past":[{"time":1797433951,"path":"//untrusted"},{"time":1797433951,"path":"/v2/radar/abc"}]}})";
    if(!wcscmp(host,L"tilecache.rainviewer.com"))return "corrupt";
    if(!wcscmp(host,L"api-v3.amtraker.com"))return R"({"5":[{"lat":34.05,"lon":-118.24,"trainNum":"5","routeName":"Western","trainState":"Active","updatedAt":"2026-12-16T07:10:00-08:00","velocity":18}]})";
    if(path.find(L"fuelsource.csv")!=wstring::npos)return "01:00,100,50,50,0,0,0,0,300,0,0,10,30,0\n02:00,,,,,,,,,,,,,\n";
    if(path.find(L"stats.txt")!=wstring::npos)return R"({"CurrentSystemDemand":600,"CurrentSystemDemandPlusUnloaded4h":800})";
    if(path.find(L"demand.csv")!=wstring::npos)return "01:00,1,2,600,\n02:00,700,700,,\n";
    if(path.find(L"weather")!=wstring::npos)return "{}";
    return "not json";
}
namespace {
string sampleTfr(const wchar_t*,const wstring& path){
    if(path.find(L"geoserver")!=wstring::npos){
        string result=R"({"type":"FeatureCollection","features":[)";
        for(int i=0;i<=14;i++){
            if(i)result+=",";
            auto id=std::to_string(1000+(i==14?2:i));
            auto x=std::to_string(i==14?1:i),east=std::to_string((i==14?1:i)+.1);
            result+=R"({"properties":{"NOTAM_KEY":"6/)"+id+R"(-1-FDC-F","TITLE":"Test, CA","STATE":"CA","LEGAL":"VIP"},)"
                    R"("geometry":{"type":"Polygon","coordinates":[[[)"+x+",0],["+east+",0],["+x+",0.1],["+x+",0]]]}}";
        }
        return result+"]}";
    }
    if(path.size()!=27)return {};
    string id(path.begin()+19,path.begin()+23);
    string start="2026-12-16T09:00:00",end=id=="1001"?"2027-12-16T21:00:00":
        id=="1003"?"2026-12-16T09:30:00":"2026-12-17T21:00:00";
    string window="<dateEffective>"+start+"</dateEffective>";
    if(id!="1000")window+="<dateExpire>"+end+"</dateExpire>";
    auto daily=id=="1002"?"<isTimeSeparate>TRUE</isTimeSeparate><startTime>2026-12-15T10:00:00</startTime>"
        "<endTime>2026-12-15T12:00:00</endTime>":"";
    return "<XNOTAM-Update><Not><NotUid><noSeqNo>"+id+"</noSeqNo></NotUid>"+window+
        "<TfrNot><TFRAreaGroup><aseTFRArea><valDistVerLower>0</valDistVerLower><uomDistVerLower>FT</uomDistVerLower>"
        "<valDistVerUpper>180</valDistVerUpper><uomDistVerUpper>FL</uomDistVerUpper><ScheduleGroup>"+window+daily+
        "</ScheduleGroup></aseTFRArea></TFRAreaGroup></TfrNot></Not></XNOTAM-Update>";
}
string bytesOf(uint64_t number){
    string result;
    while(number>127){result+=char((number&127)|128);number>>=7;}
    return result+char(number);
}
string block(unsigned tag,const string& data){return char(tag)+bytesOf(data.size())+data;}
string sampleCruise(const wchar_t*,const wstring& path){
    if(path.find(L"/tiles/")!=wstring::npos){
        string layer=block(10,"vessels")+block(26,"mmsi")+block(26,"source")+block(34,block(10,"aishub"));
        unsigned i=0;
        for(auto id:{308457000,111111111,311042900,311058700}){
            layer+=block(34,bytesOf(40)+bytesOf(id));
            layer+=block(18,block(18,bytesOf(0)+bytesOf(++i)+bytesOf(1)+bytesOf(0)));
        }
        return block(26,layer);
    }
    if(path.find(L"mmsi=308457000,311042900,311058700&")==wstring::npos)return {};
    return R"({"type":"FeatureCollection","features":[
      {"geometry":{"type":"Point","coordinates":[11,0]},"properties":{"kind":"vessel","source":"aishub","mmsi":308457000,"name":"LINER","type":60,"seen":"2026-12-16T09:59:00Z","cog":35,"sog":15,"length":299}},
      {"geometry":{"type":"Point","coordinates":[0,0]},"properties":{"kind":"vessel","source":"aishub","mmsi":111111111,"name":"FERRY","type":60,"seen":"2026-12-16T09:59:00Z"}},
      {"geometry":{"type":"Point","coordinates":[1,0]},"properties":{"kind":"vessel","source":"aishub","mmsi":311042900,"name":"STALE","type":60,"seen":"2026-12-16T08:59:59Z"}},
      {"geometry":{"type":"Point","coordinates":[2,0]},"properties":{"kind":"vessel","source":"aishub","mmsi":311058700,"name":"CARGO","type":70,"seen":"2026-12-16T09:59:00Z"}}
    ]})";
}
int testTrafficFeeds(){
    Config c;c.selectMode(TrafficMode);c.place={L"Origin",0,0};
    CHECK(c.on(FlightRestrictions) && c.on(Marine));
    const auto now=parseLaunchTime(L"2026-12-16T10:00:00Z");
    auto v=flightRestrictions(c.place,now,sampleTfr);
    CHECK(!v.offline && v.points.size()==10 && v.range==1000);
    CHECK(v.points.front().restriction->id==L"6/1002" && v.points.back().restriction->id==L"6/1012");
    CHECK(v.points.front().restriction->outlines.size()==2 && v.points.front().restriction->altitude==L"SFC–FL180");
    auto& a=*v.points.front().restriction;
    CHECK(a.windows.size()==2 && a.next(now)->start==now && a.next(now)->end==now+7200);
    CHECK(a.next(now+7200)->start==now+86400 && !a.next(now+86400+7200));
    v.stamp=now;
    CHECK(v.pick(now+4)==1);
    v.points.resize(1);updateRestrictions(v,now);
    CHECK(v.range==250);
    updateRestrictions(v,now+86400+7200);CHECK(v.points.empty());
    auto ships=cruiseShips(c.place,now,sampleCruise);
    CHECK(ships.mapShips.size()==1 && ships.mapShips[0].call==L"LINER");
    CHECK(ships.mapShips[0].glyph()==Glyph::Cruise && ships.mapShips[0].track==35);
    CruiseService mix;mix.origin=c.place;mix.global=ships;mix.local.ok=true;
    auto newer=ships.mapShips.front();newer.seen=now;newer.globalReport=false;newer.miles=3;
    mix.local.include(newer);
    Vessel tanker;tanker.type=80;tanker.miles=2;tanker.mmsi=123456789;tanker.seen=now;
    mix.local.include(tanker);
    auto markers=mix.combined(c.place,now,maxDensity);
    CHECK(markers.mapShips.size()==2 && markers.mapShips.front().glyph()==Glyph::Tanker);
    CHECK(markers.mapShips.back().miles==3 && markers.mapShips.back().glyph()==Glyph::Cruise);
    CHECK(mix.combined(c.place,now+3600,maxDensity).mapShips.size()==2);
    CHECK(mix.combined(c.place,now+3601,maxDensity).mapShips.empty());
    mix.local={};
    CHECK(mix.combined({L"Test port",0,11},now,maxDensity).mapShips.front().miles<.1);
    // A distant liner shares the same density budget as a full local port.
    tanker.call=L"LOCAL";tanker.speed=10;
    for(int i=0;i<maxDensity;++i){
        ++tanker.mmsi;tanker.miles=1.+i*.01;mix.local.include(tanker,maxDensity);
    }
    Model port;port.marine.select(c.place,false);
    port.marine.feed=mix.combined(c.place,now,maxDensity);
    CHECK(port.marine.feed.mapShips.size()==maxDensity && port.marine.feed.distantLiners.size()==1);
    FullMapView harbor;harbor.windowed=true;harbor.resize(1280,800,0);
    for(int density:{40,maxDensity})for(double miles:{50.,1500.}){
        c.windowDensity=density;harbor.manual.miles=miles;
        harbor.collect(port,c,now,1000);
        CHECK(harbor.targets.size()==size_t(density));
        CHECK((harbor.targets.back().item.glyph==Glyph::Cruise)==(miles>1000));
    }
    // Local park geometry must work without a network callback.
    Config region;region.place={L"Murrieta",33.55391,-117.21392};
    auto noWeb=[](const wchar_t*,const wstring&)->string{throw std::runtime_error("Parks made a network request");};
    auto parkData=getViews(Parks,region,now,noWeb);
    CHECK(parkData.count(Parks) && !parkData.at(Parks).points.empty());
    auto& park=parkData.at(Parks).points.front();
    CHECK(park.park && !park.park->outlines.empty() && park.miles<50);
    auto hasPark=[&](const wstring& kind){
        auto& area=parkData.at(Parks);
        for(auto* list:{&area.points,&area.mapExtras})for(auto& p:*list)
            if(p.subtitle==kind && p.park && !p.park->outlines.empty())return true;
        return false;
    };
    CHECK(hasPark(L"State park"));
    region.place={L"Tokyo",35.6895,139.6917};
    parkData=getViews(Parks,region,now,noWeb);
    CHECK(parkData.count(Parks) && hasPark(L"National park"));
    c.enabled.set(Aprs);
    auto aprsSample=[](const wchar_t*,const wstring& path)->string{
        if(path.find(L"w=-2&")!=wstring::npos)return R"({"stations":[
          {"callsign":"HERE","lat":0.2,"lon":0,"last_seen":"2026-12-16T09:58:00Z"}]})";
        return R"({"stations":[
          {"callsign":"HERE","lat":0.3,"lon":0,"last_seen":"2026-12-16T09:59:00Z","symbol_code":"_","comment":"Clear skies at the summit."},
          {"callsign":"FAR","lat":4.4,"lon":0,"last_seen":"2026-12-16T09:51:03.184Z","speed_kmh":18.52},
          {"callsign":"STALE","lat":2,"lon":0,"last_seen":"2026-12-16T09:30:00Z"},
          {"callsign":"OUTSIDE","lat":8,"lon":0,"last_seen":"2026-12-16T09:55:00Z"}]})";
    };
    auto radio=getViews(Aprs,c,now,aprsSample);
    CHECK(radio.count(Aprs) && radio.at(Aprs).points.size()==2);
    auto& packets=radio.at(Aprs).points;
    CHECK(packets[0].subtitle==L"WX" && packets[1].miles>300 && packets[1].fields[1].value==L"10.0");
    CHECK(packets[0].aprs && packets[0].aprs->text==L"Clear skies at the summit.");
    CHECK(packets[1].aprs && packets[1].aprs->lines.empty());
    CHECK(packets[1].aprs->duration()==4 && packets[1].aprs->firstLine(0)==-1);
    auto raw=[](const wchar_t* host,const wstring& path)->string{
        if(wstring(host)!=L"api.aprs.world" || path!=L"/api/stations/TEST-1/raw?limit=10")return {};
        return R"({"packets":[{"raw":"TEST-1>APRS::TEST-2   :Link open{32"},{"raw":"TEST-1>APRS:>OK"}]})";
    };
    CHECK(recentAprsPackets(L"TEST-1",raw)==L"TEST-1>APRS::TEST-2   :Link open{32\r\n\r\nTEST-1>APRS:>OK");
    CHECK(recentAprsPackets(L"../test",raw).empty());
    auto direct=aprsPositions("TEST5>APRS::TEST-2   :Link open{32\r\n"
        "TEST5>APRS:!0400.00N/00000.00W>270/023\n"
        "TEST6>APRS:!0500.00N/00000.00W>270/023Cloudy and cool.\n",c,now);
    CHECK(direct.points.size()==2 && direct.points[0].aprs && direct.points[1].aprs);
    CHECK(direct.points[0].aprs->title==L"MESSAGE" && direct.points[0].aprs->text==L"TEST-2   :Link open{32");
    CHECK(direct.points[0].aprs->packet==L"TEST5>APRS::TEST-2   :Link open{32");
    CHECK(direct.points[1].aprs->text==L"Cloudy and cool.");
    auto longText=string(350,'X')+"1234567890123🌐é 終";
    auto note=std::make_shared<AprsReport>(AprsReport::World,aprsText(longText));
    CHECK(note->scrollSteps()>1 && note->text==wstring(350,L'X')+L"1234567890123🌐é 終");
    for(auto& line:note->lines)CHECK(!line.empty() && !IS_HIGH_SURROGATE(line.back()) && !IS_LOW_SURROGATE(line.front()));
    CHECK(note->scrollSteps(true)>0 && note->wideLines.size()<note->lines.size());
    wstring reassembled;
    for(auto& line:note->wideLines){
        CHECK(!line.empty() && !IS_HIGH_SURROGATE(line.back()) && !IS_LOW_SURROGATE(line.front()));
        reassembled+=line;
    }
    CHECK(reassembled==note->text);
    direct.points[0].aprs=note;direct.stamp=now;
    Tick last=now+note->duration();int firstLine=-1;
    CHECK(direct.pick(now,&firstLine)==0 && firstLine==0);
    int previous=0;
    for(Tick t=now;t<last;t++){
        CHECK(direct.pick(t,&firstLine)==0 && direct.pick(t)==0);
        CHECK(firstLine>=previous && firstLine<=previous+1);
        CHECK(size_t(firstLine)+AprsReport::visibleLines<=note->lines.size());
        previous=firstLine;
    }
    CHECK(size_t(firstLine)==note->scrollSteps());
    CHECK(direct.pick(last,&firstLine)==1 && firstLine==0);
    auto shortNote=direct.points[1].aprs;
    CHECK(shortNote->scrollSteps()==0 && shortNote->firstLine(shortNote->duration()-1)==0);
    CHECK(direct.pick(last+shortNote->duration(),&firstLine)==0 && firstLine==0);
    {
        // Compare actual rendered pixels. Only the note and its scroll indicator
        // should change within the sidebar before the selected station changes.
        Config radioConfig;radioConfig.selectMode(RadioMode);
        Model screen;screen.layout.grid=Grid{320,1,1};screen.layout.focus=Aprs;
        screen.instruments[Aprs]=direct;screen.sample.extraViews={Aprs};
        Surface surface;CHECK(surface.resize(screen.layout.grid));
        auto draw=[&](Tick t){
            screen.viewUtc=t;screen.arrange(radioConfig);
            surface.render(screen,radioConfig);
        };
        draw(now);
        CHECK(screen.layout.details.size()==3 && screen.layout.details.front().value==L"23");
        vector<uint32_t> before(surface.pixels,surface.pixels+surface.pixelCount());
        draw(last-1);
        bool moved=false,stats=false;
        auto origin=surface.grid.origin(0);
        for(int y=80;y<221;y++)for(int x=14;x<106;x++){
            int offset=(origin.y+y)*320+x;
            if(y<148)moved|=before[offset]!=surface.pixels[offset];
            if(y>=156){
                CHECK(before[offset]==surface.pixels[offset]);
                stats|=(before[offset]&0x00ffffff)!=0;
            }
        }
        CHECK(moved && stats);
        auto& future=screen.instruments[Aprs].points.front();
        future.utc=now+15;future.fields.clear();
        draw(now);
        CHECK(screen.layout.details.size()==1 && screen.layout.details.front().value==L"0");
    }
    wchar_t temp[MAX_PATH]{},csv[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,temp) && GetTempFileNameW(temp,L"hud",0,csv));
    auto f=_wfopen(csv,L"wb");CHECK(f);
    fputs("utc,callsign,latitude,longitude,description,message,packet\n"
          "2026-12-16T09:59:00Z,TEST1,1,0,WX,\"Hello, world\",TEST1>APRS:>Hello\n"
          "2026-12-16T09:59:00Z,TEST2,2,0,Clear skies,,\n",f);
    fclose(f);
    auto local=parseTelemetry(csv,Aprs,c,now);
    CHECK(DeleteFileW(csv));
    CHECK(local[Aprs].points.size()==2 && local[Aprs].points[0].aprs->text==L"Hello, world");
    CHECK(local[Aprs].points[0].aprs->packet==L"TEST1>APRS:>Hello");
    CHECK(local[Aprs].points[1].aprs->text==L"Clear skies");
    auto bad=[](const wchar_t*,const wstring&){return string("\x1a\xff");};
    CHECK(!cruiseShips(c.place,now,bad).ok && flightRestrictions(c.place,now,bad).offline);
    return 0;
}
} // namespace
static int testInstruments(){
    CHECK(testTrafficFeeds()==0);
    CHECK(testOrbitMap()==0);
    CHECK(testSpaceViews()==0);
    Config c;c.place={L"Los Angeles",34.052,-118.243};
    Tick time=unixBase+1797433951;
    Config initial;
    CHECK(initial.place.name==L"Tokyo" && initial.fahrenheit && !initial.tones && initial.priority);
    CHECK(initial.mode==AllMode && !initial.fullMap && initial.skin==Skin::Default);
    CHECK(initial.mask==((1u<<Count)-1) && initial.launches && initial.graph && initial.meter && initial.nowPlaying);
    CHECK(wstring(modes[AllMode])==L"Default");
    CHECK(initial.enabled.count()==std::size(channels)-29);
    for(auto id:{Broadcast,Aprs,PollutionMap,Metar,HamPass,Antipode,Towers,Position,
                 Fires,Lightning,Radar,GpsWeek,Locator,Repeater,HF,Ocean,Plants,Radiation,Water,
                 Sidereal,TrainsSky,Cables,RadioWx,Stations,Rail,Parks,Road,RoadCameras,Economies})CHECK(!initial.on(id));
    for(auto id:{Spectrum,Latency,LocalAI,TopApps,Ups,BatteryLife,Roads,Chokepoints,AirEmergency,
                 Disasters,NaturalEvents,WorldNews,LocalNews,ConflictNews,CyberNews,GoogleNews})CHECK(initial.on(id));
    CHECK(!c.on(Radar)&&c.on(Moon)&&c.on(Health));
    c.setReading(Radar,true);c.setReading(Lightning,true);
    CHECK(c.on(Radar) && c.on(Lightning));
    for(auto& spec:channels){
        CHECK(&channel(spec.id)==&spec && extra(spec.feed) && spec.seconds>=1 && !bit(spec.id));
        CHECK(inMode(AllMode,spec.id));
        for(unsigned i=0;i<std::size(locales);i++){
            c.language=Language(i);CHECK(*c.tr(spec.name));
        }
    }
    c.language=Language::English;
    const vector<vector<Metric>> categories{
        {},
        {Cpu,Ram,Gpu,Disk,SystemInfo,Processes,Audio,Idle,Battery},
        {Temperatures,Fans,Vram,DiskIO,Health,Latency,Connectivity,TopApps,Spectrum,LocalAI},
        {Rx,Tx,Adapter,Outages,Cables},
        {Aircraft,Marine,FlightRestrictions,Rail,Road,Roads,TotalPlanes,RoadCameras,Chokepoints,AirEmergency},
        {Repeater,Broadcast,RadioWx,HF,Aprs,Towers,HamPass},
        {Satellites,SpaceWx,Iss,Moon,Sun,Planets,Asteroids,Meteors,TrainsSky,Daylight,Reentry,Voyager,Dsn,Juno,CrewStations,StarChart,Orbitals,TotalSats},
        {Weather,Weekly,Quakes,Fires,Wildfires,Lightning,AirQuality,Radar,Volcano,Ocean,Tides,Alerts,Radiation,Parks,PollutionMap,TotalQuakes,Snow,Pressure,Stations,Metar,Disasters,NaturalEvents},
        {Clock,LocalDate,Uptime,Zulu,Julian,GpsWeek,Sidereal,Locator,Declination,Position,Antipode,WorldTime,EventLog},
        {CpuWatts,GpuWatts,BatteryLife,Ups,PowerGrid,Renewables,PcPower,EnergyUse,
            GenerationMix,GridCapacity,GridForecast,Plants,SolarPotential,Water,Economies},
        {WorldNews,LocalNews,ConflictNews,CyberNews,GoogleNews}
    };
    CHECK(categories.size()==ModeCount);
    Config all;all.setAllReadings(true);CHECK(all.on(Towers));
    CHECK(all.on(Fires) && all.on(Wildfires));
    all.fullMap=true;all.mapHighlights=15;all.place=c.place;all.tones=true;
    all.setReading(Wildfires,false);all.setReading(Quakes,true);all.locks.set(Wildfires);
    all.selectMode(AllMode);
    CHECK(all.enabled==initial.enabled && !all.locks.any() && all.on(Quakes) && all.on(Wildfires));
    CHECK(all.fullMap && all.mapHighlights==15 && all.place.lat==c.place.lat && all.tones);
    all.setReading(Fires,true);all.selectMode(AllMode);CHECK(!all.on(Fires));
    for(int i=0;i<ModeCount;++i){
        all.selectMode(Mode(i));
        const auto selected=all.active();
        const auto& group=categories[i];
        for(int j=0;j<EndMetric;j++)if(j!=Count)
            CHECK(selected.on(Metric(j))==(i==AllMode?initial.on(Metric(j)):std::count(group.begin(),group.end(),Metric(j))==1));
        CHECK(selected.timeEnabled()==(i==AllMode||i==TimeMode));
        CHECK(selected.launches==(i==AllMode||i==SpaceMode) && selected.satelliteMap==(i==AllMode||i==SpaceMode));
        CHECK(selected.nowPlaying==(i==AllMode||i==SystemMode));
        CHECK(selected.graph==selected.nowPlaying && selected.meter==selected.nowPlaying);
        CHECK(selected.publicIp==(i==NetworkMode));
        CHECK(selected.aircraftMap==(i==AllMode||i==TrafficMode) && selected.aircraftMap==selected.marineMap);
    }
    {
        // One batched request, with the center at the configured location
        // and longitude wrapping across the date line.
        Config air=c;air.setAllReadings(false);air.setReading(PollutionMap,true);
        air.place={L"Pacific",0,179.95};
        static wstring query;
        static string payload;
        static int calls=0;
        auto fetch=[](const wchar_t* host,const wstring& path)->string{
            if(wcscmp(host,L"air-quality-api.open-meteo.com"))return {};
            ++calls;query=path;return payload;
        };
        auto makeGrid=[](int count,int bad=-1){
            string s="[";
            for(int i=0;i<count;i++){
                if(i)s+=",";
                s+=R"({"location_id":)"+std::to_string(i==bad?0:i)+
                    R"(,"current":{"time":1797433951,"us_aqi":)"+std::to_string(i==3?183:30+i)+"}}";
            }
            return s+"]";
        };
        // Regional cloud samples use their own field, time and host. Reuse
        // the same projection and reject incomplete or out-of-range values.
        static int cloudCalls=0;
        auto clouds=[](const wchar_t* host,const wstring& path)->string{
            if(wcscmp(host,L"api.open-meteo.com") || path.find(L"current=cloud_cover")==wstring::npos)return {};
            ++cloudCalls;
            return payload;
        };
        payload="[";
        for(int i=0;i<AirField::count;++i){
            if(i)payload+=",";
            payload+=R"({"current":{"time":1797433951,"cloud_cover":50}})";
        }
        payload+="]";
        CHECK(!fetchLayers({},air.place,time,false,{},clouds).clouds && !cloudCalls);
        auto layer=fetchLayers({},air.place,time,true,{},clouds);
        CHECK(layer.clouds && layer.clouds->sample(0,0)==50 && layer.cloudsAt==time && cloudCalls==1);
        payload.replace(payload.find("50}}"),2,"101");
        CHECK(!fetchLayers({},air.place,time,true,{},clouds).clouds);
        CHECK(fetchLayers(layer,air.place,time,true,{},clouds).clouds==layer.clouds);
        calls=0;payload=makeGrid(AirField::count);
        auto data=getViews(PollutionMap,air,time,fetch);
        CHECK(calls==1 && data.size()==1 && channel(PollutionMap).seconds==3600);
        CHECK(std::count(query.begin(),query.end(),L',')==2*(AirField::count-1));
        CHECK(query.find(L"179.9500,-179.")!=wstring::npos && query.find(L"&current=us_aqi")!=wstring::npos);
        auto& region=data.at(PollutionMap);
        CHECK(region.aqi==68 && !region.warning && region.kind==Instrument::AirMap);
        CHECK(region.airField && region.airField->peak==3 && region.airField->sample(0,0)==68);
        CHECK(region.airField->sample(14,0)==68.5f && region.airField->sample(-140,84)==30);
        CHECK(getViews(PollutionMap,air,time+7201,fetch).empty());
        payload=makeGrid(AirField::count-1);CHECK(getViews(PollutionMap,air,time,fetch).empty());
        payload=makeGrid(AirField::count,4);CHECK(getViews(PollutionMap,air,time,fetch).empty());
        payload=makeGrid(AirField::count);
        payload.replace(payload.find("aqi\":68")+5,2,"null");
        CHECK(getViews(PollutionMap,air,time,fetch).empty());
        air.place={L"Tokyo",35.6895,139.6917};
        Model city;city.instruments=data;city.sample.extraViews={PollutionMap};city.viewUtc=time;
        city.layout.focus=PollutionMap;
        Surface canvas;CHECK(canvas.resize(400));
        vector<uint32_t> first;
        for(auto theme:{Skin::Default,Skin::Evangelion}){
            air.skin=theme;
            city.layout.grid=Grid{400};city.layout.side={Ram,Cpu};city.arrange(air);
            CHECK(city.layout.widePlot && !city.layout.sideCount());
            canvas.render(city,air);
            CHECK(canvas.regionalMaps.at(PollutionMap).airField==region.airField);
            vector<uint32_t> image(canvas.pixels,canvas.pixels+canvas.pixelCount());
            CHECK(image!=first);
            // The normal header is transparent between the two labels.
            // Only the header gets a desktop shadow, never the raster edges.
            int top=canvas.grid.origin(0).y+canvas.grid.px(57);
            CHECK((image[(top+canvas.grid.px(13))*400+200]>>24)==0);
            canvas.render(city,air,nullptr,false);
            int plot=(top+canvas.grid.px(30))*400;
            CHECK(std::equal(image.begin()+plot,image.end(),canvas.pixels+plot));
            first.swap(image);
            city.layout.grid=SaverFrame::gridFor(960,540);city.arrange(air);
            SaverFrame wall;
            // A large setting should fall back to a regular panel instead of
            // shrinking the two-row map to fit this small preview.
            auto display=air;display.scale=150;
            CHECK(wall.render(city,display,960,540,time) && wall.featured==Count);
            CHECK(wall.panelWidth==480 && wall.displayed[PollutionMap]);
            display.scale=90;
            CHECK(wall.render(city,display,960,540,time) && wall.featured==PollutionMap);
            CHECK(wall.featureMap.airField==region.airField && wall.featureMap.width>wall.featureMap.height);
        }
        auto& map=canvas.regionalMaps.at(PollutionMap);
        auto before=map.pixels;
        auto next=std::make_shared<AirField>();next->values.fill(188);
        CHECK(map.prepare(air.place,140,480,false,104,next) && before!=map.pixels);
        CHECK(map.prepare(air.place,140,480,false,104) && !map.airField);
    }
    CHECK(c.on(Latency) && c.on(Dsn) && channel(Dsn).seconds==300);
    {
        static string feed;
        auto mock=[](const wchar_t* host,const wstring& path)->string{
            if(!wcscmp(host,L"services3.arcgis.com") && path.find(L"ContainmentDateTime%20IS%20NULL")!=wstring::npos &&
               path.find(L"ControlDateTime%20IS%20NULL")!=wstring::npos && path.find(L"FireOutDateTime%20IS%20NULL")!=wstring::npos)return feed;
            if(!wcscmp(host,L"air-quality-api.open-meteo.com"))return feed;
            return {};
        };
        auto fire=[](double lat,string acres,string amount,string type="WF"){
            return R"({"geometry":{"x":-118.243,"y":)"+std::to_string(lat)+
                R"(},"attributes":{"IncidentName":"TEST","IncidentTypeCategory":")"+type+
                R"(","ModifiedOnDateTime_dt":1797433951000,"IncidentSize":)"+acres+R"(,"PercentContained":)"+amount+"}}";
        };
        feed=R"({"features":[)"+fire(35,"400","0")+","+fire(34.15,"100","0")+","+
             fire(34.16,"100","50")+","+fire(34.17,"700","null")+","+fire(34.18,"null","1")+","+
             fire(34.19,"99","0")+","+fire(34.06,"700","100")+","+fire(34.06,"700","0","RX")+","+
             fire(42,"700","0")+"]}";
        const wstring fireId=L"{AAAAAAAA-AAAA-AAAA-AAAA-AAAAAAAAAAAA}";
        static int perimeterCalls=0;
        auto perimeter=[](const wchar_t* host,const wstring& path)->string{
            if(wcscmp(host,L"services3.arcgis.com") || path.find(L"WFIGS_Interagency_Perimeters")==wstring::npos ||
               path.find(L"AAAAAAAA-AAAA-AAAA-AAAA-AAAAAAAAAAAA")==wstring::npos)return {};
            ++perimeterCalls;
            return R"({"features":[{"attributes":{"attr_IrwinID":"{AAAAAAAA-AAAA-AAAA-AAAA-AAAAAAAAAAAA}","poly_DateCurrent":1797433951000},"geometry":{"rings":[[[-118,34],[-118.01,34],[-118,34.01],[-118,34]],[[-118,34],[-118,34],[-118,34],[-118,35]]]}},{"attributes":{"attr_IrwinID":"other","poly_DateCurrent":1797433951000},"geometry":{"rings":[]}}]})";
        };
        auto bounds=fetchLayers({},c.place,time,false,{fireId,fireId,L"invalid"},perimeter);
        CHECK(bounds.fires && bounds.fires->size()==1 && bounds.fires->at(fireId).rings.size()==1);
        CHECK(!fetchLayers({},c.place,time,false,{L"invalid"},perimeter).fires && perimeterCalls==1);
        CHECK(fetchLayers({},c.place,time+15*86400,false,{fireId},perimeter).fires->empty());
        auto data=getViews(Wildfires,c,time,mock);
        CHECK(data.count(Wildfires) && data.at(Wildfires).points.size()==6);
        auto& view=data.at(Wildfires);view.stamp=time;
        CHECK(view.points[0].fields[0].value==L"100" && view.points[0].fields[1].value==L"0%");
        CHECK(view.points[2].fields[1].value==L"—" && view.points[3].unmeasuredFire && view.points[3].fields[0].title==L"CONTAINED");
        CHECK(view.caution(time) && !view.caution(time+86400) && !view.event.empty());
        for(int i=1;i<=5;i++)CHECK(!view.caution(time+4*i));
        CHECK(getViews(Wildfires,c,time+15*86400,mock).empty());
        feed=R"({"features":[)";
        for(int i=11;i>=0;--i)feed+=fire(34.06+i*.01,"0.01","0")+(i?",":"]}");
        auto many=getViews(Wildfires,c,time,mock);
        CHECK(many.at(Wildfires).points.size()==10 && many.at(Wildfires).points[0].fields[0].value==L"0.01");
        feed.insert(feed.size()-2,","+fire(34.25,"300","10"));
        many=getViews(Wildfires,c,time,mock);
        CHECK(many.at(Wildfires).points.size()==10 && many.at(Wildfires).points.front().cautionUntil>time);
        feed.insert(1,R"("exceededTransferLimit":true,)");
        CHECK(getViews(Wildfires,c,time,mock).at(Wildfires).offline);
        feed=R"({"features":[]})";CHECK(getViews(Wildfires,c,time,mock).empty());
        feed="network failure";CHECK(getViews(Wildfires,c,time,mock).at(Wildfires).offline);
        feed=R"({"features":[)"+fire(34.08,"1","0")+","+fire(34.12,"300","1")+"]}";
        CHECK(getViews(Wildfires,c,time,mock).at(Wildfires).points.front().cautionUntil>time);
        for(int index:{-1,0,50,51,100,101,150,151,200,201,300,301}){
            feed=R"({"current":{"time":1797433951,"us_aqi":)"+std::to_string(index)+"}}";
            auto quality=getViews(AirQuality,c,time,mock);
            if(index<0){CHECK(quality.empty());continue;}
            auto& air=quality.at(AirQuality);
            CHECK(air.aqi==index && air.warning==(index>=151));
            CHECK(wstring(air.airCategory())==(index<=50?L"GOOD":index<=100?L"MODERATE":index<=150?L"SENSITIVE GROUPS":
                 index<=200?L"UNHEALTHY":index<=300?L"VERY UNHEALTHY":L"HAZARDOUS"));
        }
    }
    Config utc;utc.useUtc=true;
    auto instant=parseLaunchTime(L"2026-01-01T00:15:00Z");
    CHECK(!c.useUtc && utc.timeLabel(instant,true)==L"01/01 00:15Z");
    SYSTEMTIME local{},source=utc.displayTime(instant);
    CHECK(SystemTimeToTzSpecificLocalTimeEx(nullptr,&source,&local));
    CHECK(c.timeLabel(instant,true)==format(L"%02d/%02d %02d:%02d",local.wMonth,local.wDay,local.wHour,local.wMinute));
    auto sampleDsn=[](const wchar_t*,const wstring&)->string{
        return R"(<dsn>
        <station friendlyName="Goldstone"/>
        <dish name="DSS25" azimuthAngle="174" elevationAngle="31">
          <upSignal active="false" spacecraft="BEPI"/>
          <downSignal active="true" spacecraft="BEPI" dataRate="2731" band="X" power="-140"/>
        </dish>
        <station friendlyName="Canberra"/>
        <dish name="DSS34" azimuthAngle="7" elevationAngle="43">
          <upSignal active="true" spacecraft="B101" band="S" power="0.1"/>
          <downSignal active="true" spacecraft="B101" dataRate="10000" band="S" power="-100"/>
          <downSignal active="true" spacecraft="B101" dataRate="7000000" band="X" power="-83"/>
          <upSignal active="true" spacecraft="TEST" signalType="none"/>
        </dish>
        <dish name="DSS36" activity="Spacecraft Test or Training" azimuthAngle="0" elevationAngle="90">
          <downSignal active="true" spacecraft="TEST"/>
        </dish>
        <timestamp>1797433951000</timestamp></dsn>)";
    };
    auto dsn=getViews(Dsn,c,time,sampleDsn);
    CHECK(dsn.count(Dsn) && dsn.at(Dsn).links.size()==3);
    const auto& card=dsn.at(Dsn);
    CHECK(card.stamp==time && card.pick(time+4)==1 && card.pick(time+12)==0);
    CHECK(card.links[0].station==L"Goldstone" && card.links[0].elevation==31 && !card.links[0].transmitting);
    CHECK(card.links[2].station==L"Canberra" && card.links[2].rate==7000000 && card.links[2].transmitting);
    CHECK(getViews(Dsn,c,time+600,sampleDsn).empty() && getViews(Dsn,c,time-300,sampleDsn).empty());
    CHECK(readDsn(sampleDsn(nullptr,L"")+"<",time).empty());
    auto later=card;later.stamp+=300;later.links[2].power=-84;
    appendDsnHistory(later,card);
    CHECK(later.links[2].history.size()==2 && later.links[2].history.front()==-83);
    CHECK(later.links[1].history.front()==-100);
    {
        // Finish an in-flight Space request in a different mode. Returning to
        // Space and switching time zones should both reuse the same sample.
        Model live;
        Config prefs;prefs.selectMode(SystemMode);prefs.setAllReadings(false);
        Instruments worker;Settings settings;
        worker.update(live,prefs.active(),settings,1000,L"");
        auto stamp=utcSeconds();auto snapshot=card;snapshot.stamp=stamp;
        worker.due[Dsn]=stamp+300;
        auto& task=worker.tasks.front();task.feed=Dsn;task.revision=worker.revision;
        std::promise<Series> response;task.work=response.get_future();
        response.set_value({{Dsn,snapshot}});
        worker.update(live,prefs.active(),settings,1100,L"");
        live.update(prefs.active(),{},1100);
        CHECK(!live.layout.shows(Dsn));
        prefs.selectMode(SpaceMode);prefs.setAllReadings(false);prefs.enabled.set(Dsn);
        worker.show(live,Dsn,1200);
        worker.update(live,prefs.active(),settings,1200,L"");
        live.update(prefs.active(),{},1200);
        CHECK(live.layout.shows(Dsn) && live.layout.details.size()==4);
        CHECK(worker.notices[Dsn].find(prefs.timeLabel(stamp))==0);
        prefs.useUtc=true;prefs.place=c.place;
        worker.update(live,prefs.active(),settings,1300,L"");
        CHECK(worker.notices[Dsn].find(prefs.timeLabel(stamp))==0);
        CHECK(worker.due[Dsn]==stamp+300 && !task.work.valid() && live.instruments.at(Dsn).links.size()==3);
    }
    // Two ten-minute samples from the JPL Jupiter-centered vector table.
    auto junoFeed=[](const wchar_t* host,const wstring&)->string{
        if(!wcscmp(host,L"naif.jpl.nasa.gov"))
            return "91 2027 JAN 01 15:13:50 5/0852089021.212 2027 JAN 17 23:16:11\n";
        return R"(Target body name: Juno (spacecraft) (-61)
Center body name: Jupiter (599)
Output type : GEOMETRIC cartesian states
Output units : KM-S
Reference frame : ICRF
JDUT
$$SOE
2461391.250000000, A.D. 2026-Dec-16 18:00:00.0000, 2880.307399,619523.062647,-574746.330683,2.365949,7.832384,-13.780225,
2461391.256944444, A.D. 2026-Dec-16 18:10:00.0000, 4299.755371,624199.284698,-582992.876676,2.365517,7.755337,-13.708473,
$$EOE)";
    };
    CHECK(c.on(Juno) && channel(Juno).seconds==86400);
    const auto observed=parseLaunchTime(L"2026-12-16T18:44:00Z");
    auto j=junoView(junoFeed,c.place,observed);
    CHECK(j.kind==Instrument::Jovian && j.jovian && j.jovian->tracked && j.fields.size()==4);
    CHECK(j.jovian->orbit.size()==2 && j.caption==L"PJ 91");
    CHECK(!j.jovian->outside && j.fields[0].unit==L"Rj" && !j.fields[2].value.empty());
    auto peri=parseLaunchTime(L"2027-01-17T23:16:11Z");
    CHECK(j.jovian->nextObservation>peri+1800 && j.jovian->nextObservation<peri+3600);
    auto distant=j;distant.jovian=std::make_shared<JovianView>(*j.jovian);
    for(auto& state:distant.jovian->orbit)state.km={0,0,5500000};
    projectJuno(distant,c.place,observed);
    const auto& zoom=*distant.jovian;
    CHECK(zoom.outside && zoom.tracked && zoom.radius==j.jovian->radius);
    CHECK(std::abs(std::max(std::abs(zoom.craft.x)/78,std::abs(zoom.craft.y)/42)-1)<.0001);
    for(auto& p:zoom.moons)CHECK(std::abs(p.x)<75 && std::abs(p.y)<40);
    projectJuno(distant,c.place,observed+1800);
    CHECK(!zoom.tracked && !zoom.outside);
    auto missing=junoView(recordedFeed,c.place,observed);
    CHECK(!missing.jovian->tracked && !missing.empty());
    auto quakes=getViews(Quakes,c,time,recordedFeed);
    CHECK(quakes.size()==2 && quakes.at(TotalQuakes).headline==L"2" && quakes.at(Quakes).points.size()==1);
    CHECK(quakes.at(Quakes).warning && quakes.at(Quakes).alertUntil==time+900);
    {
        auto warnings=[](const wchar_t*,const wstring& path)->string{
            if(path.find(L"point=")!=wstring::npos)
                return R"({"features":[{"id":"local","properties":{"status":"Actual","event":"Flood Watch","severity":"Moderate","expires":"2027-01-01T00:00:00Z"}}]})";
            return R"({"features":[{"id":"remote","properties":{"status":"Actual","event":"Tornado Warning","severity":"Extreme","expires":"2027-01-01T00:00:00Z"},"geometry":{"type":"Polygon","coordinates":[[[-102,34],[-102,35],[-101,35],[-102,34]]]}},{"properties":{"event":"No coordinates","status":"Actual","expires":"2027-01-01T00:00:00Z"}},{"properties":{"event":"Expired","status":"Actual","expires":"2020-01-01T00:00:00Z"}}]})";
        };
        Config wide=c;wide.browsingMap=true;wide.windowRadius=2000;
        CHECK(wide.lightningRange()>=2800);
        auto regional=getViews(Alerts,wide,time,warnings);
        auto& forecast=regional.at(Alerts);
        CHECK(!forecast.warning && forecast.points.size()==1 && forecast.mapExtras.size()==1);
        CHECK(forecast.points[0].lat==wide.place.lat && !forecast.points[0].weatherArea);
        CHECK(forecast.mapExtras[0].weatherArea && forecast.mapExtras[0].miles>250);
        auto remote=getViews(Quakes,wide,time,recordedFeed);
        CHECK(remote.at(Quakes).points.size()==2);
        auto flashes=[](const wchar_t*,const wstring&)->string{
            return R"({"flashes":[[1797433951000,41,-95,2e-12]]})";
        };
        CHECK(getViews(Lightning,c,time,flashes).empty());
        CHECK(getViews(Lightning,wide,time,flashes).count(Lightning));
    }
    auto light=getViews(Lightning,c,time,recordedFeed);
    CHECK(light.size()==1 && light.at(Lightning).points.size()==1 && light.at(Lightning).warning);
    CHECK(getViews(Lightning,c,time+1801,recordedFeed).empty());
    CHECK(getViews(Radar,c,time,recordedFeed).empty());
    CHECK(getViews(Rail,c,time,recordedFeed).at(Rail).points.size()==1);
    CHECK(getViews(TotalPlanes,c,time,recordedFeed).at(TotalPlanes).headline==L"12400");
    auto grid=getViews(PowerGrid,c,time,recordedFeed);
    CHECK(grid.at(PowerGrid).headline==L"600" && grid.at(Renewables).headline==L"40.0");
    CHECK(grid.at(GridForecast).headline==L"700" && grid.at(GridForecast).trace.size()==2);
    CHECK(grid.at(GridCapacity).headline==L"75.0" && grid.at(GenerationMix).trace[2]==300);
    auto plants=getViews(Plants,c,time,recordedFeed).at(Plants);
    CHECK(plants.points.size()==10 && plants.points.front().miles<plants.points.back().miles);
    CHECK(plants.points.back().miles<=250 && plants.points.front().fields.size()==3);
    auto sunFeed=[](const wchar_t*,const wstring& path){
        if(path.find(L"shortwave_radiation")==wstring::npos)return string{};
        string times,watts;
        for(int i=1;i<=24;i++){
            times+=(i>1?",":"")+std::to_string(1797433951/3600*3600+i*3600);
            watts+=i>1?",500":"500";
        }
        return R"({"hourly":{"time":[)"+times+R"(],"shortwave_radiation":[)"+watts+"]}}";
    };
    auto solar=getViews(Snow,c,time,sunFeed);
    CHECK(solar.at(SolarPotential).headline==L"9.60" && solar.at(SolarPotential).trace.size()==24);
    CHECK(!getViews(Snow,c,time+3600,sunFeed).count(SolarPotential));
    {
        Config energy;energy.selectMode(InfrastructureMode);
        EnergyMeter meter;Series readings;
        auto path=settingsPath(false)+format(L".energy-test-%lu",GetCurrentProcessId());
        meter.load(path);
        auto sample=[&](Tick t,double cpu,double gpu){meter.update(readings,energy,t,cpu,gpu);};
        sample(time,100,200);sample(time+6,200,400);
        CHECK(readings.at(PcPower).caption==L"CPU + GPU" && readings.at(PcPower).headline==L"600.0");
        CHECK(meter.wh[3].day==.75 && readings.at(EnergyUse).headline==L"0.75" && readings.at(EnergyUse).unit==L"Wh");
        sample(time+8,NAN,100);sample(time+10,NAN,100);
        CHECK(readings.at(PcPower).caption==L"GPU ONLY" && meter.wh[3].day==.75);
        CHECK(std::abs(meter.wh[2].day-200./3600)<1e-8);
        sample(time+12,NAN,NAN);CHECK(readings.at(PcPower).empty());
        sample(time+14,100,NAN);sample(time+180,100,NAN);
        CHECK(!meter.wh[1].day);
        sample(time+188,NAN,NAN);CHECK(readings.at(EnergyUse).empty());
        meter.save();EnergyMeter restart;restart.load(path);
        CHECK(restart.wh[3].month==.75 && !restart.wh[3].session);
        restart.update(readings,energy,time+86400*32,0,0);
        CHECK(!restart.wh[3].month && !restart.wh[2].day);
        restart.path.clear();CHECK(DeleteFileW(path.c_str()));
    }
    auto aprsUnits=c;aprsUnits.fahrenheit=false;
    auto aprs=aprsPositions("# comment\nTEST1>APRS:!3403.10N/11814.84W>270/023\n"
        "TEST2>APRS:@161514z3403.00N/11713.00W_090/008g010t068\n"
        "TEST3>APRS:=9960.00N/11814.84W>\nTEST4>APRS:!bad\n",aprsUnits,time);
    CHECK(aprs.points.size()==2 && aprs.points.front().subtitle==L"MOBILE" && aprs.points.back().fields.size()==3);
    CHECK(aprs.points.back().fields.back().value==L"20");
    auto aprsDefault=aprsPositions("TEST2>APRS:@161514z3403.00N/11713.00W_090/008g010t068\n",c,time);
    CHECK(aprsDefault.points.size()==1 && aprsDefault.points.front().fields.size()==3 && aprsDefault.points.front().fields.back().value==L"68");
    CHECK(columns("a,\"b,c\",7\r").at(1)=="b,c");
    for(auto id:{Repeater,RadioWx}){
        auto group=stationViews(id,c,time);
        CHECK(group.count(id)&&!group.at(id).points.empty());
        auto& all=group.at(id).points;
        CHECK(all.size()<=10 && std::is_sorted(all.begin(),all.end(),[](auto& a,auto& b){return a.miles<b.miles;}));
    }
    CHECK(!tile('t',c.place).empty()&&!continents().empty());
    Model model;auto& views=model.instruments;
    clocks(views,c,parseLaunchTime(L"2000-01-01T12:00:00Z"));CHECK(views[Julian].headline==L"2451545.00000");
    clocks(views,c,time);ephemeris(views,c.place,time);
    CHECK(views[Locator].headline==L"DM04vb" && views[GpsWeek].fields.back().value==L"18");
    CHECK(views[Moon].phase>78&&views[Moon].phase<90 && views[Moon].fields.size()==4);
    CHECK(views[Sun].phase>1&&views[Sun].phase<8);
    const auto& orbits=views.at(Planets);
    const wchar_t* names[]={L"Mercury",L"Venus",L"Earth",L"Mars",L"Jupiter",L"Saturn",L"Uranus",L"Neptune"};
    CHECK(orbits.kind==Instrument::Planetary && orbits.points.size()==std::size(names));
    CHECK(orbits.stamp==time && orbits.pick(time+32)==0);
    Series elsewhere;
    ephemeris(elsewhere,{L"Sydney",-33.87,151.21},time);
    for(size_t i=0;i<orbits.points.size();++i){
        const auto& point=orbits.points[i];
        CHECK(point.name==names[i] && orbits.pick(time+i*4)==i);
        CHECK(point.lon>=0 && point.lon<360 && std::abs(point.lat)<8);
        CHECK(point.lon==elsewhere.at(Planets).points.at(i).lon);
        CHECK(point.fields.size()==4 && point.fields[0].unit==L"km/s" && point.fields[3].unit==L"min");
        if(i)CHECK(std::stod(point.subtitle)>std::stod(orbits.points[i-1].subtitle));
    }
    const auto& earth=orbits.points[2];
    CHECK(earth.lon>84 && earth.lon<86 && std::abs(earth.lat)<.01);
    CHECK(std::abs(std::stod(earth.subtitle)-.984)<.002 && std::abs(std::stod(earth.fields[0].value)-30.26)<.1);
    CHECK(earth.fields[2].value==L"0.00°" && std::abs(std::stod(earth.fields[3].value)-8.18)<.05);
    Series tomorrow;
    ephemeris(tomorrow,c.place,time+86400);
    CHECK(tomorrow.at(Planets).points[2].lon>earth.lon+.9 && tomorrow.at(Planets).points[2].lon<earth.lon+1.1);
    CHECK(views[Meteors].deadline>time && views[Declination].headline.find(L"E")!=wstring::npos);
    CHECK(views[Daylight].phase< -22);
    OrbitCatalog catalog;
    CHECK(catalog.load("OBJECT_NAME,OBJECT_ID,EPOCH,MEAN_MOTION,ECCENTRICITY,INCLINATION,RA_OF_ASC_NODE,ARG_OF_PERICENTER,MEAN_ANOMALY,EPHEMERIS_TYPE,CLASSIFICATION_TYPE,NORAD_CAT_ID,ELEMENT_SET_NO,REV_AT_EPOCH,BSTAR,MEAN_MOTION_DOT,MEAN_MOTION_DDOT\n"
        "ISS (ZARYA),1998-067A,2026-12-16T05:23:27.484224,15.49891222,.0007036,51.6313,119.1403,134.0570,226.0999,0,U,25544,999,59997,.96173365E-4,.5017E-4,0\n")==1);
    PassData passes;catalog.passes(c.place,time,passes);
    CHECK(passes.series.at(HamPass).deadline>time && !passes.series.at(TotalSats).empty());
    views[Juno]=j;
    views[Dsn]=later;
    CHECK(views[Sun].fields[1].text(utc).back()==L'Z' && views[Sun].fields[1].text(c).back()!=L'Z');
    views.insert(quakes.begin(),quakes.end());views.insert(grid.begin(),grid.end());
    views.insert(light.begin(),light.end());
    // Exercise these panels explicitly, regardless of the startup preset.
    c.setReading(Repeater,true);
    views[Repeater]=stationViews(Repeater,c,time).at(Repeater);
    views[Vram]=views[Renewables];views[DiskIO]=views[PowerGrid];
    views[Radar].frames.emplace_back(65536,0);views[Radar].times.push_back(time);views[Radar].range=40;
    views[Radar].kind=Instrument::Precipitation;
    model.layout.grid=Grid{320,2,2,0};Surface surface;
    CHECK(surface.resize(model.layout.grid));
    for(auto& pair:views){
        c.setReading(pair.first,true);
        model.layout.reveal(pair.first,3333);model.layout.focus=pair.first;model.layout.focusAt=999999;
        model.update(c,{},3333,false,false);
        CHECK(model.layout.shows(pair.first));
        std::set<Metric> distinct;
        for(auto& p:model.layout.panels){
            CHECK(distinct.insert(p.focus).second && p.sideCount()<=4);
            for(auto side:p.side)CHECK(side<Count);
        }
        surface.render(model,c);
        CHECK(surface.pixels[0]==0);
    }
    Instruments board;Settings settings;Config filtered;
    filtered.enabled.reset();filtered.enabled.set(EventLog);filtered.enabled.set(Zulu);
    for(int i=0;i<50;i++)board.note(L"TITLE",std::to_wstring(i),time);
    board.update(model,filtered,settings,111,L"");
    CHECK(board.events.entries.size()==36 && views.count(EventLog));
    const auto before=views.at(EventLog).session;
    CHECK(before && before->entries.size()==36 && !views.at(EventLog).empty());
    board.update(model,filtered,settings,112,L"");
    CHECK(views.at(EventLog).session==before);
    recordReceipt(L"unrecognized",L"/private",42);
    recordReceipt(L"api.adsb.lol",L"/empty",0);
    recordReceipt(L"api.rainviewer.com",L"/public/weather-maps.json",130);
    recordReceipt(L"geocoding-api.open-meteo.com",L"/?name=secret",75);
    recordReceipt(L"tilecache.rainviewer.com",L"/tile",1100);
    board.update(model,filtered,settings,113,L"");
    auto log=views.at(EventLog).session;
    CHECK(log && log!=before && before->responses==0 && log->entries.size()==36);
    CHECK(log->responses==3 && log->bytes==1305 && log->entries[0].bytes==1230);
    CHECK(log->entries[0].source==L"RainViewer" && log->entries[0].detail==L"Weather radar");
    CHECK(log->entries[1].source==L"Open-Meteo" && log->entries[1].detail==L"Location");
    auto arrived=log->entries.front().utc;
    CHECK(log->first(arrived+11)==0 && log->first(arrived+12)==1);
    CHECK(log->first(arrived+116)==27 && log->first(arrived+120)==0);
    board.note(L"ISS",L"",arrived,arrived+120);
    board.update(model,filtered,settings,114,L"");
    CHECK(views.at(EventLog).session->entries.front().eventAt==arrived+120);
    for(int i=0;i<50;++i)recordReceipt(L"earthquake.usgs.gov",L"/earthquakes",12);
    board.update(model,filtered,settings,115,L"");
    CHECK(board.events.responses==53 && board.events.bytes==1905);
    CHECK(board.events.entries.front().source==L"USGS" && board.events.entries.size()<=36);
    CHECK(!board.tasks[0].work.valid() && !board.tasks[1].work.valid());
    filtered.locks.set(EventLog);
    filtered.setReading(Cpu,true);
    for(size_t theme=0;theme<=Skin::Amp;++theme)for(int width:{1,2}){
        filtered.skin=theme;
        model.layout.grid=Grid{400,width,1,0};
        model.layout.side={Cpu};
        model.layout.companions={{Cpu}};
        model.layout.reveal(EventLog,2000);
        Sample sample;sample[Cpu].digits=L"7";
        model.update(filtered,std::move(sample),2001,false,false);
        const auto& panels=model.layout.panels;
        const Panel* panel=&model.layout;
        if(width>1){
            auto found=std::find_if(panels.begin(),panels.end(),[](auto& p){return p.focus==EventLog;});
            CHECK(found!=panels.end());
            panel=&*found;
        }
        CHECK(panel->focus==EventLog && panel->widePlot && !panel->sideCount());
        CHECK(surface.resize(model.layout.grid));
        surface.render(model,filtered);
    }
    Config empty;
    empty.setAllReadings(false);
    for(int size:{1,2}){
        model.layout.grid=Grid{320,size,size,0};
        CHECK(surface.resize(model.layout.grid));
        model.update(empty,{},4000,false,true);
        CHECK(model.layout.focus==Count && !model.layout.shows(EventLog) && model.layout.strips.empty());
        surface.render(model,empty);
        CHECK(std::all_of(surface.pixels,surface.pixels+surface.pixelCount(),[](auto pixel){return pixel==0;}));
    }
    return 0;
}
