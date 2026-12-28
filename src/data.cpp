#include "map-search.hpp"
#ifndef __APPLE__
#include <shlobj.h>
#include <shellapi.h>
#include <winhttp.h>
#endif
#include <mutex>
#include <picojson.h>

namespace hud {
using std::string;
using Json=picojson::value;
// These addresses arrive as data from external services. Never pass a
// custom protocol, credentials, a port or a file path to the Windows shell.
bool reportUrl(const wstring& url){
    if(url.rfind(L"https://",0)!=0 || url.size()>2048)return false;
    for(auto ch:url)if(ch<=32 || ch==127 || ch==L'\\' || ch==L'"' || iswspace(ch))return false;
    auto host=url.substr(8,url.find_first_of(L"/?#",8)-8);
    auto dot=host.rfind(L'.');
    if(!dot || dot==wstring::npos || dot+2>=host.size() || host.size()>253 || host.find(L"..")!=wstring::npos)return false;
    CharLowerBuffW(host.data(),DWORD(host.size()));
    if(host.compare(dot,wstring::npos,L".local")==0 || host.compare(dot,wstring::npos,L".localhost")==0)return false;
    for(size_t i=0;i<host.size();++i){
        auto ch=host[i];
        if(ch>=L'a' && ch<=L'z')continue;
        if(i>dot || (!(ch>=L'0' && ch<=L'9') && ch!=L'.' && ch!=L'-'))return false;
    }
    return true;
}
#ifndef __APPLE__
void openReport(HWND owner,const wstring& url){
    if(reportUrl(url))ShellExecuteW(owner,L"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
}
#endif
// Keep persisted IDs independent of category order, including the old themed presets.
static constexpr int modeIds[]{0,1,15,11,6,7,2,4,14,16,17};
static_assert(std::size(modeIds)==ModeCount);
// The original window stored expansion bits by category index. Keep
// those file positions stable even when categories are merged or reordered.
static constexpr int sidebarBits[]{0,1,2,3,4,5,6,7,10,11,12};
static_assert(std::size(sidebarBits)==ModeCount);
static Mode savedMode(int id){
    switch(id){
    case 3:case 13:return AllMode;      // Retired Local and Global. Keep saved switches.
    case 5:case 8:return TrafficMode;   // Marine, Aviation
    case 9:return EnvironmentMode;      // Weather
    case 10:return SpaceMode;           // Astronomy
    case 12:return HardwareMode;        // Power
    }
    for(int i=0;i<ModeCount;i++)if(modeIds[i]==id)return Mode(i);
    return AllMode;
}
static string utf8(const wstring& s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    string buf(n,'\0');
    if(n)WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),buf.data(),n,nullptr,nullptr);
    return buf;
}
static wstring wide(const string& s){
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
    wstring buf(n,0);
    if(n)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),buf.data(),n);
    return buf;
}
static double num(const Json& obj,const char* key,double fallback){
    const auto& v=obj.get(key);
    return v.is<double>() && std::isfinite(v.get<double>()) ? v.get<double>():fallback;
}
static wstring str(const Json& obj,const char* key){
    const auto& v=obj.get(key);
    return v.is<string>()?wide(v.get<string>()).substr(0,120):wstring();
}
#include "skins.inc"

static Place location(const Json& obj){
    return {str(obj,"name"), num(obj,"latitude",999),num(obj,"longitude",999),str(obj,"region")};
}
#ifndef __APPLE__
wstring settingsPath(bool fallback){
    if(fallback) {
        wchar_t folder[MAX_PATH]{};
        if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,folder)))return {};
        return wstring(folder)+L"\\norad-at-home.json";
    }
    wchar_t exe[32768]{};
    GetModuleFileNameW(nullptr,exe,32768);
    const wstring path(exe);
    return path.substr(0,path.find_last_of(L"\\/")+1)+L"norad-at-home.json";
}
// Copy only app data from the same directory. Never overwrite a new profile
// or touch the old files, so older portable copies remain usable.
wstring restorePreferences(const wstring& portable,const wstring& local,Config& c){
    auto legacy=[](const wstring& file){
        return file.substr(0,file.find_last_of(L"\\/")+1)+L"EvangelionHUD";
    };
    auto plain=[](const wstring& file){
        DWORD a=GetFileAttributesW(file.c_str());
        return a!=INVALID_FILE_ATTRIBUTES && !(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
    };
    if(!local.empty()){
        auto prefix=local.substr(0,local.find_last_of(L'.'));
        for(auto suffix:{L".weather.json",L".satellites.csv",L".satellites.csv.retry",L".energy.json"}){
            auto dest=prefix+suffix,old=legacy(local)+suffix;
            if(!plain(dest) && plain(old))CopyFileW(old.c_str(),dest.c_str(),TRUE);
        }
    }
    for(auto file:{portable,local})if(!file.empty() && loadConfig(file,c))return file;
    for(auto file:{portable,local})if(!file.empty()){
        auto old=legacy(file)+L".json";
        if(!plain(old) || !loadConfig(old,c))continue;
        if(CopyFileW(old.c_str(),file.c_str(),TRUE))return file;
        if(file!=local && !local.empty() && CopyFileW(old.c_str(),local.c_str(),TRUE))return local;
        return file;
    }
    c.color=c.skinPrimary();
    return portable;
}
// A reader may briefly hold the previous settings file open after a save.
// Retry only sharing conflicts and keep the last good file on disk.
static bool retryFileAccess(DWORD error,unsigned attempt){
    if(attempt>=4 || (error!=ERROR_SHARING_VIOLATION && error!=ERROR_LOCK_VIOLATION &&
                       error!=ERROR_ACCESS_DENIED))return false;
    Sleep(5u<<attempt);
    return true;
}
#endif
static bool loadObject(const wstring& path,Json& obj){
    FILE* f=_wfopen(path.c_str(),L"rb");
#ifndef __APPLE__
    for(unsigned i=0;!f && retryFileAccess(GetLastError(),i);++i)
        f=_wfopen(path.c_str(),L"rb");
#endif
    if(!f)return false;
    // Allow settings saved by v1.5.0 with ten fully populated mode selections.
    string bytes(65536,'\0');
    size_t n=fread(bytes.data(),1,bytes.size(),f);
    fclose(f);
    if(!n||n==bytes.size())return false;
    bytes.resize(n);
    return picojson::parse(obj,bytes).empty() && obj.is<picojson::object>();
}
static bool saveObject(const wstring& path,const picojson::object& obj){
    if(path.empty())return false;
    auto encoded=Json(obj).serialize(true);
#ifdef __APPLE__
    return mac::writeFile(path,encoded);
#else
    auto tmp=path+format(L".%lu.tmp",GetCurrentProcessId());
    HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    bool ok=WriteFile(f,encoded.data(),DWORD(encoded.size()),&written,nullptr)&&written==encoded.size();
    CloseHandle(f);
    for(unsigned i=0;ok;++i){
        if(MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))return true;
        if(!retryFileAccess(GetLastError(),i))break;
    }
    DeleteFileW(tmp.c_str());return false;
#endif
}

