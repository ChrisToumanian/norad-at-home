#include "hud.hpp"

namespace hud {
// One token every 200 seconds, with room for 16 requests after idle
// time. Even a full bucket plus a day of refills stays below 500.
// Share only timing data between the widget and standalone .scr.
Tick flightAllowance(const wstring& ledger,Tick utc,unsigned retrySeconds){
    struct Times {Tick next=0,blocked=0;};
    constexpr Tick refill=200,capacity=16;
#ifdef __APPLE__
    int file=open(mac::path(ledger).c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600);
    if(file<0)return 60;
    if(flock(file,LOCK_EX|LOCK_NB)){close(file);return 60;}
    Times times{};
    if(pread(file,&times,sizeof(times),0)!=sizeof(times))times={};
#else
    HANDLE file=CreateFileW(ledger.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,
                            OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return 60;
    Times times{};
    DWORD n=0;
    if(!ReadFile(file,&times,sizeof(times),&n,nullptr) || (n && n!=sizeof(times)))times={};
#endif
    if(times.next>utc+capacity*refill)times.next=utc+capacity*refill;
    if(times.blocked>utc+7*86400)times.blocked=0;
    Tick ready=std::max(times.blocked,std::max(times.next,(capacity-1)*refill)-(capacity-1)*refill);
    Tick wait=ready>utc?ready-utc:0;
    if(retrySeconds || !wait){
        if(retrySeconds)times.blocked=std::max(times.blocked,utc+retrySeconds);
        else times.next=std::max(utc,times.next)+refill;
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
    return priority>=AirPriority::FireService || role==L"MEDICAL" || role==L"RESCUE" ||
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
