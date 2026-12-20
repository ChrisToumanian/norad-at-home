#include "instruments.hpp"

namespace hud {
Glyph Vessel::glyph() const{
    if(type>=60 && type<=69)return cruiseMmsi(mmsi)?Glyph::Cruise:Glyph::Ferry;
    if(type>=70 && type<=79)return Glyph::Cargo;
    if(type>=80 && type<=89)return Glyph::Tanker;
    if(type==52 || type==31 || type==32)return Glyph::Tug;
    if(type==36)return Glyph::Sail;
    if(type==37 || (type>=40 && type<=49))return Glyph::Yacht;
    if(type==30)return Glyph::Fishing;
    if(type==50 || emergencyService())return Glyph::Patrol;
    return Glyph::Generic;
}
const wchar_t* shipCredit(ShipSource source){
    switch(source){
    case ShipSource::Volunteer:return L"Open Waters AIS volunteer database · ODbL 1.0";
    case ShipSource::Kystverket:return L"Norwegian Coastal Administration · NLOD 2.0";
    case ShipSource::BarentsWatch:return L"BarentsWatch · Norwegian Coastal Administration · NLOD 2.0";
    case ShipSource::Digitraffic:return L"Fintraffic / digitraffic.fi · CC BY 4.0";
    default:return L"AISHub contributors · aishub.net";
    }
}
void shipDetails(Contact& point,const Vessel& vessel){
    point.shipSource=vessel.source;
    point.glyph=vessel.glyph();
    point.more(L"Reported destination",vessel.destination);
    if(!vessel.destination.empty() && vessel.eta.size()==11 && vessel.eta[2]=='-' && vessel.eta[5]==' ' && vessel.eta[8]==':'){
        int m,d,h,n;
        if(swscanf(vessel.eta.c_str(),L"%d-%d %d:%d",&m,&d,&h,&n)==4 &&
           m>=1 && m<=12 && d>=1 && d<=31 && h>=0 && h<24 && n>=0 && n<60)
            point.more(L"Reported ETA",vessel.eta,L"UTC");
    }
    static const wchar_t* modes[]={L"Under way",L"At anchor",L"Not under command",L"Restricted maneuverability",
        L"Constrained by draught",L"Moored",L"Aground",L"Fishing",L"Under sail"};
    if(vessel.nav>=0 && vessel.nav<int(std::size(modes)))point.more(L"Navigation",modes[vessel.nav]);
    point.more(L"Flag",vessel.flag);
    if(vessel.callsign!=point.name)point.more(L"Call sign",vessel.callsign);
    if(vessel.imo)point.more(L"IMO",std::to_wstring(vessel.imo));
    if(vessel.beam)point.more(L"Beam",std::to_wstring(vessel.beam),L"m");
    if(vessel.draught>0)point.more(L"Draught",format(L"%.1f",vessel.draught),L"m");
    if(vessel.heading>=0)point.more(L"Heading",format(L"%03u",unsigned(vessel.heading+.5)%360),L"°");
}
const wchar_t* Vessel::category() const {
    // AIS ship and cargo type. The last digit of the larger families
    // describes cargo hazards, not the vessel's function.
    if(type>=60 && type<=69)return cruiseMmsi(mmsi)?L"CRUISE SHIP":L"PASSENGER";
    if(type>=70 && type<=79)return L"CARGO";
    if(type>=80 && type<=89)return L"TANKER";
    if(type>=40 && type<=49)return L"FAST CRAFT";
    switch(type){
    case 30:return L"FISHING";
    case 31:case 32:return L"TOWING";
    case 33:return L"DREDGER";
    case 34:return L"DIVING";
    case 36:return L"SAILBOAT";
    case 37:return L"PLEASURE";
    case 50:return L"PILOT";
    case 51:return L"RESCUE";
    case 52:return L"TUG";
    case 53:return L"TENDER";
    case 55:return L"LAW ENFORCEMENT";
    case 58:return L"MEDICAL";
    default:return nullptr;
    }
}

bool Vessel::emergencyService() const{
    // AIS service types 51, 55 and 58 cover rescue, police and medical
    // transport. A fireboat may instead identify itself by name.
    if(type==51 || type==55 || type==58)return true;
    unsigned prefix=mmsi/1000000;
    if(prefix==970 || prefix==972 || prefix==974)return true; // AIS-SART, MOB and EPIRB
    if(call.empty())return false;
    wstring name=call;
    CharUpperBuffW(name.data(),DWORD(name.size()));
    for(auto& ch:name)if(!iswalpha(ch))ch=L' ';
    name=L" "+name+L" ";
    for(auto word:{L" MARINE RESCUE ",L" SEA RESCUE ",L" RNLI ",L" USCG ",L" LIFEBOAT "})
        if(name.find(word)!=wstring::npos)return true;
    if(type>=60 && type<90)return false;
    for(auto word:{L" FIREBOAT ",L" FIRE BOAT ",L" FIRE RESCUE ",L" POLICE ",L" SHERIFF ",
                   L" RESCUE ",L" COAST GUARD ",L" AMBULANCE ",L" PARAMEDIC "})
        if(name.find(word)!=wstring::npos)return true;
    return false;
}

// One centered area query, up to the anonymous 100-square-degree limit.
// Reduce the radius at high latitudes instead of requesting a grid of boxes.
int marineRadius(const Place& p,double miles){
    const double cosLat=std::cos(p.lat*deg);
    int r=int(std::clamp(std::ceil(miles),double(MarineGrid::radius),340.));
    while(r>MarineGrid::radius){
        double arc=r/3958.76;
        if(cosLat>std::sin(arc) && 4*(arc/deg)*(std::asin(std::sin(arc)/cosLat)/deg)<98)break;
        --r;
    }
    return r;
}
vector<wstring> marineQueries(const Place& p,int radius){
    if(!p.valid())return {};
    // Enclose a spherical cap, then discard the corners when parsing.
    constexpr double rad=3.14159265358979323846/180;
    double angle=radius/3958.76;
    double south=std::max(-90.,p.lat-angle/rad-.0001);
    double north=std::min(90.,p.lat+angle/rad+.0001);
    double span=north==90 || south==-90?180:
        std::asin(std::sin(angle)/std::cos(rad*p.lat))/rad+.0001;
    vector<wstring> requests;
    auto add=[&](double west,double east){
        // Open Waters permits 100 square degrees per anonymous area request.
        // Near a pole even the minimum 50-mile circle may need several queries.
        int parts=int(std::ceil((north-south)*(east-west)/99));
        for(int i=0;i<parts;++i){
            double a=west+(east-west)*i/parts,b=west+(east-west)*(i+1)/parts;
            requests.push_back(format(L"/v1/vessels?bbox=%.4f,%.4f,%.4f,%.4f&kind=vessel&max_age=60m&max_age_moving=60m",south,a,north,b));
        }
    };
    double west=p.lon-span,east=p.lon+span;
    if(span>=180)add(-180,180);
    else if(west< -180){add(west+360,180);add(-180,east);}
    else if(east>180){add(west,180);add(-180,east-360);}
    else add(west,east);
    return requests;
}

void MarineFeed::include(const Vessel& ship,size_t capacity){
    capacity=std::clamp<size_t>(capacity,1,maxDensity);
    auto insert=[&](vector<Vessel>& list,size_t limit){
        if(list.size()==limit && ship.miles>=list.back().miles)return;
        for(auto& other:list)if(other.mmsi==ship.mmsi)return;
        auto pos=std::upper_bound(list.begin(),list.end(),ship.miles,
                                  [](double d,const Vessel& v){return d<v.miles;});
        list.insert(pos,ship);
        if(list.size()>limit)list.pop_back();
    };
    insert(nearest,MarineGrid::limit);insert(mapShips,capacity);
    if(!ship.stationary && ship.speed>=1){
        insert(moving,MarineGrid::limit);insert(mapMoving,capacity);
    }
}

void MarineGrid::select(const Place& p,bool movingOnly){
    if(center.lat!=p.lat || center.lon!=p.lon || center.valid()!=p.valid()){
        feed={};stamp={};refreshAt=rotateAt=index=0;
    }
    if(movingOnly!=hideStationary)rotateAt=index=0;
    center=p;
    hideStationary=movingOnly;
}
bool MarineGrid::due(Tick now,bool visible,bool fullMap) const {
    bool fast=fullMap && feed.ok && now+interval>=refreshAt+mapInterval;
    return visible && center.valid() && (fast || now>=refreshAt) && now>=blockedUntil;
}
void MarineGrid::accept(MarineFeed result,const Place& request,Tick now){
    if(result.retrySeconds)blockedUntil=now+std::max(interval,Tick(result.retrySeconds)*1000);
    if(request.lat!=center.lat || request.lon!=center.lon)return;
    feed=std::move(result);
    refreshAt=now+interval;
    index=0;rotateAt=now+highlight;
    if(feed.ok)stamp=utcSeconds();
}
void MarineGrid::advance(Tick now,bool entering){
    if(entering || !rotateAt || index>=ships().size()){
        if(index>=ships().size())index=0;
        rotateAt=now+highlight;
    }else if(now>=rotateAt && ships().size()>1){
        index=(index+1)%ships().size();
        rotateAt=now+highlight;
    }
}
const wchar_t* MarineGrid::status(Tick now) const {
    if(now<blockedUntil)return L"Marine data rate limited";
    if(now>=refreshAt)return L"Checking marine traffic…";
    if(!feed.ok)return L"Marine data unavailable";
    if(ships().empty())return hideStationary?L"No moving vessels":L"No recent vessels";
    return nullptr;
}
} // namespace hud
