// Shared labels, units and formatting for samples from both operating systems.
bool PublicAddress::select(const AdapterInfo& adapter,Tick now){
    if(id==adapter.id && local==adapter.localIp)return false;
    id=adapter.id;local=adapter.localIp;address.clear();due=now;
    return true;
}
void PublicAddress::accept(wstring value,Tick now){
    address=std::move(value);
    due=now+(address.empty()?5:30)*60000;
}

static wstring decimal(double x){
    return x>=99.95? format(L"%.0f",x) : format(L"%.1f",x);
}
static void percent(Reading& r,double value,const wchar_t* name,const wchar_t* key,
                    wstring detail,wstring note){
    r.title=name;r.shortName=key;r.unit=L"%";r.percent=true;
    r.value=std::clamp(value,0.,100.);
    r.digits=format(L"%.0f",r.value);
    r.detail=detail;r.note=note;r.sideTitle=name;r.sideValue=r.digits;r.sideUnit=L"%";
}
void traffic(Reading& r,double bytes,bool down){
    double rate=bytes;
    wstring unit=L"B/s";
    for(auto u:{L"KB/s",L"MB/s",L"GB/s",L"TB/s"}){
        if(rate<999.5)break;
        rate/=1000;unit=u;
    }
    r.title=down?L"RECEIVE":L"SEND";r.shortName=down?L"RX":L"TX";
    // Three numeral slots at every scale. The decimal moves between slots
    // and a rounded 1000 promotes the value to the next unit.
    r.value=bytes;
    if(unit==L"B/s")r.digits=format(L"%03d",int(std::round(rate)));
    else if(std::round(rate*100)<1000)r.digits=format(L"%.2f",rate);
    else if(std::round(rate*10)<1000)r.digits=format(L"%.1f",rate);
    else r.digits=format(L"%.0f",rate);
    r.unit=unit;
    r.sideTitle=down?L"RX / DOWN":L"TX / UP";r.sideValue=r.digits;r.sideUnit=unit;
    r.detail=L"ADAPTER";r.note=L"TOTAL";
}
