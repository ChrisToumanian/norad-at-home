#include "map-search.hpp"
#include "vector-tile.hpp"
#include <cstring>
#include <picojson.h>
#include <sstream>
#ifdef __APPLE__
#include "xml.hpp"
#else
#include <objidl.h>
#include <gdiplus.h>
#include <shlwapi.h>
#include <xmllite.h>
#include <elscore.h>
#include <elssrvc.h>
#endif
#include <set>
#include <mutex>
namespace hud {
namespace {
using J=picojson::value;
using Arr=picojson::array;
const J& at(const J& o,const char* k){static const J nil;return o.is<picojson::object>()?o.get(k):nil;}
const Arr& arr(const J& j){static const Arr empty;return j.is<Arr>()?j.get<Arr>():empty;}
const J& nth(const J& a,size_t i){static const J nil;return i<arr(a).size()?arr(a)[i]:nil;}
J json(const string& body){
    J value;
    if(!body.empty() && picojson::parse(value,body).empty())return value;
    return {};
}
double val(const J& v,double fallback=NAN){
    if(v.is<double>() && std::isfinite(v.get<double>()))return v.get<double>();
    if(v.is<string>()){
        auto& s=v.get<string>();char* e;
        auto n=strtod(s.c_str(),&e);if(e!=s.c_str() && !*e && std::isfinite(n))return n;
    }
    return fallback;
}
double num(const J& o,const char* key,double fallback=NAN){return val(at(o,key),fallback);}
wstring str(const J& o,const char* key){
    auto& v=at(o,key);
    return v.is<string>()?fromBytes(v.get<string>()):wstring();
}
// Decode complete summaries and publisher URLs without cutting a UTF-8
// sequence at the small telemetry field limit used by fromBytes().
wstring reportText(const J& o,const char* key,size_t limit=1200){
    auto& v=at(o,key);
    if(!v.is<string>())return {};
    auto& s=v.get<string>();
    if(s.empty() || s.size()>65536)return {};
    wstring text(s.size(),L'\0');
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),text.data(),int(text.size()));
    text.resize(n);
    if(text.size()>limit){
        text.resize(limit);if(IS_HIGH_SURROGATE(text.back()))text.pop_back();text+=L"…";
    }
    for(auto& ch:text)if(ch<32)ch=L' ';
    return text;
}
string between(string_view body,string_view key,string_view end){
    size_t pos=body.find(key);
    if(pos==string::npos)return {};
    pos+=key.size();
    auto stop=body.find(end,pos);
    if(stop==string::npos || stop-pos>1024)return {};
    auto part=body.substr(pos,stop-pos);
    if(part.size()>=2 && part.front()=='"' && part.back()=='"')part=part.substr(1,part.size()-2);
    return string(part);
}
wstring digits(double n,int precision=0){return std::isfinite(n)?format(L"%.*f",precision,n):L"";}
Tick epoch(double n){return n>0 && n<5e9?unixBase+Tick(n):0;}
Tick iso(wstring s){
    if(s.size()<16)return 0;
    if(s[10]==' ')s[10]='T';
    if(s.size()==16)s+=L":00";
    if(s.size()==19)s+=L"Z";
    if(s.size()>=25 && (s[19]=='-'||s[19]=='+')){
        int hh=0,mm=0;
        if(swscanf(s.c_str()+20,L"%d:%d",&hh,&mm)!=2||hh<0||hh>23||mm<0||mm>59)return 0;
        auto t=parseLaunchTime(s.substr(0,19)+L"Z");
        return t?t+(s[19]=='-'?1:-1)*(hh*3600+mm*60):0;
    }
    return parseLaunchTime(s);
}
bool recent(Tick t,Tick now,unsigned seconds){return t && t<=now+300 && t+seconds>=now;}
void putTime(Contact& v,const wchar_t* title,Tick instant,bool date=false){
    if(instant && v.fields.size()<4)v.fields.push_back({title,L"",L"",instant,date});
}
void put(Contact& v,wstring name,wstring value,wstring unit=L""){
    if(!value.empty() && v.fields.size()<4)v.fields.push_back({std::move(name),std::move(value),std::move(unit)});
}
struct Area {
    double south,north,west,east;
    Area(const Place& p,double span):south(std::max(-90.,p.lat-span)),north(std::min(90.,p.lat+span)){
        double half=std::min(3.,span/std::max(.01,cos(p.lat*deg)));
        west=std::max(-180.,p.lon-half);east=std::min(180.,p.lon+half);
    }
    wstring box()const{return format(L"%.4f,%.4f,%.4f,%.4f",west,south,east,north);}
    wstring latFirst()const{return format(L"%.4f,%.4f,%.4f,%.4f",south,west,north,east);}
};
void seismic(Series& out,Load get,const Place& p,Tick utc,MapArea capacity){
    auto root=json(get(L"earthquake.usgs.gov",L"/earthquakes/feed/v1.0/summary/all_day.geojson"));
    if(!at(root,"features").is<Arr>())return;
    Instrument map;
    int count=0,significant=0;double maximum=-10,most=-10;
    vector<double> hours(24);
    std::optional<Contact> alert;
    for(auto& f:arr(at(root,"features"))){
        auto& prop=at(f,"properties");auto& xy=at(at(f,"geometry"),"coordinates");
        Tick t=epoch(num(prop,"time")/1000);
        double mag=num(prop,"mag"),depth=val(nth(xy,2));
        if(!recent(t,utc,86400)||!std::isfinite(mag)||str(prop,"type")!=L"earthquake")continue;
        ++count;maximum=std::max(maximum,mag);if(mag>=4.5)++significant;
        ++hours[23-std::min<Tick>(23,(utc>t?utc-t:0)/3600)];
        Contact v;
        v.name=L"M"+digits(mag,1)+L"  "+str(prop,"place");v.lat=val(nth(xy,1));v.lon=val(nth(xy,0));
        v.strength=mag;v.utc=t;v.subtitleAt=t;
        auto level=str(prop,"alert");
        v.alertSignal=level==L"yellow" || level==L"orange" || level==L"red";
        auto url=str(prop,"url");
        if(url.rfind(L"https://earthquake.usgs.gov/",0)==0 && reportUrl(url))
            v.sources.push_back({L"USGS",url});
        v.more(L"USGS alert",level);
        put(v,L"MAGNITUDE",digits(mag,1));put(v,L"DEPTH",digits(depth,1),L"km");
        v.more(L"Review",str(prop,"status"));v.more(L"Scale",str(prop,"magType"));
        v.more(L"Felt reports",digits(num(prop,"felt")));v.more(L"Intensity",digits(num(prop,"mmi"),1),L"MMI");
        v.more(L"Network",str(prop,"net"));v.more(L"Event code",str(prop,"code"));
        if(std::abs(v.lat)<=90 && std::abs(v.lon)<=180 && mag>=4.5 && mag>most &&
            recent(t,utc,900) && distanceMiles(p.lat,p.lon,v.lat,v.lon)<=100){
            most=mag;alert=v;
        }
        map.nearby(p,v,20,capacity?12438:250,capacity);
    }
    if(alert){
        map.points.erase(std::remove_if(map.points.begin(),map.points.end(),[&](auto& r){return r.utc==alert->utc&&r.name==alert->name;}),map.points.end());
        map.mapExtras.erase(std::remove_if(map.mapExtras.begin(),map.mapExtras.end(),[&](auto& r){return r.utc==alert->utc&&r.name==alert->name;}),map.mapExtras.end());
        map.nearby(p,*alert,21,250,capacity);
        auto i=std::find_if(map.points.begin(),map.points.end(),[&](auto& v){return v.utc==alert->utc&&v.name==alert->name;});
        if(i!=map.points.end())std::rotate(map.points.begin(),i,i+1);
        map.event=alert->name;map.warning=true;map.alertUntil=alert->utc+900;
    }
    if(!map.points.empty())out[Quakes]=std::move(map);
    auto& g=out[TotalQuakes];g.kind=Instrument::Chart;g.trace=hours;
    g.headline=std::to_wstring(count);g.unit=L"/ 24 h";g.caption=L"USGS";g.legend=L"WORLD";
    g.add(L"M 4.5+",std::to_wstring(significant));if(count)g.add(L"MAXIMUM",digits(maximum,1),L"M");
    g.add(L"PAST HOUR",digits(hours.back()));
}
void propagation(Series& out,Load get){
    auto xml=get(L"www.hamqsl.com",L"/solarxml.php");
    if(xml.find("<solardata>")==string::npos)return;
    auto& h=out[HF];h.kind=Instrument::Table;h.caption=L"N0NBH / HAMQSL";h.legend=L"HF";
    for(auto name:{"80m-40m","30m-20m","17m-15m","12m-10m"}){
        Contact item;item.name=fromBytes(name);
        string tag=string("<band name=\"")+name+"\" time=\"";
        auto d=between(xml,tag+"day\">","<"),n=between(xml,tag+"night\">","<");
        if(!d.empty()&&!n.empty()){
            item.subtitle=fromBytes(d+"/"+n);h.points.push_back(item);
        }
    }
    for(auto pair:{std::pair{"solarflux",L"FLUX"},{"kindex",L"KP"},{"solarwind",L"WIND"},{"xray",L"X-RAY"}})
        h.add(pair.second,fromBytes(between(xml,string("<")+pair.first+">","<")));
    h.headline=L"DAY / NIGHT";
}
void solarActivity(Series& out,Load get,Tick utc){
    auto sw=[&](const wchar_t* path){return json(get(L"services.swpc.noaa.gov",path));};
    auto& v=out[SpaceWx];v.kind=Instrument::Chart;
    auto kp=sw(L"/products/noaa-planetary-k-index.json");
    for(auto it=arr(kp).rbegin();it!=arr(kp).rend();++it){
        double n=num(*it,"Kp");
        if(std::isfinite(n) && recent(iso(str(*it,"time_tag")),utc,21600)){v.add(L"KP",digits(n,2));break;}
    }
    // Limit peak memory by discarding each NOAA array before opening the next.
    auto current=[&](const wchar_t* path,const char* key,const char* second){
        auto rows=sw(path);
        for(auto& row:arr(rows)){
            auto& active=at(row,"active");
            if((active.is<bool>()&&!active.get<bool>())||!recent(iso(str(row,"time_tag")),utc,7200))continue;
            double value=num(row,key);
            if(!std::isfinite(value))continue;
            if(second){v.add(L"SOLAR WIND",digits(value),L"km/s");v.add(L"DENSITY",digits(num(row,second),1),L"p/cc");}
            else v.add(L"BZ / GSM",digits(value,1),L"nT");
            break;
        }
    };
    current(L"/json/rtsw/rtsw_wind_1m.json","proton_speed","proton_density");
    current(L"/json/rtsw/rtsw_mag_1m.json","bz_gsm",nullptr);
    auto flux=sw(L"/json/f107_cm_flux.json");
    double radio=num(nth(flux,0),"flux");
    if(std::isfinite(radio))v.legend=digits(radio)+L" SFU";
    auto scales=sw(L"/products/noaa-scales.json");
    auto& level=at(scales,"0");
    for(auto k:{"G","R","S"}){
        auto scale=str(at(level,k),"Scale");if(scale.empty())continue;
        v.caption+=fromBytes(k)+scale+L" ";
        if(scale[0]>=L'3'){v.warning=true;v.event=v.caption;v.alertUntil=utc+900;}
    }
    auto xr=sw(L"/json/goes/primary/xrays-6-hour.json");
    double last=0;
    for(auto& r:arr(xr)){
        double f=num(r,"flux");
        if(str(r,"energy")!=L"0.1-0.8nm" || !(f>0) || !recent(iso(str(r,"time_tag")),utc,7200))continue;
        last=f;v.trace.push_back(log10(f));v.stamp=iso(str(r,"time_tag"));
    }
    if(last && recent(v.stamp,utc,1200)){
        int i=std::clamp(int(floor(log10(last)))+8,0,4);
        v.headline=format(L"%lc%.1f",L"ABCMX"[i],last/pow(10,i-8));
        v.unit=L"X-RAY";
        if(i==4){v.warning=true;v.event=L"X-CLASS FLARE";v.alertUntil=v.stamp+1200;}
    }else if(!v.fields.empty()){v.headline=L"SWPC";v.trace.clear();}
}
void airports(Series& out,Load get,const Config& c,Tick utc){
    bool wide=c.browsingMap && localNewsMiles(c)>90;
    auto coord=Area(c.place,wide?3.3:1.4).latFirst();
    for(auto id:{Metar,Stations}){
        if(!c.on(id))continue;
        auto list=json(get(L"aviationweather.gov",wstring(id==Metar?L"/api/data/metar?bbox=":L"/api/data/stationinfo?bbox=")+coord+L"&format=json"));
        for(auto& s:arr(list)){
            Contact v;v.lat=num(s,"lat");v.lon=num(s,"lon");v.name=str(s,"icaoId");
            if(v.name.empty())v.name=str(s,"id");
            if(id==Metar){
                v.utc=epoch(num(s,"obsTime"));if(!recent(v.utc,utc,10800))continue;
                v.subtitle=str(s,"rawOb");
                // These are display filters on observed conditions, not warnings from an agency.
                v.alertSignal=num(s,"wgst")>=50 || num(s,"wspd")>=50 || str(s,"fltCat")==L"LIFR";
                put(v,L"FLIGHT",str(s,"fltCat"));
                double t=num(s,"temp");if(std::isfinite(t))put(v,L"TEMP",digits(c.degrees(t)),c.temperatureUnit());
                put(v,L"WIND",digits(num(s,"wspd")),L"kt");
                auto visibility=str(s,"visib");
                if(visibility.empty())visibility=digits(num(s,"visib"),1);
                put(v,L"VISIBILITY",visibility,L"mi");
                v.more(L"Cloud cover",str(s,"cover"));v.more(L"Sea level",digits(num(s,"slp"),1),L"hPa");
                v.more(L"Raw report",v.subtitle.substr(0,300));
                v.more(L"Station",str(s,"name"));v.more(L"Elevation",digits(num(s,"elev")),L"m");
                double dew=num(s,"dewp");if(std::isfinite(dew))v.more(L"Dew point",digits(c.degrees(dew),1),c.temperatureUnit());
                if(str(s,"wdir")==L"VRB")v.more(L"Wind from",L"Variable");
                else v.more(L"Wind from",digits(num(s,"wdir")),L"°");
                v.more(L"Gusts",digits(num(s,"wgst")),L"kt");v.more(L"Altimeter",digits(num(s,"altim"),1),L"hPa");
            }else{
                v.subtitle=str(s,"site");put(v,L"ELEVATION",digits(num(s,"elev")),L"m");
                put(v,L"REGION",str(s,"state"));put(v,L"COUNTRY",str(s,"country"));
                v.more(L"IATA",str(s,"iataId"));v.more(L"FAA",str(s,"faaId"));v.more(L"WMO",digits(num(s,"wmoId")));
                wstring products;
                for(const auto& item:arr(at(s,"siteType")))if(item.is<string>() && products.size()<65){
                    if(!products.empty())products+=L" / ";
                    products+=fromBytes(item.get<string>());
                }
                v.more(L"Reports",products);
            }
            out[id].nearby(c.place,v,10,wide?220:90,c.extraCapacity());
        }
    }
}
void infrastructure(Series& out,Metric id,Load get,const Place& p,MapArea capacity){
    if(!(p.lat>16 && p.lat<73 && p.lon< -60))return;
    auto query=[&](wstring suffix,bool reservoir=false){
        wstring base=reservoir?L"/aa38u6OgfNoCkTJ6/ArcGIS/rest/services/CDEC_Reservoir_Levels_Daily_Updated_Points":
            L"/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_"+suffix;
        auto path=base+L"/FeatureServer/0/query?where=1%3D1&geometry="+Area(p,reservoir?2.:1.2).box()+
            L"&geometryType=esriGeometryEnvelope&inSR=4326&outSR=4326&outFields=*&resultRecordCount=1000&f=json";
        auto set=json(get(reservoir?L"services.arcgis.com":L"services1.arcgis.com",path));
        for(auto& f:arr(at(set,"features"))){
            auto& a=at(f,"attributes");Contact v;
            auto& g=at(f,"geometry");v.lat=num(g,"y");v.lon=num(g,"x");v.name=str(a,"CALLSIGN");
            if(reservoir){
                if(num(a,"Storage",-1)<0)continue;
                v.name=str(a,"Station_Name");v.subtitle=str(a,"CDEC_ID")+L"  "+digits(num(a,"YYYYMMDD"));
                put(v,L"STORAGE",digits(num(a,"Storage")/1000,1),L"kaf");
                put(v,L"CAPACITY",digits(num(a,"Pct_of_Capacity")),L"%");
                if(num(a,"Pct_of_Average")>=0)put(v,L"AVG RATIO",digits(num(a,"Pct_of_Average")),L"%");
            }else if(id==Towers){
                v.subtitle=str(a,"LICENSEE");
                put(v,L"LICENSEE",v.subtitle);put(v,L"HEIGHT",digits(num(a,"ALLSTRUC"),1),L"m");
                put(v,L"STRUCTURE",str(a,"STRUCTYPE"));
            }else{
                if(str(a,"STATUS")!=L"LIC")continue;
                v.subtitle=str(a,"CITY");
                auto freq=str(a,"FREQUENCY");
                put(v,L"FREQUENCY",freq.substr(0,freq.find(' ')),suffix[0]=='F'?L"MHz":L"kHz");
                put(v,L"SERVICE",str(a,"SERVICE"));put(v,L"CLASS",str(a,"CLASS"));
            }
            if(!reservoir){
                v.more(L"State",str(a,"STATE"));v.more(L"County",str(a,"COUNTY"));
                if(id==Towers)v.more(L"City",str(a,"CITY"));
                else v.more(L"Licensee",str(a,"LICENSEE"));
            }else v.more(L"Station ID",str(a,"CDEC_ID"));
            out[id].nearby(p,v,10,reservoir?140:80,capacity);
        }
    };
    if(id==Water)query(L"",true);
    else if(id==Towers)query(L"CellularTowers");
    else {query(L"FM_TransTowers");query(L"AM_Transmission_Towers");}
}

