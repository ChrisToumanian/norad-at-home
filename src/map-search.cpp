#include "map-search.hpp"

namespace hud::search {
wstring fold(const wstring& value){
    // Callsigns often vary in spacing or punctuation. Decompose accents
    // before comparing so "Sao Paulo" also matches "SÃO PAULO".
    wstring s=value;
    if(std::any_of(s.begin(),s.end(),[](wchar_t ch){return ch>=128;})){
        int n=FoldStringW(MAP_COMPOSITE,s.data(),int(s.size()),nullptr,0);
        if(n>0){
            wstring decomposed(n,0);
            if(FoldStringW(MAP_COMPOSITE,s.data(),int(s.size()),decomposed.data(),n))s=std::move(decomposed);
        }
    }
    CharUpperBuffW(s.data(),DWORD(s.size()));
    s.erase(std::remove_if(s.begin(),s.end(),[](wchar_t ch){
        if(ch<128)return !(ch>=L'A' && ch<=L'Z') && !(ch>=L'0' && ch<=L'9');
        return (ch>=0x300 && ch<=0x36f) || ch==0xb7 || ch==0x2014 || ch==0x2019;
    }),s.end());
    return s;
}
namespace {
constexpr size_t maxHits=60;
int score(const wstring& key,const wstring& q){
    auto i=key.find(q);
    return i==wstring::npos?100:i?6:key.size()==q.size()?0:3;
}
// Keep the same priority when trimming the atlas and when merging late
// results, so a long list of places cannot displace a matching object.
int group(Kind kind){
    if(kind==Report || kind==Catalog || kind==Park)return 0;
    return kind==City?1:2;
}
bool before(const Result& a,const Result& b){
    if(group(a.kind)!=group(b.kind))return group(a.kind)<group(b.kind);
    if(a.rank!=b.rank)return a.rank<b.rank;
    if((a.kind==Catalog)!=(b.kind==Catalog))return b.kind==Catalog;
    return a.miles!=b.miles?a.miles<b.miles:a.place.name<b.place.name;
}
bool same(const Result& a,const Result& b){
    if(a.key.type!=Count || b.key.type!=Count)return a.key==b.key;
    return a.kind==b.kind && std::abs(a.place.lat-b.place.lat)<.02 &&
        distanceMiles(a.place.lat,a.place.lon,b.place.lat,b.place.lon)<1. && fold(a.place.name)==fold(b.place.name);
}
}
void combine(Results& matches,Results more){
    for(auto& item:more){
        if(matches.size()>=maxHits && !before(item,matches.back()))continue;
        if(std::any_of(matches.begin(),matches.end(),[&](const auto& r){return same(r,item);}))continue;
        auto at=std::upper_bound(matches.begin(),matches.end(),item,before);
        matches.insert(at,std::move(item));
        if(matches.size()>maxHits)matches.pop_back();
    }
}
Results localPlaces(const Atlas& atlas,const Place& origin,const wstring& query){
    auto q=fold(query);
    if(q.empty())return {};
    struct Match {int score;double miles;const Label* label;};
    vector<Match> hits;
    for(auto& label:atlas){
        int n=score(label.folded,q);
        if(n==100)continue;
        auto& p=label.place;
        if(label.kind==Airport && n==3 && fold(p.name)==q)n=0;
        hits.push_back({n,distanceMiles(origin.lat,origin.lon,p.lat,p.lon),&label});
    }
    // Sort only the best few dozen. A single letter can match most cities.
    auto end=hits.begin()+std::min(hits.size(),maxHits*2);
    std::partial_sort(hits.begin(),end,hits.end(),[](const Match& a,const Match& b){
        if(group(a.label->kind)!=group(b.label->kind))return group(a.label->kind)<group(b.label->kind);
        if(a.score!=b.score)return a.score<b.score;
        if(a.miles>250 && b.miles>250){
            unsigned ar=a.label->kind==City?a.label->rank:0,br=b.label->kind==City?b.label->rank:0;
            if(ar!=br)return ar>br;
        }
        return a.miles<b.miles;
    });
    Results out;
    for(auto it=hits.begin();it!=end && out.size()<maxHits;++it){
        auto& label=*it->label;
        Result r{label.place,label.kind};
        r.rank=it->score;r.miles=it->miles;
        if(label.kind==Park){
            auto p=std::make_shared<Contact>();
            p->name=r.place.name;p->subtitle=r.place.region;p->incidentId=label.parkId;
            p->lat=r.place.lat;p->lon=r.place.lon;
            r.report=std::move(p);r.key.type=Parks;r.key.name=label.parkId;
        }
        if(std::none_of(out.begin(),out.end(),[&](const Result& v){return same(v,r);}))out.push_back(std::move(r));
    }
    std::stable_sort(out.begin(),out.end(),before);
    return out;
}
void History::refresh(const Model& model,const Config& config,ManualMap& manual,Tick utc){
    auto train=model.instruments.find(Rail);
    Tick nextRail=train==model.instruments.end()?0:train->second.stamp;
    const auto& fleet=model.marine.feed;
    size_t count=fleet.mapShips.size()+fleet.distantLiners.size();
    ReadingSet layers;
    for(auto id:{Aircraft,Marine,Rail})layers[id]=config.on(id);
    bool filter=government!=config.governmentAircraftOnly || moving!=config.hideStationary;
    if(!filter && enabled==layers && air==model.air.stamp && sea==model.marine.stamp &&
       ships==count && rail==nextRail && utc<prune)return;
    if(filter)saved.clear();
    enabled=layers;air=model.air.stamp;sea=model.marine.stamp;rail=nextRail;
    government=config.governmentAircraftOnly;moving=config.hideStationary;ships=count;
    prune=utc+60;
    Config vehicles=config;
    // Keep the latest fix even when its emergency clears. Filtering this
    // cache on ingestion could bring back a previous emergency squawk.
    vehicles.alertsOnly=false;
    vehicles.setAllReadings(false);
    for(auto id:{Aircraft,Marine,Rail})vehicles.setReading(id,layers[id]);
    FullMapView view;view.windowed=true;
    if(layers.any())view.collect(model,vehicles,utc,GetTickCount64(),true);
    std::map<Id,bool> present;
    for(auto& target:view.targets){
        auto& p=target.item;
        if(!p.trackId || !p.utc || p.utc+searchLifetime<utc || p.localOnly)continue;
        Id id{target.type,p.trackId};
        present[id]=true;
        auto& old=saved[id];
        if(old && old->utc>=p.utc)continue;
        auto ll=coordinatesAtOffset(config.place,target.east,target.north);
        p.lat=ll.first;p.lon=ll.second;p.course=target.heading;
        old=std::make_shared<Contact>(std::move(p));
    }
    vector<Id> discard;
    for(auto& [id,p]:saved)if(!layers[id.first] || p->utc+searchLifetime<utc)discard.push_back(id);
    for(auto& id:discard)saved.erase(id);
    // Bound memory even after a day spent panning over busy airports.
    constexpr size_t capacity=2048;
    vector<Id> missing;
    for(auto& [id,p]:saved)if(!present.count(id))missing.push_back(id);
    std::sort(missing.begin(),missing.end(),[&](auto a,auto b){return saved.at(a)->utc>saved.at(b)->utc;});
    while(saved.size()>capacity && !missing.empty()){saved.erase(missing.back());missing.pop_back();}
    auto snapshot=std::make_shared<vector<LastFix>>();
    for(auto id:missing)snapshot->push_back({id.first,saved.at(id)});
    manual.recent=std::move(snapshot);
}
Results reports(const Model& model,const Config& config,const wstring& query,RecentFixes recent){
    auto q=fold(query);
    Results results;
    // Reuse the map's conversions, filters and stable identifiers. Do this
    // only for a query, without building another projected image.
    FullMapView view;
    view.windowed=true;view.manual.recent=std::move(recent);
    view.collect(model,config,model.viewUtc?model.viewUtc:utcSeconds(),GetTickCount64(),true);
    for(auto& target:view.targets){
        auto& p=target.item;
        if(!config.readingOn(target.type))continue;
        int n=q.empty()?0:score(fold(p.name),q);
        if(n && !q.empty()){
            auto alias=[&](const wstring& s){
                if(!s.empty())n=std::min(n,1+score(fold(s),q));
            };
            if(q.size()>2)alias(p.subtitle);
            for(const auto* fields:{&p.fields,&p.extraFields})for(auto& f:*fields){
                if(f.title==L"ID" || f.title==L"MMSI" || f.title==L"NORAD" || f.title==L"ICAO" ||
                   f.title==L"IMO" || f.title==L"Registration" || f.title==L"Call sign" ||
                   f.title==L"MISSION" || f.title==L"VEHICLE" || f.title==L"IATA" ||
                   f.title.find(L" ID")!=wstring::npos)alias(f.value);
            }
        }
        if(n>=100)continue;
        auto [lat,lon]=coordinatesAtOffset(config.place,target.plotted.east,target.plotted.north);
        p.lat=lat;p.lon=lon;p.course=target.heading;
        // Outlines belong to the old projection. The area refresh will
        // attach the real geometry at the new center.
        p.park.reset();p.restriction.reset();p.weatherArea.reset();
        Result r{{p.name,lat,lon},Report,target.key()};
        r.miles=p.miles;r.rank=n;
        r.report=std::make_shared<Contact>(std::move(p));
        results.push_back(std::move(r));
    }
    Results best;
    combine(best,std::move(results));
    return best;
}
void center(ManualMap& manual,Place& location,const Result& hit,const MapPicks& frame){
    manual.setSelection(hit.key);
    if(hit.kind==Catalog){
        manual.catalogShip=hit.place.name;
        return; // A name alone must never place a marker at 0°, 0°.
    }
    location=hit.place;
    if(hit.key.type==Count){
        manual.namedPin=hit.place;
        return;
    }
    manual.searchReport=hit.report;
    // The displayed plane can be ahead of the feed sample by the time a
    // choice is made. Read this frame once and never bind camera to track.
    if(frame.miles<=0 || frame.plot.bottom<=frame.plot.top)return;
    for(auto& mark:frame.marks)if(mark.key==hit.key){
        double scale=2*frame.miles/(frame.plot.bottom-frame.plot.top);
        auto [lat,lon]=coordinatesAtOffset({L"map",frame.lat,frame.lon},
            (mark.x-(frame.plot.left+frame.plot.right)*.5)*scale,
            ((frame.plot.top+frame.plot.bottom)*.5-mark.y)*scale);
        location.lat=lat;location.lon=lon;break;
    }
}
Results catalog(const wstring& query,const Config& config){
    if(!config.on(Marine) || config.alertsOnly)return {};
    auto token=fold(query);
    if(token.size()<3)return {};
    static constexpr struct { unsigned mmsi; const wchar_t* name; } liners[]{
#include "cruise-names.inc"
    };
    bool numeric=token.find_first_not_of(L"0123456789")==wstring::npos;
    if(numeric && token.size()!=9)return {};
    Results out;
    for(auto& ship:liners){
        int rank=numeric?(std::to_wstring(ship.mmsi)==token?0:100):score(fold(ship.name),token);
        if(rank>=100)continue;
        Result r{{ship.name,91,0},Catalog};
        r.key.type=Marine;r.key.track=ship.mmsi;r.rank=rank;
        out.push_back(std::move(r));
    }
    std::sort(out.begin(),out.end(),before);
    return out;
}
Online lookup(const wstring& text,const Config& config){
    // Restrict online search to plausible identifiers and vessel names.
    // Never send a partial keystroke stream, arbitrary URLs or coordinates.
    if(text.size()>40)return {};
    auto token=fold(text);
    if(token.size()<3 || token.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=wstring::npos)return {};
    auto first=token.find_first_of(L"0123456789");
    bool digits=token.find_first_not_of(L"0123456789")==wstring::npos;
    if(config.on(Aircraft) && !digits && first!=wstring::npos && token.size()>=4 && token.size()<=8){
        if(token.size()==6 && token.find_first_not_of(L"0123456789ABCDEF")==wstring::npos &&
           (first==0 || token.substr(0,3).find_first_of(L"0123456789")!=wstring::npos))
            return {Aircraft,L"/v2/icao/"+token};
        if(first==1 && token[0]==L'N')return {Aircraft,L"/v2/reg/"+token};
        if(first>=2 && first<=4)return {Aircraft,L"/v2/callsign/"+token};
    }
    if(!config.on(Marine) || (digits?token.size()!=9:token.size()<4))return {};
    wstring name;
    for(auto ch:text){
        if(ch==L' ')name+=L"%20";
        else if(ch==L'\'' )name+=L"%27";
        else if((ch>=L'a' && ch<=L'z') || (ch>=L'A' && ch<=L'Z') || (ch>=L'0' && ch<=L'9') || ch==L'-')name+=ch;
        else return {};
    }
    // The same time window applies to every vessel, moving or stationary.
    // Ask for a name prefix as well as catalog IDs when there is room.
    const auto age=std::to_wstring(searchLifetime);
    const wstring filters=L"&kind=vessel&max_age="+age+L"&max_age_moving="+age;
    if(digits)return {Marine,L"/v1/vessels?mmsi="+token+filters};
    auto prefix=L"/v1/vessels?q="+name+filters;
    auto ships=catalog(text,config);
    if(ships.empty())return {Marine,prefix,{},token};
    auto batch=[&](size_t start){
        wstring ids;
        for(auto i=start;i<std::min(ships.size(),start+10);++i){
            if(!ids.empty())ids+=L",";
            ids+=std::to_wstring(ships[i].key.track);
        }
        return L"/v1/vessels?mmsi="+ids+filters;
    };
    return {Marine,batch(0),ships.size()>10?batch(10):ships.front().rank?prefix:wstring{},token};
}
Reply decode(Metric type,const string& body,Config config,Tick utc){
    if((type!=Aircraft && type!=Marine) || !config.on(type))return {};
    config.setAllReadings(false);config.setReading(type,true);
    Model model;model.viewUtc=utc;
    if(type==Aircraft){
        model.air.center=config.place;model.air.stamp=utc;
        model.air.feed=flightPositions(body,config.place);
        if(!model.air.feed.ok)return {{},0,true};
    }else{
        model.marine.center=config.place;model.marine.stamp=utc;
        model.marine.feed=vesselPositions(body,config.place,utc);
        if(!model.marine.feed.ok)return {{},0,true};
    }
    return {reports(model,config,L"")};
}
Reply fetch(Online request,Config config,const wstring& ledger){
    if(request.type==Count || !config.on(request.type))return {};
    if(request.type==Aircraft){
        if(ledger.empty())return {};
        if(auto delay=flightAllowance(ledger,utcSeconds()))return {{},unsigned(delay),false};
    }
    unsigned retry=0;
    auto start=GetTickCount64();
    auto body=requestData(request.type,request.path,retry);
    if(request.type==Aircraft && retry)flightAllowance(ledger,utcSeconds(),retry);
    auto reply=decode(request.type,body,config,utcSeconds());
    if(!request.more.empty() && !retry && !reply.failed && GetTickCount64()-start<1500){
        auto extra=requestData(request.type,request.more,retry);
        auto second=decode(request.type,extra,std::move(config),utcSeconds());
        combine(reply.results,std::move(second.results));
    }
    // Ignore renamed ships or reused MMSIs with an unrelated current name.
    if(!request.shipName.empty()){
        auto& hits=reply.results;
        for(auto& hit:hits)hit.rank=score(fold(hit.place.name),request.shipName);
        hits.erase(std::remove_if(hits.begin(),hits.end(),[](const Result& r){
            return r.rank>=100;
        }),hits.end());
        std::sort(hits.begin(),hits.end(),before);
    }
    reply.retry=retry;
    return reply;
}
}
