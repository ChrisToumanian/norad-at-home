#include "instruments.hpp"
#include <picojson.h>
#ifdef __APPLE__
#include <arpa/inet.h>
#else
#include <ws2tcpip.h>
#endif

namespace hud {
bool validPlug(const wstring& ip){
#ifdef __APPLE__
    in_addr addr{};
    auto input=mac::utf8(ip);
    if(inet_pton(AF_INET,input.c_str(),&addr)!=1)return false;
    auto a=ntohl(addr.s_addr);
    char output[INET_ADDRSTRLEN]{};
    return (a>>24==10 || a>>20==0xac1 || a>>16==0xc0a8) &&
           inet_ntop(AF_INET,&addr,output,sizeof(output)) && input==output;
#else
    IN_ADDR addr{};
    if(ip.find(L'\0')!=wstring::npos || InetPtonW(AF_INET,ip.c_str(),&addr)!=1)return false;
    auto& a=addr.S_un.S_un_b;
    if(a.s_b1!=10 && !(a.s_b1==172 && a.s_b2>=16 && a.s_b2<=31) && !(a.s_b1==192 && a.s_b2==168))return false;
    wchar_t canonical[16]{};
    return InetNtopW(AF_INET,&addr,canonical,16) && ip==canonical;
#endif
}
static bool plausible(double w){return w>=0 && w<=50000;}
double shellyWatts(const string& json){
    picojson::value v;
    if(!picojson::parse(v,json).empty() || !v.is<picojson::object>() || !v.get("apower").is<double>())return NAN;
    double n=v.get("apower").get<double>();
    return plausible(n)?n:NAN;
}
void EnergyMeter::update(Series& out,const Config& c,Tick utc,double cpu,double gpu,double wall){
    bool usePlug=c.on(PlugPower) && validPlug(c.plugIp);
    if(plug!=c.plugIp){
        plug=c.plugIp;wh[4]={};dirty=true;
        if(source==4)source=0;
    }
    // One exclusive source at a time. A disconnected plug must never silently
    // substitute component readings for wall power, or bridge a missing interval.
    unsigned next=usePlug?(plausible(wall)?4u:0u):(plausible(cpu)?1u:0u)+(plausible(gpu)?2u:0u);
    if(c.on(PlugPower))out[PlugPower]={};
    if(c.on(PcPower))out[PcPower]={};
    if(c.on(EnergyUse))out[EnergyUse]={};
    if(c.on(PowerCost))out[PowerCost]={};
    if(!next){previous=0;source=0;return;}
    double w=usePlug?wall:((next&1)?cpu:0)+((next&2)?gpu:0);
    // Billing periods always use the PC calendar, independent of the clock display preference.
    Config local;auto t=local.displayTime(utc);
    unsigned today=t.wYear*10000+t.wMonth*100+t.wDay;
    if(date!=today){
        for(auto& bucket:wh){
            bucket.day=0;
            if(date/100!=today/100)bucket.month=0;
        }
        date=today;dirty=true;
    }
    auto& totals=wh[next];
    if(source==next && previous && utc>previous && utc-previous<=8){
        double interval=double(utc-previous);
        double delta=(watts+w)*interval/7200.;
        totals.session+=delta;
        double elapsed=t.wHour*3600+t.wMinute*60+t.wSecond;
        double sinceMidnight=delta*std::min(1.,elapsed/interval);
        totals.day+=sinceMidnight;totals.month+=t.wDay==1?sinceMidnight:delta;
        dirty=true;
    }else history.clear();
    previous=utc;watts=w;source=next;
    if(!lastWrite || utc<lastWrite)lastWrite=utc;
    if(utc-lastWrite>=60){save();lastWrite=utc;}
    history.push_back(w);if(history.size()>32)history.erase(history.begin());
    const wchar_t* label=usePlug?L"WALL":next==3?L"CPU + GPU":next==2?L"GPU ONLY":L"CPU ONLY";
    auto power=[&](Instrument& v){
        v.headline=format(L"%.1f",w);v.unit=L"W";v.kind=Instrument::Chart;
        v.trace=history;v.caption=label;v.legend=usePlug?L"SHELLY":L"LIVE";
        if(next&1)v.add(L"CPU",format(L"%.1f",cpu),L"W");
        if(next&2)v.add(L"GPU",format(L"%.1f",gpu),L"W");
        v.add(L"PEAK",format(L"%.1f",*std::max_element(history.begin(),history.end())),L"W");
        v.add(L"TODAY",format(L"%.3f",totals.day/1000),L"kWh");
    };
    if(usePlug)power(out[PlugPower]);
    if(c.on(PcPower))power(out[PcPower]);
    auto summary=[&](Instrument& v,bool cost){
        auto value=[&](double n){return cost?format(n*c.energyRate<10?L"%.4f":L"%.2f",n*c.energyRate/1000):
            n<1000?format(L"%.2f",n):format(L"%.3f",n/1000);};
        auto unit=[&](double n){return cost?L"USD":n<1000?L"Wh":L"kWh";};
        v.headline=value(totals.day);v.unit=unit(totals.day);v.caption=label;v.legend=cost?L"EST / DAY":L"TODAY";
        v.add(L"SESSION",value(totals.session),unit(totals.session));
        v.add(L"TODAY",value(totals.day),unit(totals.day));
        v.add(L"MONTH",value(totals.month),unit(totals.month));
        if(cost)v.add(L"USD/kWh",format(L"%.5g",c.energyRate));
        else v.add(L"POWER",format(L"%.1f",w),L"W");
    };
    if(c.on(EnergyUse))summary(out[EnergyUse],false);
    if(c.on(PowerCost) && c.energyRate>0)summary(out[PowerCost],true);
}

Instrument powerPlants(const Place& p,size_t capacity){
    Instrument v;
#ifdef __APPLE__
    if(!p.valid())return v;
    auto blob=mac::resource(7);
    auto bytes=reinterpret_cast<const BYTE*>(blob.data());
    size_t size=blob.size();
#else
    auto module=GetModuleHandleW(nullptr);
    auto res=FindResourceW(module,MAKEINTRESOURCEW(7),RT_RCDATA);
    if(!res || !p.valid())return v;
    auto bytes=static_cast<const unsigned char*>(LockResource(LoadResource(module,res)));
    if(!bytes)return v;
    size_t size=SizeofResource(module,res);
#endif
    constexpr const wchar_t* fuels[]{L"Solar",L"Wind",L"Hydro",L"Gas",L"Nuclear",L"Coal",L"Oil",
                                    L"Biomass",L"Geothermal",L"Waste",L"Storage"};
    for(size_t i=0;i+14<=size;){
        float pos[3];memcpy(pos,bytes+i,12);
        unsigned fuel=bytes[i+12],len=bytes[i+13];i+=14;
        if(i+len>size)break;
        string_view name(reinterpret_cast<const char*>(bytes+i),len);i+=len;
        if(std::abs(pos[0]-p.lat)>4)continue;
        Contact pt;pt.lat=pos[0];pt.lon=pos[1];pt.name=fromBytes(name);
        pt.subtitle=fuel<std::size(fuels)?fuels[fuel]:L"Other";
        pt.fields={{L"FUEL",pt.subtitle,L""},{L"CAPACITY",format(L"%.1f",pos[2]),L"MW"},
                   {L"CATALOG",L"WRI 2021",L""}};
        v.nearby(p,std::move(pt),10,250,capacity);
    }
    return v;
}
} // namespace hud
