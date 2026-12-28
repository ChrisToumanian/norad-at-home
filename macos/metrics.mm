#include "instruments.hpp"
#import <Cocoa/Cocoa.h>
#include <picojson.h>
#include <fstream>
#include <sstream>
#include <mutex>
#include <IOKit/IOKitLib.h>
#include <CoreAudio/CoreAudio.h>
#include <IOKit/ps/IOPowerSources.h>
#include <mach/mach.h>
#include <sys/sysctl.h>
#include <sys/mount.h>
#include <libproc.h>
#include <mach/mach_time.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <arpa/inet.h>

namespace hud {
Song nowPlaying();
void readSpectrum(Instrument&,bool);
#include "readings.inc"
namespace {
string localRequest(int port,const wchar_t* path){return mac::loopback(port,path);}
#include "local-inference.inc"
#include "ping-history.inc"

// Some drivers publish no performance data. Never turn a missing property into a zero.
template<class Visit> void devices(const char* name,NSString* property,Visit visit){
    io_iterator_t entries=IO_OBJECT_NULL;
    if(IOServiceGetMatchingServices(kIOMainPortDefault,IOServiceMatching(name),&entries)!=KERN_SUCCESS)return;
    while(auto device=IOIteratorNext(entries)){
        id value=CFBridgingRelease(IORegistryEntryCreateCFProperty(device,(__bridge CFStringRef)property,kCFAllocatorDefault,0));
        if([value isKindOfClass:NSDictionary.class])visit((NSDictionary*)value);
        IOObjectRelease(device);
    }
    IOObjectRelease(entries);
}
void gpu(Reading& reading){
    double usage=-1;
    devices("IOAccelerator",@"PerformanceStatistics",[&](NSDictionary* values){
        NSNumber* percent=values[@"Device Utilization %"]?:values[@"GPU Activity(%)"];
        if([percent isKindOfClass:NSNumber.class] && percent.doubleValue>=0 && percent.doubleValue<=100)
            usage=std::max(usage,percent.doubleValue);
    });
    if(usage>=0)percent(reading,usage,L"GPU LOAD",L"GPU",L"DEVICE",L"IOKIT");
}
// External sensors may export fresh measurements without a privileged helper.
void cooling(Cooling& values,unsigned mask,Tick utc){
    auto file=mac::path(telemetryPath()+L"cooling.csv");
    struct stat info{};
    if(lstat(file.c_str(),&info) || !S_ISREG(info.st_mode) || info.st_size>65536)return;
    std::ifstream input(file);
    string line;
    for(int i=0;i<65 && std::getline(input,line);++i){
        auto row=columns(line);
        if(row.size()!=4 || row[1].empty())continue;
        auto stamp=parseLaunchTime(fromBytes(row[0]));
        if(!stamp || stamp>utc+60 || stamp+300<utc)continue;
        char* end=nullptr;
        double n=strtod(row[2].c_str(),&end);
        if(end==row[2].c_str() || *end || !std::isfinite(n))continue;
        auto name=fromBytes(row[1]).substr(0,25);
        if(row[3]=="C" && n>=-20 && n<=150)values.temps.push_back({name,int(lround(n)),Sensor::Celsius});
        if(row[3]=="RPM" && n>=0 && n<=50000)values.fans.push_back({name,int(lround(n)),Sensor::RPM});
    }
    values.filter(mask);
}
double latency(){
    if(mac::offline())return -1;
    // Only the same literal destination as the Windows ICMP reading is probed.
    FILE* pipe=popen("/sbin/ping -n -c 1 -W 750 -t 2 1.1.1.1 2>/dev/null","r");
    if(!pipe)return -1;
    char line[512];double value=-1;
    while(fgets(line,sizeof(line),pipe)){
        auto match=strstr(line,"time=");
        double ms=0;
        if(match && sscanf(match,"time=%lf",&ms)==1 && ms>=0 && ms<=750)value=ms;
    }
    pclose(pipe);
    return value;
}
constexpr double GiB=1073741824.;
wstring systemString(const char* key){
    char buffer[256]{};
    size_t size=sizeof(buffer);
    return sysctlbyname(key,buffer,&size,nullptr,0)?L"":mac::wide(buffer);
}
struct NetworkSample {
    AdapterInfo adapter;
    uint64_t rx=0,tx=0;
};
NetworkSample network(){
    NetworkSample result;
    ifaddrs* list=nullptr;
    if(getifaddrs(&list))return result;
    for(auto p=list;p;p=p->ifa_next){
        if(!p->ifa_addr || !(p->ifa_flags&IFF_UP) || p->ifa_flags&IFF_LOOPBACK)continue;
        int family=p->ifa_addr->sa_family;
        if(family==AF_LINK && p->ifa_data){
            auto info=static_cast<if_data*>(p->ifa_data);
            result.rx+=info->ifi_ibytes;
            result.tx+=info->ifi_obytes;
        }
        if(family!=AF_INET || result.adapter.available())continue;
        char ip[INET_ADDRSTRLEN]{};
        auto addr=reinterpret_cast<sockaddr_in*>(p->ifa_addr);
        if(!inet_ntop(AF_INET,&addr->sin_addr,ip,sizeof(ip)))continue;
        result.adapter.localIp=mac::wide(ip);
        result.adapter.name=mac::wide(p->ifa_name);
        result.adapter.id=if_nametoindex(p->ifa_name);
    }
    freeifaddrs(list);
    return result;
}
void battery(Reading& r){
    auto snapshot=IOPSCopyPowerSourcesInfo();
    if(!snapshot)return;
    NSArray* sources=CFBridgingRelease(IOPSCopyPowerSourcesList(snapshot));
    for(id item in sources){
        NSDictionary* source=(__bridge NSDictionary*)IOPSGetPowerSourceDescription(snapshot,(__bridge CFTypeRef)item);
        if(![source[@"Type"] isEqual:@"InternalBattery"])continue;
        double max=[source[@"Max Capacity"] doubleValue];
        if(max>0)percent(r,100*[source[@"Current Capacity"] doubleValue]/max,L"BATTERY",L"BAT",L"POWER",
            [source[@"Is Charging"] boolValue]?L"CHARGING":[source[@"Power Source State"] isEqual:@"AC Power"]?L"AC":L"BATTERY");
        break;
    }
    CFRelease(snapshot);
}
void audio(Reading& r){
    AudioObjectPropertyAddress addr{kAudioHardwarePropertyDefaultOutputDevice,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    AudioDeviceID device=0;
    UInt32 n=sizeof(device);
    if(AudioObjectGetPropertyData(kAudioObjectSystemObject,&addr,0,nullptr,&n,&device))return;
    addr={kAudioDevicePropertyVolumeScalar,kAudioDevicePropertyScopeOutput,kAudioObjectPropertyElementMain};
    Float32 level=0;
    n=sizeof(level);
    if(AudioObjectGetPropertyData(device,&addr,0,nullptr,&n,&level)){
        addr.mElement=1;
        if(AudioObjectGetPropertyData(device,&addr,0,nullptr,&n,&level))return;
    }
    percent(r,level*100,L"VOLUME",L"VOL",L"OUTPUT",L"CORE AUDIO");
}
vector<Reading> volumes(){
    vector<Reading> result;
    struct statfs* mounts=nullptr;
    int count=getmntinfo(&mounts,MNT_NOWAIT);
    for(int i=0;i<count;++i){
        auto& disk=mounts[i];
        auto path=std::string_view(disk.f_mntonname);
        // APFS exposes several helper volumes for the same startup disk.
        if(!(disk.f_flags&MNT_LOCAL) || !disk.f_blocks ||
           (path!="/" && !path.starts_with("/Volumes/")))continue;
        auto label=path=="/"?L"Startup":mac::wide(path.substr(9));
        auto size=double(disk.f_blocks)*disk.f_bsize/GiB;
        auto free=double(disk.f_bavail)*disk.f_bsize/GiB;
        auto& r=result.emplace_back();
        percent(r,100*(1-free/size),L"DISK USED",label.c_str(),L"FREE",decimal(free)+L" GiB");
        r.capacityGiB=size;r.volumeName=r.sideTitle=label;r.sideValue=decimal(free);r.sideUnit=L"GiB";
    }
    return result;
}
}
wstring parseAddress(const std::string& body,bool ipv6){
    if(body.empty() || body.size()>64 || body.find('\0')!=std::string::npos)return {};
    auto text=body.substr(0,body.find_last_not_of(" \r\n\t")+1);
    int family=ipv6?AF_INET6:AF_INET;
    in6_addr addr{};
    char ip[INET6_ADDRSTRLEN]{};
    if(inet_pton(family,text.c_str(),&addr)!=1 || !inet_ntop(family,&addr,ip,sizeof(ip)))return {};
    return mac::wide(ip);
}
struct Sampler::Impl {
    uint64_t total=0,idle=0;
    Tick sampled=0,diskDue=0;
    NetworkSample link;
    vector<Reading> disks;
};
Sampler::Sampler():impl(new Impl){}
Sampler::~Sampler()=default;
Sample Sampler::poll(unsigned mask,const wstring& resolution,bool,bool playing){
    auto& previous=*impl;
    auto now=GetTickCount64();
    Sample sample;
    auto host=mach_host_self();
    if(mask&bit(Cpu)){
        host_cpu_load_info_data_t cpu{};
        mach_msg_type_number_t count=HOST_CPU_LOAD_INFO_COUNT;
        if(host_statistics(host,HOST_CPU_LOAD_INFO,(host_info_t)&cpu,&count)==KERN_SUCCESS){
            uint64_t idle=cpu.cpu_ticks[CPU_STATE_IDLE],total=0;
            for(auto tick:cpu.cpu_ticks)total+=tick;
            if(total>previous.total && previous.total && idle>=previous.idle){
                double usage=1.-double(idle-previous.idle)/(total-previous.total);
                percent(sample[Cpu],usage*100,L"CPU LOAD",L"CPU",L"30s PEAK",L"");
            }
            previous.total=total;previous.idle=idle;
        }
    }
    NSProcessInfo* system=NSProcessInfo.processInfo;
    auto total=double(system.physicalMemory)/GiB;
    if(mask&bit(SystemInfo)){
        auto v=system.operatingSystemVersion;
        auto& info=sample.info;
        info.architecture=systemString("hw.machine");
        info.rows={{L"OS",format(L"macOS %ld.%ld.%ld",long(v.majorVersion),long(v.minorVersion),long(v.patchVersion))},
                   {L"HOST",systemString("hw.model")},{L"RES",resolution},
                   {L"CPU",systemString("machdep.cpu.brand_string")},{L"RAM",decimal(total)+L" GiB"},
                   {L"THR",std::to_wstring(system.activeProcessorCount)},{L"BLD",systemString("kern.osversion")}};
    }
    if((mask&bit(Ram)) && total>0){
        vm_statistics64_data_t vm{};
        mach_msg_type_number_t count=HOST_VM_INFO64_COUNT;
        if(host_statistics64(host,HOST_VM_INFO64,(host_info64_t)&vm,&count)==KERN_SUCCESS){
            // Count active, wired and compressed memory. Reclaimable file
            // cache is excluded so this is an estimate of resident use.
            double used=(double(vm.active_count)+vm.wire_count+vm.compressor_page_count)*vm_kernel_page_size/GiB;
            percent(sample[Ram],100*used/total,L"MEMORY",L"RAM",L"USED",decimal(used)+L" / "+decimal(total)+L" GiB");
            auto& r=sample[Ram];r.sideTitle=L"RAM USED";r.sideValue=decimal(used);r.sideUnit=L"GiB";r.capacityGiB=total;
        }
    }
    mach_port_deallocate(mach_task_self(),host);
    if(mask&bit(Disk)){
        if(now>=previous.diskDue){previous.disks=volumes();previous.diskDue=now+30000;}
        sample.drives=previous.disks;
        if(!sample.drives.empty())sample[Disk]=sample.drives.front();
    }
    if(mask&(bit(Adapter)|bit(Rx)|bit(Tx))){
        auto current=network();
        if(mask&bit(Adapter))sample.adapter=current.adapter;
        double elapsed=(now-previous.sampled)/1000.;
        if(previous.sampled && elapsed>0 && elapsed<5){
            if(current.rx>=previous.link.rx)traffic(sample[Rx],(current.rx-previous.link.rx)/elapsed,true);
            if(current.tx>=previous.link.tx)traffic(sample[Tx],(current.tx-previous.link.tx)/elapsed,false);
        }
        previous.link=current;
        previous.sampled=now;
    }
    if(playing)sample.song=nowPlaying();
    if(mask&bit(Gpu))gpu(sample[Gpu]);
    if(mask&(bit(Temperatures)|bit(Fans)))cooling(sample.cooling,mask,utcSeconds());
    if(mask&bit(Battery))battery(sample[Battery]);
    if(mask&bit(Audio))audio(sample[Audio]);
    if(mask&bit(Processes)){
        int count=proc_listallpids(nullptr,0);
        if(count>0){
            auto& r=sample[Processes];
            r.title=r.sideTitle=L"PROCESSES";r.shortName=L"PROC";r.value=count;
            r.digits=r.sideValue=std::to_wstring(count);r.detail=L"SYSTEM";r.note=L"macOS";
        }
    }
    if(mask&bit(Idle)){
        auto& r=sample[Idle];
        auto sec=unsigned(CGEventSourceSecondsSinceLastEventType(kCGEventSourceStateCombinedSessionState,kCGAnyInputEventType));
        r.value=sec;r.digits=r.sideValue=std::to_wstring(sec<60?sec:sec<3600?sec/60:sec/3600);
        r.unit=r.sideUnit=sec<60?L"s":sec<3600?L"min":L"h";
        r.title=r.sideTitle=L"IDLE TIME";r.shortName=L"IDLE";r.detail=L"SESSION";r.note=L"NO INPUT";
    }
    return sample;
}

struct LocalReader::Impl {
    std::array<Tick,EndMetric> due{};
    EnergyMeter energy;
    vector<double> pingHistory,reads,writes;
    Tick diskAt=0,readCount=0,writeCount=0;
    void disk(Instrument& v){
        Tick now=GetTickCount64(),rd=0,wr=0;
        devices("IOBlockStorageDriver",@"Statistics",[&](NSDictionary* stats){
            rd+=[stats[@"Bytes (Read)"] unsignedLongLongValue];
            wr+=[stats[@"Bytes (Write)"] unsignedLongLongValue];
        });
        if(!rd && !wr)return;
        if(diskAt && now>diskAt && now-diskAt<10000 && rd>=readCount && wr>=writeCount){
            double factor=1000./((now-diskAt)*1048576.);
            double r=(rd-readCount)*factor,w=(wr-writeCount)*factor;
            reads.push_back(r);writes.push_back(w);
            if(reads.size()>32){reads.erase(reads.begin());writes.erase(writes.begin());}
            v.kind=Instrument::Chart;v.headline=format(L"%.1f",r+w);v.unit=L"MiB/s";
            v.trace=reads;v.second=writes;v.caption=L"READ / WRITE";v.legend=L"I/O";
            v.add(L"READ",format(L"%.2f",r),L"MiB/s");v.add(L"WRITE",format(L"%.2f",w),L"MiB/s");
        }
        diskAt=now;readCount=rd;writeCount=wr;
    }
    Tick lastProcesses=0;
    struct Usage {uint64_t start,cpu;};
    std::map<int,Usage> previous;

