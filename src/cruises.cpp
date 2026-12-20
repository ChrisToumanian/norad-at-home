#include "vector-tile.hpp"
#include "instruments.hpp"
#include <set>

namespace hud {
namespace {
// Open Waters publishes a passenger layer as Mapbox vector tiles. Read
// just its identifiers and provider tags. Tile coordinates are quantized,
// so use the separate GeoJSON reports for actual positions and telemetry.
constexpr unsigned fleet[]{
#include "cruise-mmsi.inc"
};
using mvt::fields;
using mvt::varint;
struct Value {string_view text;uint64_t number=0;};
bool readLayer(string_view layer,std::set<unsigned>& ids){
    vector<string_view> keys,features;
    vector<Value> values;
    string_view name;
    bool ok=true;
    if(!fields(layer,[&](unsigned tag,uint64_t,string_view part){
        if(tag==10)name=part;
        if(tag==18 && features.size()<20000)features.push_back(part);
        if(tag==26 && keys.size()<256)keys.push_back(part);
        if(tag==34 && values.size()<150000){
            Value value;
            if(!fields(part,[&](unsigned field,uint64_t n,string_view text){
                if(field==10)value.text=text;
                if(field==32 || field==40)value.number=n;
                if(field==48 && !(n&1))value.number=n/2;
            }))ok=false;
            values.push_back(value);
        }
    }) || !ok || name!="vessels")return false;
    for(auto feature:features){
        string_view tags,source;
        uint64_t mmsi=0;
        if(!fields(feature,[&](unsigned tag,uint64_t,string_view data){if(tag==18)tags=data;}))return false;
        while(!tags.empty()){
            uint64_t key=0,value=0;
            if(!varint(tags,key) || !varint(tags,value) || key>=keys.size() || value>=values.size())return false;
            if(keys[key]=="mmsi")mmsi=values[value].number;
            if(keys[key]=="source")source=values[value].text;
        }
        if(mmsi<=999999999 && std::binary_search(std::begin(fleet),std::end(fleet),unsigned(mmsi))
           && source=="aishub")ids.insert(unsigned(mmsi));
    }
    return true;
}
bool cruiseIds(string_view tile,std::set<unsigned>& ids){
    bool loaded=false;
    return fields(tile,[&](unsigned tag,uint64_t,string_view layer){
        if(tag==26 && readLayer(layer,ids))loaded=true;
    }) && loaded;
}
} // namespace

bool cruiseMmsi(unsigned id){return std::binary_search(std::begin(fleet),std::end(fleet),id);}

MarineFeed cruiseShips(const Place& place,Tick utc,Load get){
    if(!place.valid())return {};
    constexpr auto host=L"ais.openwaters.io";
    auto failure=[](){return MarineFeed{};};
    // The four world quadrants avoid sending the observer's location. A ship
    // near a tile edge can appear more than once. Deduplicate before lookup.
    std::set<unsigned> ids;
    bool received=false;
    for(int x=0;x<2;++x)for(int y=0;y<2;++y){
        auto path=format(L"/v1/vessels/tiles/1/%d/%d?type=60-69&kind=vessel&max_age=60m&max_age_moving=60m",x,y);
        auto tile=get(host,path);
        if(tile.empty())continue;
        if(cruiseIds(tile,ids))received=true;
    }
    if(!received)return failure();
    MarineFeed report;
    auto next=ids.begin();
    // Anonymous lookups accept ten MMSIs. Leave room for the local Marine
    // traffic map in the same minute, even when the catalog grows.
    for(int batch=0;next!=ids.end() && batch<10;++batch){
        vector<unsigned> group;
        wstring path=L"/v1/vessels?mmsi=";
        while(next!=ids.end() && group.size()<10){
            if(!group.empty())path+=L",";
            path+=std::to_wstring(*next);
            group.push_back(*next++);
        }
        auto body=get(host,path+L"&type=60-69&kind=vessel&max_age=60m&max_age_moving=60m");
        auto part=parseCruiseReports(body,place,utc,group);
        if(!part.ok)break;
        report.ok=true;
        for(auto& ship:part.mapShips){ship.globalReport=true;report.include(ship,maxDensity);}
    }
    if(!ids.empty() && !report.ok)return failure();
    report.ok=true; // A valid empty survey clears old cruise reports.
    return report;
}

MarineFeed CruiseService::combined(const Place& center,Tick utc,size_t limit) const{
    MarineFeed result;
    result.ok=local.ok;
    result.retrySeconds=local.retrySeconds;
    // Choose the freshest report per MMSI before sorting and applying
    // density. A vessel entering the local box keeps its selection and trail.
    std::map<unsigned,const Vessel*> ships;
    if(global.ok)for(auto& ship:global.mapShips)
        if(ship.seen+marineLifetime>=utc)ships[ship.mmsi]=&ship;
    auto collect=[&](const vector<Vessel>& list){
        for(auto& ship:list){
            if(ship.seen && ship.seen+marineLifetime<utc)continue;
            auto& candidate=ships[ship.mmsi];
            if(!candidate || candidate->seen<=ship.seen)candidate=&ship;
        }
    };
    collect(local.mapShips);collect(local.mapMoving);
    for(const auto& [id,ship]:ships){
        Vessel v=*ship;
        if(v.globalReport)relocateReport(origin,center,v.miles,v.bearing);
        result.include(v,limit);
    }
    if(limit==maxDensity && result.mapShips.size()==limit){
        // Keep the overflow separate so a zoom can reveal a distant ship
        // without another network call or reducing the local request size.
        for(const auto& [id,ship]:ships){
            if(ship->glyph()!=Glyph::Cruise)continue;
            if(std::any_of(result.mapShips.begin(),result.mapShips.end(),
                [id](const Vessel& v){return id==v.mmsi;}))continue;
            Vessel v=*ship;
            if(v.globalReport)relocateReport(origin,center,v.miles,v.bearing);
            result.distantLiners.push_back(std::move(v));
        }
    }
    // The compact panel stays local whenever nearby vessels are available.
    // The interactive map keeps the wider sample as well.
    for(auto* list:{&result.nearest,&result.moving})if(!list->empty() && list->front().miles<=MarineGrid::radius)
        list->erase(std::remove_if(list->begin(),list->end(),[](const Vessel& v){
            return v.miles>MarineGrid::radius;
        }),list->end());
    if(!ships.empty())result.ok=true;
    return result;
}

void CruiseService::update(MarineGrid& sea,Tick now,bool showing,bool localChanged,size_t limit){
    bool changed=localChanged;
    if(localChanged){
        local=std::move(sea.feed);
        localCenter=sea.center;
    }else if(localCenter.lat!=sea.center.lat || localCenter.lon!=sea.center.lon){
        local={};localCenter=sea.center;changed=true;
    }
    if(pending.valid() && pending.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        MarineFeed response;
        try{response=pending.get();}catch(...){}
        if(response.ok){global=std::move(response);origin=requested;}
        changed=true;
    }
    if(changed && sea.center.valid()){
        sea.feed=combined(sea.center,utcSeconds(),limit);
        if(sea.index>=sea.ships().size())sea.index=0;
    }
    if(showing && sea.center.valid() && !pending.valid() && now>=next && now>=sea.blockedUntil){
        requested=sea.center;
        next=now+MarineGrid::interval;
        try{pending=std::async(std::launch::async,cruiseShips,requested,utcSeconds(),downloadFeed);}
        catch(...){}
    }
}
} // namespace hud
