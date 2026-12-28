#pragma once
#include "screensaver.hpp"
#include "window-view.hpp"
#include "map-details.hpp"
#include "map-search.hpp"

// The serial renderer owns all mutable data. Only a finished image crosses
// to the AppKit thread, so a slow feed cannot block the menu or input.
namespace hud {
bool supportsSpectrum();
bool confirmSpectrum();
void observePlayers();
void testSpectrum();
inline bool macSupported(Metric id){return id!=Spectrum || supportsSpectrum();}
template<class T> bool ready(std::future<T>& task){
    return task.valid() && task.wait_for(std::chrono::seconds(0))==std::future_status::ready;
}
struct Engine {
    Model model;
    Instruments board;
    Settings reports;
    Sampler sampler;
    WeatherCache weather;
    LaunchTracker launches;
    PublicAddress address;
    OrbitCatalog catalog;
    Place lastPlace,forecastPlace,airPlace,marinePlace;
    std::future<Report> forecastTask;
    std::future<LaunchFeed> launchTask;
    std::future<AircraftFeed> airTask;
    std::future<MarineFeed> marineTask;
    CruiseService liners;
    std::future<SatelliteSky> satelliteTask;
    std::future<wstring> ipTask;
    Tick nextFlight=0;
    bool regionalRequest=false,mapAirCheck=false,mapAirEnabled=false;
    MapSweep flightSweep,vesselSweep;
    MapDetails details;
    search::History history;
    std::future<RegistryFacts> factsTask;
    std::map<wstring,std::pair<Tick,RegistryFacts>> facts;
    wstring requestedKey;
    Tick nextLookup=0;
    wstring addressFor;
    const wstring prefix=[]{
        auto file=settingsPath(false);
        return file.substr(0,file.find_last_of(L'.'));
    }();
    const wstring weatherPath=prefix+L".weather.json";
    const wstring orbitPath=prefix+L".satellites.csv";
    const wstring budget=prefix+L".adsb";
    Surface desktop;
    std::unique_ptr<SaverFrame> wall;
    Tick sampled=0,painted=0;
    Sample current;

