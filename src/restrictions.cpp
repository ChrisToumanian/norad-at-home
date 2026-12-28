#include "instruments.hpp"
#include <picojson.h>
#ifdef __APPLE__
#include "xml.hpp"
#else
#include <shlwapi.h>
#include <xmllite.h>
#endif
#include <mutex>

namespace hud {
namespace {
using Window=FlightArea::Window;
constexpr Tick day=86400;
struct Schedule {
    vector<Window> slots;
    wstring altitude;
};
#ifndef __APPLE__
struct Release {void operator()(IUnknown* p) const {p->Release();}};
#endif
Tick instant(wstring value){
    // FAA effective times are UTC. The named zones are for local presentation.
    if(value.size()==19)value+=L'Z';
    return parseLaunchTime(value);
}
using Tags=std::map<wstring,wstring>;
wstring level(Tags& area,const wstring& suffix){
    auto value=area[L"valDistVer"+suffix],unit=area[L"uomDistVer"+suffix];
    if(value.empty() || value.size()>6 || value.find_first_not_of(L"0123456789")!=wstring::npos)return {};
    if(unit==L"FL")return L"FL"+value;
    if(unit!=L"FT")return {};
    if(value==L"0")return L"SFC";
    return value+(area[L"codeDistVer"+suffix]==L"HEI"?L" AGL":L" FT");
}
void appendWindow(Schedule& result,Tags& notice,Tags& area,Tags& schedule){
    Tick start=instant(notice[L"dateEffective"]),end=instant(notice[L"dateExpire"]);
    // Require a bounded event. Some permanent or until-further-notice
    // restrictions are also present in the TFR layer.
    if(!start || end<=start || end-start>90*day)return;
    auto a=instant(schedule[L"dateEffective"]),b=instant(schedule[L"dateExpire"]);
    if(!a || !b)return;
    start=std::max(start,a);end=std::min(end,b);
    if(start>=end)return;
    auto lower=level(area,L"Lower"),upper=level(area,L"Upper");
    wstring band=lower.empty()||upper.empty()?L"":lower+L"–"+upper;
    if(result.slots.empty())result.altitude=band;
    else if(band!=result.altitude)result.altitude=L"VARIES";
    if(schedule[L"isTimeSeparate"]==L"TRUE" || schedule.count(L"startTime") || schedule.count(L"endTime")){
        auto from=instant(schedule[L"startTime"]),to=instant(schedule[L"endTime"]);
        if(!from || !to)return;
        // The date on startTime may be the day the notice was drawn up.
        // Intersect each daily interval (including overnight ones) with the event.
        auto length=(to%day+day-from%day)%day;
        if(!length)return;
        for(Tick t=start-start%day-day+from%day;t<end;t+=day)
            if(t+length>start)result.slots.push_back({std::max(start,t),std::min(end,t+length)});
    }else if(notice[L"codeDailyOper"]!=L"true" || area[L"isScheduledTfrArea"]==L"FALSE"){
        result.slots.push_back({start,end});
    }
}
std::optional<Schedule> readSchedule(const string& xml,const wstring& id){
    if(xml.empty() || xml.size()>4*1024*1024)return {};
#ifdef __APPLE__
    auto reader=std::make_unique<IXmlReader>(xml,32);
#else
    std::unique_ptr<IStream,Release> stream(SHCreateMemStream(reinterpret_cast<const BYTE*>(xml.data()),UINT(xml.size())));
    IXmlReader* raw=nullptr;
    if(!stream || FAILED(CreateXmlReader(__uuidof(IXmlReader),reinterpret_cast<void**>(&raw),nullptr)))return {};
    std::unique_ptr<IXmlReader,Release> reader(raw);
    if(FAILED(reader->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit)) ||
       FAILED(reader->SetProperty(XmlReaderProperty_MaxElementDepth,32)) ||
       FAILED(reader->SetInput(stream.get())))return {};
#endif
    Schedule result;
    Tags notice,area,schedule;
    std::array<wstring,33> path;
    XmlNodeType type;
    HRESULT status;
    while((status=reader->Read(&type))==S_OK){
        UINT depth=0;
        if(FAILED(reader->GetDepth(&depth)) || depth>=path.size())return {};
        const wchar_t* value=nullptr;
        if(type==XmlNodeType_Element){
            if(FAILED(reader->GetLocalName(&value,nullptr)))return {};
            path[depth]=value;
            if(!depth && path[0]!=L"XNOTAM-Update")return {};
            if(path[depth]==L"aseTFRArea")area.clear();
            if(path[depth]==L"ScheduleGroup")schedule.clear();
        }else if(type==XmlNodeType_Text && depth>=2){
            auto& parent=path[depth-2];auto& key=path[depth-1];
            Tags* target=parent==L"Not" || parent==L"NotUid"?&notice:
                         parent==L"aseTFRArea"?&area:parent==L"ScheduleGroup"?&schedule:nullptr;
            UINT n=0;
            if(target && reader->GetValue(&value,&n)==S_OK && n<=64)(*target)[key]=wstring(value,n);
        }else if(type==XmlNodeType_EndElement && path[depth]==L"ScheduleGroup"){
            if(result.slots.size()>2048)return {};
            appendWindow(result,notice,area,schedule);
        }
    }
    if(status!=S_FALSE || notice[L"noSeqNo"].empty() ||
       notice[L"noSeqNo"].find_first_not_of(L"0123456789")!=wstring::npos ||
       wcstoul(notice[L"noSeqNo"].c_str(),nullptr,10)!=wcstoul(id.c_str()+2,nullptr,10))return {};
    // A NOTAM can cover nested zones and overlapping or disjoint windows.
    std::sort(result.slots.begin(),result.slots.end(),[](Window a,Window b){return a.start<b.start;});
    vector<Window> merged;
    for(auto slot:result.slots){
        if(merged.empty() || merged.back().end<slot.start)merged.push_back(slot);
        else merged.back().end=std::max(merged.back().end,slot.end);
    }
    result.slots=std::move(merged);
    return result;
}

using Json=picojson::value;
using Array=picojson::array;
wstring field(const Json& object,const char* key){
    if(!object.is<picojson::object>() || !object.get(key).is<string>())return {};
    return fromBytes(object.get(key).get<string>());
}
struct Notice {
    wstring id,location,reason,revision;
    double miles=1e9,bearing=0;
    vector<vector<FlightArea::Point>> outlines;
};
void outline(Notice& notice,const Json& polygon,const Place& place){
    if(!polygon.is<Array>() || polygon.get<Array>().empty())return;
    const auto& ring=polygon.get<Array>().front();
    if(!ring.is<Array>() || ring.get<Array>().size()<4 || ring.get<Array>().size()>12000)return;
    vector<FlightArea::Point> points;
    double left=1e9,right=-1e9,top=-1e9,bottom=1e9;
    for(auto& position:ring.get<Array>()){
        if(!position.is<Array>())return;
        auto& xy=position.get<Array>();
        if(xy.size()<2 || !xy[0].is<double>() || !xy[1].is<double>())return;
        double lon=xy[0].get<double>(),lat=xy[1].get<double>();
        if(!(std::abs(lon)<=180 && std::abs(lat)<=90))return;
        auto d=distanceMiles(place.lat,place.lon,lat,lon),angle=bearingTo(place,lat,lon)*deg;
        double x=d*std::sin(angle),y=d*std::cos(angle);
        left=std::min(left,x);right=std::max(right,x);bottom=std::min(bottom,y);top=std::max(top,y);
        points.push_back({float(x),float(y)});
    }
    if(left>=right || bottom>=top)return;
    auto x=(left+right)/2,y=(top+bottom)/2;
    if(auto distance=std::hypot(x,y);distance<notice.miles){
        notice.miles=distance;
        notice.bearing=std::fmod(360+std::atan2(x,y)/deg,360.);
    }
    notice.outlines.push_back(std::move(points));
}

bool readShapes(const string& payload,const Place& place,std::map<wstring,Notice>& notices){
    Json root;
    if(!picojson::parse(root,payload).empty() || field(root,"type")!=L"FeatureCollection" ||
       !root.get("features").is<Array>())return false;
    for(auto& feature:root.get("features").get<Array>()){
        if(!feature.is<picojson::object>())continue;
        auto& props=feature.get("properties");
        auto id=field(props,"NOTAM_KEY");
        id=id.substr(0,id.find(L'-'));
        if(id.size()!=6 || id[1]!=L'/' || id[0]<L'0' || id[0]>L'9' ||
           id.find_first_not_of(L"0123456789",2)!=wstring::npos)continue;
        auto& shape=feature.get("geometry");
        if(!shape.is<picojson::object>())continue;
        auto& item=notices[id];item.id=id;
        item.revision=field(props,"LAST_MODIFICATION_DATETIME");
        item.reason=field(props,"LEGAL");
        auto title=field(props,"TITLE"),state=field(props,"STATE");
        item.location=title.substr(0,title.find(L','));
        item.location.erase(0,item.location.find_first_not_of(L' '));
        if(item.location.empty())item.location=state;
        else if(state.size()==2 && item.location!=state)item.location+=L", "+state;
        if(item.location.empty())item.location=id;
        auto& coords=shape.get("coordinates");
        auto type=field(shape,"type");
        if(type==L"Polygon")outline(item,coords,place);
        if(type==L"MultiPolygon" && coords.is<Array>())
            for(auto& polygon:coords.get<Array>())outline(item,polygon,place);
    }
    return true;
}
} // namespace

