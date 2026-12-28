#include "instruments.hpp"
#include <charconv>
#include <string_view>
#include <math.h>
#include <stdio.h>

// Keep the upstream port's helper functions (including fmod) private to this
// translation unit. The catalog carries its own unrestricted numeric IDs.
namespace {
namespace sgp {
#include <sgp4/SGP4.c>
}
}
#undef pi
#undef twopi
#undef deg2rad

namespace hud {
namespace {
constexpr double radians=3.14159265358979323846/180.,kmPerMile=1.609344;
constexpr size_t maxBytes=8*1024*1024;
using Field=std::string_view;
struct Orbit {
    wstring name,launch;
    unsigned id=0;
    bool knownPurpose=false;
    double epoch=0,rev=0,ecc=0,inc=0,node=0,arg=0,mean=0,drag=0;
};

template<typename T> bool number(Field field,T& n){
    if(field.empty())return false;
#ifdef __APPLE__
    // libc++ on older macOS releases has integer-only from_chars.
    if constexpr(std::is_floating_point_v<T>){
        if(field.size()>64)return false;
        char buffer[65]{};
        std::memcpy(buffer,field.data(),field.size());
        char* end=nullptr;
        n=strtod(buffer,&end);
        return end==buffer+field.size() && std::isfinite(n);
    }else
#endif
    {
        auto end=field.data()+field.size();
        auto result=std::from_chars(field.data(),end,n);
        return result.ec==std::errc() && result.ptr==end && std::isfinite(double(n));
    }
}
wstring decode(Field field){
    if(field.empty() || field.size()>128)return {};
    wchar_t out[129]{};
    int len=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,field.data(),int(field.size()),out,128);
    return wstring(out,len);
}
bool fields(Field line,std::array<Field,17>& parts){
    if(line.size()>1024)return false;
    if(!line.empty() && line.back()=='\r')line.remove_suffix(1);
    for(size_t i=0;i<parts.size();++i){
        if(line.empty())return false;
        if(line.front()=='"'){
            line.remove_prefix(1);
            size_t end=line.find('"');
            if(end==Field::npos)return false;
            parts[i]=line.substr(0,end);
            line.remove_prefix(end+1);
        }else{
            size_t end=line.find(',');
            parts[i]=line.substr(0,end);
            line.remove_prefix(parts[i].size());
        }
        if(i+1==parts.size())return line.empty();
        if(line.empty() || line.front()!=',')return false;
        line.remove_prefix(1);
    }
    return false;
}
const wchar_t* purposeOf(unsigned id,const wstring& name);
bool parse(const std::array<Field,17>& f,Orbit& o){
    if(!number(f[11],o.id) || !o.id || !number(f[3],o.rev) || o.rev<.1 || o.rev>18 ||
       !number(f[4],o.ecc) || o.ecc<0 || o.ecc>=1 || !number(f[5],o.inc) || o.inc<0 || o.inc>180 ||
       !number(f[6],o.node) || !number(f[7],o.arg) || !number(f[8],o.mean) ||
       !number(f[14],o.drag) || std::abs(o.drag)>10)return false;
    for(double angle:{o.node,o.arg,o.mean})if(angle<0 || angle>360)return false;
    auto stamp=decode(f[2]);
    if(stamp.empty())return false;
    if(stamp.back()!=L'Z')stamp+=L'Z';
    Tick seconds=parseLaunchTime(stamp);
    if(!seconds)return false;
    o.epoch=double(seconds);
    if(stamp[19]==L'.'){
        double weight=.1;
        for(size_t i=20;i+1<stamp.size();++i,weight*=.1)o.epoch+=weight*(stamp[i]-L'0');
    }
    o.name=decode(f[0]);o.launch=decode(f[1]);
    o.knownPurpose=purposeOf(o.id,o.name)!=nullptr;
    return !o.name.empty();
}

double julian(double utc){return 2440587.5+(utc-11644473600.)/86400.;}
bool propagate(const Orbit& orbit,Tick utc,double position[3],double* speed=nullptr){
    if(std::abs(double(utc)-orbit.epoch)>7*86400)return false;
    sgp::ElsetRec rec{};
    rec.whichconst=wgs72;
    rec.jdsatepoch=julian(orbit.epoch);
    rec.no_kozai=orbit.rev*(2*180*radians/1440.);
    rec.ecco=orbit.ecc;rec.bstar=orbit.drag;
    rec.inclo=orbit.inc*radians;rec.nodeo=orbit.node*radians;
    rec.argpo=orbit.arg*radians;rec.mo=orbit.mean*radians;
    if(!sgp::sgp4init('i',&rec) || rec.error)return false;
    double velocity[3]{};
    if(!sgp::sgp4(&rec,(double(utc)-orbit.epoch)/60.,position,velocity) || rec.error)return false;
    if(speed)*speed=std::hypot(velocity[0],velocity[1],velocity[2]);
    return true;
}

struct Observer {
    double sl,cl,st,ct,rho,z;
    Observer(const Place& p,Tick utc){
        double theta=sgp::gstime(julian(double(utc)))+p.lon*radians;
        sl=std::sin(p.lat*radians);cl=std::cos(p.lat*radians);
        st=std::sin(theta);ct=std::cos(theta);
        // Rotate a WGS-84 sea-level observer into the TEME frame.
        constexpr double e2=.0066943799901413165;
        double n=6378.137/std::sqrt(1-e2*sl*sl);
        rho=n*cl;z=n*(1-e2)*sl;
    }
    bool project(const double r[3],Satellite& sat) const {
        double radial=ct*r[0]+st*r[1]-rho,dz=r[2]-z;
        double east=ct*r[1]-st*r[0],north=cl*dz-sl*radial,up=cl*radial+sl*dz;
        double horizontal=std::hypot(north,east);
        double range=std::hypot(horizontal,up);
        if(!std::isfinite(range) || range<=0)return false;
        sat.miles=range/kmPerMile;
        sat.elevation=std::atan2(up,horizontal)/radians;
        sat.bearing=std::atan2(east,north)/radians;
        if(sat.bearing<0)sat.bearing+=360;
        return true;
    }
};

std::string readFile(const wstring& path,size_t limit){
    FILE* f=_wfopen(path.c_str(),L"rb");
    if(!f)return {};
    std::string data;
    if(!fseek(f,0,SEEK_END)){
        long length=ftell(f);
        if(length>0 && size_t(length)<=limit && !fseek(f,0,SEEK_SET)){
            data.resize(size_t(length));
            if(fread(data.data(),1,data.size(),f)!=data.size())data.clear();
        }
    }
    fclose(f);
    return data;
}
bool writeFile(const wstring& path,const std::string& data){
#ifdef __APPLE__
    return mac::writeFile(path,data);
#else
    auto temp=path+format(L".%lu.tmp",GetCurrentProcessId());
    FILE* f=_wfopen(temp.c_str(),L"wb");
    if(!f)return false;
    auto written=fwrite(data.data(),1,data.size(),f);
    if(!fclose(f) && written==data.size() && MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))return true;
    DeleteFileW(temp.c_str());
    return false;
#endif
}
}

