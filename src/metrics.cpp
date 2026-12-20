#include "hud.hpp"
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <tlhelp32.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <map>

namespace hud {
// Ask Windows which interface and source address it would route through.
// This lookup only reads the routing table. No packets go to the test address.
AdapterInfo activeAdapter(){
    for(int family:{AF_INET,AF_INET6}){
        SOCKADDR_INET dest{},src{};
        dest.si_family=ADDRESS_FAMILY(family);
        if(family==AF_INET)InetPtonW(family,L"1.1.1.1",&dest.Ipv4.sin_addr);
        else InetPtonW(family,L"2606:4700:4700::1111",&dest.Ipv6.sin6_addr);
        MIB_IPFORWARD_ROW2 route{};
        if(GetBestRoute2(nullptr,0,nullptr,&dest,0,&route,&src)!=NO_ERROR || src.si_family!=family)continue;
        MIB_IF_ROW2 row{};
        row.InterfaceLuid=route.InterfaceLuid;
        if(GetIfEntry2(&row)!=NO_ERROR || row.OperStatus!=IfOperStatusUp || row.Type==IF_TYPE_SOFTWARE_LOOPBACK)continue;
        wchar_t local[INET6_ADDRSTRLEN]{};
        auto address=family==AF_INET?static_cast<void*>(&src.Ipv4.sin_addr):static_cast<void*>(&src.Ipv6.sin6_addr);
        if(!InetNtopW(family,address,local,INET6_ADDRSTRLEN))continue;
        AdapterInfo info;
        info.id=row.InterfaceLuid.Value;
        info.name=*row.Alias?row.Alias:row.Description;
        info.localIp=local;
        const auto rate=row.ReceiveLinkSpeed;
        if(rate && rate!=ULONGLONG(-1)){
            if(rate>=1000000000)info.speed=format(L"%.3g Gbps",rate/1.e9);
            else if(rate>=1000000)info.speed=format(L"%.0f Mbps",rate/1.e6);
            else info.speed=format(L"%.0f Kbps",rate/1.e3);
        }
        return info;
    }
    return {};
}

wstring parseAddress(const std::string& body,bool ipv6){
    if(body.empty() || body.size()>64 || body.find('\0')!=std::string::npos)return {};
    auto last=body.find_last_not_of(" \t\r\n");
    if(last==std::string::npos)return {};
    auto value=body.substr(0,last+1);
    int family=ipv6?AF_INET6:AF_INET;
    IN6_ADDR binary{};
    wchar_t address[INET6_ADDRSTRLEN]{};
    if(InetPtonA(family,value.c_str(),&binary)!=1 || !InetNtopW(family,&binary,address,INET6_ADDRSTRLEN))return {};
    return address;
}
#include "readings.inc"
static Tick ticks(FILETIME t) {return (Tick(t.dwHighDateTime)<<32)|t.dwLowDateTime;}
// The MinGW endpointvolume header only forward-declares IAudioMeterInformation.
struct OutputMeter : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float*)=0;
};
static void volume(Reading* reading,Song& song){
    IMMDeviceEnumerator* devices=nullptr;
    IMMDevice* device=nullptr;
    IAudioEndpointVolume* level=nullptr;
    if(SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices))) &&
       SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,&device))){
        if(reading && SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_INPROC_SERVER,nullptr,reinterpret_cast<void**>(&level)))){
            float v=0;
            BOOL muted=FALSE;
            if(SUCCEEDED(level->GetMasterVolumeLevelScalar(&v)) && SUCCEEDED(level->GetMute(&muted)))
                percent(*reading,100*v,L"VOLUME",L"VOL",L"OUTPUT",muted?L"MUTED":L"ON");
        }
        if(song.available()){
            constexpr IID meterId{0xc02216f6,0x8c67,0x4b5b,{0x9d,0x00,0xd0,0x08,0xe7,0x3e,0x00,0x64}};
            OutputMeter* meter=nullptr;
            if(SUCCEEDED(device->Activate(meterId,CLSCTX_INPROC_SERVER,nullptr,reinterpret_cast<void**>(&meter)))){
                float peak=0;
                if(SUCCEEDED(meter->GetPeakValue(&peak)))song.peak=std::clamp(peak,0.f,1.f);
                meter->Release();
            }
        }
    }
    if(level)level->Release();
    if(device)device->Release();
    if(devices)devices->Release();
}
static vector<Reading> localDrives(){
    vector<Reading> drives;
    const DWORD letters=GetLogicalDrives();
    DWORD oldMode=0;
    BOOL changed=SetThreadErrorMode(SEM_FAILCRITICALERRORS,&oldMode);
    for(int i=0;i<26;++i){
        if(!(letters&(1u<<i)))continue;
        wchar_t root[]{wchar_t(L'A'+i),L':',L'\\',0};
        auto type=GetDriveTypeW(root);
        if(type!=DRIVE_FIXED && type!=DRIVE_REMOVABLE && type!=DRIVE_RAMDISK && type!=DRIVE_CDROM)continue;
        ULARGE_INTEGER total{},free{};
        if(!GetDiskFreeSpaceExW(root,&free,&total,nullptr)||!total.QuadPart)continue;
        wchar_t name[MAX_PATH+1]{};
        if(!GetVolumeInformationW(root,name,MAX_PATH+1,nullptr,nullptr,nullptr,nullptr,0))name[0]=0;
        auto letter=wstring(root,2);
        auto left=free.QuadPart/1073741824.;
        auto unit=left>=1024?L"TiB":L"GiB";
        auto value=decimal(left>=1024?left/1024:left);
        Reading r;
        percent(r,100.*(1.-double(free.QuadPart)/total.QuadPart),L"DISK USED",letter.c_str(),
                letter+L" FREE",value+L" "+unit);
        r.unnamedDrive=!name[0];
        r.capacityGiB=total.QuadPart/1073741824.;
        r.volumeName=name[0]?name:L"Local disk";
        r.sideTitle=letter+L" "+r.volumeName;
        r.sideValue=value;r.sideUnit=unit;
        drives.push_back(std::move(r));
    }
    if(changed)SetThreadErrorMode(oldMode,nullptr);
    return drives;
}
struct Sampler::Impl {
    Tick time=0,idle=0,kernel=0,user=0,diskDue=0,gpuRetry=0;
    Tick infoDue=0,adapterDue=0;
    AdapterInfo adapter;
    wstring monitor;
    SystemSummary info;
    std::map<Tick,std::pair<Tick,Tick>> counters;
    PDH_HQUERY query=nullptr;
    PDH_HCOUNTER engines=nullptr;
    vector<Reading> drives;
    std::unique_ptr<MediaReader> player;
    std::unique_ptr<CoolingReader> cooling;
    Impl(){CoInitializeEx(nullptr,COINIT_MULTITHREADED);}
    ~Impl(){cooling.reset();player.reset();if(query)PdhCloseQuery(query);CoUninitialize();}
    void graphics(Reading& r,Tick now){
        if(now<gpuRetry)return;
        if(!query){
            if(PdhOpenQueryW(nullptr,0,&query)!=ERROR_SUCCESS||
               PdhAddEnglishCounterW(query,L"\\GPU Engine(*)\\Utilization Percentage",0,&engines)!=ERROR_SUCCESS){
                if(query)PdhCloseQuery(query);
                query=nullptr;gpuRetry=now+60000;return;
            }
            PdhCollectQueryData(query);
            return;
        }
        if(PdhCollectQueryData(query)!=ERROR_SUCCESS)return;
        DWORD size=0,count=0;
        if(DWORD(PdhGetFormattedCounterArrayW(engines,PDH_FMT_DOUBLE,&size,&count,nullptr))!=PDH_MORE_DATA||!size||size>16777216)return;
        vector<BYTE> bytes(size);
        auto* items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(bytes.data());
        if(PdhGetFormattedCounterArrayW(engines,PDH_FMT_DOUBLE,&size,&count,items)!=ERROR_SUCCESS)return;
        std::map<wstring,double> sums;
        for(DWORD i=0;i<count;i++){
            auto& v=items[i];
            if(v.FmtValue.CStatus!=PDH_CSTATUS_VALID_DATA && v.FmtValue.CStatus!=PDH_CSTATUS_NEW_DATA)continue;
            auto key=wcsstr(v.szName,L"luid_");
            if(key)sums[key]+=v.FmtValue.doubleValue;
        }
        double peak=0;
        for(auto& pair:sums)peak=std::max(peak,pair.second);
        if(!sums.empty())percent(r,peak,L"GPU LOAD",L"GPU",L"ENGINE",L"BUSIEST");
    }
    void network(Sample& s,unsigned mask,Tick elapsed){
        MIB_IF_TABLE2* list=nullptr;
        if(GetIfTable2(&list)!=NO_ERROR){counters.clear();return;}
        Tick rx=0,tx=0;
        bool measured=false;
        decltype(counters) current;
        for(ULONG i=0;i<list->NumEntries;i++){
            auto& row=list->Table[i];
            if(row.OperStatus!=IfOperStatusUp || !row.InterfaceAndOperStatusFlags.HardwareInterface ||
               row.InterfaceAndOperStatusFlags.FilterInterface || row.Type==IF_TYPE_SOFTWARE_LOOPBACK)continue;
            auto id=row.InterfaceLuid.Value;
            current[id]={row.InOctets,row.OutOctets};
            auto p=counters.find(id);
            if(p==counters.end()||p->second.first>row.InOctets||p->second.second>row.OutOctets)continue;
            rx+=row.InOctets-p->second.first;tx+=row.OutOctets-p->second.second;
            measured=true;
        }
        FreeMibTable(list);counters.swap(current);
        if(!measured||!elapsed)return;
        if(mask&bit(Rx))traffic(s[Rx],rx*1000./elapsed,true);
        if(mask&bit(Tx))traffic(s[Tx],tx*1000./elapsed,false);
        if((mask&bit(Rx))&&(mask&bit(Tx))){
            s[Rx].detail=L"SEND";s[Rx].note=s[Tx].digits+L" "+s[Tx].unit;
            s[Tx].detail=L"RECEIVE";s[Tx].note=s[Rx].digits+L" "+s[Rx].unit;
        }
    }
};
Sampler::Sampler():impl(new Impl){}
Sampler::~Sampler()=default;
Sample Sampler::poll(unsigned mask,const wstring& monitor,bool displayChanged,bool nowPlaying){
    auto& a=*impl;
    const auto now=GetTickCount64(),elapsed=now-a.time;
    a.time=now;
    Sample s{};
    if(mask&bit(Adapter)){
        if(now>=a.adapterDue || elapsed>5000){
            a.adapter=activeAdapter();
            a.adapterDue=now+5000;
        }
        s.adapter=a.adapter;
    }else {a.adapter={};a.adapterDue=0;}
    if(elapsed>5000){a.kernel=0;a.counters.clear();a.diskDue=0;}
    FILETIME idle,kernel,user;
    if((mask&bit(Cpu))&&GetSystemTimes(&idle,&kernel,&user)){
        Tick total=ticks(kernel)+ticks(user), rest=ticks(idle);
        if(a.kernel && total>a.kernel && rest>=a.idle && rest-a.idle<=total-a.kernel)
            percent(s[Cpu],100.*(1.-double(rest-a.idle)/(total-a.kernel)),L"CPU LOAD",L"CPU",L"30s PEAK",L"");
        a.kernel=total;a.idle=rest;
    }else a.kernel=0;
    constexpr double GiB=1073741824.;
    if(mask&bit(SystemInfo)){
        if(displayChanged || now>=a.infoDue || elapsed>5000 || monitor!=a.monitor){
            a.info=querySystemSummary(monitor);
            a.monitor=monitor;a.infoDue=now+60000;
        }
        s.info=a.info;
        if(mask&bit(Uptime)){
            auto seconds=now/1000;
            s.info.rows.push_back({L"UP",format(L"%02llu:%02llu:%02llu",seconds/3600,seconds/60%60,seconds%60)});
        }
    }else a.infoDue=0;
    if(mask&(bit(Ram)|bit(SystemInfo))){
        MEMORYSTATUSEX m{};m.dwLength=sizeof(m);
        if(GlobalMemoryStatusEx(&m)&&m.ullTotalPhys){
            double used=(m.ullTotalPhys-m.ullAvailPhys)/GiB;
            auto memory=decimal(used)+L" / "+decimal(m.ullTotalPhys/GiB)+L" GiB";
            for(auto& row:s.info.rows)if(row.key==L"RAM")row.value=memory;
            if(mask&bit(Ram)){
                auto& r=s[Ram];
                percent(r,used*GiB*100/m.ullTotalPhys,L"MEMORY",L"RAM",L"USED",memory);
                r.sideTitle=L"RAM USED";r.sideValue=decimal(used);r.sideUnit=L"GiB";
                r.capacityGiB=m.ullTotalPhys/GiB;
            }
        }
    }
    if(mask&bit(Disk)){
        if(now>=a.diskDue){
            a.drives=localDrives();a.diskDue=now+30000;
        }
        s.drives=a.drives;
        if(!s.drives.empty())s[Disk]=s.drives.front();
    }else a.diskDue=0;
    if(mask&(bit(Rx)|bit(Tx)))a.network(s,mask,elapsed);else a.counters.clear();
    if(mask&bit(Gpu))a.graphics(s[Gpu],now);
    else if(a.query){PdhCloseQuery(a.query);a.query=nullptr;}
    if(mask&bit(Battery)){
        SYSTEM_POWER_STATUS p{};
        if(GetSystemPowerStatus(&p)&&p.BatteryLifePercent<=100&&p.BatteryFlag!=255&&!(p.BatteryFlag&128))
            percent(s[Battery],p.BatteryLifePercent,L"BATTERY",L"BAT",L"POWER",
                    p.BatteryFlag&8?L"CHARGING":p.ACLineStatus==1?L"AC":L"BATTERY");
    }
    if(mask&(bit(Temperatures)|bit(Fans))){
        if(!a.cooling)a.cooling=std::make_unique<CoolingReader>();
        s.cooling=a.cooling->poll(mask,now);
    }else a.cooling.reset();
    if(nowPlaying){
        if(!a.player)a.player=std::make_unique<MediaReader>();
        s.song=a.player->poll(now);
    }else a.player.reset();
    if((mask&bit(Audio))||s.song.available())volume((mask&bit(Audio))?&s[Audio]:nullptr,s.song);
    if(mask&bit(Processes)){
        HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        if(snapshot!=INVALID_HANDLE_VALUE){
            PROCESSENTRY32W p{};p.dwSize=sizeof(p);
            unsigned count=0,threads=0;
            if(Process32FirstW(snapshot,&p))do{count++;threads+=p.cntThreads;}while(Process32NextW(snapshot,&p));
            CloseHandle(snapshot);
            if(count){
                auto& r=s[Processes];
                r.title=r.sideTitle=L"PROCESSES";r.shortName=L"PROC";r.value=count;
                r.digits=r.sideValue=std::to_wstring(count);r.detail=L"THREADS";r.note=std::to_wstring(threads);
            }
        }
    }
    if(mask&bit(Idle)){
        LASTINPUTINFO li{sizeof(li),0};
        if(GetLastInputInfo(&li)){
            auto& r=s[Idle];
            DWORD sec=(GetTickCount()-li.dwTime)/1000;
            r.value=sec;r.digits=r.sideValue=std::to_wstring(sec<60?sec:sec<3600?sec/60:sec/3600);
            r.unit=r.sideUnit=sec<60?L"s":sec<3600?L"min":L"h";
            r.title=r.sideTitle=L"IDLE TIME";r.shortName=L"IDLE";r.detail=L"SESSION";r.note=L"NO INPUT";
        }
    }
    return s;
}
}
