#include "instruments.hpp"

namespace hud {
static bool plausible(double w){return w>=0 && w<=50000;}
void EnergyMeter::update(Series& out,const Config& c,Tick utc,double cpu,double gpu){
    // Keep separate totals for CPU, GPU and combined readings. Never bridge
    // a gap in telemetry or count two different sets of sensors as one.
    unsigned next=(plausible(cpu)?1u:0u)+(plausible(gpu)?2u:0u);
    if(c.on(PcPower))out[PcPower]={};
    if(c.on(EnergyUse))out[EnergyUse]={};
    if(!next){previous=0;source=0;return;}
    double w=((next&1)?cpu:0)+((next&2)?gpu:0);
    // Daily and monthly totals follow the PC calendar, even in UTC mode.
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
    const wchar_t* label=next==3?L"CPU + GPU":next==2?L"GPU ONLY":L"CPU ONLY";
    if(c.on(PcPower)){
        auto& v=out[PcPower];
        v.headline=format(L"%.1f",w);v.unit=L"W";v.kind=Instrument::Chart;
        v.trace=history;v.caption=label;v.legend=L"LIVE";
        if(next&1)v.add(L"CPU",format(L"%.1f",cpu),L"W");
        if(next&2)v.add(L"GPU",format(L"%.1f",gpu),L"W");
        v.add(L"PEAK",format(L"%.1f",*std::max_element(history.begin(),history.end())),L"W");
        v.add(L"TODAY",format(L"%.3f",totals.day/1000),L"kWh");
    }
    if(c.on(EnergyUse)){
        auto& v=out[EnergyUse];
        auto value=[](double n){return n<1000?format(L"%.2f",n):format(L"%.3f",n/1000);};
        auto unit=[](double n){return n<1000?L"Wh":L"kWh";};
        v.headline=value(totals.day);v.unit=unit(totals.day);v.caption=label;v.legend=L"TODAY";
        v.add(L"SESSION",value(totals.session),unit(totals.session));
        v.add(L"TODAY",value(totals.day),unit(totals.day));
        v.add(L"MONTH",value(totals.month),unit(totals.month));
        v.add(L"POWER",format(L"%.1f",w),L"W");
    }
}

Instrument powerPlants(const Place& p,MapArea capacity){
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
        double reach=std::max(250.,std::hypot(capacity.width,capacity.height));
        if(std::abs(pos[0]-p.lat)>reach/68. ||
           distanceMiles(p.lat,p.lon,pos[0],pos[1])>reach)continue;
        Contact pt;pt.lat=pos[0];pt.lon=pos[1];pt.name=fromBytes(name);
        pt.subtitle=fuel<std::size(fuels)?fuels[fuel]:L"Other";
        pt.fields={{L"FUEL",pt.subtitle,L""},{L"CAPACITY",format(L"%.1f",pos[2]),L"MW"},
                   {L"CATALOG",L"WRI 2021",L""}};
        v.nearby(p,std::move(pt),10,reach,capacity);
    }
    return v;
}
} // namespace hud