// A tiny immutable snapshot can be used from the UI while the worker
// refreshes its catalog. Only track one core module per station.
struct CrewOrbits {vector<Orbit> entries;};

// TEME to WGS-84, shared by the follow camera and the regional map.
static bool groundPoint(const Orbit& orbit,Tick t,Place& p,double* speed=nullptr,double* altitude=nullptr){
    constexpr double e2=.0066943799901413165;
    double r[3];
    if(!propagate(orbit,t,r,speed))return false;
    double xy=std::hypot(r[0],r[1]),lat=std::atan2(r[2],xy*(1-e2)),radius=0;
    for(int i=0;i<5;++i){
        double s=std::sin(lat);
        radius=6378.137/std::sqrt(1-e2*s*s);
        lat=std::atan2(r[2]+e2*radius*s,xy);
    }
    p.lat=lat/radians;
    p.lon=std::remainder((std::atan2(r[1],r[0])-sgp::gstime(julian(double(t))))/radians,360.);
    if(altitude)*altitude=xy/std::cos(lat)-radius;
    return std::isfinite(p.lat) && std::isfinite(p.lon);
}

// Project an entire revolution in the map's own coordinates. The short
// local trace on a station card has a different origin and cannot be reused.
vector<StationPass> stationPasses(const SatelliteSky& sky,const Place& city,Tick utc,bool paths){
    vector<StationPass> result;
    if(!sky.crew || !city.valid() || !sky.computed || utc<sky.computed || utc-sky.computed>3600)return result;
    auto offset=[&](const Place& p){
        double d=distanceMiles(city.lat,city.lon,p.lat,p.lon);
        double a=bearingTo(city,p.lat,p.lon)*radians;
        return Satellite::Offset{d*std::sin(a),d*std::cos(a)};
    };
    for(const auto& orbit:sky.crew->entries){
        Place p,next;double speed=0,alt=0;
        if(!groundPoint(orbit,utc,p,&speed,&alt) || !(alt>0) ||
           !groundPoint(orbit,utc+Satellite::horizon,next))continue;
        StationPass pass;
        auto& a=pass.contact;
        a.name=orbit.id==25544?L"ISS":L"TIANGONG";
        a.trackId=orbit.id;a.utc=utc;a.lat=p.lat;a.lon=p.lon;
        a.miles=distanceMiles(city.lat,city.lon,p.lat,p.lon);
        a.bearing=bearingTo(city,p.lat,p.lon);
        int heading=int(std::round(bearingTo(p,next.lat,next.lon))+360)%360;
        a.fields={{L"ALTITUDE",format(L"%.1f",alt),L"km"},{L"SPEED",format(L"%.2f",speed),L"km/s"},
                  {L"TRACK",format(L"%03d",heading),L"°"},{L"PERIOD",format(L"%.1f",1440/orbit.rev),L"min"}};
        pass.ahead=offset(next);
        if(paths){
            constexpr int half=96;
            pass.path.reserve(2*half+1);
            for(int i=-half;i<=half;++i){
                auto dt=Tick(std::lround(std::abs(i)*43200./(half*orbit.rev)));
                Place q;
                if(!groundPoint(orbit,i<0?utc-dt:utc+dt,q)){pass.path.clear();break;}
                pass.path.push_back(offset(q));
            }
        }
        result.push_back(std::move(pass));
    }
    return result;
}