double decimal(const string& s){
    char* end=nullptr;
    double n=strtod(s.c_str(),&end);
    return end!=s.c_str() && !*end && std::isfinite(n)?n:NAN;
}
void fires(Series& out,Load get,const Place& p,Tick utc,MapArea capacity){
    bool usa=p.lon>=-125 && p.lon<=-67 && p.lat>=26 && p.lat<=48;
    auto raw=get(L"firms.modaps.eosdis.nasa.gov",wstring(L"/data/active_fire/noaa-20-viirs-c2/csv/J1_VIIRS_C2_")+
                 (usa?L"USA_contiguous_and_Hawaii":L"Global")+L"_24h.csv");
    string_view csv(raw);
    auto& v=out[Fires];
    while(!csv.empty()){
        auto n=csv.find('\n');auto line=csv.substr(0,n);
        csv.remove_prefix(n==string_view::npos?csv.size():n+1);
        if(line.size()>240)continue;
        auto a=columns(line);
        if(a.size()<13||a[6].size()!=4)continue;
        Contact pt;pt.lat=decimal(a[0]);pt.lon=decimal(a[1]);
        if(!std::isfinite(pt.lat) || (!capacity && std::abs(p.lat-pt.lat)>4))continue;
        // Avoid formatting thousands of distant detections on a busy day.
        if(capacity.height>0 && distanceMiles(p.lat,p.lon,pt.lat,pt.lon)>
           std::max(250.,std::hypot(capacity.width,capacity.height)))continue;
        pt.utc=iso(fromBytes(a[5]+"T"+a[6].substr(0,2)+":"+a[6].substr(2)));
        if(!recent(pt.utc,utc,86400))continue;
        pt.name=L"VIIRS / "+fromBytes(a[7]);pt.subtitleAt=pt.utc;pt.withDate=true;
        pt.more(L"Brightness I4",digits(decimal(a[2]),1),L"K");pt.more(L"Brightness I5",digits(decimal(a[10]),1),L"K");
        pt.more(L"Scan",digits(decimal(a[3]),2),L"km");pt.more(L"Track",digits(decimal(a[4]),2),L"km");
        if(a[12]=="D" || a[12]=="N")pt.more(L"Pass",a[12]=="D"?L"Day":L"Night");
        put(pt,L"RADIATIVE",fromBytes(a[11]),L"MW");put(pt,L"CONFIDENCE",fromBytes(a[8]));
        put(pt,L"LAT",digits(pt.lat,3));put(pt,L"LON",digits(pt.lon,3));
        v.nearby(p,pt,10,capacity?12438:250,capacity);
    }
    if(!v.points.empty() && v.points[0].miles<15 && recent(v.points[0].utc,utc,10800)){
        v.event=L"VIIRS "+v.points[0].subtitle;v.alertUntil=v.points[0].utc+10800;
    }
}
bool validIncident(const wstring& id){
    if(id.size()!=38 || id.front()!=L'{' || id.back()!=L'}')return false;
    for(int i=1;i<37;++i){
        if(i==9 || i==14 || i==19 || i==24){if(id[i]!=L'-')return false;}
        else if(!iswxdigit(id[i]))return false;
    }
    return true;
}
void wildfires(Series& out,Load get,const Place& p,Tick utc,MapArea capacity){
    // WFIGS reports points of origin, not fire perimeters. Filter the national
    // feed locally so the request doesn't need the user's coordinates.
    auto root=json(get(L"services3.arcgis.com",
        L"/T4QMspbfLg3qTGWY/arcgis/rest/services/WFIGS_Incident_Locations_Current/FeatureServer/0/query"
        L"?f=json&where=IncidentTypeCategory%3D%27WF%27%20AND%20FireOutDateTime%20IS%20NULL"
        L"%20AND%20ControlDateTime%20IS%20NULL%20AND%20ContainmentDateTime%20IS%20NULL"
        L"&outFields=IrwinID,IncidentName,IncidentTypeCategory,IncidentSize,PercentContained,POOState,"
        L"ModifiedOnDateTime_dt,FireDiscoveryDateTime&returnGeometry=true&outSR=4326"));
    auto& truncated=at(root,"exceededTransferLimit");
    auto& v=out[Wildfires];
    if(!at(root,"features").is<Arr>() || (truncated.is<bool>() && truncated.get<bool>())){
        v.offline=true;v.headline=L"Feed unavailable";return;
    }
    for(auto& f:arr(at(root,"features"))){
        auto& a=at(f,"attributes");auto& geo=at(f,"geometry");
        Contact pt;
        pt.lat=num(geo,"y");pt.lon=num(geo,"x");
        pt.utc=epoch(num(a,"ModifiedOnDateTime_dt")/1000);
        if(str(a,"IncidentTypeCategory")!=L"WF" || !recent(pt.utc,utc,14*86400))continue;
        double acres=num(a,"IncidentSize"),contained=num(a,"PercentContained");
        if(contained==100)continue;
        pt.name=str(a,"IncidentName");
        auto id=str(a,"IrwinID");
        if(validIncident(id)){
            CharUpperBuffW(id.data(),DWORD(id.size()));pt.incidentId=std::move(id);
        }
        auto state=str(a,"POOState");
        pt.subtitle=L"NIFC";
        pt.more(L"Incident type",str(a,"IncidentTypeCategory"));pt.more(L"State",state);
        if(state.size()==5 && state.rfind(L"US-",0)==0)pt.subtitle+=L" / "+state.substr(3);
        if(pt.name.empty())pt.name=pt.subtitle;
        pt.unmeasuredFire=!(acres>0);
        if(!pt.unmeasuredFire)put(pt,L"ACRES",acres<.01?L"<0.01":digits(acres,acres<1?2:acres<100?1:0));
        put(pt,L"CONTAINED",contained>=0 && contained<100?digits(contained)+L"%":L"—");
        putTime(pt,L"UPDATED",pt.utc,true);
        putTime(pt,L"DISCOVERED",epoch(num(a,"FireDiscoveryDateTime")/1000),true);
        // A visual cue only. Unknown containment must never imply zero.
        if(acres>=100 && contained>=0 && contained<50 && pt.utc+86400>utc &&
           distanceMiles(p.lat,p.lon,pt.lat,pt.lon)<=25)pt.cautionUntil=pt.utc+86400;
        v.nearby(p,std::move(pt),10,capacity?12438:250,capacity);
    }
    if(!v.points.empty() && v.points.front().cautionUntil){
        v.event=v.points.front().name;v.alertUntil=v.points.front().cautionUntil;
    }
}
void lightning(Series& out,Load get,const Config& config,Tick utc){
    auto& p=config.place;
    const MapArea capacity=config.extraCapacity();
    const int range=config.lightningRange();
    const double span=capacity?range/69.:1.;
    if(p.lon> -21+span*2||p.lat>59+span||p.lat< -59-span)return;
    Area area(p,span);
    if(capacity){
        double half=span/std::max(.05,cos(std::min(89.,std::abs(p.lat)+span)*deg));
        area.west=std::max(-180.,p.lon-half);area.east=std::min(180.,p.lon+half);
    }
    auto data=json(get(L"api.wxalerts.org",L"/lightning/flashes?bbox="+area.box()+
                        (capacity?L"&minutes=30&limit=8192":L"&minutes=30&limit=300")));
    auto& v=out[Lightning];
    for(auto& row:arr(at(data,"flashes"))){
        Contact pt;pt.utc=epoch(val(nth(row,0))/1000);
        if(!recent(pt.utc,utc,1800))continue;
        pt.lat=val(nth(row,1));pt.lon=val(nth(row,2));
        pt.name=L"GOES / GLM";pt.subtitleAt=pt.utc;
        put(pt,L"ENERGY",digits(val(nth(row,3))*1e15,1),L"fJ");
        putTime(pt,L"",pt.utc);v.nearby(p,pt,32,range,capacity);
    }
    if(!v.points.empty() && v.points[0].miles<=10){
        v.warning=true;v.event=v.points[0].name;v.alertUntil=v.points[0].utc+1800;
    }
}
wstring params(const Place& p){return format(L"latitude=%.4f&longitude=%.4f",p.lat,p.lon);}
bool containsPoint(const J& polygon,const Place& p){
    bool hit=false;
    for(auto& ring:arr(polygon)){
        auto& r=arr(ring);
        for(size_t i=0,j=r.size()-1;i<r.size();j=i++){
            double x=val(nth(r[i],0)),y=val(nth(r[i],1)),a=val(nth(r[j],0)),b=val(nth(r[j],1));
            if((y>p.lat)!=(b>p.lat) && p.lon<(a-x)*(p.lat-y)/(b-y)+x)hit=!hit;
        }
    }
    return hit;
}
// Inverse of the local map projection. Sample all 77 positions in a
// single hourly request, with the same physical spacing at any latitude.
std::shared_ptr<const AirField> regionalGrid(Load get,const Place& p,Tick utc,bool clouds,Tick& stamp){
    if(!p.valid())return {};
    wstring latitudes,longitudes;
    double phi=p.lat*deg,sl=std::sin(phi),cl=std::cos(phi);
    for(int i=0;i<AirField::count;++i){
        int x=i%AirField::cols-AirField::cols/2,y=AirField::rows/2-i/AirField::cols;
        double angle=std::hypot(x,y)*AirField::spacing/3958.76,bearing=std::atan2(double(x),double(y));
        double s=std::sin(angle),c=std::cos(angle);
        double lat=std::asin(std::clamp(sl*c+cl*s*std::cos(bearing),-1.,1.));
        double lon=p.lon+std::atan2(s*std::sin(bearing),cl*c-sl*s*std::cos(bearing))/deg;
        if(i){latitudes+=L",";longitudes+=L",";}
        latitudes+=format(L"%.4f",lat/deg);
        longitudes+=format(L"%.4f",std::remainder(lon,360.));
    }
    wstring path=clouds?L"/v1/forecast":L"/v1/air-quality";
    path+=L"?latitude="+latitudes+L"&longitude="+longitudes+L"&current=";
    path+=clouds?L"cloud_cover":L"us_aqi";
    auto root=json(get(clouds?L"api.open-meteo.com":L"air-quality-api.open-meteo.com",path+L"&timeformat=unixtime"));
    const auto& cells=arr(root);
    if(cells.size()!=AirField::count)return {};
    auto field=std::make_shared<AirField>();
    field->values.fill(-1);
    stamp=0;
    for(size_t i=0;i<cells.size();++i){
        auto& current=at(cells[i],"current");
        Tick t=epoch(num(current,"time"));
        double id=num(cells[i],"location_id",double(i)),value=num(current,clouds?"cloud_cover":"us_aqi");
        if(!(id>=0 && id<AirField::count && std::floor(id)==id) || field->values[int(id)]!=-1 ||
           !(value>=0 && value<=(clouds?100:9999)) || !recent(t,utc,7200) || (stamp && t!=stamp))return {};
        stamp=t;
        field->values[int(id)]=int(std::round(value));
        if(field->values[int(id)]>field->values[field->peak])field->peak=int(id);
    }
    return field;
}
void pollution(Series& out,Load get,const Place& p,Tick utc){
    Tick stamp=0;
    auto field=regionalGrid(get,p,utc,false,stamp);
    if(!field)return;
    auto& v=out[PollutionMap];
    v.kind=Instrument::AirMap;v.stamp=stamp;v.aqi=field->values[AirField::count/2];
    v.headline=std::to_wstring(v.aqi);v.unit=L"US AQI";v.airField=std::move(field);
}
void air(Series& out,Load get,const Place& p,Tick utc){
    auto root=json(get(L"air-quality-api.open-meteo.com",L"/v1/air-quality?"+params(p)+
        L"&current=us_aqi,pm2_5,pm10,ozone,carbon_monoxide,aerosol_optical_depth&timeformat=unixtime"));
    auto& a=at(root,"current");
    Tick t=epoch(num(a,"time"));
    double index=num(a,"us_aqi");
    if(!recent(t,utc,10800) || !(index>=0 && index<=9999))return;
    auto& v=out[AirQuality];v.aqi=int(std::round(index));v.warning=v.aqi>=151;
    v.headline=std::to_wstring(v.aqi);v.unit=L"US AQI";v.stamp=t;
    v.caption=L"CAMS / Open-Meteo";
    v.add(L"PM2.5",digits(num(a,"pm2_5"),1),L"µg/m³");v.add(L"PM10",digits(num(a,"pm10"),1),L"µg/m³");
    v.add(L"OZONE",digits(num(a,"ozone"),1),L"µg/m³");v.add(L"CO",digits(num(a,"carbon_monoxide")),L"µg/m³");
    if(p.lat<17||p.lat>73||p.lon> -56)return;
    auto hms=json(get(L"api.wildfiredata.dev",L"/v1/smoke/latest.geojson"));
    auto date=str(hms,"date");
    if(!recent(iso(date+L"T00:00"),utc,172800))return;
    for(auto& f:arr(at(hms,"features"))){
        auto& g=at(f,"geometry");auto& xy=at(g,"coordinates");
        bool hit=str(g,"type")==L"Polygon"?containsPoint(xy,p):
            std::any_of(arr(xy).begin(),arr(xy).end(),[&](auto& poly){return containsPoint(poly,p);});
        if(hit){
            v.caption=L"HMS "+date.substr(5);v.legend=L"SMOKE "+str(at(f,"properties"),"density");break;
        }
    }
}
vector<uint32_t> pixels(const string& body){
    static const unsigned char header[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,1,0,0,0,1,0};
    if(body.size()<33 || body.size()>1024*1024 || memcmp(body.data(),header,sizeof(header)))return {};
#ifdef __APPLE__
    return mac::radarImage(body);
#else
    auto* stream=SHCreateMemStream(reinterpret_cast<const BYTE*>(body.data()),UINT(body.size()));
    if(!stream)return {};
    vector<uint32_t> rgba;
    {
        Gdiplus::Bitmap bmp(stream);
        Gdiplus::Rect area(0,0,256,256);
        Gdiplus::BitmapData data{};
        if(bmp.GetWidth()==256 && bmp.GetHeight()==256 &&
            bmp.LockBits(&area,Gdiplus::ImageLockModeRead,PixelFormat32bppPARGB,&data)==Gdiplus::Ok){
            rgba.resize(256*256);
            for(int y=0;y<256;++y)memcpy(rgba.data()+256*y,static_cast<BYTE*>(data.Scan0)+y*data.Stride,1024);
            bmp.UnlockBits(&data);
        }
    }
    stream->Release();
    return rgba;
#endif
}
void radar(Series& out,Load get,const Place& p,Tick utc){
    if(std::abs(p.lat)>83)return;
    auto root=json(get(L"api.rainviewer.com",L"/public/weather-maps.json"));
    auto& past=arr(at(at(root,"radar"),"past"));
    auto& v=out[Radar];v.kind=Instrument::Precipitation;v.caption=L"RainViewer";
    v.range=43./172*cos(p.lat*deg)*24901/128;
    for(size_t i=past.size()>4?past.size()-4:0;i<past.size();i++){
        Tick t=epoch(num(past[i],"time"));auto path=str(past[i],"path");
        if(!recent(t,utc,4800)||path.rfind(L"/v2/radar/",0)||path.size()>72||
            path.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_-",10)!=wstring::npos)continue;
        auto data=pixels(get(L"tilecache.rainviewer.com",path+format(L"/256/7/%.4f/%.4f/2/1_1.png",p.lat,p.lon)));
        if(data.empty())continue;
        v.frames.push_back(std::move(data));v.times.push_back(t);v.stamp=t;
    }
}
void volcano(Series& out,Load get,const Place& p,MapArea capacity){
    auto root=json(get(L"volcanoes.usgs.gov",L"/vsc/api/volcanoApi/elevated"));
    auto& v=out[Volcano];
    for(auto& row:arr(root)){
        Contact a;a.name=str(row,"vName");a.lat=num(row,"lat");a.lon=num(row,"long");
        a.subtitle=str(row,"alertLevel");put(a,L"AVIATION",str(row,"colorCode"));put(a,L"OBS",str(row,"obs"));
        a.more(L"Volcano ID",digits(num(row,"vnum")));a.more(L"Previous level",str(row,"alertLevelPrev"));
        a.utc=iso(str(row,"sentUtc"));
        if(a.utc)a.extraFields.push_back({L"Notice",L"",L"",a.utc,true});
        auto synopsis=str(row,"noticeSynopsis");
        if(synopsis.size()>520)synopsis=synopsis.substr(0,519)+L"…";
        a.more(L"Observatory notice",synopsis);
        put(a,L"LEVEL",a.subtitle);v.nearby(p,a,24,13000,capacity);
    }
    v.kind=Instrument::World;
}
void buoys(Series& out,Load get,const Config& c,Tick utc){
    std::istringstream input(get(L"www.ndbc.noaa.gov",L"/data/latest_obs/latest_obs.txt"));
    string line;
    while(std::getline(input,line)){
        if(line.empty()||line[0]=='#'||line.size()>400)continue;
        std::istringstream data(line);
        string r[19];bool valid=true;
        for(auto& s:r)if(!(data>>s)){valid=false;break;}
        if(!valid)continue;
        Contact a;a.lat=decimal(r[1]);a.lon=decimal(r[2]);
        a.utc=iso(fromBytes(r[3]+"-"+r[4]+"-"+r[5]+"T"+r[6]+":"+r[7]));
        if(!recent(a.utc,utc,10800))continue;
        a.name=L"NDBC "+fromBytes(r[0]);a.subtitleAt=a.utc;
        a.alertSignal=decimal(r[9])>=17.5 || decimal(r[10])>=25 || decimal(r[11])>=4;
        double temp=decimal(r[18]);
        if(temp> -15 && temp<60)put(a,L"WATER",digits(c.degrees(temp)),c.temperatureUnit());
        put(a,L"WAVES",digits(decimal(r[11]),1),L"m");put(a,L"PERIOD",digits(decimal(r[12]),1),L"s");
        put(a,L"WIND",digits(decimal(r[9]),1),L"m/s");
        a.more(L"Wind from",digits(decimal(r[8])),L"°");a.more(L"Gusts",digits(decimal(r[10]),1),L"m/s");
        a.more(L"Wave direction",digits(decimal(r[14])),L"°");a.more(L"Pressure",digits(decimal(r[15]),1),L"hPa");
        double airTemp=decimal(r[17]);
        if(airTemp>=-90 && airTemp<=65)a.more(L"Air",digits(c.degrees(airTemp),1),c.temperatureUnit());
        if(!a.fields.empty())out[Ocean].nearby(c.place,a,10,c.browsingMap?12438:200,c.extraCapacity());
    }
    // NDBC separates wind waves and swell in the spectral summary. Bound
    // additional traffic to the closest reporting wave buoy once per hour.
    for(auto& pt:out[Ocean].points){
        auto station=pt.name.substr(5);
        if(station.size()!=5 || station.find_first_not_of(L"0123456789")!=wstring::npos ||
            std::none_of(pt.fields.begin(),pt.fields.end(),[](auto& f){return f.title==L"WAVES";}))continue;
        std::istringstream spec(get(L"www.ndbc.noaa.gov",L"/data/realtime2/"+station+L".spec"));
        while(std::getline(spec,line)){
            if(line.empty()||line[0]=='#')continue;
            std::istringstream row(line);
            string f[8];for(auto& token:f)row>>token;
            auto t=iso(fromBytes(f[0]+"-"+f[1]+"-"+f[2]+"T"+f[3]+":"+f[4]));
            if(!recent(t,utc,10800) || !(decimal(f[6])>=0) || !(decimal(f[7])>0))break;
            for(auto& field:pt.fields){
                if(field.title==L"WAVES")field={L"SWELL",fromBytes(f[6]),L"m"};
                else if(field.title==L"PERIOD")field.value=fromBytes(f[7]);
            }
            break;
        }
        break;
    }
}
void tides(Series& out,Load get,const Place& p,Tick utc){
    std::istringstream data(tile('t',p));string line;
    double best=120;wstring id,name;
    while(std::getline(data,line)){
        auto a=columns(line,'\t');if(a.size()<4)continue;
        double miles=distanceMiles(p.lat,p.lon,decimal(a[0]),decimal(a[1]));
        if(miles<best){id=fromBytes(a[2]);name=fromBytes(a[3]);best=miles;}
    }
    if(id.empty())return;
    Tick time=utc*10000000;FILETIME ft{DWORD(time),DWORD(time>>32)};SYSTEMTIME d{};
    FileTimeToSystemTime(&ft,&d);
    auto query=[&](const wchar_t* interval){
        auto path=format(L"/api/prod/datagetter?product=predictions&begin_date=%04d%02d%02d%%20%02d:00&range=48&datum=MLLW&station=",
                        d.wYear,d.wMonth,d.wDay,d.wHour)+id+L"&time_zone=gmt&units=english&interval="+interval+L"&format=json";
        return json(get(L"api.tidesandcurrents.noaa.gov",path));
    };
    auto hilo=query(L"hilo");
    auto& v=out[Tides];v.kind=Instrument::Chart;v.caption=name;v.legend=L"MLLW";
    for(auto& row:arr(at(hilo,"predictions"))){
        Tick t=iso(str(row,"t"));if(t<=utc)continue;
        Contact pt;pt.utc=t;pt.name=str(row,"type")==L"H"?L"HIGH":L"LOW";pt.subtitle=digits(num(row,"v"),1)+L" ft";
        v.points.push_back(pt);
    }
    if(v.points.empty())return;
    auto hourly=query(L"h");
    for(auto& row:arr(at(hourly,"predictions"))){
        double h=num(row,"v");if(!std::isfinite(h))continue;
        v.trace.push_back(h);v.times.push_back(iso(str(row,"t")));
    }
    v.deadline=v.points.front().utc;
}
// Use only NWS-supplied boundaries. A label marks the affected area,
// never an estimated tornado, hurricane or flood location.
bool warningShape(const J& f,const Place& place,Contact& pt){
    auto& shape=at(f,"geometry");
    auto& coords=at(shape,"coordinates");
    auto boundary=std::make_shared<MapShape>();
    size_t budget=8192;
    double largest=0;
    auto outline=[&](const J& polygon){
        auto& points=arr(nth(polygon,0));
        if(points.size()<4 || points.size()>budget)return;
        vector<MapShape::Point> line;
        double minX=1e6,minY=1e6,maxX=-1e6,maxY=-1e6;
        for(auto& pair:points){
            double lat=val(nth(pair,1)),lon=val(nth(pair,0));
            if(!(std::abs(lat)<=90 && std::abs(lon)<=180))return;
            double miles=distanceMiles(place.lat,place.lon,lat,lon),a=bearingTo(place,lat,lon)*deg;
            double x=miles*std::sin(a),y=miles*std::cos(a);
            minX=std::min(minX,x);maxX=std::max(maxX,x);
            minY=std::min(minY,y);maxY=std::max(maxY,y);
            line.push_back({float(x),float(y)});
        }
        if(line.front().east!=line.back().east || line.front().north!=line.back().north)return;
        auto area=(maxX-minX)*(maxY-minY);
        if(area>largest){
            auto center=coordinatesAtOffset(place,(minX+maxX)/2,(minY+maxY)/2);
            pt.lat=center.first;pt.lon=center.second;
            largest=area;
        }
        budget-=line.size();boundary->outlines.push_back(std::move(line));
    };
    auto type=str(shape,"type");
    if(type==L"Polygon")outline(coords);
    if(type==L"MultiPolygon")for(auto& poly:arr(coords))outline(poly);
    if(!largest)return false;
    pt.weatherArea=std::move(boundary);
    return true;
}
void alerts(Series& out,Load get,const Config& c,Tick utc){
    auto& p=c.place;
    if(!c.browsingMap && (p.lon> -60 || p.lat<16))return;
    if(c.browsingMap && (p.lat< -20 || (p.lon>0 && p.lon<115)))return;
    auto& v=out[Alerts];v.kind=Instrument::Table;
    auto unlocated=std::make_shared<vector<wstring>>();
    bool received=false;
    std::set<wstring> seen;
    auto read=[&](const J& data,bool local){
        if(!at(data,"features").is<Arr>())return;
        received=true;
        for(auto& f:arr(at(data,"features"))){
            auto& a=at(f,"properties");Contact pt;pt.name=str(a,"event");pt.utc=iso(str(a,"expires"));
            if(auto end=iso(str(a,"ends"));end && end<pt.utc)pt.utc=end;
            if(str(a,"status")!=L"Actual" || str(a,"messageType")==L"Cancel" || pt.utc<=utc || pt.name.empty())continue;
            auto key=str(a,"id");if(key.empty())key=str(f,"id");
            if(!key.empty() && !seen.insert(key).second)continue;
            pt.lat=p.lat;pt.lon=p.lon;
            bool polygon=warningShape(f,p,pt);
            if(!local && !polygon){
                if(!key.empty())unlocated->push_back(key);
                continue;
            }
            pt.incidentId=key;
            pt.subtitle=str(a,"severity");
            pt.more(L"Map marker",polygon?L"Warning area":L"Applies here");
            pt.more(L"Affected area",str(a,"areaDesc").substr(0,280));
            pt.more(L"Headline",str(a,"headline").substr(0,320));
            pt.more(L"Details",reportText(a,"description",1800));
            pt.more(L"Instructions",reportText(a,"instruction"));
            pt.more(L"Alert reason",L"Active NWS notice · "+pt.subtitle);
            if(key.rfind(L"https://api.weather.gov/alerts/",0)==0 && reportUrl(key))
                pt.sources.push_back({L"Official report · weather.gov",key});
            pt.more(L"Urgency",str(a,"urgency"));pt.more(L"Certainty",str(a,"certainty"));
            auto issued=iso(str(a,"sent"));
            putTime(pt,L"ISSUED",issued?issued:iso(str(a,"effective")),true);putTime(pt,L"EXPIRES",pt.utc,true);
            put(pt,L"OFFICE",str(a,"senderName"));
            if(!local){
                pt.miles=distanceMiles(p.lat,p.lon,pt.lat,pt.lon);
                v.mapExtras.push_back(std::move(pt));
            }else if(pt.subtitle==L"Severe" || pt.subtitle==L"Extreme"){
                v.event=pt.name;v.warning=true;v.alertUntil=pt.utc;v.points.insert(v.points.begin(),std::move(pt));
            }else v.points.push_back(std::move(pt));
        }
    };
    read(json(get(L"api.weather.gov",format(L"/alerts/active?point=%.4f,%.4f",p.lat,p.lon))),true);
    // Regional notices never activate the local priority or sound.
    if(c.browsingMap){
        read(json(get(L"api.weather.gov",L"/alerts/active")),false);
        std::stable_sort(v.mapExtras.begin(),v.mapExtras.end(),[](auto& a,auto& b){return a.miles<b.miles;});
        if(v.mapExtras.size()>maxDensity){
            auto area=c.extraCapacity();
            MapArea::spread(v.mapExtras,[&](const Contact& a){
                return area.polar(a.miles,bearingTo(p,a.lat,a.lon));
            });
            v.mapExtras.resize(maxDensity);
        }
        if(!unlocated->empty()){
            std::sort(unlocated->begin(),unlocated->end());
            v.unlocatedAlerts=std::move(unlocated);
        }
    }
    if(!received){v.offline=true;v.headline=L"Feed unavailable";}
}
void radiation(Series& out,Load get,const Place& p,Tick utc,MapArea capacity){
    if(p.lon<3||p.lon>17||p.lat<46||p.lat>56){
        if(!capacity || distanceMiles(p.lat,p.lon,51,10)>std::hypot(capacity.width,capacity.height)+360)return;
    }
    auto data=json(get(L"www.imis.bfs.de",L"/ogc/opendata/ows?service=WFS&version=1.0.0&request=GetFeature&typeName=opendata:odlinfo_odl_1h_latest&outputFormat=application/json"));
    for(auto& f:arr(at(data,"features"))){
        auto& a=at(f,"properties");auto& xy=at(at(f,"geometry"),"coordinates");
        Contact pt;pt.lat=val(nth(xy,1));pt.lon=val(nth(xy,0));pt.utc=iso(str(a,"end_measure"));
        if(num(a,"site_status")!=1 || !recent(pt.utc,utc,14400))continue;
        pt.name=str(a,"name");pt.subtitleAt=pt.utc;
        put(pt,L"GAMMA",digits(num(a,"value"),3),L"µSv/h");
        put(pt,L"COSMIC",digits(num(a,"value_cosmic"),3),L"µSv/h");
        pt.more(L"Terrestrial",digits(num(a,"value_terrestrial"),3),L"µSv/h");pt.more(L"Station ID",str(a,"id"));
        pt.more(L"Elevation",digits(num(a,"height_above_sea")),L"m");pt.more(L"Interval",str(a,"duration"));
        out[Radiation].nearby(p,pt,10,capacity?12438:125,capacity);
    }
}

void closeApproaches(Series& out,Load get,Tick utc){
    auto data=json(get(L"ssd-api.jpl.nasa.gov",L"/cad.api?dist-max=0.1&diameter=true&limit=10"));
    auto& v=out[Asteroids];v.kind=Instrument::Table;v.caption=L"JPL / CAD";
    for(auto& row:arr(at(data,"data"))){
        Contact pt;
        pt.utc=epoch((val(nth(row,2))-2440587.5)*86400-69.184);
        if(pt.utc<=utc || !nth(row,0).is<string>())continue;
        pt.name=fromBytes(nth(row,0).get<string>());
        pt.subtitle=digits(val(nth(row,4))*389.172,2)+L" LD";
        double d=val(nth(row,11))*1000;
        bool estimate=!(d>0);
        if(estimate)d=1329000/sqrt(.14)*pow(10,-val(nth(row,10))/5);
        put(pt,estimate?L"EST. DIA":L"DIAMETER",digits(d),L"m");
        put(pt,L"SPEED",digits(val(nth(row,7)),1),L"km/s");putTime(pt,L"",pt.utc,true);
        put(pt,L"DISTANCE",pt.subtitle);v.points.push_back(pt);
    }
    if(!v.points.empty())v.deadline=v.points.front().utc;
}
void probes(Series& out,Load get,Tick utc){
    for(int n=1;n<=2;n++){
        auto path=L"/api/horizons.api?format=json&COMMAND=%27-3"+std::to_wstring(n)+
            L"%27&CENTER=%27500%40399%27&MAKE_EPHEM=YES&EPHEM_TYPE=OBSERVER&QUANTITIES=%2720,21%27&OBJ_DATA=NO&TLIST="+digits((utc-unixBase)/86400.+2440587.5,6);
        auto root=json(get(L"ssd.jpl.nasa.gov",path));
        auto& result=at(root,"result");if(!result.is<string>())continue;
        std::istringstream data(between(result.get<string>(),"$$SOE","$$EOE"));
        string date,time;double au,rate,delay;
        if(!(data>>date>>time>>au>>rate>>delay)||!(au>1 && au<1000 && delay>0))continue;
        auto& v=out[Voyager];v.kind=Instrument::Table;v.caption=L"JPL / HORIZONS";
        Contact pt;pt.name=format(L"Voyager %d",n);pt.subtitle=digits(au,2)+L" AU";
        put(pt,L"EARTH",digits(au*.14959787,2),L"Gkm");put(pt,L"LIGHT TIME",digits(delay/60.,2),L"h");
        put(pt,L"RADIAL",digits(rate,1),L"km/s");putTime(pt,L"",utc,true);v.points.push_back(pt);
    }
}
void reentries(Series& out,Load get,Tick utc){
    auto data=json(get(L"sicto.si",L"/api/sis-reentry.php?a=list"));
    for(auto& row:arr(at(data,"satellites"))){
        auto& when=at(row,"when");
        auto t=iso(str(row,"epoch"));
        if(str(row,"state")!=L"falling" || !recent(t,utc,30*86400) || str(when,"middle").empty())continue;
        auto& v=out[Reentry];v.kind=Instrument::Table;v.caption=L"SIS / EST.";
        Contact pt;pt.name=str(row,"name");pt.subtitle=str(when,"middle");
        put(pt,L"EARLY",str(when,"early"));put(pt,L"LATE",str(when,"late"));
        put(pt,L"NORAD",digits(num(row,"norad")));putTime(pt,L"EPOCH",t,true);
        v.points.push_back(pt);
    }
}
void worldFlights(Series& out,Load get){
    auto html=get(L"www.adsb.lol",L"/live");
    auto pos=html.find("aircraft tracked and aircraft on the ground right now");
    if(pos==string::npos)return;
    auto counts=between(string_view(html).substr(pos),"<dd>","</dd>");
    auto dot=counts.find("·");if(dot==string::npos)return;
    unsigned all=0,ground=0;
    if(sscanf(counts.c_str(),"%u",&all)!=1 || sscanf(counts.c_str()+dot+2,"%u",&ground)!=1 ||
       all<ground || all>1000000)return;
    auto& v=out[TotalPlanes];v.headline=std::to_wstring(all);v.unit=L"ADS-B";v.caption=L"adsb.lol";
    v.add(L"GROUND",digits(ground));v.add(L"AIRBORNE",digits(all-ground));
}
void outages(Series& out,Load get,Tick utc,const Place& place,MapArea capacity){
    std::map<wstring,std::pair<double,double>> centers;
    std::istringstream input(tile('c'));string line;
    while(std::getline(input,line)){
        auto a=columns(line,'\t');if(a.size()>=3)centers[fromBytes(a[2])]={decimal(a[0]),decimal(a[1])};
    }
    auto root=json(get(L"api.ioda.inetintel.cc.gatech.edu",format(L"/v2/outages/events?entityType=country&from=%llu&until=%llu&limit=25",utc-unixBase-86400,utc-unixBase)));
    auto& v=out[Outages];v.kind=Instrument::World;v.caption=L"IODA / 24H";
    for(auto& a:arr(at(root,"data"))){
        auto loc=str(a,"location");
        if(loc.rfind(L"country/",0)||!centers.count(loc.substr(8)))continue;
        auto xy=centers.at(loc.substr(8));Contact pt;pt.lat=xy.first;pt.lon=xy.second;
        pt.name=str(a,"location_name");pt.utc=epoch(num(a,"start"));pt.subtitle=str(a,"datasource");
        if(!pt.utc || !(num(a,"duration")>=0))continue;
        putTime(pt,L"START",pt.utc,true);put(pt,L"DURATION",digits(num(a,"duration")/60),L"min");
        pt.more(L"Country code",loc.substr(8));
        put(pt,L"SIGNAL",pt.subtitle);v.nearby(place,std::move(pt),25,13000,capacity);
    }
    v.kind=Instrument::World;
}
void cables(Series& out,Load get,const Place& p,MapArea capacity){
    auto root=json(get(L"www.submarinecablemap.com",L"/api/v3/cable/cable-geo.json"));
    auto& v=out[Cables];v.caption=L"TeleGeography";
    for(auto& f:arr(at(root,"features"))){
        Contact pt;pt.name=str(at(f,"properties"),"name");double best=13000;
        pt.more(L"Cable ID",str(at(f,"properties"),"id"));
        for(auto& line:arr(at(at(f,"geometry"),"coordinates"))){
            vector<POINT> path;
            for(auto& xy:arr(line)){
                double lat=val(nth(xy,1)),lon=val(nth(xy,0));
                if(!(std::abs(lat)<=90 && std::abs(lon)<=180))continue;
                POINT point{LONG(round(lon*10)),LONG(round(lat*10))};
                if(!path.empty() && abs(point.x-path.back().x)<12 && abs(point.y-path.back().y)<12)continue;
                path.push_back(point);
                double miles=distanceMiles(p.lat,p.lon,lat,lon);
                if(miles<best){pt.lat=lat;pt.lon=lon;best=miles;}
            }
            if(path.size()>1)v.paths.push_back(std::move(path));
        }
        if(best<13000)v.nearby(p,pt,10,13000,capacity);
    }
    v.kind=Instrument::World;
}
void grid(Series& out,Load get){
    std::istringstream fuel(get(L"www.caiso.com",L"/outlook/current/fuelsource.csv"));
    std::istringstream demand(get(L"www.caiso.com",L"/outlook/current/demand.csv"));
    auto& load=out[PowerGrid];auto& green=out[Renewables];
    load.kind=green.kind=Instrument::Chart;
    string line;
    Instrument forecast;forecast.kind=Instrument::Chart;
    wstring peakTime;double peak=0;
    while(std::getline(demand,line)){
        auto a=columns(line);
        if(a.size()<4)continue;
        bool current=decimal(a[3])>0;
        if(current){forecast.trace.clear();peak=0;}
        auto expected=decimal(a[1]);
        if(expected>0){
            forecast.trace.push_back(expected);
            if(expected>peak){peak=expected;peakTime=fromBytes(a[0]);}
        }
        if(!current)continue;
        load.trace.push_back(decimal(a[3]));load.headline=fromBytes(a[3]);load.unit=L"MW";
        load.caption=L"CAISO / "+fromBytes(a[0])+L" PT";load.legend=L"LOAD";
    }
    if(!load.trace.empty() && forecast.trace.size()>=2){
        forecast.headline=digits(peak);forecast.unit=L"MW";
        forecast.caption=L"CAISO / PEAK";forecast.legend=peakTime+L" PT";
        forecast.add(L"LOAD",load.headline,L"MW");
        forecast.add(L"FORECAST",digits(forecast.trace.front()),L"MW");
        forecast.add(L"PEAK",forecast.headline,L"MW");forecast.add(L"TIME",peakTime,L"PT");
        out[GridForecast]=std::move(forecast);
    }
    auto stats=json(get(L"www.caiso.com",L"/outlook/current/stats.txt"));
    auto demandNow=num(stats,"CurrentSystemDemand"),capacity=num(stats,"CurrentSystemDemandPlusUnloaded4h");
    if(demandNow>0 && capacity>=demandNow){
        auto& v=out[GridCapacity];v.headline=digits(100*demandNow/capacity,1);v.unit=L"%";
        v.caption=L"CAISO / 4H";v.legend=L"LOAD";
        v.add(L"LOAD",digits(demandNow),L"MW");v.add(L"CAPACITY",digits(capacity),L"MW");
        v.add(L"AVAILABLE",digits(capacity-demandNow),L"MW");
    }
    while(std::getline(fuel,line)){
        auto a=columns(line);if(a.size()<14)continue;
        double clean=0,total=0,values[14]{};
        for(int i=1;i<14;i++){
            if(i==11 || i==12)continue; // storage and imports aren't local generation
            double n=decimal(a[i]);
            if(!std::isfinite(n)){total=0;break;}
            values[i]=std::max(0.,n);
            if(i<=6)clean+=values[i];
            total+=values[i];
        }
        if(!(total>0))continue;
        auto& mix=out[GenerationMix];mix.kind=Instrument::Mix;
        mix.trace={values[1],values[2],values[8],values[9],values[6]+values[10],
                   values[3]+values[4]+values[5]+values[7]+values[13]};
        mix.headline=digits(total);mix.unit=L"MW";mix.caption=L"CAISO / "+fromBytes(a[0])+L" PT";
        mix.legend=digits(total/1000,2)+L" GW";mix.fields.clear();
        mix.add(L"GAS",digits(values[9]),L"MW");mix.add(L"HYDRO",digits(mix.trace[4]),L"MW");
        mix.add(L"SOLAR",digits(values[1]),L"MW");mix.add(L"WIND",digits(values[2]),L"MW");
        green.trace.push_back(clean/total*100);green.headline=digits(green.trace.back(),1);green.unit=L"%";
        green.caption=L"CAISO / "+fromBytes(a[0])+L" PT";green.legend=L"GEN";
        green.fields.clear();load.fields.clear();
        for(auto v:{&green,&load}){
            v->add(L"GENERATION",digits(total),L"MW");v->add(L"SOLAR",digits(values[1]),L"MW");
            v->add(L"WIND",fromBytes(a[2]),L"MW");v->add(L"NUCLEAR",fromBytes(a[8]),L"MW");
        }
    }
}
#include "parks.inc"
void trains(Series& out,Load get,const Place& p,Tick utc,MapArea capacity){
    // A local telemetry export can also supply freight, maintenance or
    // transit runs where a railroad does not offer an open position feed.
    if(get==downloadFeed){
        Config local;local.place=p;local.browsingMap=capacity!=0;
        if(capacity.height>0){local.windowRadius=capacity.height;local.windowAspect=capacity.width/capacity.height;}
        auto supplied=parseTelemetry(telemetryPath()+L"trains.csv",Rail,local,utc);
        if(supplied.count(Rail))out[Rail]=std::move(supplied.at(Rail));
    }
    if(finnishRail(p)){
        auto root=json(get(L"rata.digitraffic.fi",L"/api/v2/graphql/graphql"));
        auto& running=at(at(root,"data"),"currentlyRunningTrains");
        if(!running.is<Arr>() && !out.count(Rail)){
            out[Rail].offline=true;out[Rail].headline=L"Feed unavailable";return;
        }
        for(const auto& train:arr(running)){
            auto& fixes=at(train,"trainLocations");
            auto& fix=nth(fixes,0);
            auto& xy=at(fix,"location");
            Contact pt;pt.utc=iso(str(fix,"timestamp"));
            pt.lon=val(nth(xy,0));pt.lat=val(nth(xy,1));
            if(!recent(pt.utc,utc,capacity?3600:900) || !(pt.lat>55 && pt.lat<73 && pt.lon>14 && pt.lon<38))continue;
            auto& kind=at(train,"trainType");
            auto op=str(at(train,"operator"),"shortCode");
            auto number=digits(num(train,"trainNumber"));
            auto day=str(train,"departureDate");
            if(number.empty() || day.size()!=10)continue;
            pt.name=str(kind,"name")+L" "+number;
            pt.subtitle=str(at(kind,"trainCategory"),"name");
            pt.trackId=railId(L"FI/"+op+L"/"+day+L"/"+number);
            auto speed=num(fix,"speed");
            if(speed>=0 && speed<500)put(pt,L"SPEED",digits(speed),L"km/h");
            put(pt,L"TYPE",pt.subtitle);put(pt,L"Operator",op);
            auto& prior=nth(fixes,1);
            auto& before=at(prior,"location");
            double lat=val(nth(before,1)),lon=val(nth(before,0));
            Tick then=iso(str(prior,"timestamp"));
            auto gap=distanceMiles(lat,lon,pt.lat,pt.lon);
            if(speed>0 && then<pt.utc && pt.utc-then<=120 && gap>.003 && gap<.02+.09*(pt.utc-then)){
                pt.course=bearingTo({L"",lat,lon},pt.lat,pt.lon);
                put(pt,L"TRACK",digits(pt.course),L"°");
            }
            pt.glyph=Glyph::Train;
            pt.more(L"Service date",day);pt.more(L"Source",L"Fintraffic / digitraffic.fi · CC BY 4.0");
            out[Rail].nearby(p,pt,10,capacity?12438:175,capacity);
        }
        return;
    }
    if(!northAmericanRail(p))return;
    auto root=json(get(L"api-v3.amtraker.com",L"/v3/trains"));
    if(!root.is<picojson::object>() && !out.count(Rail)){
        out[Rail].offline=true;out[Rail].headline=L"Feed unavailable";return;
    }
    if(!root.is<picojson::object>())return;
    for(auto& line:root.get<picojson::object>())for(auto& a:arr(line.second)){
        if(str(a,"trainState")!=L"Active")continue;
        Contact pt;pt.lat=num(a,"lat");pt.lon=num(a,"lon");pt.utc=iso(str(a,"updatedAt"));
        if(!recent(pt.utc,utc,capacity?3600:1800))continue;
        pt.name=str(a,"trainNum")+L" "+str(a,"routeName");pt.subtitle=str(a,"destName");
        auto service=str(a,"trainID");
        if(service.empty())service=pt.name+L"/"+str(a,"origCode");
        pt.trackId=railId(L"NA/"+str(a,"provider")+L"/"+service);
        pt.glyph=Glyph::Train;
        put(pt,L"SPEED",digits(num(a,"velocity")),L"mph");put(pt,L"HEADING",str(a,"heading"));
        static const wchar_t* compass[]={L"N",L"NNE",L"NE",L"ENE",L"E",L"ESE",L"SE",L"SSE",L"S",L"SSW",L"SW",L"WSW",L"W",L"WNW",L"NW",L"NNW"};
        for(unsigned i=0;i<std::size(compass);++i)if(str(a,"heading")==compass[i]){
            pt.course=i*22.5;break;
        }
        pt.more(L"Origin",str(a,"origName"));pt.more(L"Reported stop",str(a,"eventName"));
        auto status=str(a,"statusMsg");
        if(status.find_first_not_of(L" \t\n\r")!=wstring::npos)pt.more(L"Status",status.substr(0,120));
        pt.more(L"Provider",str(a,"provider"));pt.more(L"Service ID",str(a,"trainID"));
        for(const auto& stop:arr(at(a,"stations"))){
            if(str(stop,"status")!=L"Enroute")continue;
            pt.more(L"Next stop",str(stop,"name"));
            auto scheduled=iso(str(stop,"schArr")),arrival=iso(str(stop,"arr"));
            if(scheduled)pt.extraFields.push_back({L"Scheduled",L"",L"",scheduled,true});
            if(arrival && arrival!=scheduled && arrival>=pt.utc)
                pt.extraFields.push_back({L"Est. arrival",L"",L"",arrival,true});
            break;
        }
        put(pt,L"TO",pt.subtitle);putTime(pt,L"",pt.utc);out[Rail].nearby(p,pt,10,capacity?12438:175,capacity);
    }
}
#include "regional-feeds.inc"

void trafficReports(Series& out,Load get,const Place& p,MapArea capacity){
    if(p.lat>=47 && p.lat<=61 && p.lon>=-140 && p.lon<=-112){
        reports::bcTraffic(out,get,p,capacity);return;
    }
    if(p.lon< -127||p.lon> -112||p.lat<31||p.lat>44)return;
    auto xml=get(L"media.chp.ca.gov",L"/sa_xml/sa.xml");
    string_view body(xml);
    while(!body.empty()){
        size_t end=body.find("</Log>");if(end==string_view::npos)break;
        auto record=body.substr(0,end);body.remove_prefix(end+6);
        auto coords=columns(between(record,"<LATLON>","<"),':');if(coords.size()!=2)continue;
        Contact pt;pt.lat=decimal(coords[0])/1e6;pt.lon=-std::abs(decimal(coords[1]))/1e6;
        pt.name=fromBytes(between(record,"<LogType>","<"));pt.subtitle=fromBytes(between(record,"<Location>","<"));
        put(pt,L"AREA",fromBytes(between(record,"<Area>","<")));put(pt,L"ROAD",pt.subtitle);
        put(pt,L"PT",fromBytes(between(record,"<LogTime>","<")));out[Road].nearby(p,pt,10,90,capacity);
    }
}
void pressure(Series& out,Load get,const Place& p,Tick utc){
    auto root=json(get(L"api.open-meteo.com",L"/v1/forecast?"+params(p)+L"&hourly=snow_depth,snowfall,pressure_msl,shortwave_radiation&past_days=1&forecast_days=3&timeformat=unixtime"));
    auto& h=at(root,"hourly");auto& time=arr(at(h,"time"));double total=0;
    for(size_t i=0;i<time.size();++i){
        auto t=epoch(val(time[i]));if(t>utc||!recent(t,utc,86399))continue;
        for(auto id:{Pressure,Snow}){
            double n=val(nth(at(h,id==Snow?"snow_depth":"pressure_msl"),i));
            if(!std::isfinite(n))continue;
            auto& v=out[id];v.kind=Instrument::Chart;v.stamp=t;v.caption=L"Open-Meteo";v.legend=L"24H";
            v.trace.push_back(n);
            if(id==Snow){
                total+=val(nth(at(h,"snowfall"),i),0);
                v.headline=digits(n*100,1);v.unit=L"cm";
            }else{v.headline=digits(n,1);v.unit=L"hPa";}
        }
    }
    // Each shortwave value is the mean over the preceding hour. Use 24 full
    // forecast intervals starting at the current hour for a flat 1 kWp array.
    Instrument solar;double wh=0,peak=0;
    Tick first=utc-utc%3600+3600;
    for(size_t i=0;i<time.size() && solar.trace.size()<24;++i){
        auto t=epoch(val(time[i]));
        if(t!=first+solar.trace.size()*3600)continue;
        double radiation=val(nth(at(h,"shortwave_radiation"),i));
        if(!(radiation>=0 && radiation<=1600))break;
        double w=std::min(1000.,radiation*.8);
        solar.trace.push_back(w);wh+=w;peak=std::max(peak,w);
    }
    if(solar.trace.size()==24){
        solar.kind=Instrument::Chart;solar.headline=digits(wh/1000,2);solar.unit=L"kWh";
        solar.caption=L"1 kWp / EST";solar.legend=L"24H";
        solar.add(L"ARRAY",L"1.0",L"kWp");solar.add(L"PEAK",digits(peak),L"W");
        solar.add(L"YIELD",solar.headline,L"kWh");solar.add(L"LOSSES",L"20",L"%");
        out[SolarPotential]=std::move(solar);
    }
    if(out.count(Pressure)){
        auto& v=out.at(Pressure);v.add(L"Δ 24H",digits(v.trace.back()-v.trace.front(),1),L"hPa");
        v.add(L"MIN",digits(*std::min_element(v.trace.begin(),v.trace.end()),1));v.add(L"MAX",digits(*std::max_element(v.trace.begin(),v.trace.end()),1));
    }
    if(out.count(Snow))out.at(Snow).add(L"SNOW / 24H",digits(total,1),L"cm");
}
// APRS World's public viewport API. Send integer-degree bounds, never an
// identifier. Keep the small local search unless it yields fewer than four.
Instrument publicAprs(const Place& place,Tick utc,Load get,MapArea capacity){
    if(!place.valid())return {};
    Instrument result;
    bool answered=false;
    std::map<wstring,Contact> stations;
    for(int miles:{100,500}){
        if(miles==100 && std::hypot(capacity.width,capacity.height)>100)continue;
        if(miles==500 && capacity.height>0)
            miles=std::clamp(int(std::ceil(std::hypot(capacity.width,capacity.height))),125,500);
        double angle=miles/3958.76;
        int south=int(std::max(-90.,std::floor(place.lat-angle/deg)));
        int north=int(std::min(90.,std::ceil(place.lat+angle/deg)));
        double span=south<=-90 || north>=90?180:std::asin(std::sin(angle)/std::cos(place.lat*deg))/deg;
        int west=span==180?-180:int(std::floor(place.lon-span));
        int east=span==180?180:int(std::ceil(place.lon+span));
        auto read=[&](int w,int e){
            auto path=format(L"/api/stations/bbox?w=%d&s=%d&e=%d&n=%d&since=900&limit=1500",w,south,e,north);
            auto root=json(get(L"api.aprs.world",path));
            if(!at(root,"stations").is<Arr>())return;
            answered=true;
            for(auto& item:arr(at(root,"stations"))){
                Contact pt;
                pt.name=str(item,"callsign");pt.utc=iso(str(item,"last_seen"));
                pt.lat=num(item,"lat");pt.lon=num(item,"lon");
                if(pt.name.empty() || pt.name.size()>16 || !pt.utc || pt.utc>utc+60 || pt.utc+900<=utc ||
                   !(std::abs(pt.lat)<=90 && std::abs(pt.lon)<=180) || (pt.lat==0 && pt.lon==0))continue;
                auto existing=stations.find(pt.name);
                if(existing!=stations.end() && existing->second.utc>=pt.utc)continue;
                double speed=num(item,"speed_kmh"),course=num(item,"course_deg"),altitude=num(item,"altitude_m");
                pt.subtitle=str(item,"symbol_code")==L"_"?L"WX":speed>1?L"MOBILE":L"APRS";
                auto symbol=str(item,"symbol_code"),table=str(item,"symbol_table");
                if(symbol.size()==2)pt.alertSignal=responseSymbol(symbol[0],symbol[1]);
                else if(table.size()==1 && symbol.size()==1)pt.alertSignal=responseSymbol(table[0],symbol[0]);
                pt.more(L"Symbol code",symbol.substr(0,2));
                const auto& note=at(item,"comment");
                pt.aprs=std::make_shared<AprsReport>(AprsReport::World,
                    note.is<string>()?aprsText(note.get<string>()):wstring{});
                putTime(pt,L"UPDATED",pt.utc);
                if(speed>=0 && speed<2000)put(pt,L"SPEED",digits(speed/1.852,1),L"kt");
                if(course>=0 && course<=360)put(pt,L"COURSE",digits(course),L"°");
                if(altitude>=-500 && altitude<=50000)put(pt,L"ALTITUDE",digits(altitude),L"m");
                auto key=pt.name;stations[std::move(key)]=std::move(pt);
            }
        };
        read(std::max(-180,west),std::min(180,east));
        if(west< -180)read(west+360,180);
        if(east>180)read(-180,east-360);
        result.points.clear();result.mapExtras.clear();
        for(auto& [call,pt]:stations)result.nearby(place,pt,10,miles,capacity);
        if(!answered || result.points.size()>=4)break;
    }
    if(!answered){result.offline=true;result.headline=L"Feed unavailable";}
    return result;
}
} // namespace
void search::addParks(search::Atlas& out,Language language){
    Config c;c.language=language;
    parkmap::nearby(c,&out);
}
// Only use known incident identifiers. The projection uses the same city and
// azimuthal distances as the other layers. Never infer a perimeter from acres.
RegionalLayers fetchLayers(RegionalLayers current,const Place& place,Tick utc,bool clouds,
                           const vector<wstring>& incidents,Load get){
    if(!place.valid())return current;
    if(clouds){
        Tick stamp=0;
        if(auto grid=regionalGrid(get,place,utc,true,stamp)){
            current.clouds=std::move(grid);current.cloudsAt=stamp;
        }
    }
    wstring ids;
    std::set<wstring> requested;
    for(const auto& id:incidents){
        if(!validIncident(id) || !requested.insert(id).second)continue;
        if(!ids.empty())ids+=L",";
        ids+=L"%27%7B"+id.substr(1,36)+L"%7D%27";
        if(requested.size()==32)break; // Stay below the request URL size limit.
    }
    if(ids.empty())return current;
    auto root=json(get(L"services3.arcgis.com",
        L"/T4QMspbfLg3qTGWY/arcgis/rest/services/WFIGS_Interagency_Perimeters/FeatureServer/0/query"
        L"?f=json&where=attr_IrwinID%20IN%20("+ids+L")&outFields=attr_IrwinID,poly_DateCurrent"
        L"&returnGeometry=true&outSR=4326&maxAllowableOffset=0.0006&geometryPrecision=5&resultRecordCount=40"));
    if(!at(root,"features").is<Arr>())return current;
    auto polygons=std::make_shared<RegionalLayers::Boundaries>();
    size_t budget=36000;
    for(auto& feature:arr(at(root,"features"))){
        auto& attr=at(feature,"attributes");
        auto id=str(attr,"attr_IrwinID");CharUpperBuffW(id.data(),DWORD(id.size()));
        Tick stamp=epoch(num(attr,"poly_DateCurrent")/1000);
        if(!requested.count(id) || !recent(stamp,utc,14*86400))continue;
        auto& boundary=(*polygons)[id];
        if(boundary.observed>stamp)continue;
        if(boundary.observed<stamp){boundary.rings.clear();boundary.observed=stamp;}
        for(auto& polygon:arr(at(at(feature,"geometry"),"rings"))){
            auto& ring=arr(polygon);
            if(ring.size()<4 || ring.size()>budget)continue;
            vector<RegionalLayers::Point> path;
            for(auto& xy:ring){
                double lat=val(nth(xy,1)),lon=val(nth(xy,0));
                if(!(std::abs(lat)<=90 && std::abs(lon)<=180))break;
                double miles=distanceMiles(place.lat,place.lon,lat,lon);
                if(!(miles<=600))break;
                double a=bearingTo(place,lat,lon)*deg;
                path.push_back({float(miles*std::sin(a)),float(miles*std::cos(a))});
            }
            if(path.size()!=ring.size() || path.front().east!=path.back().east ||
               path.front().north!=path.back().north)continue;
            budget-=path.size();
            boundary.rings.push_back(std::move(path));
        }
    }
    current.fires=std::move(polygons);current.firesAt=utc;
    return current;
}
// Only the selected transponder ID goes out. No map coordinates, names,
// or third-party URLs are used to form these optional registry requests.
RegistryFacts lookupFacts(Metric type,unsigned track,Load get){
    RegistryFacts result;
    auto fetch=[&](const wchar_t* host,const wstring& path){
        return json(get==downloadFeed?downloadLookup(host,path,result.retry):get(host,path));
    };
    auto add=[&](const wchar_t* key,wstring value){
        if(!value.empty() && value.size()<=120)result.fields.push_back({key,std::move(value),L""});
    };
    if(type==Aircraft){
        if(!track || track>0xffffff)return result;
        const auto hex=format(L"%06X",track);
        auto root=fetch(L"api.adsbdb.com",L"/v0/aircraft/"+hex);
        const auto& data=at(at(root,"response"),"aircraft");
        if(str(data,"mode_s")!=hex)return result;
        add(L"Manufacturer",str(data,"manufacturer"));
        add(L"Model",str(data,"type"));
        add(L"Registration",str(data,"registration"));
        add(L"Registered country",str(data,"registered_owner_country_name"));
        if(!result.fields.empty())result.source=L"ADSBdb";
        return result;
    }
    if(type!=Marine || track<100000000 || track>999999999)return result;
    auto root=fetch(L"ais.openwaters.io",L"/v1/vessels/"+std::to_wstring(track));
    const auto& p=at(root,"properties");
    if(num(p,"mmsi")!=track)return result;
    const auto& data=at(p,"particulars");
    const auto& wiki=at(at(p,"sources"),"wikidata");
    if(str(wiki,"license")!=L"CC0-1.0")return result;
    auto value=[&](const char* key){
        if(str(at(p,"provenance"),key)!=L"wikidata")return wstring{};
        auto s=str(data,key);
        return s.empty()?digits(num(data,key)):s;
    };
    auto kind=value("ship_type");
    add(L"Ship type",kind);
    add(L"Operator",value("operator"));
    add(L"Home port",value("home_port"));
    add(L"Built",value("year_built"));
    add(L"Builder",value("builder"));
    add(L"Gross tonnage",value("gross_tonnage"));
    add(L"Registry",value("registry"));
    if(!result.fields.empty())result.source=L"Open Waters / Wikidata";
    if(!cruiseMmsi(track) && kind.find(L"cruise")==wstring::npos && kind.find(L"passenger")==wstring::npos &&
       kind.find(L"ferry")==wstring::npos)return result;
    const wstring prefix=L"https://www.wikidata.org/wiki/";
    auto url=str(wiki,"url");
    if(url.rfind(prefix,0)!=0)return result;
    auto id=url.substr(prefix.size());
    if(id.size()<2 || id.size()>14 || id[0]!=L'Q' || id.find_first_not_of(L"0123456789",1)!=wstring::npos)return result;
    auto record=fetch(L"www.wikidata.org",L"/w/api.php?action=wbgetentities&ids="+id+L"&props=claims&format=json");
    const auto& claims=at(at(at(record,"entities"),string(id.begin(),id.end()).c_str()),"claims");
    // P1083 may also describe crew or vehicle spaces. Prefer explicit
    // passenger counts and never present design capacity as occupancy.
    int capacity=0,passengers=0;
    for(const auto& claim:arr(at(claims,"P1083"))){
        if(str(claim,"rank")==L"deprecated")continue;
        const auto& q=at(at(at(claim,"mainsnak"),"datavalue"),"value");
        auto unit=str(q,"unit");double amount=num(q,"amount");
        bool pax=unit==L"http://www.wikidata.org/entity/Q319604";
        if(!(amount>0 && amount<=20000 && floor(amount)==amount) || (!pax && unit!=L"1" && unit!=L"http://www.wikidata.org/entity/Q5"))continue;
        const auto& part=arr(at(at(claim,"qualifiers"),"P518"));
        if(!part.empty()){
            if(part.size()!=1 || str(at(at(part[0],"datavalue"),"value"),"id")!=L"Q319604")continue;
            pax=true;
        }
        auto& best=pax?passengers:capacity;
        best=std::max(best,int(amount));
    }
    if(passengers)add(L"Passenger capacity",std::to_wstring(passengers));
    else if(capacity)add(L"Max capacity",std::to_wstring(capacity));
    if(passengers || capacity)result.source=L"Open Waters / Wikidata";
    return result;
}
#include "wikidata.inc"
wstring recentAprsPackets(const wstring& call,Load get){
    // Only a selected public station can trigger this request. Treat received
    // packets as plain text, never as URLs or commands.
    if(call.empty() || call.size()>16 ||
       call.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=wstring::npos)return {};
    auto root=json(get(L"api.aprs.world",L"/api/stations/"+call+L"/raw?limit=10"));
    wstring result;
    size_t count=0;
    for(auto& row:arr(at(root,"packets"))){
        const auto& raw=at(row,"raw");
        if(!raw.is<string>())continue;
        auto line=aprsText(raw.get<string>());
        if(line.empty())continue;
        if(!result.empty())result+=L"\r\n\r\n";
        result+=line;
        if(++count==10)break;
    }
    return result;
}
Series getViews(Metric id,const Config& c,Tick utc,Load get){
    Series out;
    for(auto pair:{std::pair{Aprs,L"aprs.csv"},{Broadcast,L"broadcast.csv"},{Towers,L"towers.csv"},
        {Radiation,L"radiation.csv"},{TotalPlanes,L"aircraft.csv"},{Reentry,L"reentry.csv"}}){
        if(id!=pair.first)continue;
        auto local=parseTelemetry(telemetryPath()+pair.second,id,c,utc);
        if(local.count(id)&&!local.at(id).empty())return local;
    }
    const auto& p=c.place;
    switch(id){
    case Aprs:{
        if(!c.on(Aprs))break;
        auto path=telemetryPath();
#ifdef __APPLE__
        if(get==downloadFeed && std::filesystem::exists(mac::path(path+L"aprs-call.txt")))
#else
        if(get==downloadFeed && GetFileAttributesW((path+L"aprs-call.txt").c_str())!=INVALID_FILE_ATTRIBUTES)
#endif
            out[Aprs]=readAprs(c,utc);
#ifdef __APPLE__
        else if(get!=downloadFeed || !std::filesystem::exists(mac::path(path+L"aprs.csv")))
#else
        else if(get!=downloadFeed || GetFileAttributesW((path+L"aprs.csv").c_str())==INVALID_FILE_ATTRIBUTES)
#endif
            out[Aprs]=publicAprs(p,utc,get,c.extraCapacity());
        break;
    }
    case Quakes:seismic(out,get,p,utc,c.extraCapacity());break;
    case HF:propagation(out,get);break;
    case SpaceWx:solarActivity(out,get,utc);break;
    case Metar:airports(out,get,c,utc);break;
    case Water:if(p.lon< -112 && p.lon> -127 && p.lat>30 && p.lat<44)infrastructure(out,id,get,p,c.extraCapacity());break;
    case Broadcast:case Towers:infrastructure(out,id,get,p,c.extraCapacity());break;
    case Fires:fires(out,get,p,utc,c.extraCapacity());break;
    case Wildfires:wildfires(out,get,p,utc,c.extraCapacity());break;
    case Lightning:lightning(out,get,c,utc);break;
    case AirQuality:air(out,get,p,utc);break;
    case PollutionMap:pollution(out,get,p,utc);break;
    case Radar:radar(out,get,p,utc);break;
    case Volcano:volcano(out,get,p,c.extraCapacity());break;
    case Ocean:buoys(out,get,c,utc);break;
    case Tides:tides(out,get,p,utc);break;
    case Alerts:alerts(out,get,c,utc);break;
    case Radiation:radiation(out,get,p,utc,c.extraCapacity());break;
    case Asteroids:closeApproaches(out,get,utc);break;
    case Voyager:probes(out,get,utc);break;
    case Juno:out[Juno]=junoView(get,p,utc);break;
    case Dsn:out[Dsn]=readDsn(get(L"eyes.nasa.gov",L"/dsn/data/dsn.xml"),utc);break;
    case Reentry:reentries(out,get,utc);break;
    case TotalPlanes:worldFlights(out,get);break;
    case Outages:outages(out,get,utc,c.place,c.extraCapacity());break;
    case Cables:cables(out,get,p,c.extraCapacity());break;
    case PowerGrid:grid(out,get);break;
    case Plants:out[Plants]=powerPlants(p,c.extraCapacity());break;
    case FlightRestrictions:out[FlightRestrictions]=flightRestrictions(p,utc,get,c.extraCapacity());break;
    case Parks:out[Parks]=parkmap::nearby(c);break;
    case Rail:trains(out,get,p,utc,c.extraCapacity());break;
    case Road:trafficReports(out,get,p,c.extraCapacity());break;
    case RoadCameras:reports::cameras(out,get,c,utc);break;
    case Chokepoints:reports::passages(out,get,c,utc);break;
    case NaturalEvents:reports::nature(out,get,c,utc);break;
    case Disasters:reports::disasters(out,get,c,utc);break;
    case Economies:reports::economies(out,get,c);break;
    case GoogleNews:reports::googleNews(out,get,c,utc);break;
    case WorldNews:case LocalNews:case ConflictNews:case CyberNews:reports::stories(out,get,id,c,utc);break;
    case Snow:pressure(out,get,p,utc);break;
    default:break;
    }
    for(auto it=out.begin();it!=out.end();)if(it->second.empty() && !it->second.unlocatedAlerts)it=out.erase(it);else ++it;
    return out;
}
vector<uint32_t> terrainTile(int z,int x,int y,unsigned& retry){
    return pixels(terrainData(z,x,y,retry));
}
} // namespace hud