    // Sample only processes macOS already allows us to inspect. Match both
    // PID and launch time so a reused PID never inherits a CPU delta.
    void topProcesses(Instrument& card){
        vector<pid_t> pids(std::clamp(proc_listallpids(nullptr,0)+64,64,32768));
        int count=proc_listallpids(pids.data(),int(pids.size()*sizeof(pid_t)));
        auto now=GetTickCount64();
        mach_timebase_info_data_t timebase{};
        mach_timebase_info(&timebase);
        double ms=std::max<Tick>(1,now-lastProcesses)*NSProcessInfo.processInfo.activeProcessorCount;
        struct Row {wstring name;double cpu,memory;};
        vector<Row> rows;
        std::map<int,Usage> next;
        for(int i=0;i<count && i<int(pids.size());++i){
            proc_taskallinfo info{};
            auto pid=pids[i];
            if(pid<=0 || proc_pidinfo(pid,PROC_PIDTASKALLINFO,0,&info,sizeof(info))!=sizeof(info))continue;
            auto& task=info.ptinfo;
            auto& process=info.pbsd;
            auto& usage=next[pid];
            usage={process.pbi_start_tvsec*1000000+process.pbi_start_tvusec,task.pti_total_user+task.pti_total_system};
            double cpu=-1;
            auto last=previous.find(pid);
            if(last!=previous.end() && last->second.start==usage.start && last->second.cpu<=usage.cpu){
                double ns=(usage.cpu-last->second.cpu)*double(timebase.numer)/timebase.denom;
                cpu=std::min(100.,ns/(10000*ms));
            }
            rows.push_back({mac::wide(process.pbi_name[0]?process.pbi_name:process.pbi_comm),cpu,task.pti_resident_size/1048576.});
        }
        previous.swap(next);lastProcesses=now;
        card.kind=Instrument::Table;card.caption=L"CPU / RAM";
        for(bool memory:{false,true}){
            std::sort(rows.begin(),rows.end(),[memory](const Row& a,const Row& b){
                return memory?a.memory>b.memory:a.cpu>b.cpu;
            });
            for(size_t i=0;i<std::min<size_t>(3,rows.size());++i){
                auto& row=rows[i];
                if(!memory && row.cpu<0)continue;
                auto& contact=card.points.emplace_back();
                contact.name=row.name;
                contact.subtitle=memory?format(L"%.0f MiB",row.memory):format(L"%.1f%%",row.cpu);
                if(row.cpu>=0)contact.fields.push_back({L"CPU",format(L"%.1f",row.cpu),L"%"});
                contact.fields.push_back({L"RAM",format(L"%.0f",row.memory),L"MiB"});
            }
        }
    }
};
LocalReader::LocalReader():impl(new Impl){}
LocalReader::~LocalReader()=default;
Series LocalReader::read(const Config& c,Tick utc,Metric selected,const ReadingSet* demand){
    @autoreleasepool {
        Series out;
        auto due=[&](Metric id){
            if(!c.on(id) || utc<impl->due[id])return false;
            if(demand && (id==Ups || id==Latency || id==LocalAI) && !(*demand)[id])return false;
            impl->due[id]=utc+channel(id).seconds;
            return true;
        };
        if(due(Spectrum))readSpectrum(out[Spectrum],selected==Spectrum);
        if(due(DiskIO))impl->disk(out[DiskIO]);
        if(due(Latency))recordPing(out[Latency],impl->pingHistory,latency());
        if(due(TopApps))impl->topProcesses(out[TopApps]);
        for(auto [feed,file]:{std::pair{Health,L"health.csv"},{LocalAI,L"ai.csv"},{Ups,L"ups.csv"}}){
            if(!due(feed))continue;
            if(feed==Ups && !mac::offline())readUps(out[Ups]);
            if(feed==LocalAI)inference(out[LocalAI],utc);
            auto local=parseTelemetry(telemetryPath()+file,feed,c,utc);
            if(local.count(feed))out[feed]=std::move(local[feed]);
        }
        if(due(Connectivity)){
            auto adapter=network().adapter;
            auto& card=out[Connectivity];
            card.headline=adapter.available()?L"CONNECTED":L"OFFLINE";
            card.caption=adapter.name;
            card.stamp=utc;
        }
        if(due(BatteryLife)){
            double left=IOPSGetTimeRemainingEstimate();
            if(left>0 && std::isfinite(left)){
                auto& card=out[BatteryLife];
                card.headline=remaining(utc+Tick(left),utc);card.caption=L"BATTERY";card.stamp=utc;
            }
        }
        // User-provided sensors remain opt-in and never require a privileged helper.
        bool metering=c.on(PcPower)||c.on(EnergyUse);
        if(utc>=impl->due[Vram] && (metering||c.on(CpuWatts)||c.on(GpuWatts)||c.on(Vram))){
            impl->due[Vram]=utc+2;
            auto local=parseTelemetry(telemetryPath()+L"power.csv",Vram,c,utc);
            auto watts=[&](Metric metric)->double{
                if(!local.count(metric))return NAN;
                for(auto& field:local[metric].fields)if(field.title==L"watts"){
                    wchar_t* end=nullptr;
                    double value=wcstod(field.value.c_str(),&end);
                    if(end!=field.value.c_str() && !*end)return value;
                }
                return NAN;
            };
            if(metering){
                if(impl->energy.path.empty())impl->energy.load(settingsPath(false)+L".energy.json");
                impl->energy.update(out,c,utc,watts(CpuWatts),watts(GpuWatts));
            }
            for(auto& [metric,card]:local)if(c.on(metric))out[metric]=std::move(card);
        }
        return out;
    }
}
}