Instrument followStation(const SatelliteSky& sky,Tick utc){
    if(!sky.crew || !sky.computed || utc<sky.computed || utc-sky.computed>3600)return {};
    const auto& entries=sky.crew->entries;
    for(size_t n=0;n<entries.size();++n){
        const auto& orbit=entries[(utc/15+n)%entries.size()];
        StationView data;
        data.id=orbit.id;
        data.center.name=orbit.id==25544?L"ISS":L"TIANGONG";
        auto project=[&](Tick t,Place& p,double* speed=nullptr){
            return groundPoint(orbit,t,p,speed,speed?&data.altitudeKm:nullptr);
        };
        auto& p=data.center;
        if(!project(utc,p,&data.speedKmS)||!p.valid()||!(data.altitudeKm>0))continue;
        bool valid=true;
        constexpr int mid=std::tuple_size<decltype(data.track)>::value/2;
        for(int i=-mid;i<=mid;++i)if(i){
            Place q;
            if(!project(i<0?utc-18*(-i):utc+18*i,q)){valid=false;break;}
            auto distance=distanceMiles(p.lat,p.lon,q.lat,q.lon),bearing=bearingTo(p,q.lat,q.lon)*radians;
            data.track[mid+i]={float(distance*std::sin(bearing)),float(distance*std::cos(bearing))};
        }
        if(!valid)continue;
        Instrument v;
        v.kind=Instrument::StationTrack;v.stamp=utc;v.headline=p.name;
        v.caption=format(L"%.2f°%lc",std::abs(p.lat),p.lat<0?L'S':L'N');
        v.legend=format(L"%.2f°%lc",std::abs(p.lon),p.lon<0?L'W':L'E');
        const auto& next=data.track[mid+1];
        int heading=int(std::round(std::atan2(next.east,next.north)/radians)+360)%360;
        v.add(L"ALTITUDE",format(L"%.1f",data.altitudeKm),L"km");
        v.add(L"SPEED",format(L"%.2f",data.speedKmS),L"km/s");
        v.add(L"TRACK",format(L"%03d",heading),L"°");
        v.add(L"PERIOD",format(L"%.1f",1440/orbit.rev),L"min");
        v.station=std::make_shared<StationView>(std::move(data));
        return v;
    }
    return {};
}