void EnergyMeter::load(const wstring& file){
    path=file;
    Json data;
    if(!loadObject(path,data))return;
    auto stamp=num(data,"date",0);
    if(!(stamp>=20000101 && stamp<=99991231))return;
    date=unsigned(stamp);
    for(unsigned i=1;i<wh.size();++i){
        auto& row=data.get(std::to_string(i));
        if(!row.is<picojson::object>())continue;
        double day=num(row,"day",0),month=num(row,"month",0);
        if(day>=0 && month>=day && month<=1e8){wh[i].day=day;wh[i].month=month;}
    }
}
void EnergyMeter::save(){
    if(path.empty() || !dirty)return;
    picojson::object data;
    data["date"]=Json(double(date));
    for(unsigned i=1;i<wh.size();++i){
        picojson::object totals;
        totals["day"]=Json(wh[i].day);totals["month"]=Json(wh[i].month);
        data[std::to_string(i)]=Json(totals);
    }
    if(saveObject(path,data))dirty=false;
}

static void loadDisplay(const Json& obj,DisplayOptions& c,int initialScale){
    auto integer=[&](const char* key,int def,int lo,int hi){
        auto val=num(obj,key,def);
        return val>=lo&&val<=hi?int(val):def;
    };
    auto flag=[&](const char* key,bool& v){if(obj.get(key).is<bool>())v=obj.get(key).get<bool>();};
    c.skin=Skin::Default;
    auto key=str(obj,"skin");
    if(!key.empty()){
        const auto& list=skins();
        if(auto old=legacySkin(key))key=list[old].key;
        for(size_t i=0;i<list.size();++i)if(list[i].key==key){c.skin=i;break;}
    }
    // Earlier settings used orange as a sentinel. Keep literal orange available
    // as a user override and follow edits to the skin when no override is set.
    c.color=integer("primaryBGR",c.skinPrimary(),0,0xffffff);
    bool useSkinPrimary=c.color==orange;
    flag("useSkinPrimary",useSkinPrimary);
    if(useSkinPrimary)c.color=c.skinPrimary();
    c.brightness=integer("brightness",100,20,100);
    c.scale=integer("scale",initialScale,75,200);
    if(std::find(std::begin(scales),std::end(scales),c.scale)==std::end(scales))c.scale=initialScale;
    auto interval=num(obj,"switchSeconds",defaultSwitchSeconds);
    auto match=std::find(std::begin(switchIntervals),std::end(switchIntervals),interval);
    c.switchSeconds=match==std::end(switchIntervals)?defaultSwitchSeconds:*match;
    c.monitor=str(obj,"monitor");
    flag("shuffle",c.shuffle);flag("animate",c.animate);
    c.fullMap=obj.get("fullMap").is<bool>() && obj.get("fullMap").get<bool>();
    c.mapHighlights=integer("mapHighlights",int(mapHighlightLimit),1,int(mapFeedLimit));
}

