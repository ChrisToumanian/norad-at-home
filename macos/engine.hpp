#pragma once
#include "screensaver.hpp"
#include "instruments.hpp"

// The serial renderer owns all mutable data. Only a finished image crosses
// to the AppKit thread, so a slow feed cannot block the menu or input.
namespace hud {
// Unavailable host sensors never occupy a slot or create an empty poll.
inline bool macSupported(Metric id){
    switch(id){
        case Gpu:case Temperatures:case Fans:case MusicBar:case DiskIO:
        case Latency:case Spectrum:case PlugPower:return false;
        default:return true;
    }
}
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

        // Reserve a token before every request, including faster map updates.
        auto& air=model.air;
        air.select(c.place,c.governmentAircraftOnly);
        if(ready(airTask)){
            auto result=airTask.get();
            if(result.retrySeconds)flightAllowance(budget,utc,result.retrySeconds);
            air.accept(std::move(result),airPlace,now);
        }
        bool burst=c.fullMap && wall && wall->mapType==Aircraft;
        if(!airTask.valid() && now>=nextFlight && air.due(now,wants(Aircraft),burst)){
            auto wait=flightAllowance(budget,utc);
            nextFlight=now+wait*1000;
            if(!wait){
                airPlace=c.place;
                airTask=std::async(std::launch::async,fetchAircraft,c.place,c.fullMap);
            }
        }
        auto& sea=model.marine;
        sea.select(c.place,c.hideStationary);
        bool received=ready(marineTask);
        if(received)sea.accept(marineTask.get(),marinePlace,now);
        liners.update(sea,now,wants(Marine),received && marinePlace.lat==sea.center.lat && marinePlace.lon==sea.center.lon,mapFeedLimit);
        if(!marineTask.valid() && sea.due(now,wants(Marine),c.fullMap)){
            marinePlace=c.place;
            marineTask=std::async(std::launch::async,fetchMarine,c.place);
        }
        auto& sat=model.satellites;
        sat.select(c.place,c.hideStarlink,c.hideNorad);
        if(ready(satelliteTask))sat.accept(satelliteTask.get(),now);
        bool pass=c.on(Iss)||wants(HamPass)||wants(TrainsSky)||wants(TotalSats)||wants(CrewStations)||wants(Orbitals);
        bool due=pass && (!sat.sky.computed||utc>=sat.sky.computed+1800);
        if((wants(Satellites)||due) && !satelliteTask.valid() && (utc>=sat.nextAt || utc<sat.sky.computed))
            satelliteTask=std::async(std::launch::async,&OrbitCatalog::poll,&catalog,c.place,orbitPath,c.hideStarlink,c.hideNorad);
    }
    void update(const Config& c,const wstring& resolution,Tick now,bool record){
        auto utc=utcSeconds();
        if(record){
            current=sampler.poll(c.mask,resolution);
            sampled=now;
        }
        board.update(model,c,reports,now,orbitPath,false,wall?&wall->displayed:nullptr);
        refresh(c,now,utc);
        auto input=current;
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
                                     false,false,single && model.sample.adapter.available(),single && c.timeEnabled());
        model.showTime=single && launches.band==LaunchTracker::Band::Time;
        model.showNetwork=single && launches.band==LaunchTracker::Band::Network;
        if(!single)model.arrange(c,now);
        model.mapLaunches.clear();
        if(c.fullMap && c.launches && !launches.stale(now)){
            for(auto& item:launches.feed.items){
                if(item.utc<utc || (c.spaceXOnly && item.provider!=L"SpaceX"))continue;
                if(distanceMiles(c.place.lat,c.place.lon,item.lat,item.lon)<=c.launchRadius)
                    model.mapLaunches.push_back(item);
                if(model.mapLaunches.size()>=32)break;
            }
        }
        board.transitions(model,c,now);
    }

    struct Image {uint32_t* pixels;int w,h;};
    Image draw(const Config& c,Grid grid,bool full,int width,int height,bool changed){
        auto now=GetTickCount64();
        bool sample=!sampled || now-sampled>=1000;
        bool redraw=changed || sample || !painted;
        if(redraw){
            auto previous=model.layout.grid;
            model.layout.grid=grid;
            if(previous.columns==grid.columns && previous.rows==grid.rows)
                model.layout.grid.stacks=previous.stacks;
            if(!full && !c.fullMap)wall.reset();
            else if(!wall || wall->widget==full){
                wall=std::make_unique<SaverFrame>();
                wall->widget=!full;
            }
            update(c,format(L"%d × %d",width,height),now,sample||changed);
            if(wall){
                // The wall rearranges its atlas. Preserve the desktop's layout.
                wall->atlas.motion.live=c.animate;
                auto copy=model;
                if(!wall->render(copy,c,full?width:grid.width(),full?height:grid.height(),model.viewUtc,now))return {};
            }else{
                if(!desktop.resize(model.layout.grid))return {};
                desktop.motion.live=c.animate;
                desktop.render(model,c);
            }
        }else if(wall && c.fullMap){
            if(!wall->survey.animating() || (now-painted)*1000<unsigned(wall->survey.frameInterval()))return {};
            wall->survey.paint(wall->pixels,now);
            wall->mapType=wall->survey.featured;
        }else{
            auto& motion=wall?wall->motion:desktop.motion;
            if(c.fullMap || !c.animate || motion.tracks.empty() || now-painted<40)return {};
            if(wall)motion.restore(wall->pixels.data(),wall->width);
            else motion.restore(desktop.pixels,grid.width());
        }
        painted=now;
        if(wall){
            if(!c.fullMap && c.animate)
                wall->motion.paint(wall->pixels.data(),wall->width,wall->height,now,wall->brightness);
            return {wall->pixels.data(),wall->width,wall->height};
        }
        if(c.animate)desktop.motion.paint(desktop.pixels,grid.width(),grid.height(),now);
        return {desktop.pixels,grid.width(),std::max(1,desktop.grid.visibleHeight())};
    }
};
}