struct OrbitCatalog::Impl {
    vector<Orbit> catalog;
    std::shared_ptr<const CrewOrbits> crew;
    vector<size_t> nearby;
    Place observer;
    Tick scanned=0,fetched=0,retry=0;
    bool loaded=false,hideStarlink=false,hideNorad=false;
    std::string (*fetch)()=nullptr;
};
OrbitCatalog::OrbitCatalog(std::string (*fetch)()):impl(new Impl){impl->fetch=fetch;}
OrbitCatalog::~OrbitCatalog()=default;

size_t OrbitCatalog::load(const std::string& csv){
    if(csv.empty() || csv.size()>maxBytes)return 0;
    Field input(csv);
    vector<Orbit> parsed;
    std::array<Field,17> row;
    bool header=true;
    while(!input.empty()){
        size_t end=input.find('\n');
        auto line=input.substr(0,end);
        input.remove_prefix(line.size()+(end!=Field::npos));
        if(header){
            if(!fields(line,row) || row[0]!="OBJECT_NAME" || row[2]!="EPOCH" ||
               row[3]!="MEAN_MOTION" || row[11]!="NORAD_CAT_ID" || row[14]!="BSTAR")return 0;
            header=false;
        }else if(fields(line,row)){
            Orbit o;
            if(parse(row,o))parsed.push_back(std::move(o));
        }
    }
    if(parsed.empty())return 0;
    auto crew=std::make_shared<CrewOrbits>();
    for(unsigned id:{25544u,48274u}){
        auto it=std::find_if(parsed.begin(),parsed.end(),[=](const Orbit& o){return o.id==id;});
        if(it!=parsed.end())crew->entries.push_back(*it);
    }
    impl->crew=std::move(crew);
    impl->catalog=std::move(parsed);
    impl->scanned=0;
    return impl->catalog.size();
}

SatelliteSky OrbitCatalog::predict(const Place& place,Tick utc,bool hideStarlink,bool hideNorad){
    auto& a=*impl;
    SatelliteSky sky{place,{},0,false,hideStarlink,hideNorad};
    if(!place.valid() || a.catalog.empty())return sky;
    sky.crew=a.crew;
    Observer viewer(place,utc);
    vector<size_t> selected;
    vector<std::pair<size_t,Satellite>> visible;
    const auto capacity=std::clamp<size_t>(markerLimit,mapFeedLimit,maxDensity);
    selected.reserve(capacity+1);
    bool scan=!a.scanned || a.hideStarlink!=hideStarlink || a.hideNorad!=hideNorad || utc<a.scanned || utc-a.scanned>=60 ||
              a.observer.lat!=place.lat || a.observer.lon!=place.lon;
    auto consider=[&](size_t index){
        const auto& orbit=a.catalog[index];
        if((hideStarlink && orbit.name.rfind(L"STARLINK",0)==0) || (hideNorad && !orbit.knownPurpose)){
            if(std::abs(double(utc)-orbit.epoch)<=7*86400)sky.computed=utc;
            return;
        }
        double r[3]{};
        Satellite item;
        if(!propagate(orbit,utc,r) || !viewer.project(r,item))return;
        // Keep a generous margin around nearby objects, including those
        // just below the horizon. Recheck the entire catalog every minute.
        if(scan && (item.miles<1800 || (markerArea.limit && item.elevation>=-6)))a.nearby.push_back(index);
        sky.computed=utc;
        if(item.elevation<=0)return;
        if(markerArea.limit){
            item.id=orbit.id;
            visible.emplace_back(index,std::move(item));return;
        }
        auto& items=sky.mapObjects;
        if(items.size()==capacity && item.miles>=items.back().miles)return;
        if(std::any_of(items.begin(),items.end(),[&](auto& other){return other.id==orbit.id;}))return;
        item.name=orbit.name;item.id=orbit.id;
        auto found=std::lower_bound(items.begin(),items.end(),item.miles,
                    [](const Satellite& x,double distance){return x.miles<distance;});
        selected.insert(selected.begin()+(found-items.begin()),index);
        items.insert(found,std::move(item));
        if(items.size()>capacity){items.pop_back();selected.pop_back();}
    };
    if(scan){
        a.nearby.clear();
        for(size_t i=0;i<a.catalog.size();++i)consider(i);
        a.observer=place;
        a.hideStarlink=hideStarlink;
        a.hideNorad=hideNorad;
        a.scanned=utc;
    }else for(auto i:a.nearby)consider(i);
    if(markerArea.limit){
        auto nearest=[](const auto& x,const auto& y){return x.second.miles<y.second.miles;};
        std::sort(visible.begin(),visible.end(),nearest);
        if(visible.size()>capacity){
            MapArea::spread(visible,[&](const auto& hit){
                auto& sat=hit.second;return markerArea.polar(sat.groundMiles(),sat.bearing);
            });
            visible.resize(capacity);
            std::sort(visible.begin(),visible.end(),nearest);
        }
        for(auto& hit:visible){
            selected.push_back(hit.first);
            hit.second.name=a.catalog[hit.first].name;
            sky.mapObjects.push_back(std::move(hit.second));
        }
    }
    // Only propagate the retained markers a second time. This is a local
    // look-ahead, with one second of overlap between five-second samples.
    Observer future(place,utc+Satellite::horizon);
    for(size_t i=0;i<selected.size();++i){
        double r[3];Satellite sat;
        if(!propagate(a.catalog[selected[i]],utc+Satellite::horizon,r) || !future.project(r,sat))continue;
        double d=sat.groundMiles(),az=sat.bearing*radians;
        sky.mapObjects[i].ahead=Satellite::Offset{d*std::sin(az),d*std::cos(az)};
    }
    const auto& all=sky.mapObjects;
    sky.objects.assign(all.begin(),all.begin()+std::min(mapHighlightLimit,all.size()));
    if(sky.objects.size()<mapHighlightLimit || sky.objects.back().miles>1000){
        a.scanned=0;
        if(!scan)return predict(place,utc,hideStarlink,hideNorad);
    }
    return sky;
}