bool loadConfig(const wstring& path, Config& c){
    Json obj;
    if(!loadObject(path,obj))return false;
    auto integer=[&](const char* key,int def,int lo,int hi){
        auto val=num(obj,key,def);
        return val>=lo&&val<=hi?int(val):def;
    };
    auto flag=[&](const char* key,bool& v){if(obj.get(key).is<bool>())v=obj.get(key).get<bool>();};
    loadDisplay(obj,c,defaultScale);
    if(obj.get("screenSaver").is<picojson::object>()){
        loadDisplay(obj.get("screenSaver"),c.screenSaver,defaultSaverScale);
    }else{
        // Import the previous monitor, brightness and timing without coupling
        // a first-time screen saver selection to the desktop skin.
        c.screenSaver=c;
        c.screenSaver.scale=defaultSaverScale;
        if(c.skin!=Skin::Quasar){
            c.screenSaver.skin=Skin::Quasar;
            c.screenSaver.color=c.screenSaver.skinPrimary();
        }
    }
    c.language=languageFromCode(str(obj,"language"));
    c.mask=integer("readings",c.mask,0,(1<<Count)-1);
    // Upgrade the former default selection without expanding a custom selection.
    auto savedCount=num(obj,"readingCount",0);
    constexpr unsigned legacyDefaults=(bit(SystemInfo)-1) & ~bit(Battery);
    if(savedCount<=SystemInfo && c.mask==legacyDefaults)c.mask|=bit(SystemInfo);
    if(savedCount<=Weekly && c.on(Weather))c.mask|=bit(Weekly);
    if(savedCount<=Aircraft)c.mask|=bit(Aircraft);
    if(savedCount<=Satellites && c.on(Aircraft))c.mask|=bit(Satellites);
    if(savedCount<=LocalDate && (c.on(Clock)||c.on(Uptime)))c.mask|=bit(LocalDate);
    if(savedCount<=Temperatures && (c.on(Cpu)||c.on(Gpu)||c.on(Disk)))c.mask|=bit(Temperatures)|bit(Fans);
    if(savedCount<=Adapter && (c.on(Rx)||c.on(Tx)))c.mask|=bit(Adapter);
    if(savedCount<=Marine && c.on(Aircraft))c.mask|=bit(Marine);
    flag("publicIp",c.publicIp);
    c.corner=integer("corner",0,0,3);
    c.margin=integer("margin",20,0,120);
    c.columns=integer("columns",1,1,maxGrid);
    c.rows=integer("rows",1,1,maxGrid);
    c.windowed=true;c.windowMaximized=false;
    flag("windowed",c.windowed);flag("windowMaximized",c.windowMaximized);
    c.windowDensity=integer("windowDensity",defaultDensity,10,maxDensity);
    int minutes=integer("windowMinutes",defaultReportMinutes,5,maxReportMinutes);
    if(std::find(std::begin(reportMinutes),std::end(reportMinutes),minutes)!=std::end(reportMinutes))
        c.windowMinutes=minutes;
    c.windowDisplay=str(obj,"windowDisplay");
    c.windowLeft=integer("windowLeft",0,-32768,32768);
    c.windowTop=integer("windowTop",0,-32768,32768);
    auto groups=unsigned(integer("windowGroups",0,0,0x1fff));
    c.windowGroups=0;
    for(int i=0;i<ModeCount;++i)if(groups&(1u<<sidebarBits[i]))c.windowGroups|=1u<<i;
    if(groups&(1u<<8))c.windowGroups|=(1u<<NetworkMode)|(1u<<InfrastructureMode); // Global maps
    if(groups&(1u<<9))c.windowGroups|=(1u<<TrafficMode)|(1u<<EnvironmentMode); // Local maps
    c.windowWidth=integer("windowWidth",1400,810,16384);
    c.windowHeight=integer("windowHeight",866,520,16384);
    flag("nowPlaying",c.nowPlaying);
    flag("launches",c.launches);flag("spaceXOnly",c.spaceXOnly);flag("hideEmptyLaunches",c.hideEmptyLaunches);
    auto radius=num(obj,"launchRadius",500);
    c.launchRadius=std::find(std::begin(launchRadii),std::end(launchRadii),radius)!=std::end(launchRadii)?int(radius):500;
    flag("graph",c.graph);flag("meter",c.meter);flag("fahrenheit",c.fahrenheit);
    flag("hideStarlink",c.hideStarlink);
    flag("hideNorad",c.hideNorad);
    flag("aircraftMap",c.aircraftMap);
    flag("governmentAircraftOnly",c.governmentAircraftOnly);
    flag("satelliteMap",c.satelliteMap);
    flag("marineMap",c.marineMap);
    flag("hideStationary",c.hideStationary);
    flag("alertsOnly",c.alertsOnly);
    flag("topography",c.topography);flag("waterways",c.waterways);
    flag("eventPriority",c.priority);flag("instrumentTones",c.tones);
    flag("useUtc",c.useUtc);
    const int modeId=integer("operationMode",0,0,17);
    c.mode=savedMode(modeId);
    c.radioModes=integer("radioModes",15,1,15);
    c.radioBands=integer("radioBands",7,1,7);
    if(obj.get("instruments").is<picojson::object>()){
        const auto& flags=obj.get("instruments");
        if(c.mode!=AllMode || modeId==3 || modeId==13 || !c.mask)
            for(int i=PcPower;i<=SolarPotential;++i)c.enabled.reset(i);
        // Fold cruise-only configurations into the existing Marine traffic switch.
        if(flags.get("Cruise ships").is<bool>() && flags.get("Cruise ships").get<bool>())c.setReading(Marine,true);
        // Older profiles may predate these feeds. The new Default preset should
        // only opt users in on first run or when they explicitly select it.
        for(auto id:{Quakes,Road,Lightning,Rail,Outages,Parks,Chokepoints,AirEmergency,
                     Disasters,NaturalEvents,WorldNews,LocalNews,ConflictNews,CyberNews})c.enabled.reset(id);
        // Older Traffic and Default presets gain the maps. Saved per-reading
        // flags below still take precedence over these initial values.
        bool traffic=c.mode==TrafficMode && (c.mask&(bit(Aircraft)|bit(Marine)));
        if(!traffic && !(c.mode==AllMode && c.mask)){
            c.enabled.reset(FlightRestrictions);
        }
        // Preserve older custom selections outside the two relevant presets.
        if((c.mode!=AllMode && c.mode!=SpaceMode) || (!c.mask && !c.launches && !c.meter && !c.graph && !c.nowPlaying)){
            c.enabled.reset(CrewStations);c.enabled.reset(StarChart);
        }
        // Respect a previous Clear all when upgrading from an earlier version.
        if(!c.mask && !c.graph && !c.meter && !c.launches && !c.nowPlaying){
            c.enabled.reset(Dsn);c.enabled.reset(Juno);c.enabled.reset(Wildfires);
        }
        for(auto& spec:channels){
            const auto& v=spec.id==Zulu && !flags.get("24-hour clock").is<bool>()?
                flags.get("UTC clock"):spec.id==Rail && !flags.get("Trains").is<bool>()?
                flags.get("Passenger trains"):flags.get(utf8(spec.name));
            if(v.is<bool>())c.enabled[spec.id]=v.get<bool>();
        }
        // Existing local-news users gain the personal RSS reader once.
        // A saved switch, Clear all and unrelated presets stay intact.
        if(!flags.get("Google News").is<bool>())
            c.enabled.set(GoogleNews,(c.mode==AllMode || c.mode==NewsMode) && c.on(LocalNews));
        // The former Highway traffic switch controlled both markers and roads.
        if(!flags.get("Highway incidents").is<bool>() && flags.get("Highway traffic").is<bool>())
            c.enabled.set(Road,flags.get("Highway traffic").get<bool>());
        if(!flags.get("Roads").is<bool>())c.enabled.set(Roads,c.on(Road));
        if(!flags.get("Traffic cams").is<bool>() && flags.get("Road cameras").is<bool>())
            c.enabled.set(RoadCameras,flags.get("Road cameras").get<bool>());
        // Older configurations gain Orbitals only if they followed the
        // stations already. The two choices are independent after that.
        if(!flags.get("Orbitals").is<bool>())c.enabled.set(Orbitals,c.on(CrewStations));
        // Keep custom modes and Clear all intact when an older file lacks the map.
        if(!flags.get("Air pollution map").is<bool>())
            c.enabled.set(PollutionMap,(c.mode==AllMode || c.mode==EnvironmentMode) &&
                          c.enabled[AirQuality] && (c.mask || c.mode==EnvironmentMode));
        // Move existing presets with their categories, but keep custom switches.
        if(!flags.get("PC power").is<bool>() &&
           (c.mode==NetworkMode || modeId==13 || c.mode==HardwareMode)){
            Config old;old.selectMode(c.mode);
            // Recognize the exact pre-Energy presets, including the former
            // Global group. A customized selection stays untouched.
            if(modeId==13){
                old.setAllReadings(false);
                for(auto id:{TotalQuakes,TotalPlanes,TotalSats,Cables,Water})old.setReading(id,true);
            }
            if(c.mode==NetworkMode)old.setReading(Cables,false);
            old.enabled.set(Outages,modeId==13);
            for(auto id:{PowerGrid,Renewables})old.enabled.set(id,modeId==13);
            for(auto id:{CpuWatts,GpuWatts,BatteryLife,Ups})old.enabled.set(id,c.mode==HardwareMode);
            if(c.mask==old.mask && c.enabled==old.enabled && !c.launches && !c.graph && !c.meter && !c.nowPlaying){
                if(modeId==13){
                    for(auto id:{Outages,PowerGrid,Renewables})c.setReading(id,false);
                }else c.selectMode(c.mode);
            }
        }
    }
    // v1.5.0 stored the active switches at the top level alongside extra
    // mode profiles. Ignore those profiles, but preserve the active session.
    bool explicitReadings=obj.get("modeReadings").is<picojson::object>();
    flag("explicitReadings",explicitReadings);
    if(!explicitReadings)c.limitToCategory();
    auto& locks=obj.get("lockedReadings");
    if(locks.is<picojson::object>())for(int i=0;i<ReadingEnd;i++){
        auto id=Metric(i);
        if(!c.readingOn(id))continue;
        if(mapOnly(id))continue;
        const auto& flag=id==Road && !locks.get("Highway incidents").is<bool>()?
            locks.get("Highway traffic"):id==Rail && !locks.get("Trains").is<bool>()?
            locks.get("Passenger trains"):locks.get(utf8(readingName(id)));
        if(flag.is<bool>() && flag.get<bool>())c.locks.set(id);
    }
    if(c.on(Marine) && locks.is<picojson::object>() && locks.get("Cruise ships").is<bool>() &&
       locks.get("Cruise ships").get<bool>())c.locks.set(Marine);
    // The original top-level weather location is now shared by all four
    // readings. Fall back to an older tracker location if it was missing.
    auto p=location(obj);
    for(auto key:{"aircraftLocation","launchLocation"}){
        if(p.valid())break;
        if(obj.get(key).is<picojson::object>())p=location(obj.get(key));
    }
    if(p.valid())c.place=p;
    return true;
}
static void saveDisplay(picojson::object& obj,const DisplayOptions& c){
    obj["skin"]=Json(utf8(c.theme()?c.theme()->key:L"default"));
    obj["primaryBGR"]=Json(double(c.color));
    obj["useSkinPrimary"]=Json(c.color==c.skinPrimary());
    obj["brightness"]=Json(double(c.brightness));
    obj["scale"]=Json(double(c.scale));
    obj["switchSeconds"]=Json(double(c.switchSeconds));
    obj["monitor"]=Json(utf8(c.monitor));obj["shuffle"]=Json(c.shuffle);
    obj["animate"]=Json(c.animate);obj["fullMap"]=Json(c.fullMap);
    obj["mapHighlights"]=Json(double(c.mapStopLimit()));
}

