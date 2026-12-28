#include "hud.hpp"
#ifndef __APPLE__
#include <winioctl.h>
#include <wbemidl.h>
#include <tlhelp32.h>
#include <cstring>
#include <cwctype>
#include <set>
#endif

namespace hud {
// These are display warnings. Discard missing fields and driver sentinels.
int Sensor::gpuWarning(int reported){
    return reported>=50 && reported<=125?reported:85;
}
int Sensor::driveWarning(int warning,int over,bool solidState){
    auto valid=[](int v){return v>=35 && v<=110;};
    if(valid(warning))return valid(over)?std::min(warning,over):warning;
    if(valid(over))return over;
    return solidState?70:60;
}
void Cooling::filter(unsigned mask){
    if(!(mask&bit(Temperatures)))temps.clear();
    // The first slot stays visible while the other sensors cycle.
    auto alert=std::find_if(temps.begin(),temps.end(),[](const Sensor& s){return s.highTemp();});
    if(alert!=temps.end() && alert!=temps.begin())std::rotate(temps.begin(),alert,alert+1);
    if(!(mask&bit(Fans)))fans.clear();
}

vector<Sensor> Cooling::visible(size_t step) const {
    // Reserve space for both kinds. Keep the first temperature (CPU package
    // or GPU) fixed when another slot can cycle through the remaining ones.
    vector<Sensor> result;
    auto take=[&](const vector<Sensor>& values,size_t slots){
        if(!slots || values.empty())return;
        const auto fixed=std::min(slots-1,values.size()-1);
        for(size_t i=0;i<fixed;++i)result.push_back(values[i]);
        result.push_back(values[fixed+step%(values.size()-fixed)]);
    };
    take(temps,fans.empty()?3:2);
    take(fans,3-result.size());
    return result;
}


#ifndef __APPLE__
namespace {
template<class T> T function(HMODULE module,const char* name){
    auto address=GetProcAddress(module,name);
    T result{};
    static_assert(sizeof(result)==sizeof(address));
    std::memcpy(&result,&address,sizeof(result));
    return result;
}
bool validTemp(double value){return std::isfinite(value) && value>0 && value<160;}
bool validRPM(double value){return std::isfinite(value) && value>=0 && value<=60000;}

// NVIDIA's driver ships NVML on supported systems. Resolve only read queries
// from System32, keeping the executable portable on machines without NVML.
struct Nvidia {
    using Device=void*;
    struct FanInfo {unsigned version,index,rpm;};
    HMODULE module=nullptr;
    using Simple=int(*)();
    Simple shutdown=nullptr;
    int (*deviceCount)(unsigned*)=nullptr;
    int (*handle)(unsigned,Device*)=nullptr;
    int (*temperature)(Device,unsigned,unsigned*)=nullptr;
    int (*threshold)(Device,unsigned,unsigned*)=nullptr;
    int (*fanCount)(Device,unsigned*)=nullptr;
    int (*rpm)(Device,FanInfo*)=nullptr;
    int (*percent)(Device,unsigned*)=nullptr;
    bool active=false;
    Nvidia(){
        module=LoadLibraryExW(L"nvml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module)return;
        auto init=function<Simple>(module,"nvmlInit_v2");
        shutdown=function<Simple>(module,"nvmlShutdown");
        deviceCount=function<decltype(deviceCount)>(module,"nvmlDeviceGetCount_v2");
        handle=function<decltype(handle)>(module,"nvmlDeviceGetHandleByIndex_v2");
        temperature=function<decltype(temperature)>(module,"nvmlDeviceGetTemperature");
        threshold=function<decltype(threshold)>(module,"nvmlDeviceGetTemperatureThreshold");
        fanCount=function<decltype(fanCount)>(module,"nvmlDeviceGetNumFans");
        rpm=function<decltype(rpm)>(module,"nvmlDeviceGetFanSpeedRPM");
        percent=function<decltype(percent)>(module,"nvmlDeviceGetFanSpeed");
        active=init && shutdown && deviceCount && handle && !init();
    }
    ~Nvidia(){
        if(active)shutdown();
        if(module)FreeLibrary(module);
    }
    void read(Cooling& out,unsigned mask){
        unsigned count=0;
        if(!active || deviceCount(&count))return;
        for(unsigned i=0;i<std::min(16u,count);++i){
            Device gpu=nullptr;
            if(handle(i,&gpu) || !gpu)continue;
            wstring name=count>1?format(L"GPU %u",i+1):L"GPU";
            unsigned value=0;
            if((mask&bit(Temperatures)) && temperature && !temperature(gpu,0,&value) && validTemp(value)){
                constexpr unsigned gpuMax=3; // NVML_TEMPERATURE_THRESHOLD_GPU_MAX
                unsigned limit=0;
                if(threshold && threshold(gpu,gpuMax,&limit))limit=0;
                out.temps.push_back({name,int(value),Sensor::Celsius,Sensor::gpuWarning(int(limit))});
            }
            if(!(mask&bit(Fans)))continue;
            unsigned fans=1;
            if(fanCount && fanCount(gpu,&fans))fans=1;
            const auto before=out.fans.size();
            for(unsigned j=0;rpm && j<std::min(8u,fans);++j){
                FanInfo info{(1u<<24)|sizeof(FanInfo),j,0};
                if(!rpm(gpu,&info) && validRPM(info.rpm))
                    out.fans.push_back({name+(fans>1?format(L" F%u",j+1):L" FAN"),int(info.rpm),Sensor::RPM});
            }
            // NVML's percentage is a requested setting, never a measured RPM.
            if(out.fans.size()==before && percent && !percent(gpu,&value) && value<=200)
                out.fans.push_back({name+L" SET",int(value),Sensor::Percent});
        }
    }
};

// The MinGW SDK lacks these WDDM 2.4 declarations. Match d3dkmthk.h's
// x64 structures for the read-only KMTQAITYPE_ADAPTERPERFDATA query.
void windowsGpu(Cooling& out,unsigned mask){
    struct Open {HDC dc;UINT adapter;LUID luid;UINT source;};
    struct Query {UINT adapter,type;void* data;UINT size;};
    struct Perf {UINT index;ULONGLONG clocks[3],bandwidth[2];ULONG rpm,power,temp;BYTE state;};
    struct Caps {UINT index;ULONGLONG bandwidth[2];ULONG rpm,maxTemp,warning;};
    static_assert(sizeof(Caps)==40 && offsetof(Caps,warning)==32);
    static_assert(sizeof(Perf)==64 && offsetof(Perf,temp)==56 && sizeof(Open)==24);
    HMODULE gdi=GetModuleHandleW(L"gdi32.dll");
    if(!gdi)return;
    auto open=function<LONG(WINAPI*)(Open*)>(gdi,"D3DKMTOpenAdapterFromHdc");
    auto query=function<LONG(WINAPI*)(Query*)>(gdi,"D3DKMTQueryAdapterInfo");
    auto close=function<LONG(WINAPI*)(const UINT*)>(gdi,"D3DKMTCloseAdapter");
    if(!open || !query || !close)return;
    Open adapter{};
    adapter.dc=GetDC(nullptr);
    if(!adapter.dc)return;
    auto status=open(&adapter);
    ReleaseDC(nullptr,adapter.dc);
    if(status<0)return;
    Perf perf{};
    Query request{adapter.adapter,62,&perf,sizeof(perf)};
    status=query(&request);
    Caps caps{};
    Query limits{adapter.adapter,63,&caps,sizeof(caps)}; // KMTQAITYPE_ADAPTERPERFDATA_CAPS
    if(status>=0 && (mask&bit(Temperatures)) && query(&limits)<0)caps.warning=0;
    close(&adapter.adapter);
    if(status<0)return;
    if((mask&bit(Temperatures)) && validTemp(perf.temp*.1))
        out.temps.push_back({L"GPU",int(std::lround(perf.temp*.1)),Sensor::Celsius,
                             Sensor::gpuWarning(int(std::lround(caps.warning*.1)))});
    // Some drivers return all-zero fields for unsupported measurements.
    if((mask&bit(Fans)) && perf.rpm && validRPM(perf.rpm))
        out.fans.push_back({L"GPU FAN",int(perf.rpm),Sensor::RPM});
}

// STORAGE_TEMPERATURE_DATA_DESCRIPTOR and STORAGE_TEMPERATURE_INFO from
// ntddstor.h. Query only mounted, local disks using zero-access handles.
struct DiskTemperatures {
    DWORD version,size;
    SHORT critical,warning;
    WORD count;
    BYTE padding[2];
    DWORD reserved[2];
    struct Info {WORD index;SHORT temp,over,under;BYTE flags[4];DWORD reserved;} info[32];
};
static_assert(offsetof(DiskTemperatures,info)==24 && sizeof(DiskTemperatures::Info)==16);
vector<Sensor> driveTemperatures(){
    vector<Sensor> out;
    std::set<DWORD> seen;
    const auto letters=GetLogicalDrives();
    auto open=[](const wstring& path){
        return CreateFileW(path.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
    };
    for(int i=0;i<26;++i){
        if(!(letters&(1u<<i)))continue;
        auto letter=format(L"%lc:",L'A'+i);
        if(GetDriveTypeW((letter+L"\\").c_str())!=DRIVE_FIXED)continue;
        HANDLE volume=open(L"\\\\.\\"+letter);
        if(volume==INVALID_HANDLE_VALUE)continue;
        STORAGE_DEVICE_NUMBER number{};
        DWORD bytes=0;
        bool ok=DeviceIoControl(volume,IOCTL_STORAGE_GET_DEVICE_NUMBER,nullptr,0,&number,sizeof(number),&bytes,nullptr);
        if(!ok || bytes<sizeof(number) || number.DeviceType!=FILE_DEVICE_DISK ||
           number.DeviceNumber==DWORD(-1) || !seen.insert(number.DeviceNumber).second){
            CloseHandle(volume);
            continue;
        }
        BOOL awake=TRUE;
        STORAGE_PROPERTY_QUERY q{};
        q.PropertyId=StorageDeviceTemperatureProperty;q.QueryType=PropertyStandardQuery;
        DiskTemperatures data{};
        ok=(!GetDevicePowerState(volume,&awake) || awake) &&
            DeviceIoControl(volume,IOCTL_STORAGE_QUERY_PROPERTY,&q,sizeof(q),&data,sizeof(data),&bytes,nullptr);
        // Index zero is the composite device temperature.
        if(ok && bytes>=offsetof(DiskTemperatures,info)+sizeof(data.info[0]) && data.count &&
           !data.info[0].index && validTemp(data.info[0].temp)){
            DEVICE_SEEK_PENALTY_DESCRIPTOR seek{};
            q.PropertyId=StorageDeviceSeekPenaltyProperty;
            bool solidState=DeviceIoControl(volume,IOCTL_STORAGE_QUERY_PROPERTY,&q,sizeof(q),
                &seek,sizeof(seek),&bytes,nullptr) && bytes>=sizeof(seek) && !seek.IncursSeekPenalty;
            int limit=Sensor::driveWarning(data.warning,data.info[0].over,solidState);
            out.push_back({letter,int(data.info[0].temp),Sensor::Celsius,limit});
        }
        CloseHandle(volume);
    }
    return out;
}

// Only connect when a known local provider is running. The stock Windows
// temperature and fan classes generally describe devices without live values.
const wchar_t* monitorProvider(){
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE)return nullptr;
    PROCESSENTRY32W entry{};
    entry.dwSize=sizeof(entry);
    const wchar_t* provider=nullptr;
    if(Process32FirstW(snapshot,&entry))do{
        if(!_wcsicmp(entry.szExeFile,L"LibreHardwareMonitor.exe")){
            provider=L"ROOT\\LibreHardwareMonitor";break;
        }
        if(!_wcsicmp(entry.szExeFile,L"OpenHardwareMonitor.exe"))provider=L"ROOT\\OpenHardwareMonitor";
    }while(Process32NextW(snapshot,&entry));
    CloseHandle(snapshot);
    return provider;
}
template<class T> struct Com {
    T* p=nullptr;
    ~Com(){if(p)p->Release();}
};
struct Text {
    BSTR p;
    explicit Text(const wchar_t* value):p(SysAllocString(value)){}
    ~Text(){SysFreeString(p);}
};
wstring field(IWbemClassObject* row,const wchar_t* key){
    VARIANT v{};
    wstring result;
    if(SUCCEEDED(row->Get(key,0,&v,nullptr,nullptr)) && v.vt==VT_BSTR && v.bstrVal)
        result=v.bstrVal;
    VariantClear(&v);
    return result;
}
void monitorReadings(const wchar_t* provider,Cooling& out,unsigned mask){
    Com<IWbemLocator> locator;
    if(FAILED(CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,
             IID_IWbemLocator,reinterpret_cast<void**>(&locator.p))))return;
    Com<IWbemServices> service;
    Text path(provider);
    if(FAILED(locator.p->ConnectServer(path.p,nullptr,nullptr,nullptr,WBEM_FLAG_CONNECT_USE_MAX_WAIT,
                                       nullptr,nullptr,&service.p)))return;
    if(FAILED(CoSetProxyBlanket(service.p,RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,
            RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE)))return;
    Text language(L"WQL"),query(L"SELECT Name, Identifier, SensorType, Value FROM Sensor "
                                L"WHERE SensorType='Temperature' OR SensorType='Fan'");
    Com<IEnumWbemClassObject> items;
    if(FAILED(service.p->ExecQuery(language.p,query.p,WBEM_FLAG_FORWARD_ONLY|WBEM_FLAG_RETURN_IMMEDIATELY,
                                   nullptr,&items.p)))return;
    double package=0,cores=0,gpu=0;
    vector<Sensor> gpuFans;
    const bool haveGpuRPM=std::any_of(out.fans.begin(),out.fans.end(),[](const Sensor& s){return s.unit==Sensor::RPM;});
    for(int i=0;i<256;++i){
        Com<IWbemClassObject> row;
        ULONG fetched=0;
        if(items.p->Next(200,1,&row.p,&fetched)!=S_OK || !fetched)break;
        VARIANT v{};
        double value=-1;
        if(SUCCEEDED(row.p->Get(L"Value",0,&v,nullptr,nullptr))){
            if(v.vt==VT_R4)value=v.fltVal;
            else if(v.vt==VT_R8)value=v.dblVal;
            else if(v.vt==VT_I4)value=v.lVal;
        }
        VariantClear(&v);
        auto type=field(row.p,L"SensorType"),id=field(row.p,L"Identifier"),name=field(row.p,L"Name");
        if(id.empty() || name.empty())continue;
        for(auto& ch:id)ch=towlower(ch);
        for(auto& ch:name)ch=towupper(ch);
        const bool graphics=id.find(L"gpu")!=wstring::npos;
        if(type==L"Fan" && (mask&bit(Fans)) && validRPM(value)){
            if(graphics){
                if(!haveGpuRPM)gpuFans.push_back({format(L"GPU F%u",unsigned(gpuFans.size()+1)),int(std::round(value)),Sensor::RPM});
            }else if(out.fans.size()<32)out.fans.push_back({name,int(std::round(value)),Sensor::RPM});
        }else if(type==L"Temperature" && (mask&bit(Temperatures)) && validTemp(value)){
            if(id.find(L"cpu")!=wstring::npos){
                if(name.find(L"PACKAGE")!=wstring::npos || name.find(L"TCTL")!=wstring::npos ||
                   name.find(L"TDIE")!=wstring::npos)package=std::max(package,value);
                else if(name.find(L"CORE")!=wstring::npos && name.find(L"DISTANCE")==wstring::npos)
                    cores=std::max(cores,value);
            }else if(graphics && name==L"GPU CORE")gpu=std::max(gpu,value);
        }
    }
    if(out.temps.empty() && gpu)out.temps.push_back({L"GPU",int(std::round(gpu)),Sensor::Celsius,Sensor::gpuWarning()});
    if(package || cores)out.temps.insert(out.temps.begin(),
        {package?L"CPU":L"CPU MAX",int(std::round(package?package:cores)),Sensor::Celsius,Sensor::cpuWarning});
    if(!gpuFans.empty()){
        out.fans.erase(std::remove_if(out.fans.begin(),out.fans.end(),
                      [](const Sensor& s){return s.unit==Sensor::Percent;}),out.fans.end());
        out.fans.insert(out.fans.begin(),gpuFans.begin(),gpuFans.end());
    }
}
}

struct CoolingReader::Impl {
    Nvidia nvidia;
    const wchar_t* provider=nullptr;
    Tick due=0,driveDue=0,providerDue=0;
    unsigned enabled=0;
    Cooling snapshot;
    vector<Sensor> drives;
};
CoolingReader::CoolingReader():impl(new Impl){}
CoolingReader::~CoolingReader()=default;
Cooling CoolingReader::poll(unsigned mask,Tick now){
    auto& a=*impl;
    mask&=bit(Temperatures)|bit(Fans);
    if(!mask)return {};
    if(now<a.due && a.enabled==mask)return a.snapshot;
    a.snapshot={};
    a.enabled=mask;
    a.due=now+5000;
    a.nvidia.read(a.snapshot,mask);
    if(!a.snapshot.available())windowsGpu(a.snapshot,mask);
    if(now>=a.providerDue){
        a.provider=monitorProvider();
        a.providerDue=now+30000;
    }
    if(a.provider)monitorReadings(a.provider,a.snapshot,mask);
    if(mask&bit(Temperatures)){
        if(now>=a.driveDue){
            a.drives=driveTemperatures();
            a.driveDue=now+30000;
        }
        a.snapshot.temps.insert(a.snapshot.temps.end(),a.drives.begin(),a.drives.end());
    }else a.driveDue=0;
    return a.snapshot;
}
#endif
} // namespace hud
