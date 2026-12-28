#include "hud.hpp"

namespace hud {
// Share request times only between search, the widget and the .scr.
// A short burst bucket smooths drags. A separate rolling 24-hour ceiling
// protects the anonymous daily allowance across restarts and longer runs.
Tick flightAllowance(const wstring& ledger,Tick utc,unsigned retrySeconds){
    constexpr Tick refill=19,capacity=16;
    struct Times {
        Tick next=0,blocked=0;
        std::array<Tick,480> sent{};
    };
#ifdef __APPLE__
    int file=open(mac::path(ledger).c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600);
    if(file<0)return 60;
    if(flock(file,LOCK_EX|LOCK_NB)){close(file);return 60;}
    Times times{};
    auto n=pread(file,&times,sizeof(times),0);
    if(n && n!=sizeof(times) && n!=2*sizeof(Tick)){close(file);return 60;}
#else
    HANDLE file=CreateFileW(ledger.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,
                            OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return 60;
    Times times{};
    DWORD n=0;
    if(!ReadFile(file,&times,sizeof(times),&n,nullptr) || (n && n!=sizeof(times) && n!=2*sizeof(Tick))){
        CloseHandle(file);return 60;
    }
#endif
    if(n==2*sizeof(Tick)){
        // Migrate any unrefilled debt from the previous 200-second bucket.
        auto debt=times.next>utc?std::min<Tick>(16,(times.next-utc+199)/200):0;
        std::fill_n(times.sent.begin(),debt,utc);
        times.next=utc+debt*refill;
    }
    if(times.next>utc+capacity*refill)times.next=utc+capacity*refill;
    if(times.blocked>utc+7*86400)times.blocked=0;
    auto& timespan=times.sent;
    auto end=std::remove_if(timespan.begin(),timespan.end(),[&](Tick t){return !t || t+86400<=utc;});
    std::fill(end,timespan.end(),0);
    Tick ready=std::max(times.blocked,std::max(times.next,(capacity-1)*refill)-(capacity-1)*refill);
    if(end==timespan.end())ready=std::max(ready,timespan.front()+86400);
    else if(end-timespan.begin()>=400){
        // Spread the reserve over the rest of the day instead of using
        // the last calls in a few minutes and going silent overnight.
        auto remaining=timespan.end()-end;
        const Tick last=*(end-1);
        if(timespan.front()+86400>last)
            ready=std::max(ready,last+(timespan.front()+86400-last)/remaining);
    }
    Tick wait=ready>utc?ready-utc:0;
    if(retrySeconds || !wait){
        if(retrySeconds)times.blocked=std::max(times.blocked,utc+retrySeconds);
        else if(end!=timespan.end()){
            times.next=std::max(utc,times.next)+refill;
            *end=utc;
        }
#ifdef __APPLE__
        if(pwrite(file,&times,sizeof(times),0)!=sizeof(times))wait=60;
#else
        if(SetFilePointer(file,0,nullptr,FILE_BEGIN)==INVALID_SET_FILE_POINTER ||
           !WriteFile(file,&times,sizeof(times),&n,nullptr) || n!=sizeof(times))wait=60;
#endif
    }
#ifdef __APPLE__
    close(file);
#else
    CloseHandle(file);
#endif
    return wait;
}

// FAA JO 7340.2 chapter 3, sections 3 and 4. Match designators with
// numeric suffixes and explicit operator names. An aircraft role does
// not confirm a dispatch, even if a nearby fire is on the map.
void Flight::classify(){
    // Use emitter category and ICAO type, never the airline or mission.
    auto known=[&](const wchar_t* types){
        return !typeCode.empty() && wstring(types).find(L" "+typeCode+L" ")!=wstring::npos;
    };
    auto starts=[&](const wchar_t* code){return typeCode.rfind(code,0)==0;};
    glyph=Glyph::Generic;
    if(category==L"A7" || known(L" R22 R44 R66 B06 B407 B412 B429 B505 B212 EC20 EC25 EC30 EC35 EC45 EC55 H125 H130 H135 H145 H160 AS50 AS55 AS65 AS32 UH1 H60 S76 S92 A109 A119 A139 A169 A189 MD52 MD60 H500 CH47 ")){
        glyph=Glyph::Rotor;
    }else if(category==L"B1")glyph=Glyph::Glider;
    else if(known(L" F15 F16 F18 F22 F35 EUFI T38 A10 RAFA "))glyph=Glyph::Fighter;
    else if(starts(L"A3") || starts(L"B7") || known(L" B38M B39M B3XM ") || starts(L"CRJ") ||
            known(L" BCS1 BCS3 B37M E135 E145 E170 E175 E75L E75S E190 E195 E290 E295 MD11 DC10 A20N A21N A19N ")){
        glyph=Glyph::Airliner;
    }else if(starts(L"GLF") || starts(L"LJ") || known(L" FA10 FA20 FA50 FA7X FA8X F900 ") ||
        known(L" C25A C25B C25C C500 C510 C525 C550 C560 C56X C650 C680 C68A C700 C750 E50P E55P E545 E550 HDJT PC24 CL30 CL35 CL60 GLEX GL5T GL7T SF50 ")){
        glyph=Glyph::Jet;
    }else if(known(L" BE20 B350 BE9L BE58 BE99 DA42 DA62 C310 C402 C414 C421 C425 C441 PA31 PA34 PA44 AT43 AT45 AT72 AT75 AT76 DH8A DH8B DH8C DH8D DHC6 P180 "))glyph=Glyph::Twin;
    else if(known(L" C150 C152 C162 C170 C172 C177 C180 C182 C185 C206 C208 C210 C240 P28A P28B P28R PA18 PA24 PA32 PA46 SR20 SR22 BE36 DA20 DA40 PC12 PC6 TBM7 TBM8 TBM9 "))glyph=Glyph::Prop;
}

void Flight::identify(wstring owner,wstring model,wstring code,bool military){
    auto clean=[](wstring s,size_t limit){
        s.erase(std::remove_if(s.begin(),s.end(),[](wchar_t ch){return ch<32;}),s.end());
        if(s.size()>limit)s.resize(limit);
        while(!s.empty() && s.back()==L' ')s.pop_back();
        return s;
    };
    auto upper=[](wstring s){
        if(!s.empty())CharUpperBuffW(s.data(),DWORD(s.size()));
        return s;
    };
    typeCode=upper(clean(code,5));
    if(typeCode.size()>4 || typeCode.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=wstring::npos)
        typeCode.clear();
    airframe=clean(model,46);
    classify();
    const auto id=upper(call),agency=L" "+upper(clean(owner,80))+L" ";
    auto prefix=[&](const wchar_t* name){
        size_t len=wcslen(name);
        return id.size()>len && id.compare(0,len,name)==0 && id[len]>=L'0' && id[len]<=L'9';
    };
    auto has=[&](const wchar_t* name){return agency.find(L" "+wstring(name)+L" ")!=wstring::npos;};
    using P=AirPriority;
    priority=P::Routine;role.clear();
    auto set=[&](P p,const wchar_t* label){priority=p;role=label;};
    if(prefix(L"TKR"))set(P::Fire,L"FIRE TANKER");
    else if(prefix(L"FRLD"))set(P::Fire,L"FIRE LEAD");
    else if(prefix(L"ARTAC"))set(P::Fire,L"AIR ATTACK");
    else if(prefix(L"XCN"))set(P::Fire,L"FIRE SCAN");
    else if(prefix(L"CFR") || has(L"CAL FIRE") || has(L"CALFIRE") ||
            has(L"FORESTRY AND FIRE PROTECTION"))set(P::FireService,L"CAL FIRE");
    else if(prefix(L"FTK") || prefix(L"MFIRE") || prefix(L"FRDMN") || prefix(L"WLDLD") ||
            has(L"FIRE DEPARTMENT") || has(L"FIRE DEPT") || has(L"FIRE PROTECTION DISTRICT") ||
            has(L"FIRE RESCUE") || has(L"FIRE AUTHORITY") || has(L"FIRE SERVICE") ||
            has(L"10 TANKER AIR CARRIER") || has(L"NEPTUNE AVIATION SERVICES"))
        set(P::FireService,L"FIRE SERVICE");
    else if(prefix(L"MEDEVAC") || prefix(L"MEDVAC") || prefix(L"MEDIC") || prefix(L"EMS") ||
            has(L"AIR AMBULANCE") || has(L"MEDEVAC") || has(L"PARAMEDIC") || has(L"EMS") ||
            has(L"LIFE FLIGHT") || has(L"LIFEFLIGHT") || has(L"EMERGENCY MEDICAL SERVICES"))
        set(P::Routine,L"MEDICAL");
    else if(prefix(L"RESCUE") || has(L"SEARCH AND RESCUE"))set(P::Routine,L"RESCUE");
    else if(prefix(L"NASA") || has(L"NASA"))set(P::Government,L"NASA");
    else if(prefix(L"NOAA") || has(L"NOAA"))set(P::Government,L"NOAA");
    else if(prefix(L"FEMA"))set(P::Government,L"FEMA");
    else if(prefix(L"CTG") || prefix(L"GCI") || prefix(L"ICG") || has(L"COAST GUARD"))
        set(P::Government,L"COAST GUARD");
    else if(prefix(L"POLICE") || has(L"POLICE") || has(L"SHERIFF") || has(L"SHERIFF'S") ||
            has(L"HIGHWAY PATROL") || has(L"LAW ENFORCEMENT"))
        set(P::Government,L"LAW ENFORCEMENT");
    else if(has(L"FOREST SERVICE"))set(P::Government,L"FOREST SERVICE");
    else if(military || has(L"AIR FORCE") || has(L"US ARMY") || has(L"US NAVY") ||
            has(L"NATIONAL GUARD"))set(P::Government,L"MILITARY");
    else if(has(L"GOVERNMENT OF") || has(L"DEPARTMENT OF THE INTERIOR") ||
            has(L"CUSTOMS AND BORDER PROTECTION"))set(P::Government,L"GOVERNMENT");
    // Role and operator are independent. A tanker callsign by itself does
    // not establish that the operator is a public agency.
    government=military || priority==P::Government || role==L"CAL FIRE" ||
        has(L"FIRE DEPARTMENT") || has(L"FIRE DEPT") || has(L"FIRE PROTECTION DISTRICT") ||
        has(L"FIRE AUTHORITY") || has(L"FOREST SERVICE") || has(L"CAL FIRE") ||
        has(L"CALFIRE") || has(L"FORESTRY AND FIRE PROTECTION") || has(L"DEPARTMENT OF THE INTERIOR");
}
bool Flight::emergencyService() const{
    // Use the known service, never proximity to a fire or government ownership.
    return !emergency.empty() || squawk==L"7700" || squawk==L"7600" || squawk==L"7500" ||
           priority>=AirPriority::FireService || role==L"MEDICAL" || role==L"RESCUE" || role==L"FEMA" ||
           role==L"LAW ENFORCEMENT" || role==L"COAST GUARD";
}
wstring Flight::description(const Config& c,bool compact)const{
    auto model=airframe.empty() || (compact && !typeCode.empty())?typeCode:airframe;
    auto text=c.tr(role);
    if(text.empty())return model;
    if(!model.empty() && (!compact || text.size()+model.size()<=18))text+=L" · "+model;
    return text;
}

void FlightGrid::select(const Place& p,bool government){
    if(!matches(p)){
        feed={};stamp={};upcoming.clear();
        refreshAt=rotateAt=index=0;
    }
    center=p;
    if(government!=governmentOnly){
        governmentOnly=government;
        feed.swapFilter();
        index=rotateAt=0;
        refill(1);
    }
}
bool FlightGrid::due(Tick now,bool visible,bool featured)const{
    bool fast=featured && feed.ok && (!feed.planes.empty() || !feed.mapPlanes.empty()) && now+interval>=refreshAt+burst;
    return visible && center.valid() && (fast || now>=refreshAt) && now>=blockedUntil;
}
void FlightGrid::accept(AircraftFeed result,const Place& request,Tick now){
    // Rate limits apply to the connection even if the user changed cities.
    if(result.retrySeconds)
        blockedUntil=now+std::max(interval,Tick(result.retrySeconds)*1000);
    if(!matches(request))return;
    std::stable_sort(result.planes.begin(),result.planes.end(),Flight::first);
    if(result.planes.size()>limit)result.planes.resize(limit);
    feed=std::move(result);
    if(governmentOnly)feed.swapFilter();
    refill(1);
    refreshAt=now+interval;
    index=0;rotateAt=now+highlight;
    if(feed.ok)stamp=utcSeconds();
}
void FlightGrid::refill(size_t start){
    upcoming.clear();
    for(size_t i=start;i<feed.planes.size();++i)upcoming.push_back(i);
    auto regular=std::find_if(upcoming.begin(),upcoming.end(),[&](size_t i){
        return feed.planes[i].priority==AirPriority::Routine;
    });
    std::shuffle(regular,upcoming.end(),rng);
    if(!start && regular==upcoming.begin() && upcoming.size()>1 && upcoming.front()==index)
        std::swap(upcoming.front(),upcoming.back());
    std::reverse(upcoming.begin(),upcoming.end());
}
void FlightGrid::advance(Tick now,bool entering){
    if(entering || !rotateAt || index>=feed.planes.size()){
        if(index>=feed.planes.size())index=0;
        rotateAt=now+highlight;
    }else if(now>=rotateAt && feed.planes.size()>1){
        if(upcoming.empty())refill(0);
        index=upcoming.back();
        upcoming.pop_back();
        rotateAt=(now-rotateAt<highlight?rotateAt:now)+highlight;
    }
}
const wchar_t* FlightGrid::status(Tick now)const{
    if(now<blockedUntil)return L"Flight data rate limited";
    if(now>=refreshAt)return L"Checking air traffic…";
    if(!feed.ok)return L"Flight data unavailable";
    if(feed.planes.empty())return governmentOnly?L"No government aircraft reported":L"No aircraft reported";
    return nullptr;
}
}