    void refresh(const Config& c,Tick now,Tick utc){
        auto wants=[&](Metric id){
            return c.on(id) && (c.fullMap || board.demand[id] || model.layout.shows(id));
        };
        if(c.place.lat!=lastPlace.lat || c.place.lon!=lastPlace.lon || lastPlace.name!=c.place.name){
            weather={};lastPlace=c.place;
            weather.load(weatherPath,c.place,utc);
        }
        if(ready(forecastTask)){
            auto result=forecastTask.get();
            if(forecastPlace.lat==c.place.lat && forecastPlace.lon==c.place.lon){
                weather.accept(std::move(result.weather),utc);
                weather.save(weatherPath,c.place);
            }
        }
        if(!forecastTask.valid() && weather.due(utc) && (wants(Weather)||wants(Weekly))){
            forecastPlace=c.place;
            weather.attempted=utc;
            weather.save(weatherPath,c.place);
            forecastTask=std::async(std::launch::async,forecast,c.place);
        }
        if(ready(launchTask))launches.accept(launchTask.get(),now);
        if(c.launches && !launchTask.valid() && now>=launches.refreshAt){
            launches.refreshAt=now+LaunchTracker::hour;
            launchTask=std::async(std::launch::async,fetchLaunches,false);
        }

        const auto& center=c.place;
        auto& air=model.air;
        // While browsing, keep the original origin on a cached response.
        // Only move the query when the normal polling budget allows it.
        if(!c.browsingMap || !air.center.valid())air.select(center,c.governmentAircraftOnly);
        else air.select(air.center,c.governmentAircraftOnly);
        if(ready(airTask)){
            auto result=airTask.get();
            if(result.retrySeconds)
                flightAllowance(budget,utc,result.retrySeconds);
            if(c.browsingMap && !result.ok && air.feed.ok && air.stamp+600>utc){
                air.refreshAt=now+FlightGrid::interval;
                air.blockedUntil=now+std::max(FlightGrid::interval,Tick(result.retrySeconds)*1000);
            }else{
                if(c.browsingMap)air.select(airPlace,c.governmentAircraftOnly);
                air.accept(std::move(result),airPlace,now);
            }
        }
        const bool full=c.fullMap;
        bool visible=(c.on(AirEmergency) || (c.on(Aircraft) &&
            (full || board.demand[Aircraft] || (model.layout.shows(Aircraft)))));
        const bool burst=full && !c.browsingMap && wall && wall->mapType==Aircraft;
        // A cached narrow snapshot can be empty. Permit one wider search
        // on entering the map, still subject to the burst gap and ledger.
        bool widen=full && visible && air.matches(center) && !regionalRequest && air.feed.ok &&
                   air.feed.mapPlanes.size()<FlightGrid::limit &&
                   now>=air.blockedUntil && now+FlightGrid::interval>=air.refreshAt+FlightGrid::burst;
        const bool manualAir=c.browsingMap && visible;
        if(!manualAir)mapAirCheck=false;
        else if(!mapAirEnabled && !airTask.valid())mapAirCheck=true;
        bool changedArea=manualAir && (!flightSweep.matches(c) || mapAirCheck) &&
                          now>=air.blockedUntil &&
                         now+FlightGrid::interval>=air.refreshAt+FlightGrid::areaPoll;
        bool periodicAir=manualAir && air.feed.ok && now>=air.blockedUntil &&
                         now+FlightGrid::interval>=air.refreshAt+FlightGrid::windowPoll;
        mapAirEnabled=manualAir;
        if(!airTask.valid() && now>=nextFlight && (changedArea || periodicAir || widen || air.due(now,visible,burst))){
            auto wait=flightAllowance(budget,utc);
            nextFlight=now+wait*1000;
            if(!wait){
                // Keep the last complete feed at its original coordinates
                // until its replacement is ready. The map reprojects it.
                mapAirCheck=false;
                // Keep the density slider independent from the search
                // radius when a wide view needs the full regional query.
                int requestedDensity=manualAir && localNewsMiles(c)>250?maxDensity:c.windowDensity;
                int reach=FlightGrid::regionalReach(requestedDensity);
                airPlace=flightSweep.next(c,Aircraft,reach);
                regionalRequest=c.browsingMap || (full && air.feed.mapPlanes.size()<=FlightGrid::contextLimit);
                airTask=std::async(std::launch::async,fetchMapAircraft,airPlace,regionalRequest,
                                         c.browsingMap?requestedDensity:0);
            }
        }
        auto& sea=model.marine;
        if(!c.browsingMap || !sea.center.valid())sea.select(center,c.hideStationary);
        else sea.select(sea.center,c.hideStationary);
        bool marineChanged=false;
        if(ready(marineTask)){
            auto result=marineTask.get();
            if(c.browsingMap && !result.ok && sea.feed.ok && sea.stamp+600>utc){
                sea.refreshAt=now+MarineGrid::interval;
                sea.blockedUntil=now+std::max(MarineGrid::mapInterval,Tick(result.retrySeconds)*1000);
            }else{
                if(c.browsingMap)sea.select(marinePlace,c.hideStationary);
                sea.accept(std::move(result),marinePlace,now);
                if(sea.center.lat==marinePlace.lat && sea.center.lon==marinePlace.lon){
                    marineChanged=true;
                }
            }
        }
        const bool showShips=c.on(Marine) && (full || board.demand[Marine] || (model.layout.shows(Marine)));
        const size_t shipLimit=c.browsingMap?maxDensity:mapFeedLimit;
        liners.update(sea,now,showShips,marineChanged,shipLimit);
        if(c.on(Marine)){
            const bool showing=showShips;
            bool changed=!vesselSweep.matches(c);
            bool windowDue=c.browsingMap && showing && now>=sea.blockedUntil && (changed || sea.feed.ok) &&
                           now+MarineGrid::interval>=sea.refreshAt+(changed?MarineGrid::areaPoll:MarineGrid::windowPoll);
            if(!marineTask.valid() && (windowDue || sea.due(now,showing,full))){
                auto span=localNewsMiles(c);
                marinePlace=vesselSweep.next(c,Marine,marineRadius(center,span));
                int reach=c.browsingMap?marineRadius(marinePlace,span):MarineGrid::radius;
                marineTask=std::async(std::launch::async,fetchMapMarine,marinePlace,shipLimit,reach);
            }
        }
        auto& sat=model.satellites;
        if(!c.browsingMap || !sat.sky.computed)sat.select(center,c.hideStarlink,c.hideNorad);
        else sat.select(sat.sky.center,c.hideStarlink,c.hideNorad);
        if(ready(satelliteTask)){
            auto result=satelliteTask.get();
            if(c.browsingMap && result.computed)sat.select(result.center,c.hideStarlink,c.hideNorad);
            if(c.browsingMap && !result.computed && sat.sky.computed && utc<sat.sky.computed+60)sat.nextAt=utc+5;
            else{
                if(c.browsingMap && !result.computed)sat.select(result.center,c.hideStarlink,c.hideNorad);
                sat.accept(std::move(result),now);
            }
        }
        const bool passData=c.on(Iss) || (c.on(HamPass) && board.demand[HamPass]) ||
            (c.on(TrainsSky) && board.demand[TrainsSky]) || (c.on(TotalSats) && board.demand[TotalSats]) ||
            (c.on(CrewStations) && board.demand[CrewStations]) ||
            (c.on(Orbitals) && board.demand[Orbitals]);
        if(c.on(Satellites)||passData){
            const bool showing=c.on(Satellites) && (full || board.demand[Satellites] || (model.layout.shows(Satellites)));
            const bool catalogDue=passData && (!sat.sky.computed || utc>=sat.sky.computed+1800);
            if((showing||catalogDue) && !satelliteTask.valid() && (utc>=sat.nextAt || utc<sat.sky.computed)){
                catalog.markerLimit=c.browsingMap?maxDensity:mapFeedLimit;
                catalog.markerArea=c.extraCapacity();
                satelliteTask=std::async(std::launch::async,&OrbitCatalog::poll,&catalog,center,orbitPath,c.hideStarlink,c.hideNorad);
            }
        }
    }
    void update(const Config& c,const wstring& resolution,Tick now,bool record){
        auto utc=utcSeconds();
        if(record)sampled=now;
        if(record && !c.browsingMap){
            current=sampler.poll(c.mask,resolution,false,c.nowPlaying);
        }
        board.update(model,c,reports,now,orbitPath,false,wall?&wall->displayed:nullptr);
        refresh(c,now,utc);
        if(c.browsingMap)model.viewUtc=utc;
        else updatePanels(c,now,utc,record);
        model.mapLaunches.clear();
        if(c.fullMap && c.launches && !launches.stale(now)){
            double reach=c.browsingMap?std::max(c.launchRadius,localNewsMiles(c)):c.launchRadius;
            for(auto& item:launches.feed.items){
                if(item.utc<utc || (c.spaceXOnly && item.provider!=L"SpaceX"))continue;
                if(distanceMiles(c.place.lat,c.place.lon,item.lat,item.lon)<=reach)model.mapLaunches.push_back(item);
                if(model.mapLaunches.size()>=size_t(c.browsingMap?maxDensity:32))break;
            }
        }
        board.transitions(model,c,now);
    }
    void updatePanels(const Config& c,Tick now,Tick utc,bool record){
        auto input=current;
        if(!c.nowPlaying)input.song={};
        input.cooling.filter(c.mask);
        if(c.wantsWeather()){
            applyWeather(input,weather.data,c,utc);
            input.weatherUnavailable=weather.failed()&&!forecastTask.valid();
        }
        address.select(c.publicIp?input.adapter:AdapterInfo{},now);
        if(ready(ipTask)){
            auto ip=ipTask.get();
            if(addressFor==address.local)address.accept(ip,now);
        }
        if(!address.local.empty() && !ipTask.valid() && now>=address.due && board.demand[Adapter]){
            addressFor=address.local;
            ipTask=std::async(std::launch::async,fetchAddress,address.local.find(L':')!=wstring::npos);
        }
        input.adapter.publicIp=address.address;
        model.update(c,std::move(input),now,record);
        bool single=model.layout.grid.capacity()==1 && !model.customBars(c);
        model.strip=launches.display(c,now,utc,single && model.layout.graph!=Count,model.layout.held,
                                     single && model.sample.song.available(),single && model.sample.cooling.available(),
                                     single && model.sample.adapter.available(),single && c.timeEnabled());
        model.showCooling=single && launches.band==LaunchTracker::Band::Cooling;
        bool music=single?launches.band==LaunchTracker::Band::Music:model.sample.song.available();
        if(music && !model.showSong)model.songSince=now;
        model.showSong=music;
        model.showTime=single && launches.band==LaunchTracker::Band::Time;
        model.showNetwork=single && launches.band==LaunchTracker::Band::Network;
        if(!single)model.arrange(c,now);
    }

