#include "instruments.hpp"
#include <tlhelp32.h>
#include <psapi.h>
#include <wbemidl.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ks.h>
#include <ksmedia.h>
#include <dxgi.h>
#include <netlistmgr.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <winhttp.h>
#include <picojson.h>
#include <complex>
#include <numeric>
#include <sstream>
namespace hud {
namespace {
template<typename T>struct Ref {
    T* p=nullptr;
    ~Ref(){if(p)p->Release();}
    T* operator->()const{return p;}
};
struct Apartment {
    HRESULT status=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~Apartment(){if(SUCCEEDED(status))CoUninitialize();}
};
struct Bstr {
    BSTR b;
    explicit Bstr(const wchar_t* s):b(SysAllocString(s)){}
    ~Bstr(){SysFreeString(b);}
};
wstring property(IWbemClassObject* obj,const wchar_t* key){
    VARIANT v{};wstring result;
    if(SUCCEEDED(obj->Get(key,0,&v,nullptr,nullptr)) && v.vt!=VT_NULL && v.vt!=VT_EMPTY &&
        SUCCEEDED(VariantChangeTypeEx(&v,&v,LOCALE_INVARIANT,0,VT_BSTR)) && v.bstrVal)result=v.bstrVal;
    VariantClear(&v);return result;
}
double value(IWbemClassObject* obj,const wchar_t* key){
    auto s=property(obj,key);wchar_t* end;
    double d=wcstod(s.c_str(),&end);
    return end!=s.c_str()&& !*end && std::isfinite(d)?d:NAN;
}
template<class Fn>void query(const wchar_t* ns,const wchar_t* request,Fn fn){
    Ref<IWbemLocator> locator;Ref<IWbemServices> srv;Ref<IEnumWbemClassObject> rows;
    Bstr space(ns),wql(L"WQL"),sql(request);
    if(FAILED(CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&locator.p))) ||
       FAILED(locator->ConnectServer(space.b,nullptr,nullptr,nullptr,WBEM_FLAG_CONNECT_USE_MAX_WAIT,nullptr,nullptr,&srv.p)) ||
       FAILED(CoSetProxyBlanket(srv.p,RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,RPC_C_AUTHN_LEVEL_CALL,
                                RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE)) ||
       FAILED(srv->ExecQuery(wql.b,sql.b,WBEM_FLAG_RETURN_IMMEDIATELY|WBEM_FLAG_FORWARD_ONLY,nullptr,&rows.p)))return;
    for(int i=0;i<96;i++){
        Ref<IWbemClassObject> row;ULONG count=0;
        if(rows->Next(500,1,&row.p,&count)!=S_OK || !count)break;
        fn(row.p);
    }
}
void health(Instrument& v){
    constexpr auto ns=L"ROOT\\Microsoft\\Windows\\Storage";
    std::map<wstring,double> wear;
    query(ns,L"SELECT DeviceId,Wear FROM MSFT_StorageReliabilityCounter",[&](auto* disk){
        double used=value(disk,L"Wear");
        if(used>=0 && used<=100)wear[property(disk,L"DeviceId")]=used;
    });
    query(ns,L"SELECT DeviceId,FriendlyName,HealthStatus,MediaType,Size FROM MSFT_PhysicalDisk",[&](auto* disk){
        auto id=property(disk,L"DeviceId");
        auto health=value(disk,L"HealthStatus");if(!(health>=0&&health<=2))return;
        Contact pt;pt.name=L"DISK "+id;
        pt.subtitle=health==0?L"HEALTHY":health==1?L"WARNING":L"UNHEALTHY";
        if(health!=0){v.warning=true;v.event=pt.name+L" "+pt.subtitle;}
        pt.fields.push_back({L"MODEL",property(disk,L"FriendlyName"),{}});
        auto type=value(disk,L"MediaType");
        if(type==4 || type==3)pt.fields.push_back({L"TYPE",type==4?L"SSD":L"HDD",{}});
        if(wear.count(id))pt.fields.push_back({L"LIFE EST.",format(L"%.0f",100-wear[id]),L"%"});
        auto bytes=value(disk,L"Size");
        if(bytes>0)pt.fields.push_back({L"CAPACITY",format(L"%.0f",bytes/1073741824.),L"GiB"});
        v.points.push_back(pt);
    });
    if(!v.points.empty()){v.kind=Instrument::Table;v.caption=L"WINDOWS";v.legend=L"DISK";}
}
void battery(Instrument& v){
    std::map<wstring,double> design;
    query(L"ROOT\\WMI",L"SELECT InstanceName,DesignedCapacity FROM BatteryStaticData",[&](auto* row){
        design[property(row,L"InstanceName")]=value(row,L"DesignedCapacity");
    });
    double full=0,rated=0;
    query(L"ROOT\\WMI",L"SELECT InstanceName,FullChargedCapacity FROM BatteryFullChargedCapacity",[&](auto* row){
        double a=value(row,L"FullChargedCapacity"),b=design[property(row,L"InstanceName")];
        if(a>0 && a<1e7 && b>0 && b<1e7){full+=a;rated+=b;}
    });
    if(!rated)return;
    v.headline=format(L"%.1f",100*full/rated);v.unit=L"%";v.caption=L"FULL / DESIGN";
    v.add(L"FULL",format(L"%.0f",full),L"mWh");v.add(L"DESIGN",format(L"%.0f",rated),L"mWh");
}
void ups(Instrument& v){
    query(L"ROOT\\CIMV2",L"SELECT * FROM Win32_UninterruptiblePowerSupply",[&](auto* obj){
        v.headline=property(obj,L"Name");v.caption=L"UPS";
        double time=value(obj,L"EstimatedRunTime"),charge=value(obj,L"EstimatedChargeRemaining");
        if(time>=0&&time<71582788)v.add(L"RUNTIME",format(L"%.0f",time),L"min");
        if(charge>=0 && charge<=100)v.add(L"CHARGE",format(L"%.0f",charge),L"%");
    });
}
struct GPU {
    HMODULE module=nullptr;
    void* device=nullptr;
    struct Memory {uint64_t total,free,used;};
    int (*memory)(void*,Memory*)=nullptr;
    int (*power)(void*,unsigned*)=nullptr;
    int (*shutdown)()=nullptr;
    template<class T>T function(const char* name){
        auto p=GetProcAddress(module,name);T fn=nullptr;
        static_assert(sizeof(fn)==sizeof(p));memcpy(&fn,&p,sizeof(fn));return fn;
    }
    bool tried=false;
    void start(){
        if(tried)return;
        tried=true;module=LoadLibraryExW(L"nvml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module)return;
        auto init=function<int(*)()>("nvmlInit_v2");
        auto end=function<int(*)()>("nvmlShutdown");
        auto handle=function<int(*)(unsigned,void**)>("nvmlDeviceGetHandleByIndex_v2");
        if(!init||!end||!handle||init())return;
        shutdown=end;
        if(handle(0,&device)){device=nullptr;return;}
        memory=function<decltype(memory)>("nvmlDeviceGetMemoryInfo");
        power=function<decltype(power)>("nvmlDeviceGetPowerUsage");
    }
    ~GPU(){if(shutdown)shutdown();if(module)FreeLibrary(module);}
};
struct Counters {
    PDH_HQUERY q=nullptr;
    PDH_HCOUNTER read=nullptr,write=nullptr,video=nullptr;
    double size=0;
    ~Counters(){if(q)PdhCloseQuery(q);}
    void collect(){
        if(!q){
            if(PdhOpenQueryW(nullptr,0,&q))return;
            PdhAddEnglishCounterW(q,L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec",0,&read);
            PdhAddEnglishCounterW(q,L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec",0,&write);
            PdhAddEnglishCounterW(q,L"\\GPU Adapter Memory(*)\\Dedicated Usage",0,&video);
            Ref<IDXGIFactory1> factory;
            if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory.p)))){
                for(unsigned i=0;i<16;i++){
                    Ref<IDXGIAdapter1> adapter;
                    if(FAILED(factory->EnumAdapters1(i,&adapter.p)))break;
                    DXGI_ADAPTER_DESC1 d{};
                    if(SUCCEEDED(adapter->GetDesc1(&d)) && !(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))size+=d.DedicatedVideoMemory;
                }
            }
        }
        PdhCollectQueryData(q);
    }
    double usage(){
        DWORD bytes=0,count=0;
        if(!video || DWORD(PdhGetFormattedCounterArrayW(video,PDH_FMT_DOUBLE,&bytes,&count,nullptr))!=PDH_MORE_DATA || !bytes || bytes>1048576)return NAN;
        vector<BYTE> data(bytes);
        auto* items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(data.data());
        if(PdhGetFormattedCounterArrayW(video,PDH_FMT_DOUBLE,&bytes,&count,items))return NAN;
        double sum=0;bool valid=false;
        for(unsigned i=0;i<count;++i)if(items[i].FmtValue.CStatus<=1){sum+=items[i].FmtValue.doubleValue;valid=true;}
        return valid?sum:NAN;
    }
    double rate(PDH_HCOUNTER h){
        PDH_FMT_COUNTERVALUE v{};
        return h && !PdhGetFormattedCounterValue(h,PDH_FMT_DOUBLE,nullptr,&v) && v.CStatus<=1?v.doubleValue/1048576.:NAN;
    }
};
void powers(double& cpu,double& gpu){
    for(auto ns:{L"ROOT\\LibreHardwareMonitor",L"ROOT\\OpenHardwareMonitor"}){
        query(ns,L"SELECT Name,Identifier,Value FROM Sensor WHERE SensorType='Power'",[&](auto* row){
            auto name=property(row,L"Name"),id=property(row,L"Identifier");
            for(auto& ch:name)ch=towupper(ch);
            double watts=value(row,L"Value");if(!(watts>=0&&watts<=5000))return;
            if(id.find(L"cpu")!=wstring::npos && name.find(L"PACKAGE")!=wstring::npos)cpu=watts;
            if(id.find(L"gpu")!=wstring::npos && !(gpu>=0) && (name.find(L"PACKAGE")!=wstring::npos ||
               name.find(L"TOTAL")!=wstring::npos || name==L"GPU POWER"))gpu=watts;
        });
        if(cpu>=0 && gpu>=0)break;
    }
}
struct ProcessTime {Tick start,use;};
Tick fileTick(FILETIME t){return (Tick(t.dwHighDateTime)<<32)+t.dwLowDateTime;}
struct ProcessesReader {
    std::map<DWORD,ProcessTime> previous;
    Tick last=0;
    void poll(Instrument& v){
        auto snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        if(snapshot==INVALID_HANDLE_VALUE)return;
        PROCESSENTRY32W item{};item.dwSize=sizeof(item);
        std::map<DWORD,ProcessTime> next;
        auto now=GetTickCount64();
        double units=100.*std::max<Tick>(now-last,1)*std::max<DWORD>(1,GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
        struct Stat{wstring name;double cpu,mb;};
        vector<Stat> rows;
        if(Process32FirstW(snapshot,&item))do{
            auto h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_VM_READ,FALSE,item.th32ProcessID);
            if(!h)continue;
            PROCESS_MEMORY_COUNTERS memory{};FILETIME start,end,kernel,user;
            if(GetProcessTimes(h,&start,&end,&kernel,&user) && GetProcessMemoryInfo(h,&memory,sizeof(memory))){
                auto& cur=next[item.th32ProcessID];cur={fileTick(start),fileTick(kernel)+fileTick(user)};
                auto prev=previous[item.th32ProcessID];double cpu=-1;
                if(prev.start==cur.start && cur.use>=prev.use)cpu=std::min(100.,(cur.use-prev.use)/units);
                rows.push_back({item.szExeFile,cpu,memory.WorkingSetSize/1048576.});
            }
            CloseHandle(h);
        }while(Process32NextW(snapshot,&item));
        CloseHandle(snapshot);previous=std::move(next);last=now;
        for(bool ram:{false,true}){
            std::sort(rows.begin(),rows.end(),[&](auto& a,auto& b){return ram?a.mb>b.mb:a.cpu>b.cpu;});
            for(size_t i=0;i<std::min<size_t>(3,rows.size());++i){
                auto& row=rows[i];if(!ram&&row.cpu<0)continue;
                Contact pt;pt.name=row.name;pt.subtitle=ram?format(L"%.0f MiB",row.mb):format(L"%.1f%%",row.cpu);
                if(row.cpu>=0)pt.fields.push_back({L"CPU",format(L"%.1f",row.cpu),L"%"});
                pt.fields.push_back({L"RAM",format(L"%.0f",row.mb),L"MiB"});v.points.push_back(pt);
            }
        }
        if(!v.points.empty()){v.kind=Instrument::Table;v.caption=L"CPU / RAM";}
    }
};