// Pass forecasts share the same orbital elements as the satellite grid.
// A pass is optically plausible only in twilight/darkness with the spacecraft sunlit.
void OrbitCatalog::passes(const Place& p,Tick utc,PassData& data){
    auto& out=data.series;
    auto sunlit=[](Tick t,const double* r,const Observer& viewer){
        double d=julian(double(t))-2451545.;
        double anomaly=(357.529+.98560028*d)*radians;
        double l=(280.459+.98564736*d+1.915*sin(anomaly)+.020*sin(2*anomaly))*radians;
        double x=cos(l),y=sin(l)*cos(23.439*radians),z=sin(l)*sin(23.439*radians);
        double proj=x*r[0]+y*r[1]+z*r[2];
        double altitude=(x*viewer.ct+y*viewer.st)*viewer.cl+z*viewer.sl;
        return altitude<sin(-6*radians) && (proj>0 || r[0]*r[0]+r[1]*r[1]+r[2]*r[2]-proj*proj>6378.*6378.);
    };
    struct Pass {Tick start=0,end=0;double peak=0,az=0;};
    auto pass=[&](const Orbit& o,Tick from,int hours,bool visible){
        Pass a;
        for(Tick t=from;t<from+hours*3600;t+=a.start?10:30){
            Observer viewer(p,t);
            Satellite v;double r[3]{};
            if(!propagate(o,t,r))break;
            if(viewer.project(r,v) && v.elevation>=10 && (!visible || sunlit(t,r,viewer))){
                if(!a.start){a.start=t;a.az=v.bearing;}
                a.end=t;a.peak=std::max(a.peak,v.elevation);
            }else if(a.start){
                if(a.end-a.start>=30)return a;
                a={};
            }
        }
        return a;
    };
    auto record=[](const Pass& a,const wstring& name){
        Contact v;v.name=name;v.utc=a.start;v.subtitleAt=a.start;v.withDate=true;
        v.fields={{L"MAX ELEV",format(L"%.0f°",a.peak),L""},{L"AZIMUTH",format(L"%03d°",int(a.az+.5)%360),L""},
                  {L"DURATION",format(L"%llu:%02llu",(a.end-a.start)/60,(a.end-a.start)%60),L""}};
        return v;
    };
    Observer observer(p,utc);
    unsigned all=0,over=0,star=0;
    std::map<wstring,vector<const Orbit*>,std::greater<wstring>> groups;
    for(auto& o:impl->catalog){
        double r[3]{};
        Satellite v;
        if(!propagate(o,utc,r) || !observer.project(r,v))continue;
        all++;
        bool constellation=o.name.rfind(L"STARLINK",0)==0;
        if(v.elevation>0){over++;if(constellation)star++;}
        if(constellation && o.rev>15.48 && o.launch.size()>=8)
            groups[o.launch.substr(0,8)].push_back(&o);
        if(o.id==25544){
            Tick start=utc;
            for(int i=0;i<3;i++){
                auto a=pass(o,start,i?36:144,true);
                if(!a.start)break;
                out[Iss].points.push_back(record(a,L"ISS / VISIBLE"));
                start=a.end+1200;
            }
        }
        struct Link {unsigned id;const wchar_t* name;const wchar_t* up;const wchar_t* down;};
        static const Link links[]={{27607,L"SO-50",L"145.850",L"436.795"},{43017,L"AO-91",L"435.250",L"145.960"},
            {25544,L"ISS / FM",L"145.990",L"437.800"}};
        for(auto& link:links)if(o.id==link.id){
            auto a=pass(o,utc,24,false);if(a.start==utc)a=pass(o,a.end+1200,24,false);
            if(!a.start)continue;
            auto item=record(a,link.name);
            item.fields.resize(1);
            item.fields.push_back({L"UP / MHz",link.up,L""});
            item.fields.push_back({L"DOWN / MHz",link.down,L""});
            out[HamPass].points.push_back(item);
        }
    }
    if(!all)return;
    auto& count=out[TotalSats];count.headline=std::to_wstring(over);count.caption=L"HORIZON";count.stamp=utc;
    count.add(L"PROPAGATED",std::to_wstring(all));count.add(L"STARLINK",std::to_wstring(star));count.add(L"OTHER",std::to_wstring(over-star));
    int scanned=0;
    for(const auto& [launch,list]:groups){
        if(list.size()<4)continue;
        if(++scanned>4)break;
        // Require four members from one deployment to cross the same sky sector together.
        auto cursor=utc;
        for(int attempt=0;attempt<4 && cursor<utc+48*3600;attempt++){
            auto a=pass(*list.front(),cursor,24,false);
            if(!a.start || a.start>utc+48*3600)break;
            cursor=a.end+1200;
            if(a.start<=utc)continue;
            unsigned nearby=0;
            for(auto o:list){
                auto b=pass(*o,a.start>utc+90?a.start-90:utc,1,false);
                if(b.start && b.start<=a.start+90 && std::abs(std::remainder(b.az-a.az,360.))<20)nearby++;
            }
            if(nearby<4)continue;
            auto item=record(a,launch);
            item.fields.back()={L"GROUP",std::to_wstring(nearby),L"SAT"};
            out[TrainsSky].points.push_back(item);
            break;
        }
    }
    for(auto id:{Iss,HamPass,TrainsSky}){
        auto& card=out[id];card.kind=Instrument::Table;
        std::sort(card.points.begin(),card.points.end(),[](auto& a,auto& b){return a.utc<b.utc;});
        if(!card.points.empty()){
            card.deadline=card.points.front().utc;card.caption=L"NEXT PASS";card.showZone=true;
        }
    }
}