bool saveConfig(const wstring& path,const Config& c){
    if(path.empty())return false;
    picojson::object obj;
    saveDisplay(obj,c);
    picojson::object screenSaver;
    saveDisplay(screenSaver,c.screenSaver);
    obj["screenSaver"]=Json(screenSaver);
    obj["language"]=Json(utf8(c.locale().code));
    obj["readings"]=Json(double(c.mask));obj["readingCount"]=Json(double(Count));
    obj["corner"]=Json(double(c.corner));obj["margin"]=Json(double(c.margin));
    obj["columns"]=Json(double(c.columns));obj["rows"]=Json(double(c.rows));
    obj["windowed"]=Json(c.windowed);obj["windowMaximized"]=Json(c.windowMaximized);
    obj["windowDensity"]=Json(double(c.windowDensity));
    obj["windowMinutes"]=Json(double(c.windowMinutes));
    obj["windowDisplay"]=Json(utf8(c.windowDisplay));
    obj["windowLeft"]=Json(double(c.windowLeft));obj["windowTop"]=Json(double(c.windowTop));
    unsigned groups=0;
    for(int i=0;i<ModeCount;++i)if(c.windowGroups&(1u<<i))groups|=1u<<sidebarBits[i];
    obj["windowGroups"]=Json(double(groups));
    obj["windowWidth"]=Json(double(c.windowWidth));obj["windowHeight"]=Json(double(c.windowHeight));
    obj["nowPlaying"]=Json(c.nowPlaying);
    obj["launches"]=Json(c.launches);obj["spaceXOnly"]=Json(c.spaceXOnly);
    obj["hideEmptyLaunches"]=Json(c.hideEmptyLaunches);obj["launchRadius"]=Json(double(c.launchRadius));
    obj["graph"]=Json(c.graph);obj["meter"]=Json(c.meter);obj["fahrenheit"]=Json(c.fahrenheit);
    obj["publicIp"]=Json(c.publicIp);
    obj["name"]=Json(utf8(c.place.name));obj["latitude"]=Json(c.place.lat);obj["longitude"]=Json(c.place.lon);
    obj["region"]=Json(utf8(c.place.region));
    obj["hideStarlink"]=Json(c.hideStarlink);
    obj["hideNorad"]=Json(c.hideNorad);
    obj["aircraftMap"]=Json(c.aircraftMap);
    obj["governmentAircraftOnly"]=Json(c.governmentAircraftOnly);
    obj["satelliteMap"]=Json(c.satelliteMap);
    obj["marineMap"]=Json(c.marineMap);
    obj["hideStationary"]=Json(c.hideStationary);
    obj["alertsOnly"]=Json(c.alertsOnly);
    obj["topography"]=Json(c.topography);obj["waterways"]=Json(c.waterways);
    obj["eventPriority"]=Json(c.priority);obj["instrumentTones"]=Json(c.tones);
    obj["useUtc"]=Json(c.useUtc);
    obj["operationMode"]=Json(double(modeIds[c.mode]));
    obj["radioModes"]=Json(double(c.radioModes));obj["radioBands"]=Json(double(c.radioBands));
    picojson::object readings;
    for(auto& spec:channels)readings[utf8(spec.name)]=Json(bool(c.enabled[spec.id]));
    obj["instruments"]=Json(readings);
    picojson::object locks;
    for(int i=0;i<ReadingEnd;i++)if(c.locks[i] && c.readingOn(Metric(i)))
        locks[utf8(readingName(Metric(i)))]=Json(true);
    obj["lockedReadings"]=Json(locks);
    obj["explicitReadings"]=Json(true);
    return saveObject(path,obj);
}

static wstring sky(int code){
    if(code==0)return L"CLEAR";
    if(code==1)return L"FAIR";
    if(code<=3)return L"CLOUDY";
    if(code<=48)return L"FOG";
    if(code<=57)return L"DRIZZLE";
    if(code<=67)return L"RAIN";
    if(code<=77||code==85||code==86)return L"SNOW";
    if(code<=82)return L"SHOWERS";
    return L"STORM";
}
static Report readPlaces(const string& body,bool citiesOnly){
    Report r;
    Json obj;
    if(picojson::parse(obj,body).empty()&&obj.is<picojson::object>()){
        const auto& hits=obj.get("results");
        if(hits.is<picojson::array>())for(const auto& hit:hits.get<picojson::array>()){
            if(!hit.is<picojson::object>())continue;
            if(citiesOnly){
                // Open-Meteo also returns peaks, dams and other landmarks.
                // Keep those in the atlas under their own symbols.
                auto code=str(hit,"feature_code");
                if(!code.empty() && code.rfind(L"PPL",0)!=0)continue;
            }
            auto p=location(hit);
            if(!p.valid())continue;
            auto area=str(hit,"admin1"),country=str(hit,"country_code");
            // Keep the actual name separate from the search result's region.
            p.region=(area.empty()||area==p.name?L"":L", "+area)+(country.empty()?L"":L", "+country);
            r.matches.push_back(std::move(p));
        }
    }
    if(r.matches.empty())r.error=L"No match. Try a city and country code.";
    return r;
}
Report parsePlaces(const string& body){return readPlaces(body,false);}

search::Reply search::decodeCities(const string& body,const wstring& query){
    if(body.empty())return {{},0,true};
    auto name=fold(query.substr(0,query.find(L',')));
    auto places=readPlaces(body,true);
    Reply reply;
    for(auto& place:places.matches){
        Result hit{std::move(place),City};
        auto key=fold(hit.place.name);
        hit.rank=key==name?0:key.rfind(name,0)==0?3:6;
        reply.results.push_back(std::move(hit));
    }
    return reply;
}

Report parseWeather(const string& body){
    Report r;
    r.error=L"Forecast unavailable";
    Json obj;
    if(!picojson::parse(obj,body).empty()||!obj.is<picojson::object>())return r;
    const auto& current=obj.get("current");
    const auto& daily=obj.get("daily");
    if(!current.is<picojson::object>()||!daily.is<picojson::object>())return r;
    auto numberAt=[&](const char* key,size_t index){
        const auto& v=daily.get(key);
        if(!v.is<picojson::array>()||index>=v.get<picojson::array>().size()||!v.get(index).is<double>())return 999.;
        double value=v.get(index).get<double>();
        return std::isfinite(value)?value:999.;
    };
    auto chance=[&](size_t i){
        double x=numberAt("precipitation_probability_max",i);
        return x>=0&&x<=100?int(std::round(x)):-1;
    };
    double temp=num(current,"temperature_2m",999), code=num(current,"weather_code",999);
    double lo=numberAt("temperature_2m_min",0),hi=numberAt("temperature_2m_max",0);
    if(std::abs(temp)>110 || std::abs(lo)>110 || std::abs(hi)>110 || hi<lo || code<0 || code>99)return r;
    r.weather={temp,lo,hi,chance(0),sky(int(code)),utcSeconds()};
    r.weather.currentCode=int(code);
    r.weather.source=body;
    const auto& dates=daily.get("time");
    if(dates.is<picojson::array>()){
        const auto& times=dates.get<picojson::array>();
        Tick previous=0;
        for(size_t i=0;i<std::min<size_t>(7,times.size());++i){
            if(!times[i].is<string>()||times[i].get<string>().size()!=10)continue;
            // Use city-local calendar dates exactly as returned, with no PC time-zone shift.
            auto stamp=parseLaunchTime(wide(times[i].get<string>())+L"T00:00:00Z");
            if(!stamp||stamp<=previous)continue;
            Tick ticks=stamp*10000000ULL;
            FILETIME ft{DWORD(ticks),DWORD(ticks>>32)};
            ForecastDay day;
            if(!FileTimeToSystemTime(&ft,&day.date))continue;
            day.low=numberAt("temperature_2m_min",i);day.high=numberAt("temperature_2m_max",i);
            if(std::abs(day.low)>110||std::abs(day.high)>110||day.low>day.high)continue;
            auto condition=numberAt("weather_code",i);
            day.code=condition>=0&&condition<=99?int(condition):-1;
            day.rain=chance(i);
            r.weather.days.push_back(day);
            previous=stamp;
        }
    }
    r.error.clear();return r;
}