constexpr unsigned samples=2048;
using Complex=std::complex<double>;
void spectrum(Instrument& v){
    Ref<IMMDeviceEnumerator> devices;Ref<IMMDevice> endpoint;Ref<IAudioClient> audio;Ref<IAudioCaptureClient> loop;
    struct Format {WAVEFORMATEX* p=nullptr;~Format(){CoTaskMemFree(p);}} format;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices.p))) ||
       FAILED(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,&endpoint.p)) ||
       FAILED(endpoint->Activate(__uuidof(IAudioClient),CLSCTX_INPROC_SERVER,nullptr,reinterpret_cast<void**>(&audio.p))) ||
       FAILED(audio->GetMixFormat(&format.p)))return;
    auto f=format.p;
    bool fp=f->wFormatTag==WAVE_FORMAT_IEEE_FLOAT;
    if(f->wFormatTag==WAVE_FORMAT_EXTENSIBLE && f->cbSize>=22)
        fp=reinterpret_cast<WAVEFORMATEXTENSIBLE*>(f)->SubFormat.Data1==WAVE_FORMAT_IEEE_FLOAT;
    if(!f->nChannels || (fp?f->wBitsPerSample!=32:f->wBitsPerSample!=16) ||
       f->nBlockAlign!=f->nChannels*f->wBitsPerSample/8 || f->nSamplesPerSec<16000)return;
    if(FAILED(audio->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK,1200000,0,f,nullptr)) ||
       FAILED(audio->GetService(IID_PPV_ARGS(&loop.p)))||FAILED(audio->Start()))return;
    std::array<Complex,samples> fft{};unsigned n=0;
    for(int i=0;i<9 && n<samples;i++){
        Sleep(10);UINT32 frames=0;BYTE* data=nullptr;DWORD flags=0;
        if(loop->GetBuffer(&data,&frames,&flags,nullptr,nullptr)!=S_OK)continue;
        for(UINT32 j=0;j<frames && n<samples;++j){
            double mean=0;
            if(data && !(flags&AUDCLNT_BUFFERFLAGS_SILENT)){
                for(int k=0;k<f->nChannels;k++){
                    auto index=j*f->nChannels+k;
                    mean+=fp?reinterpret_cast<float*>(data)[index]:reinterpret_cast<short*>(data)[index]/32768.;
                }
                mean/=f->nChannels;
            }
            fft[n]=.5*(1-cos(360*deg*n/(samples-1)))*mean;++n;
        }
        loop->ReleaseBuffer(frames);
    }
    audio->Stop();
    for(unsigned i=1,j=0;i<samples;++i){
        unsigned bit=samples>>1;
        for(;j&bit;bit>>=1)j^=bit;
        j^=bit;if(i<j)std::swap(fft[i],fft[j]);
    }
    for(unsigned len=2;len<=samples;len*=2){
        Complex step=std::polar(1.,-360*deg/len);
        for(unsigned i=0;i<samples;i+=len){
            Complex w=1.;
            for(unsigned j=0;j<len/2;j++){
                auto a=fft[i+j],b=w*fft[i+j+len/2];
                fft[i+j]=a+b;fft[i+j+len/2]=a-b;w*=step;
            }
        }
    }
    v.kind=Instrument::Equalizer;v.trace.assign(28,0);v.caption=L"LOOPBACK";v.legend=L"FFT 2048";
    double peak=0,hz=0;
    for(unsigned j=1;j<samples/2;j++){
        double freq=double(j)*f->nSamplesPerSec/samples,amp=abs(fft[j])*4/samples;
        if(freq<30 || freq>16000 || !(amp>1e-6))continue;
        auto k=std::clamp(int(log(freq/30)/log(16000./30)*28),0,27);
        v.trace[k]=std::max(v.trace[k],std::clamp(1.+20*log10(amp)/75,0.,1.));
        if(amp>peak){peak=amp;hz=freq;}
    }
    if(peak>1e-5){
        v.headline=hud::format(L"%.0f",hz);v.unit=L"Hz";v.add(L"PEAK",hud::format(L"%.1f",20*log10(peak)),L"dBFS");
    }else v.headline=L"IDLE";
}
string localRequest(int port,const wchar_t* path){
    // Local inference APIs are loopback-only. No proxy, redirects or authentication.
    struct Http {HINTERNET h;~Http(){if(h)WinHttpCloseHandle(h);}};
    Http session{WinHttpOpen(L"norad-at-home",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,0)};
    if(!session.h)return {};
    WinHttpSetTimeouts(session.h,250,350,350,500);
    Http conn{WinHttpConnect(session.h,L"127.0.0.1",INTERNET_PORT(port),0)};
    if(!conn.h)return {};
    Http req{WinHttpOpenRequest(conn.h,L"GET",path,nullptr,nullptr,nullptr,0)};
    DWORD off=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    if(!req.h || !WinHttpSetOption(req.h,WINHTTP_OPTION_DISABLE_FEATURE,&off,sizeof(off)) ||
       !WinHttpSendRequest(req.h,nullptr,0,nullptr,0,0,0)||!WinHttpReceiveResponse(req.h,nullptr))return {};
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&size,nullptr) || status!=200)return {};
    string result;char buffer[4096];DWORD n=0;
    while(WinHttpReadData(req.h,buffer,sizeof(buffer),&n)){
        if(!n){
            recordReceipt(L"local",path,result.size());
            return result;
        }
        if(result.size()+n>131072)return {};
        result.append(buffer,n);
    }
    return {};
}
void inference(Instrument& v,Tick utc){
    using J=picojson::value;
    auto get=[](const J& a,const char* key)->const J&{static const J empty;return a.is<picojson::object>()?a.get(key):empty;};
    J ollama,comfy;
    if(picojson::parse(ollama,localRequest(11434,L"/api/ps")).empty()){
        auto& models=get(ollama,"models");
        if(models.is<picojson::array>() && !models.get<picojson::array>().empty()){
            auto& model=models.get<picojson::array>().front();
            auto& name=get(model,"name");auto& bytes=get(model,"size_vram");
            if(name.is<string>()){v.headline=fromBytes(name.get<string>());v.caption=L"OLLAMA";}
            if(bytes.is<double>())v.add(L"VRAM",format(L"%.1f",bytes.get<double>()/1073741824.),L"GiB");
        }
    }
    if(picojson::parse(comfy,localRequest(8188,L"/prompt")).empty()){
        auto& n=get(get(comfy,"exec_info"),"queue_remaining");
        if(n.is<double>()){
            if(v.headline.empty()){v.headline=L"ComfyUI";v.caption=L"QUEUE";}
            v.add(L"COMFYUI",format(L"%.0f",n.get<double>()));
            if(n.get<double>()>0){v.event=L"COMFYUI";v.alertUntil=utc+15;}
        }
    }
    std::istringstream metrics(localRequest(8080,L"/metrics"));
    string line;
    while(std::getline(metrics,line))if(line.rfind("llamacpp:predicted_tokens_seconds ",0)==0){
        double rate=0;if(sscanf(line.c_str(),"llamacpp:predicted_tokens_seconds %lf",&rate)!=1||!(rate>0))continue;
        v.add(L"LLAMA.CPP",format(L"%.1f",rate),L"t/s");if(v.headline.empty())v.headline=L"llama.cpp";
    }
}
struct Link {
    int online=-1;
    Tick since=0,lastGap=0;
    vector<double> history;
    void poll(Instrument& v,Tick utc){
        Ref<INetworkListManager> mgr;
        VARIANT_BOOL connected=VARIANT_FALSE;
        if(FAILED(CoCreateInstance(CLSID_NetworkListManager,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&mgr.p))) ||
           FAILED(mgr->IsConnectedToInternet(&connected)))return;
        bool ok=connected!=VARIANT_FALSE;
        if(online!=int(ok)){
            if(online==0 && utc>since)lastGap=utc-since;
            if(online!=-1 || !ok){v.event=ok?L"RESTORED":L"OFFLINE";v.alertUntil=utc+20;}
            since=utc;online=ok;
        }
        v.headline=ok?L"ONLINE":L"OFFLINE";v.warning=!ok;v.caption=L"WINDOWS NLM";
        v.legend=remaining(utc,since);
        if(lastGap)v.add(L"LAST GAP",remaining(lastGap,0));
    }
    void ping(Instrument& v){
        auto h=IcmpCreateFile();if(h==INVALID_HANDLE_VALUE)return;
        char payload[]="HUD";alignas(ICMP_ECHO_REPLY) BYTE buffer[sizeof(ICMP_ECHO_REPLY)+64]{};
        DWORD n=IcmpSendEcho(h,0x01010101,payload,sizeof(payload),nullptr,buffer,sizeof(buffer),750);
        IcmpCloseHandle(h);
        auto reply=reinterpret_cast<ICMP_ECHO_REPLY*>(buffer);
        double ms=n && reply->Status==IP_SUCCESS?double(reply->RoundTripTime):-1.;
        history.push_back(ms);if(history.size()>30)history.erase(history.begin());
        int lost=0,diffs=0;double jitter=0,prev=-1;
        for(auto x:history){
            if(x<0){lost++;continue;}
            if(prev>=0){jitter+=std::abs(x-prev);diffs++;}
            prev=x;v.trace.push_back(x);
        }
        v.kind=Instrument::Chart;v.headline=ms<0?L"TIMEOUT":format(L"%.0f",ms);v.unit=ms<0?L"":L"ms";
        v.caption=L"1.1.1.1";v.legend=L"ICMP";
        if(diffs)v.add(L"JITTER",format(L"%.1f",jitter/diffs),L"ms");
        v.add(L"LOSS",format(L"%.1f",100.*lost/history.size()),L"%");v.add(L"PROBES",std::to_wstring(history.size()));
    }
};
} // namespace
struct LocalReader::Impl {
    GPU nv;
    Counters pdh;
    ProcessesReader apps;
    Link link;
    std::array<Tick,EndMetric> due{};
    std::map<Metric,vector<double>> history;
    EnergyMeter meter;
    double board=NAN;
    Tick nextPower=0;
    double cpu=NAN,gpu=NAN;
    vector<double> append(Metric id,double n){
        auto& seq=history[id];seq.push_back(n);if(seq.size()>32)seq.erase(seq.begin());return seq;
    }
    void sample(Series& out,const Config& c,Tick utc){
        if(c.on(Connectivity))link.poll(out[Connectivity],utc);
        if(c.on(Vram)||c.on(GpuWatts))nv.start();
        if(c.on(DiskIO)||c.on(Vram))pdh.collect();
        if(c.on(DiskIO)){
            auto& v=out[DiskIO];double rd=pdh.rate(pdh.read),wr=pdh.rate(pdh.write);
            if(rd>=0 && wr>=0){
                v.kind=Instrument::Chart;v.headline=format(L"%.1f",rd+wr);v.unit=L"MiB/s";
                v.trace=append(DiskIO,rd);v.second=append(Count,wr);v.caption=L"READ / WRITE";v.legend=L"I/O";
                v.add(L"READ",format(L"%.2f",rd),L"MiB/s");v.add(L"WRITE",format(L"%.2f",wr),L"MiB/s");
            }
        }
        if(c.on(Vram)){
            auto& v=out[Vram];GPU::Memory data{};
            bool native=nv.device && nv.memory && !nv.memory(nv.device,&data);
            double total=native?data.total:pdh.size,used=native?data.used:pdh.usage();
            if(total>0 && used>=0 && used<=total){
                double pct=100*used/total;
                v.headline=format(L"%.1f",pct);v.unit=L"%";v.kind=Instrument::Chart;v.trace=append(Vram,pct);
                v.caption=native?L"NVML":L"DXGI / PDH";v.legend=L"VRAM";
                v.add(L"USED",format(L"%.2f",used/1073741824.),L"GiB");
                v.add(L"TOTAL",format(L"%.2f",total/1073741824.),L"GiB");
            }
        }
        unsigned mw=0;
        bool nvPower=c.on(GpuWatts)&&nv.device&&nv.power&&!nv.power(nv.device,&mw);
        if((c.on(CpuWatts)||(c.on(GpuWatts)&&!nvPower)) && utc>=nextPower){
            cpu=gpu=NAN;powers(cpu,gpu);nextPower=utc+(cpu>=0||gpu>=0?6:90);
        }
        board=nvPower?mw*.001:gpu;
        for(auto id:{CpuWatts,GpuWatts})if(c.on(id)){
            auto& v=out[id];auto watts=id==CpuWatts?cpu:board;
            if(!(watts>=0))continue;
            v.kind=Instrument::Chart;v.headline=format(L"%.1f",watts);v.unit=L"W";
            v.trace=append(id,watts);v.caption=id==CpuWatts?L"PACKAGE":nvPower?L"NVML":L"WMI";
            v.add(L"PEAK",format(L"%.1f",*std::max_element(v.trace.begin(),v.trace.end())),L"W");
        }
    }
};
LocalReader::LocalReader():impl(new Impl){}
LocalReader::~LocalReader()=default;
Series LocalReader::read(const Config& c,Tick utc,Metric selected,const ReadingSet* demand){
    Apartment apartment;
    auto& a=*impl;Series out;
    auto due=[&](Metric id){
        if(!c.on(id)){a.due[id]=0;return false;}
        if(demand && (id==Latency || id==Ups) && !(*demand)[id])return false;
        if(utc<a.due[id])return false;
        a.due[id]=utc+channel(id).seconds;return true;
    };
    bool power=c.on(PcPower)||c.on(EnergyUse);
    Config sensors=c;
    if(power){
        sensors.enabled.set(CpuWatts);sensors.enabled.set(GpuWatts);
    }
    auto file=[&](Metric id,const wchar_t* name){
        auto rows=parseTelemetry(telemetryPath()+name,id,sensors,utc);
        for(auto& row:rows)if(sensors.on(row.first))out[row.first]=std::move(row.second);
    };
    if((power||c.on(Connectivity)||c.on(CpuWatts)||c.on(GpuWatts)||c.on(DiskIO)||c.on(Vram)) && utc>=a.due[Vram]){
        a.due[Vram]=utc+2;a.sample(out,sensors,utc);
        if(sensors.on(CpuWatts)||sensors.on(GpuWatts)||c.on(Vram))file(Vram,L"power.csv");
        if(power){
            if(a.meter.path.empty()){
                auto path=settingsPath(true);
                if(!path.empty())a.meter.load(path.substr(0,path.size()-5)+L".energy.json");
            }
            auto watts=[&](Metric id,double native){
                if(!sensors.on(id))return double(NAN);
                for(auto& field:out[id].fields)if(field.title==L"watts"){
                    wchar_t* end=nullptr;
                    auto n=wcstod(field.value.c_str(),&end);
                    if(end!=field.value.c_str() && !*end)return n;
                }
                return native;
            };
            a.meter.update(out,c,utc,watts(CpuWatts,a.cpu),watts(GpuWatts,a.board));
        }
        if(!c.on(CpuWatts))out.erase(CpuWatts);
        if(!c.on(GpuWatts))out.erase(GpuWatts);
    }
    if(due(Health)){health(out[Health]);file(Health,L"health.csv");}
    if(due(BatteryLife))battery(out[BatteryLife]);
    if(due(TopApps))a.apps.poll(out[TopApps]);
    if(due(Ups)){ups(out[Ups]);readUps(out[Ups]);file(Ups,L"ups.csv");}
    if(due(Latency))a.link.ping(out[Latency]);
    if(due(LocalAI)){inference(out[LocalAI],utc);file(LocalAI,L"ai.csv");}
    if(due(Spectrum)){
        if(selected==Spectrum)spectrum(out[Spectrum]);
        else{auto& v=out[Spectrum];v.headline=L"WASAPI";v.caption=L"FFT 2048";}
    }
    return out;
}
} // namespace hud