SatelliteSky OrbitCatalog::poll(const Place& place,const wstring& path,bool hideStarlink,bool hideNorad){
    auto& a=*impl;
    auto utc=utcSeconds();
    const auto retryPath=path+L".retry";
    if(!a.loaded && !path.empty()){
        a.loaded=true;
#ifdef __APPLE__
        struct stat attrs{};
        if(!stat(mac::path(path).c_str(),&attrs)){
            Tick stamp=unixBase+attrs.st_mtime;
#else
        WIN32_FILE_ATTRIBUTE_DATA attrs{};
        if(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&attrs)){
            const auto& ft=attrs.ftLastWriteTime;
            Tick stamp=((Tick(ft.dwHighDateTime)<<32)|ft.dwLowDateTime)/10000000;
#endif
            if(stamp<=utc && utc-stamp<=expiry && load(readFile(path,maxBytes))){
                a.fetched=stamp;
                a.retry=stamp+interval;
            }
        }
        Tick retry=0;
        if(number(readFile(retryPath,32),retry) && retry<=utc+86400)a.retry=std::max(a.retry,retry);
    }
    if(utc>=a.retry){
        // Back off across restarts too. CelesTrak asks clients to avoid
        // repeated requests after an error or an interrupted download.
        a.retry=utc+86400;
        if(!path.empty())writeFile(retryPath,std::to_string(a.retry));
        auto csv=a.fetch();
        if(load(csv)){
            a.fetched=utc=utcSeconds();
            a.retry=utc+interval;
            if(!path.empty()){
                writeFile(path,csv);
                writeFile(retryPath,std::to_string(a.retry));
            }
        }
    }
    if(!a.fetched || utc>a.fetched+expiry)return {place,{},0,false,hideStarlink,hideNorad};
    auto sky=predict(place,utc,hideStarlink,hideNorad);
    sky.cached=utc>=a.fetched+interval;
    return sky;
}