void WeatherCache::accept(WeatherData result,Tick utc){
    attempted=utc;
    if(result.fetched){
        data=std::move(result);
        data.fetched=utc;
    }else if(data.fetched && utc>=data.fetched+24*hour)data={};
}

bool WeatherCache::save(const wstring& path,const Place& place) const {
    picojson::object obj;
    obj["location"]=Json(utf8(format(L"%.4f,%.4f",place.lat,place.lon)));
    obj["attempted"]=Json(double(attempted));
    obj["fetched"]=Json(double(data.fetched));
    obj["response"]=Json(data.source);
    return saveObject(path,obj);
}

bool WeatherCache::load(const wstring& path,const Place& place,Tick utc){
    Json obj;
    if(!loadObject(path,obj)||str(obj,"location")!=format(L"%.4f,%.4f",place.lat,place.lon))return false;
    auto tried=num(obj,"attempted",0),received=num(obj,"fetched",0);
    if(tried<=0 || tried>utc || utc-tried>=24*hour || received<0 || received>tried)return false;
    auto& response=obj.get("response");
    WeatherData restored;
    if(received>0 && utc-received<24*hour){
        if(!response.is<string>())return false;
        restored=parseWeather(response.get<string>()).weather;
        if(!restored.fetched)return false;
        restored.fetched=Tick(received);
    }
    data=std::move(restored);attempted=Tick(tried);
    return true;
}

// Fixed HTTPS endpoints only. Never block the tray thread or allow a redirect
// to send a location to a different service.
static string download(const wchar_t* host,const wstring& path,bool schedule=false,unsigned* retrySeconds=nullptr,size_t cap=0,bool quick=false){
    const bool orbit=!wcscmp(host,L"celestrak.org");
    const bool marine=!wcscmp(host,L"ais.openwaters.io");
    // Share provider backoff across concurrent workers, including search
    // and cruise lookups. No lock is held while waiting on the network.
    static std::mutex gate;
    static std::map<wstring,Tick> blocked;
    static std::array<Tick,19> vesselCalls{};
    {
        std::lock_guard<std::mutex> lock(gate);
        auto now=utcSeconds();
        if(auto until=blocked[host];until>now){
            if(retrySeconds)*retrySeconds=unsigned(until-now);
            return {};
        }
        if(marine && path.rfind(L"/v1/vessels?",0)==0){
            auto slot=std::min_element(vesselCalls.begin(),vesselCalls.end());
            if(now<*slot+60)return {};
            *slot=now;
        }
    }
    const size_t limit=cap?cap:orbit?8*1024*1024:marine?4*1024*1024:schedule?3*1024*1024:retrySeconds?1024*1024:262144;
#ifdef __APPLE__
    unsigned retry=0;
    auto data=mac::download(host,path,limit,schedule,&retry,quick);
    if(retry){
        if(retrySeconds)*retrySeconds=retry;
        std::lock_guard<std::mutex> lock(gate);
        blocked[host]=std::max(blocked[host],utcSeconds()+retry);
    }
    if(!data.empty())recordReceipt(host,path,data.size());
    return data;
#else
    using Handle=std::unique_ptr<void,decltype(&WinHttpCloseHandle)>;
    Handle session(WinHttpOpen(L"norad-at-home/1.11 (https://github.com/ChrisToumanian/norad-at-home)",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0),WinHttpCloseHandle);
    if(!session)return {};
    // Assembling the 100-event global schedule can take tens of seconds.
    // This call runs on the dedicated launch worker, independent of weather.
    const bool slow=cap && (!wcscmp(host,L"www.adsb.lol") || !wcscmp(host,L"ssd-api.jpl.nasa.gov") ||
                              !wcscmp(host,L"api.ioda.inetintel.cc.gatech.edu"));
    if(quick)WinHttpSetTimeouts(session.get(),1200,1300,1200,2200);
    else WinHttpSetTimeouts(session.get(),4000,4000,5000,schedule?45000:slow?35000:cap?10000:6000);
    Handle conn(WinHttpConnect(session.get(),host,INTERNET_DEFAULT_HTTPS_PORT,0),WinHttpCloseHandle);
    if(!conn)return {};
    const bool trains=!wcscmp(host,L"rata.digitraffic.fi") && path==L"/api/v2/graphql/graphql";
    Handle req(WinHttpOpenRequest(conn.get(),trains?L"POST":L"GET",path.c_str(),nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE),WinHttpCloseHandle);
    if(!req)return {};
    DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(req.get(),WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy));
    if(schedule||retrySeconds||orbit||cap){
        DWORD compression=WINHTTP_DECOMPRESSION_FLAG_GZIP;
        WinHttpSetOption(req.get(),WINHTTP_OPTION_DECOMPRESSION,&compression,sizeof(compression));
    }
    const wchar_t* headers=trains?L"Content-Type: application/json\r\nDigitraffic-User: ZIPFX/NORAD-at-home\r\n":nullptr;
    DWORD bytes=trains?sizeof(railQuery)-1:0;
    if(!WinHttpSendRequest(req.get(),headers,trains?DWORD(-1):0,trains?const_cast<char*>(railQuery):nullptr,bytes,bytes,0) ||
       !WinHttpReceiveResponse(req.get(),nullptr))return {};
    DWORD status=0,len=sizeof(status);
    if(!WinHttpQueryHeaders(req.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&len,nullptr))return {};
    if(status==429 || status==503){
        DWORD delay=0;len=sizeof(delay);
        if(!WinHttpQueryHeaders(req.get(),WINHTTP_QUERY_RETRY_AFTER|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&delay,&len,nullptr)){
            SYSTEMTIME date{};len=sizeof(date);
            FILETIME file{};
            if(WinHttpQueryHeaders(req.get(),WINHTTP_QUERY_RETRY_AFTER|WINHTTP_QUERY_FLAG_SYSTEMTIME,nullptr,&date,&len,nullptr)
               && SystemTimeToFileTime(&date,&file)){
                ULARGE_INTEGER ticks{};ticks.LowPart=file.dwLowDateTime;ticks.HighPart=file.dwHighDateTime;
                auto seconds=ticks.QuadPart/10000000;
                auto now=utcSeconds()+11644473600ULL;
                if(seconds>now)delay=DWORD(std::min<Tick>(seconds-now,MAXDWORD));
            }
        }
        if(status==429 || delay){
            delay=std::max<DWORD>(status==429?300:1,delay);
            if(retrySeconds)*retrySeconds=delay;
            std::lock_guard<std::mutex> lock(gate);
            blocked[host]=std::max(blocked[host],utcSeconds()+delay);
        }
    }
    if(status!=200)return {};
    string data;
    char block[4096];
    DWORD n=0;
    const auto deadline=quick?GetTickCount64()+4000:0;
    while(data.size()<limit && (!deadline || GetTickCount64()<deadline)){
        if(!WinHttpReadData(req.get(),block,sizeof(block),&n))return {};
        if(!n){
            recordReceipt(host,path,data.size());
            return data;
        }
        data.append(block,n);
    }
    return {};