    // Only the renderer accesses the model, caches and outstanding requests.
    // A reply from a previous selection can populate the cache but never the new pin.
    void registry(ManualMap& camera,MapSubject subject,Language language){
        Tick now=utcSeconds();
        if(ready(factsTask)){
            RegistryFacts result;
            try{result=factsTask.get();}catch(...){result.retry=30;}
            nextLookup=std::max(nextLookup,now+result.retry);
            if(facts.size()>=128)facts.erase(facts.begin());
            Tick expires=now+std::max(result.retry,result.fields.empty()?600u:21600u);
            facts[requestedKey]={expires,std::move(result)};
        }
        if(camera.namedPin.valid())subject.object=camera.namedPin;
        if(camera.selected.type!=subject.type)return;
        subject.language=language;
        auto key=subject.cacheKey();
        if(key.empty())return;
        key=std::to_wstring(subject.type)+L"/"+key;
        auto found=facts.find(key);
        if(found!=facts.end() && found->second.first>now){
            camera.registry=found->second.second.fields;
            camera.attribution=found->second.second.source;
        }else if(!factsTask.valid() && now>=nextLookup){
            requestedKey=key;nextLookup=now+5;
            factsTask=std::async(std::launch::async,[subject]{return objectFacts(subject);});
        }
    }
    struct Image {uint32_t* pixels;int w,h;};
    Image draw(const Config& c,Grid grid,bool full,int width,int height,bool changed,const ManualMap* camera=nullptr){
        auto now=GetTickCount64();
        bool sample=!sampled || now-sampled>=1000;
        bool redraw=changed || sample || !painted;
        if(redraw){
            auto previous=model.layout.grid;
            model.layout.grid=grid;
            if(previous.columns==grid.columns && previous.rows==grid.rows)
                model.layout.grid.stacks=previous.stacks;
            if(wall && wall->survey.windowed!=bool(camera))sample=true;
            if(!full && !c.fullMap)wall.reset();
            else if(!wall || wall->widget!=(!full && !camera) || wall->survey.windowed!=bool(camera)){
                wall=std::make_unique<SaverFrame>();
                wall->widget=!full && !camera;
                wall->survey.windowed=bool(camera);
            }
            update(c,format(L"%d × %d",width,height),now,sample);
            if(wall){
                if(camera){
                    auto& view=wall->survey;
                    auto streets=view.manual.streets,contours=view.manual.contours;
                    auto recent=view.manual.recent;
                    view.manual=*camera;
                    view.manual.recent=std::move(recent);
                    view.manual.streets=streets;view.manual.contours=contours;
                    history.refresh(model,c,view.manual,model.viewUtc);
                    if(wall->picks.selected==camera->selected || camera->namedPin.valid())
                        registry(view.manual,wall->picks.subject,c.language);
                    view.resize(width,height,0);
                    details.update(nullptr,view.manual,c,{0,0,view.mapWidth,view.mapHeight});
                }
                // The wall rearranges its atlas. Preserve the desktop's layout.
                wall->atlas.motion.live=c.animate;
                auto copy=model;
                if(!wall->render(copy,c,full||camera?width:grid.width(),full||camera?height:grid.height(),model.viewUtc,now))return {};
            }else{
                if(!desktop.resize(model.layout.grid))return {};
                desktop.motion.live=c.animate;
                desktop.collectLinks=true;
                desktop.render(model,c,nullptr,!grid.dashboard());
            }
        }else if(wall && c.fullMap){
            if(!wall->survey.animating() || (now-painted)*1000<unsigned(wall->survey.frameInterval()))return {};
            wall->survey.paint(wall->pixels,now,camera?&wall->picks:nullptr);
            wall->mapType=wall->survey.featured;
        }else{
            auto& motion=wall?wall->motion:desktop.motion;
            if(c.fullMap || (!c.animate && (wall || desktop.titles.empty())) ||
               (motion.tracks.empty() && (wall || desktop.titles.empty())) || now-painted<40)return {};
            if(wall)motion.restore(wall->pixels.data(),wall->width);
            else motion.restore(desktop.pixels,grid.width());
        }
        painted=now;
        if(wall){
            auto& view=wall->survey;
            if(wall->widget && c.fullMap && !view.moving && !FullMapView::isScene(view.featured) && view.radius>0){
                view.manual.miles=view.radius;
                details.update(nullptr,view.manual,c,{0,0,view.mapWidth,view.mapHeight});
            }
            if(!c.fullMap && c.animate)
                wall->motion.paint(wall->pixels.data(),wall->width,wall->height,now,wall->brightness);
            return {wall->pixels.data(),wall->width,wall->height};
        }
        desktop.scrollTitles(now);
        if(c.animate)desktop.motion.paint(desktop.pixels,grid.width(),grid.height(),now);
        return {desktop.pixels,grid.width(),std::max(1,desktop.grid.visibleHeight())};
    }
};
}