namespace {
const wchar_t* purposeOf(unsigned id,const wstring& name){
    if(id==25544)return L"RESEARCH LAB";
    if(id==20580)return L"TELESCOPE";
    if(name.rfind(L"STARLINK-",0)==0 && name.find(L" [DTC]")!=wstring::npos)return L"DIRECT TO CELL";
    auto starts=[&](const wchar_t* family){return name.rfind(family,0)==0;};
    if(starts(L"STARLINK-") || starts(L"ONEWEB-") || starts(L"KUIPER-") ||
       starts(L"QIANFAN-") || starts(L"HULIANWANG DIGUI-"))return L"BROADBAND";
    if(starts(L"NAVSTAR ") || starts(L"GPS ") || starts(L"BEIDOU-") ||
       name.find(L"[GLONASS")!=wstring::npos)return L"NAVIGATION";
    if(starts(L"FLOCK ") || starts(L"LANDSAT ") || starts(L"ICEYE-") ||
       starts(L"SENTINEL-2") || name==L"EOS-08" || name==L"FORMOSAT-5")return L"EARTH IMAGING";
    if(starts(L"IRIDIUM "))return L"COMMUNICATIONS";
    if(starts(L"LEMUR-"))return L"CUBESAT";
    return nullptr;
}

}
const wchar_t* Satellite::purpose() const {return purposeOf(id,name);}

void SatelliteGrid::select(const Place& p,bool hideStarlink,bool hideNorad){
    if(sky.hideStarlink!=hideStarlink || sky.hideNorad!=hideNorad ||
       p.lat!=sky.center.lat || p.lon!=sky.center.lon || p.valid()!=sky.center.valid()){
        sky={p,{},0,false,hideStarlink,hideNorad};
        index=0;
        nextAt=rotateAt=0;
    }
}

void SatelliteGrid::accept(SatelliteSky result,Tick now){
    if(result.hideStarlink!=sky.hideStarlink || result.hideNorad!=sky.hideNorad ||
       result.center.lat!=sky.center.lat || result.center.lon!=sky.center.lon)return;
    unsigned selected=index<sky.objects.size()?sky.objects[index].id:0;
    sky=std::move(result);
    if(index>=sky.objects.size())index=0;
    for(size_t i=0;i<sky.objects.size();++i)if(sky.objects[i].id==selected)index=i;
    nextAt=sky.computed?sky.computed+5:utcSeconds()+60;
    if(!rotateAt || !selected)rotateAt=now+3000;
}

void SatelliteGrid::advance(Tick now){
    if(!sky.objects.empty() && now>=rotateAt){
        index=(index+1)%sky.objects.size();
        rotateAt=now+3000;
    }
}

const wchar_t* SatelliteGrid::status(Tick utc) const {
    if(!sky.computed && nextAt)return L"Orbits unavailable";
    if(!sky.computed || utc<sky.computed || utc-sky.computed>30)return L"Updating orbits…";
    if(sky.objects.empty())return sky.hideNorad||sky.hideStarlink?L"No matching satellites":L"No satellites above horizon";
    return nullptr;
}
} // namespace hud
