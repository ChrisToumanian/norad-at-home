#include "hud.hpp"

namespace hud {
namespace {
constexpr Tick ticksPerSecond=10000000;
Tick seconds(FILETIME ft){
    return ((Tick(ft.dwHighDateTime)<<32)|ft.dwLowDateTime)/ticksPerSecond;
}
SYSTEMTIME calendar(Tick utc,bool local){
    auto ticks=utc*ticksPerSecond;
    FILETIME ft{DWORD(ticks),DWORD(ticks>>32)};
    SYSTEMTIME t{},converted{};
    FileTimeToSystemTime(&ft,&t);
    if(local && SystemTimeToTzSpecificLocalTimeEx(nullptr,&t,&converted))return converted;
    return t;
}
bool precise(const Launch& event){
    return event.precision==L"MIN"||event.precision==L"SEC";
}
wstring countdown(Tick left,const Config& c){
    if(left>=86400)return format(c.tr(L"T−%llud %02llu:%02llu"),left/86400,left/3600%24,left/60%60);
    return format(L"T−%02llu:%02llu:%02llu",left/3600,left/60%60,left%60);
}
wstring launchDate(const Launch& event,const Config& c){
    static constexpr const wchar_t* months[]{L"JAN",L"FEB",L"MAR",L"APR",L"MAY",L"JUN",
                                            L"JUL",L"AUG",L"SEP",L"OCT",L"NOV",L"DEC"};
    bool exact=precise(event);
    auto t=calendar(event.utc,exact && !c.useUtc);
    auto date=format(L"%ls %02u",months[t.wMonth-1],unsigned(t.wDay));
    if(c.language!=Language::English){
        auto pattern=c.language==Language::Korean?L"M월 d일":
                     (c.language==Language::Japanese||c.language==Language::Chinese)?L"M月d日":L"dd MMM";
        wchar_t localized[32]{};
        if(GetDateFormatEx(c.locale().code,0,&t,pattern,localized,32,nullptr))date=localized;
    }
    // Placeholder times for a day or part of a day must not shift the date.
    return exact?date+format(L"  %02u:%02u",unsigned(t.wHour),unsigned(t.wMinute))+(c.useUtc?L"Z":L""):date+L" UTC";
}
}
SYSTEMTIME Config::displayTime(Tick utc) const {return calendar(utc,!useUtc);}
wstring Config::timeLabel(Tick utc,bool date) const {
    if(!utc)return L"—";
    auto d=displayTime(utc);
    auto text=format(L"%02d:%02d%ls",d.wHour,d.wMinute,useUtc?L"Z":L"");
    return date?format(L"%02d/%02d ",d.wMonth,d.wDay)+text:text;
}
bool Launch::imminent(Tick now) const{
    return status==L"Go" && precise(*this) && utc>now && utc-now<=600;
}
Tick utcSeconds(){
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    return seconds(ft);
}
Tick parseLaunchTime(const wstring& s){
    // LL2 timestamps are ISO 8601 UTC with an optional fractional second.
    if(s.size()<20 || s[4]!=L'-'||s[7]!=L'-'||s[10]!=L'T'||s[13]!=L':'||s[16]!=L':')return 0;
    size_t zone=19;
    if(s[zone]==L'.'){
        ++zone;
        while(zone<s.size()&&s[zone]>=L'0'&&s[zone]<=L'9')++zone;
        if(zone==20)return 0;
    }
    if(s.substr(zone)!=L"Z" && s.substr(zone)!=L"+00:00")return 0;
    auto digits=[&](int p,int n=2)->WORD{
        WORD val=0;
        for(int i=p;i<p+n;++i){
            if(s[i]<L'0'||s[i]>L'9')return 0xffff;
            val=WORD(10*val+s[i]-L'0');
        }
        return val;
    };
    SYSTEMTIME t{};
    t.wYear=digits(0,4);t.wMonth=digits(5);t.wDay=digits(8);
    t.wHour=digits(11);t.wMinute=digits(14);t.wSecond=digits(17);
    FILETIME ft{};
    return SystemTimeToFileTime(&t,&ft)?seconds(ft):0;
}
double distanceMiles(double lat1,double lon1,double lat2,double lon2){
    constexpr double radians=3.14159265358979323846/180.;
    auto x=std::sin((lat2-lat1)*radians/2),y=std::sin((lon2-lon1)*radians/2);
    auto a=x*x+std::cos(lat1*radians)*std::cos(lat2*radians)*y*y;
    return 2*3958.76*std::asin(std::sqrt(std::clamp(a,0.,1.)));
}
void LaunchTracker::accept(LaunchFeed result,Tick now){
    refreshAt=now+hour;
    failed=!result.ok;
    if(failed)return;
    feed=std::move(result);
    received=now;
    rotateAt=0;
}
LaunchStrip LaunchTracker::display(const Config& c,Tick now,Tick utc,bool graph,bool held,bool music,bool cooling,bool network,bool time){
    LaunchStrip strip;
    nearby=0;
    music=music&&c.nowPlaying;
    cooling=cooling&&(c.on(Temperatures)||c.on(Fans));
    network=network&&c.on(Adapter);
    time=time&&c.timeEnabled();
    const bool old=stale(now);
    const bool usable=feed.ok && now-received<2*hour;
    // Only retain indices into the cached schedule for this tick. A new city
    // or radius can be applied immediately without a second web request.
    vector<const Launch*> matches;
    int urgent=-1;
    if(c.launches && usable)for(const auto& e:feed.items){
        if(c.spaceXOnly && e.provider!=L"SpaceX")continue;
        if(precise(e)?e.utc<=utc:e.utc/86400<utc/86400)continue;
        if(distanceMiles(c.place.lat,c.place.lon,e.lat,e.lon)>c.launchRadius)continue;
        if(urgent<0 && !old && e.imminent(utc))
            urgent=int(matches.size());
        matches.push_back(&e);
    }
    nearby=matches.size();
    const bool launch=c.launches && (nearby||!c.hideEmptyLaunches);
    const Tick dwell=Tick(std::clamp(c.switchSeconds,8,30))*1000;
    const bool started=music&&!hadMusic;
    hadMusic=music;
    if(index>=nearby)index=0;
    if(!launch&&!music&&!cooling&&!network&&!time){band=Band::Graph;rotateAt=0;return strip;}
    const auto enabled=[&](Band b){
        switch(b){
        case Band::Music:return music;
        case Band::Launch:return launch;
        case Band::Graph:return graph;
        case Band::Cooling:return cooling;
        case Band::Network:return network;
        case Band::Time:return time;
        }
        return false;
    };
    if(urgent>=0){
        index=size_t(urgent);band=Band::Launch;rotateAt=now+dwell;
    }else if(held && enabled(band)){
        // Keep the selected band while its data is still available.
        rotateAt=now+dwell;
    }else if(!rotateAt||!enabled(band)||(started&&!held)){
        band=music?Band::Music:time?Band::Time:launch?Band::Launch:cooling?Band::Cooling:network?Band::Network:Band::Graph;
        rotateAt=now+dwell;
    }else if(!held&&now>=rotateAt){
        rotateAt=now+dwell;
        if(band==Band::Launch)index=nearby?(index+1)%nearby:0;
        constexpr Band order[]{Band::Music,Band::Time,Band::Launch,Band::Graph,Band::Cooling,Band::Network};
        auto slot=std::find(std::begin(order),std::end(order),band)-std::begin(order);
        // When only launches and the graph are active, show launches in pairs.
        if(!(band==Band::Launch && !music && !cooling && !network && !time && index%2)){
            do{slot=(slot+1)%std::size(order);}while(!enabled(order[slot]));
            band=order[slot];
        }
    }
    if(band!=Band::Launch)return strip;
    if(!nearby){
        strip.key=L"empty";
        strip.provider=c.tr(L"LAUNCHES");
        strip.description=c.tr(!usable?(old?L"SCHEDULE OFFLINE":L"LOADING SCHEDULE"):L"NO UPCOMING MATCHES");
        strip.site=c.place.name+format(L"  ·  %d %ls",c.launchRadius,c.tr(L"MI"));
        return strip;
    }
    auto& e=*matches[index];
    strip.key=std::to_wstring(e.utc)+e.provider+e.mission+e.vehicle;
    strip.provider=e.provider.empty()?c.tr(L"ORBITAL"):e.provider;
    strip.description=e.vehicle;
    if(!e.mission.empty())strip.description+=L"  /  "+e.mission;
    strip.site=e.site+format(L"  ·  %.0f %ls",distanceMiles(c.place.lat,c.place.lon,e.lat,e.lon),c.tr(L"MI"));
    strip.when=launchDate(e,c);
    strip.urgent=urgent>=0;
    auto status=e.status==L"Go"?L"GO":e.status==L"Hold"?L"HOLD":e.status.c_str();
    strip.status=format(L"%02u/%02u   %ls",unsigned(index+1),unsigned(nearby),c.tr(status));
    if(old)strip.countdown=c.tr(L"CACHED");
    else if(e.status==L"Hold")strip.countdown=c.tr(L"ON HOLD");
    else if(e.status==L"Go" && precise(e))strip.countdown=countdown(e.utc-utc,c);
    else strip.countdown=c.tr(e.status==L"TBC"?L"TENTATIVE":L"TIME TBD");
    return strip;
}
}