void updateRestrictions(Instrument& v,Tick utc){
    v.points.erase(std::remove_if(v.points.begin(),v.points.end(),[&](auto& p){
        return !p.restriction || !p.restriction->next(utc);
    }),v.points.end());
    v.deadline=0;
    double farthest=0;
    for(auto& p:v.points){
        Tick end=p.restriction->windows.back().end;
        if(!v.deadline || end<v.deadline)v.deadline=end;
        for(auto& path:p.restriction->outlines)for(auto& xy:path)
            farthest=std::max(farthest,std::hypot(double(xy.east),double(xy.north)));
    }
    v.range=std::max(250.,std::ceil(farthest/250)*250);
}

Instrument flightRestrictions(const Place& place,Tick utc,Load get,MapArea viewport){
    constexpr auto host=L"tfr.faa.gov";
    if(!place.valid())return {};
    std::map<wstring,Notice> notices;
    auto fail=[](){Instrument v;v.offline=true;v.headline=L"Feed unavailable";return v;};
    if(!readShapes(get(host,L"/geoserver/TFR/ows?service=WFS&version=1.1.0&request=GetFeature"
                       L"&typeName=TFR:V_TFR_LOC&outputFormat=application/json&srsname=EPSG:4326"),place,notices))return fail();
    vector<Notice*> byDistance;
    for(auto& pair:notices)if(!pair.second.outlines.empty())byDistance.push_back(&pair.second);
    std::sort(byDistance.begin(),byDistance.end(),[](auto a,auto b){
        return a->miles==b->miles?a->id<b->id:a->miles<b->miles;
    });
    if(viewport.height>0)MapArea::spread(byDistance,[&](auto p){return viewport.polar(p->miles,p->bearing);});
    // One national map per refresh. Only download missing or revised schedules,
    // nearest first. Never cache a failed response or retain a withdrawn notice.
    using Cache=std::map<wstring,std::pair<wstring,Schedule>>;
    static Cache cache;
    static std::mutex guard;
    Cache local;
    if(get==downloadFeed){
        std::lock_guard<std::mutex> lock(guard);
        for(auto& [id,value]:cache)if(notices.count(id) && !value.first.empty() &&
            notices.at(id).revision==value.first)local.emplace(id,value);
    }
    Instrument v;v.kind=Instrument::Map;
    int requests=0,errors=0;
    for(auto* item:byDistance){
        auto& id=item->id;
        auto it=local.find(id);
        if(it==local.end()){
            if(errors>=3 || requests>=24)continue;
            ++requests;
            auto path=L"/download/detail_"+id.substr(0,1)+L"_"+id.substr(2)+L".xml";
            auto schedule=readSchedule(get(host,path),id);
            if(!schedule){++errors;continue;}
            it=local.emplace(id,std::make_pair(item->revision,std::move(*schedule))).first;
        }
        const auto& data=it->second.second;
        if(data.slots.empty() || data.slots.back().end<=utc)continue;
        auto area=std::make_shared<FlightArea>();
        area->id=id;area->windows=data.slots;area->altitude=data.altitude;
        area->outlines=std::move(item->outlines);
        Contact pt;pt.name=item->location;pt.subtitle=item->reason;
        pt.miles=item->miles;pt.bearing=item->bearing;pt.restriction=area;
        pt.utc=instant(item->revision);
        v.points.push_back(std::move(pt));
        if(v.points.size()==(viewport.limit?viewport.limit:10))break;
    }
    if(get==downloadFeed){
        std::lock_guard<std::mutex> lock(guard);
        cache=std::move(local);
    }
    if(v.points.empty() && errors)return fail();
    updateRestrictions(v,utc);
    return v;
}
} // namespace hud