#endif
}
string wikiData(const wstring& path,unsigned& retry){
    return download(L"www.wikidata.org",path,false,&retry,3*1024*1024,true);
}
string downloadLookup(const wchar_t* host,const wstring& path,unsigned& retry){
    return download(host,path,false,&retry,1024*1024);
}
// TileJSON points at a versioned path. Accept only the version, keeping
// every request on the same HTTPS host.
wstring streetVersion(const string& json){
    picojson::value root;
    if(!picojson::parse(root,json).empty() || !root.is<picojson::object>())return {};
    auto& tiles=root.get("tiles");
    if(!tiles.is<picojson::array>() || tiles.get<picojson::array>().empty())return {};
    auto& first=tiles.get<picojson::array>().front();
    if(!first.is<string>())return {};
    auto& url=first.get<string>();
    string prefix="https://tiles.openfreemap.org/planet/";
    if(url.rfind(prefix,0))return {};
    auto end=url.find('/',prefix.size());
    if(end==string::npos || end==prefix.size() || end>prefix.size()+80)return {};
    auto key=url.substr(prefix.size(),end-prefix.size());
    if(key.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_.")!=string::npos ||
       key.front()=='.')return {};
    return L"/planet/"+fromBytes(key)+L"/";
}
string terrainData(int z,int x,int y,unsigned& retry){
    auto path=format(L"/elevation-tiles-prod/terrarium/%d/%d/%d.png",z,x,y);
    return download(L"s3.amazonaws.com",path,false,&retry,512*1024,true);
}
string streetData(const wstring& path,unsigned& retry){
    return download(L"tiles.openfreemap.org",path,false,&retry,3*1024*1024,true);
}
string downloadFeed(const wchar_t* host,const wstring& path){
    // Fixed provider allowlist at call sites. Never follow externally supplied URLs.
    if(!wcscmp(host,L"news.google.com"))return download(host,path,false,nullptr,1024*1024,true);
    if(path==L"/feed/" || path==L"/news/local-news/feed/" || path==L"/local/rss2.0.xml" ||
       path==L"/news/local-news.rss")return download(host,path,false,nullptr,768*1024,true);
    const bool fire=!wcscmp(host,L"firms.modaps.eosdis.nasa.gov");
    return download(host,path,false,nullptr,((fire || !wcscmp(host,L"api.weather.gov"))?16u:4u)*1024*1024);
}
wstring fetchAddress(bool ipv6){
    return parseAddress(download(ipv6?L"api6.ipify.org":L"api.ipify.org",L"/"),ipv6);
}
std::string fetchOrbits(){
    return download(L"celestrak.org",L"/NORAD/elements/gp.php?GROUP=active&FORMAT=csv");
}
// Higher density widens the same point request. Keep the usual small
// panel selection independent of the larger map sample.
static int flightRadius(bool regional,int density){
    if(!regional)return FlightGrid::radius;
    return FlightGrid::regionalReach(density);
}
string search::requestData(Metric type,const wstring& path,unsigned& retry){
    return download(type==Aircraft?L"api.adsb.lol":L"ais.openwaters.io",path,false,&retry,524288,true);
}
static AircraftFeed readAircraft(const string& body,bool regional,int density,const Place* origin){
    const size_t capacity=density?maxDensity:mapFeedLimit;
    Json root;
    if(!picojson::parse(root,body).empty()||!root.is<picojson::object>())return {};
    const auto& list=root.get("ac");
    if(!list.is<picojson::array>())return {};
    AircraftFeed result;
    result.ok=true;
    for(const auto& row:list.get<picojson::array>()){
        if(!row.is<picojson::object>()||str(row,"alt_baro")==L"ground")continue;
        // The point endpoint gives distance in nautical miles and bearing
        // clockwise from true north. Track describes travel, not position.
        const double lat=num(row,"lat",999),lon=num(row,"lon",999),age=num(row,"seen_pos",-1);
        if(age<0 || age>(origin?searchLifetime:density?3600:60) || std::abs(lat)>90 || std::abs(lon)>180)continue;
        // Identifier queries give absolute coordinates without dst/dir.
        const double miles=origin?distanceMiles(origin->lat,origin->lon,lat,lon):num(row,"dst",-1)*1.150779448;
        const double bearing=origin?bearingTo(*origin,lat,lon):num(row,"dir",-1);
        if(miles<0 || (!origin && miles>flightRadius(regional,density)) || bearing<0 || bearing>360)continue;
        auto track=num(row,"track",-1);
        if(track<0||track>360)track=-1;
        auto call=str(row,"flight");
        call.erase(std::remove_if(call.begin(),call.end(),[](wchar_t ch){
            return ch<=L' '||ch>126;
        }),call.end());
        if(call.empty() && origin)call=str(row,"r");
        if(call.empty() && origin)call=str(row,"hex");
        if(call.empty())call=L"—";
        auto reading=[&](const char* key,int low,int high)->std::optional<int>{
            const auto n=num(row,key,low-1);
            if(n<low || n>high)return std::nullopt;
            return int(std::round(n));
        };
        Flight plane{call.substr(0,8),miles,bearing,track};
        auto hex=str(row,"hex");
        // readsb prefixes non-ICAO transponder addresses with '~'. Keep
        // them in their own namespace so their tracks never join ICAO fixes.
        const bool alternate=hex.size()==7 && hex.front()==L'~';
        if(alternate)hex.erase(0,1);
        if(hex.size()==6 && hex.find_first_not_of(L"0123456789abcdefABCDEF")==wstring::npos)
            plane.address=unsigned(std::wcstoul(hex.c_str(),nullptr,16))|(alternate?0x1000000u:0u);
        plane.age=unsigned(std::round(age));
        plane.altitudeFt=reading("alt_baro",-2000,120000);
        if(!plane.altitudeFt)plane.altitudeFt=reading("alt_geom",-2000,120000);
        plane.groundSpeedKt=reading("gs",0,2500);
        plane.verticalFpm=reading("baro_rate",-30000,30000);
        if(!plane.verticalFpm)plane.verticalFpm=reading("geom_rate",-30000,30000);
        int flags=reading("dbFlags",0,65535).value_or(0);
        plane.category=str(row,"category").substr(0,2);
        plane.registration=str(row,"r").substr(0,16);
        auto squawk=str(row,"squawk");
        if(squawk.size()==4)plane.squawk=squawk;
        auto signal=str(row,"emergency");
        for(auto value:{L"general",L"lifeguard",L"minfuel",L"nordo",L"unlawful",L"downed"})
            if(signal==value)plane.emergency=signal;
        plane.airspeed=reading("tas",1,2500);
        plane.selectedAltitude=reading("nav_altitude_mcp",0,65000);
        if(!plane.selectedAltitude)plane.selectedAltitude=reading("nav_altitude_fms",0,65000);
        plane.identify(str(row,"ownOp"),str(row,"desc"),str(row,"t"),(flags&1)!=0);
        // The compact flight panel ranks by role. In a busy windowed
        // query, sample across the full response before discarding rows.
        auto nearer=[](const Flight& a,const Flight& b){return a.miles<b.miles;};
        auto insert=[&](vector<Flight>& list,size_t limit,auto first){
            auto pos=std::upper_bound(list.begin(),list.end(),plane,first);
            if(pos==list.end() && list.size()>=limit)return;
            list.insert(pos,plane);
            if(list.size()>limit)list.pop_back();
        };
        if(miles<=FlightGrid::radius)insert(result.planes,FlightGrid::limit,Flight::first);
        if(density && !origin)result.mapPlanes.push_back(plane);
        else insert(result.mapPlanes,capacity,nearer);
        if(plane.government){
            if(miles<=FlightGrid::radius)insert(result.alternatePlanes,FlightGrid::limit,Flight::first);
            if(density && !origin)result.alternateMap.push_back(plane);
            else insert(result.alternateMap,capacity,nearer);
        }
    }
    for(auto* list:{&result.mapPlanes,&result.alternateMap}){
        auto& all=*list;
        if(density && !origin){
            if(all.size()>capacity){
                auto reach=flightRadius(regional,density);
                MapArea area(capacity,reach,reach);
                std::stable_sort(all.begin(),all.end(),[](const Flight& a,const Flight& b){
                    if(a.emergencyCode()!=b.emergencyCode())return a.emergencyCode();
                    if(a.age/30!=b.age/30)return a.age/30<b.age/30;
                    return MapArea::shuffle(a.address)<MapArea::shuffle(b.address);
                });
                MapArea::spread(all,[&](const Flight& f){return area.polar(f.miles,f.bearing);});
                all.resize(capacity);
            }
            std::stable_sort(all.begin(),all.end(),[](auto& a,auto& b){return a.miles<b.miles;});
        }
        if(regional && !density){
            size_t local=std::count_if(all.begin(),all.end(),[](const Flight& f){return f.miles<=FlightGrid::radius;});
            if(all.size()>std::max(local,FlightGrid::contextLimit))all.resize(std::max(local,FlightGrid::contextLimit));
        }
    }
    return result;
}
AircraftFeed parseAircraft(const string& body,bool regional,int density){
    return readAircraft(body,regional,density,nullptr);
}
AircraftFeed search::flightPositions(const string& body,const Place& center){
    return readAircraft(body,true,maxDensity,&center);
}
AircraftFeed fetchAircraft(Place center,bool regional){
    return fetchMapAircraft(center,regional,0);
}
AircraftFeed fetchMapAircraft(Place center,bool regional,int density){
    if(!center.valid())return {};
    // Widen an existing request rather than making a second API call.
    double miles=flightRadius(regional,density);
    auto path=format(L"/v2/point/%.4f/%.4f/%d",center.lat,center.lon,int(std::ceil(miles/1.150779448)));
    unsigned delay=0;
    auto feed=parseAircraft(download(L"api.adsb.lol",path,false,&delay,density?4*1024*1024:0),regional,density);
    feed.retrySeconds=delay;
    return feed;
}
static MarineFeed readMarine(const string& body,const Place& center,Tick utc,const vector<unsigned>* cruise,size_t capacity=mapFeedLimit,int radius=MarineGrid::radius,bool searchOnly=false){
    Json root;
    if(!center.valid() || !picojson::parse(root,body).empty() || !root.is<picojson::object>() ||
       str(root,"type")!=L"FeatureCollection" || !root.get("features").is<picojson::array>())return {};
    MarineFeed result;
    result.ok=true;
    auto& records=root.get("features").get<picojson::array>();
    bool broad=capacity==maxDensity && records.size()>capacity && !searchOnly && !cruise;
    std::map<unsigned,Vessel> fleet;
    for(const auto& feature:records){
        if(!feature.is<picojson::object>())continue;
        const auto& props=feature.get("properties");
        const auto& geom=feature.get("geometry");
        if(!props.is<picojson::object>() || str(props,"kind")!=L"vessel" ||
           !geom.is<picojson::object>() || str(geom,"type")!=L"Point" ||
           !geom.get("coordinates").is<picojson::array>())continue;
        const auto& xy=geom.get("coordinates").get<picojson::array>();
        if(xy.size()<2 || !xy[0].is<double>() || !xy[1].is<double>())continue;
        double lon=xy[0].get<double>(),lat=xy[1].get<double>();
        if(!(std::abs(lat)<=90 && std::abs(lon)<=180))continue;
        auto id=num(props,"mmsi",0);
        if(id<1 || id>999999999 || std::floor(id)!=id)continue;
        auto seen=parseLaunchTime(str(props,"seen"));
        // Only an explicit search may return a dated last position. Keep
        // the regular moving layers and cruise survey on their live policy.
        if(!seen || seen>utc+60 || seen+(searchOnly?searchLifetime:marineLifetime)<utc)continue;
        Vessel ship;
        auto source=str(props,"source");
        if(source!=L"aishub"){
            if(!searchOnly)continue;
            if(source.rfind(L"station:",0)==0 && source.size()>8)ship.source=ShipSource::Volunteer;
            else if(source==L"kystverket")ship.source=ShipSource::Kystverket;
            else if(source==L"barentswatch")ship.source=ShipSource::BarentsWatch;
            else if(source==L"digitraffic")ship.source=ShipSource::Digitraffic;
            else continue;
        }
        ship.mmsi=unsigned(id);ship.seen=seen;
        ship.miles=distanceMiles(center.lat,center.lon,lat,lon);
        if(cruise){
            if(std::find(cruise->begin(),cruise->end(),ship.mmsi)==cruise->end())continue;
        }else if(ship.miles>radius)continue;
        constexpr double rad=3.14159265358979323846/180;
        double phi=center.lat*rad,d=(lon-center.lon)*rad,t=lat*rad;
        ship.bearing=std::atan2(std::sin(d)*std::cos(t),
              std::cos(phi)*std::sin(t)-std::sin(phi)*std::cos(t)*std::cos(d))/rad;
        if(ship.bearing<0)ship.bearing+=360;
        for(auto key:{"name","callsign"}){
            ship.call=str(props,key).substr(0,40);
            for(auto& ch:ship.call)if(ch<32)ch=L' ';
            auto first=ship.call.find_first_not_of(L" @");
            if(first!=wstring::npos){
                ship.call=ship.call.substr(first,ship.call.find_last_not_of(L" @")-first+1);
                break;
            }
            ship.call.clear();
        }
        if(ship.call.empty())ship.call=format(L"%09u",ship.mmsi);
        auto speed=num(props,"sog",-1),course=num(props,"cog",-1),heading=num(props,"heading",-1);
        if(speed>=0 && speed<102.3)ship.speed=speed;
        if(course>=0 && course<360)ship.track=course;
        if(heading>=0 && heading<360)ship.heading=heading;
        auto length=num(props,"length",0),type=num(props,"type",0),nav=num(props,"nav_status",-1);
        if(length>=1 && length<=1022)ship.length=int(std::round(length));
        if(type>=1 && type<=99 && std::floor(type)==type)ship.type=int(type);
        auto clean=[&](const char* key,size_t limit){
            auto value=str(props,key).substr(0,limit);
            for(auto& ch:value)if(ch<32)ch=L' ';
            auto first=value.find_first_not_of(L" @");
            return first==wstring::npos?wstring{}:value.substr(first,value.find_last_not_of(L" @")-first+1);
        };
        ship.destination=clean("destination",40);ship.eta=clean("eta",16);
        ship.flag=clean("flag",3);ship.callsign=clean("callsign",12);
        auto beam=num(props,"beam",0),draft=num(props,"draught",0),imo=num(props,"imo",0);
        if(beam>0 && beam<=126)ship.beam=int(std::round(beam));
        if(draft>0 && draft<25.5)ship.draught=draft;
        if(imo>=1000000 && imo<=9999999 && std::floor(imo)==imo)ship.imo=unsigned(imo);
        if(nav>=0 && nav<15 && std::floor(nav)==nav)ship.nav=int(nav);
        ship.stationary=nav==1 || nav==5 || nav==6 || (ship.speed>=0 && ship.speed<1);
        if(cruise && (ship.type<60 || ship.type>69))continue;
        if(broad){
            auto& latest=fleet[ship.mmsi];
            if(latest.seen<ship.seen)latest=std::move(ship);
        }else result.include(ship,capacity);
    }
    if(broad){
        MapArea area(capacity,radius,radius);
        vector<const Vessel*> ships;
        for(auto& entry:fleet)ships.push_back(&entry.second);
        std::stable_sort(ships.begin(),ships.end(),[](auto a,auto b){
            if(a->seen/300!=b->seen/300)return a->seen>b->seen;
            return MapArea::shuffle(a->mmsi)<MapArea::shuffle(b->mmsi);
        });
        auto sample=[&](vector<Vessel>& list,vector<Vessel>& nearby){
            auto order=ships;
            MapArea::spread(order,[&](auto s){return area.polar(s->miles,s->bearing);});
            order.resize(std::min(order.size(),capacity));
            auto nearer=[](auto a,auto b){return a->miles<b->miles;};
            std::sort(order.begin(),order.end(),nearer);
            for(auto s:order)list.push_back(*s);
            auto count=std::min(ships.size(),MarineGrid::limit);
            std::partial_sort(ships.begin(),ships.begin()+count,ships.end(),nearer);
            for(size_t i=0;i<count;++i)nearby.push_back(*ships[i]);
        };
        sample(result.mapShips,result.nearest);
        ships.erase(std::remove_if(ships.begin(),ships.end(),[](auto s){return s->stationary || s->speed<1;}),ships.end());
        sample(result.mapMoving,result.moving);
    }
    return result;
}
MarineFeed search::vesselPositions(const string& body,const Place& center,Tick utc){
    return readMarine(body,center,utc,nullptr,50,12438,true);
}
MarineFeed parseMarine(const string& body,const Place& center,Tick utc,size_t capacity){
    return readMarine(body,center,utc,nullptr,capacity);
}
MarineFeed parseCruiseReports(const string& body,const Place& center,Tick utc,const vector<unsigned>& ids){
    return readMarine(body,center,utc,&ids);
}
MarineFeed fetchMarine(Place center){
    return fetchMapMarine(center,mapFeedLimit);
}
MarineFeed fetchMapMarine(Place center,size_t capacity,int radius){
    MarineFeed all;
    for(const auto& path:marineQueries(center,radius)){
        unsigned retry=0;
        auto body=download(L"ais.openwaters.io",path,false,&retry);
        if(body.empty()){MarineFeed failed;failed.retrySeconds=retry;return failed;}
        auto part=readMarine(body,center,utcSeconds(),nullptr,capacity,radius);
        if(!part.ok)return {};
        if(!all.ok)all=std::move(part);
        else{
            for(auto& ship:part.mapShips)all.include(ship,capacity);
            for(auto& ship:part.mapMoving)all.include(ship,capacity);
        }
    }
    return all;
}
LaunchFeed parseLaunches(const string& body){
    Json root;
    if(!picojson::parse(root,body).empty()||!root.is<picojson::object>())return {};
    auto& list=root.get("results");
    if(!list.is<picojson::array>())return {};
    LaunchFeed result;
    auto text=[](const Json& obj,const char* key){return obj.is<picojson::object>()?str(obj,key):wstring();};
    for(const auto& row:list.get<picojson::array>()){
        if(!row.is<picojson::object>())continue;
        Launch event;
        event.utc=parseLaunchTime(str(row,"net"));
        auto& pad=row.get("pad");
        if(!event.utc||!pad.is<picojson::object>())continue;
        event.lat=num(pad,"latitude",999);event.lon=num(pad,"longitude",999);
        if(std::abs(event.lat)>90||std::abs(event.lon)>180)continue;
        event.site=text(pad.get("location"),"name");
        if(event.site.empty())event.site=str(pad,"name");
        if(event.site.empty())continue;
        event.site=event.site.substr(0,event.site.find(L','));
        event.status=text(row.get("status"),"abbrev");
        event.precision=text(row.get("net_precision"),"abbrev");
        if(event.status!=L"Go"&&event.status!=L"TBC"&&event.status!=L"TBD"&&event.status!=L"Hold")continue;
        if(event.precision!=L"MIN"&&event.precision!=L"SEC"&&event.precision!=L"HR"&&
           event.precision!=L"DAY"&&event.precision!=L"AM"&&event.precision!=L"PM")continue;
        auto& provider=row.get("launch_service_provider");
        event.provider=text(provider,"name");
        if(event.provider.size()>15 && !text(provider,"abbrev").empty())event.provider=text(provider,"abbrev");
        auto& rocket=row.get("rocket");
        if(rocket.is<picojson::object>())event.vehicle=text(rocket.get("configuration"),"name");
        event.mission=text(row.get("mission"),"name");
        auto name=str(row,"name");
        auto separator=name.find(L" | ");
        if(event.vehicle.empty())event.vehicle=name.substr(0,separator);
        if(event.mission.empty() && separator!=wstring::npos)event.mission=name.substr(separator+3);
        result.items.push_back(std::move(event));
    }
    std::stable_sort(result.items.begin(),result.items.end(),[](const Launch& a,const Launch& b){return a.utc<b.utc;});
    result.ok=true;
    return result;
}
LaunchFeed fetchLaunches(bool development){
    // One anonymous global schedule page. No user location is sent to LL2.
    auto host=development?L"lldev.thespacedevs.com":L"ll.thespacedevs.com";
    return parseLaunches(download(host,L"/2.3.0/launches/upcoming/?mode=normal&format=json&limit=100&ordering=net&hide_recent_previous=true",true));
}
static wstring placePath(const wstring& city,Language language,unsigned count){
    wstring url=L"/v1/search?count="+std::to_wstring(count)+L"&language="+locales[size_t(language)].code+L"&name=";
    for(unsigned char ch:utf8(city)){
        if((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='-')url+=wchar_t(ch);
        else url+=format(L"%%%02X",unsigned(ch));
    }
    return url;
}
search::Reply search::cities(const wstring& query,Language language){
    if(query.empty())return {};
    unsigned retry=0;
    auto body=download(L"geocoding-api.open-meteo.com",placePath(query,language,40),false,&retry,262144,true);
    auto reply=decodeCities(body,query);
    reply.retry=retry;
    return reply;
}
Report searchPlaces(wstring city,Language language){
    auto body=download(L"geocoding-api.open-meteo.com",placePath(city,language,10));
    if(body.empty())return {{},{},L"Search failed. Check your internet connection."};
    return parsePlaces(body);
}
Report forecast(Place p){
    wstring path=format(L"/v1/forecast?latitude=%.4f&longitude=%.4f",p.lat,p.lon);
    path+=L"&current=temperature_2m,weather_code&daily=weather_code,temperature_2m_min,temperature_2m_max,precipitation_probability_max&timezone=auto&forecast_days=7";
    return parseWeather(download(L"api.open-meteo.com",path));
}
void applyWeather(Sample& out,const WeatherData& data,const Config& c,Tick utc){
    auto& r=out[Weather];
    r={};out.week.clear();out.cachedWeek=false;out.weatherCode=-1;
    if(!c.wantsWeather() || !data.fetched || utc<data.fetched)return;
    const auto age=utc-data.fetched;
    if(c.on(Weekly) && age<24*WeatherCache::hour){
        out.week=data.days;
        out.cachedWeek=age>=WeatherCache::hour;
    }
    if(!c.on(Weather)||age>=2*WeatherCache::hour)return;
    r.title=L"WEATHER";r.shortName=L"WX";
    out.weatherCode=data.currentCode;
    r.value=c.degrees(data.temp);r.digits=std::to_wstring(int(r.value));
    r.unit=c.temperatureUnit();
    r.detail=data.sky;
    if(age>=WeatherCache::hour)r.detail=format(c.tr(L"OLD %llum"),age/60);
    r.note=format(L"%d° / %d°",c.degrees(data.low),c.degrees(data.high));
    if(data.rain>=0)r.note+=format(L"   %d%%",data.rain);
}
}
