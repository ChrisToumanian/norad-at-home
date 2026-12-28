#include "instruments.hpp"
#ifdef __APPLE__
#include "xml.hpp"
#else
#include <shlwapi.h>
#include <xmllite.h>
#endif

namespace hud {
namespace {
#ifndef __APPLE__
struct Release {
    void operator()(IUnknown* p) const {p->Release();}
};
#endif
wstring value(IXmlReader* reader){
    const wchar_t* s=nullptr;
    UINT n=0;
    return reader->GetValue(&s,&n)==S_OK && n && n<=128?wstring(s,n):wstring();
}
double number(const wstring& s){
    wchar_t* end=nullptr;
    double n=wcstod(s.c_str(),&end);
    return !s.empty() && !*end && std::isfinite(n)?n:NAN;
}
}
Instrument readDsn(const string& xml,Tick utc){
    if(xml.empty() || xml.size()>256*1024)return {};
#ifdef __APPLE__
    auto reader=std::make_unique<IXmlReader>(xml,8);
    auto raw=reader.get();
#else
    std::unique_ptr<IStream,Release> input(SHCreateMemStream(
        reinterpret_cast<const BYTE*>(xml.data()),UINT(xml.size())));
    IXmlReader* raw=nullptr;
    if(!input || FAILED(CreateXmlReader(__uuidof(IXmlReader),reinterpret_cast<void**>(&raw),nullptr)))return {};
    std::unique_ptr<IXmlReader,Release> reader(raw);
    if(FAILED(reader->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit)) ||
       FAILED(reader->SetProperty(XmlReaderProperty_MaxElementDepth,8)) ||
       FAILED(reader->SetInput(input.get())))return {};
#endif
    auto attribute=[&](const wchar_t* key){
        if(reader->MoveToAttributeByName(key,nullptr)!=S_OK)return wstring();
        auto text=value(raw);
        reader->MoveToElement();
        return text;
    };
    Instrument card;
    card.kind=Instrument::Dish;
    wstring station;
    DsnLink dish;
    XmlNodeType type;
    HRESULT status;
    bool timestamp=false;
    while((status=reader->Read(&type))==S_OK){
        UINT depth=0;
        if(FAILED(reader->GetDepth(&depth)))return {};
        if(timestamp && type==XmlNodeType_Text && depth==2){
            double ms=number(value(raw));
            if(!(ms>0 && ms<5e12))return {};
            card.stamp=unixBase+Tick(ms/1000);
        }
        if(type!=XmlNodeType_Element)continue;
        const wchar_t* name=nullptr;
        if(FAILED(reader->GetLocalName(&name,nullptr)))return {};
        std::wstring_view tag(name);
        if(depth==0 && tag!=L"dsn")return {};
        if(depth==1){
            // NASA emits a station marker followed by its sibling dishes.
            timestamp=tag==L"timestamp";
            dish={};
            if(tag==L"station")station=attribute(L"friendlyName");
            if(tag!=L"dish" || station.empty())continue;
            auto activity=attribute(L"activity");
            if(!activity.empty() && activity.find(L"Telemetry")==wstring::npos)continue;
            dish.azimuth=number(attribute(L"azimuthAngle"));
            dish.elevation=number(attribute(L"elevationAngle"));
            if(!(dish.azimuth>=0 && dish.azimuth<=360 && dish.elevation>=0 && dish.elevation<=90))continue;
            dish.station=station;
            dish.dish=attribute(L"name");
            continue;
        }
        const bool rx=tag==L"downSignal";
        if(depth!=2 || dish.dish.empty() || (!rx && tag!=L"upSignal") ||
           attribute(L"active")!=L"true" || attribute(L"signalType")==L"none")continue;
        auto link=dish;
        link.craft=attribute(L"spacecraft");
        link.band=attribute(L"band");
        if(link.craft.empty() || link.craft==L"DSN" || link.craft.size()>24 || link.band.size()>8)continue;
        if(std::any_of(card.links.begin(),card.links.end(),[&](const auto& item){
            return item.dish==link.dish && item.craft==link.craft && item.band==link.band && item.receiving==rx;
        }))continue;
        link.receiving=rx;link.transmitting=!rx;
        double rate=number(attribute(L"dataRate")),power=number(attribute(L"power"));
        if(rate>0 && rate<1e12)link.rate=rate;
        if(rx && power<0 && power> -300)link.power=power;
        if(!rx && power>0 && power<1000)link.power=power;
        if(link.power)link.history.push_back(link.power);
        if(card.links.size()>=64)return {};
        card.links.push_back(std::move(link));
    }
    if(status!=S_FALSE || card.stamp>utc+120 || card.stamp+600<=utc)return {};

    // A craft can use different bands for TX and RX. Keep each downlink and
    // show the return path once, retaining standalone uplinks when present.
    vector<DsnLink> links;
    for(auto& link:card.links){
        bool paired=false;
        for(auto& other:card.links)if(other.dish==link.dish && other.craft==link.craft &&
            other.receiving!=link.receiving){paired=true;break;}
        if(paired && !link.receiving)continue;
        if(paired)link.transmitting=true;
        links.push_back(link);
    }
    card.links=std::move(links);
    return card;
}
void appendDsnHistory(Instrument& current,const Instrument& previous){
    if(current.stamp<previous.stamp || current.stamp-previous.stamp>600)return;
    for(auto& a:current.links)for(const auto& b:previous.links){
        if(a.dish!=b.dish || a.craft!=b.craft || a.band!=b.band || a.receiving!=b.receiving || !a.power)continue;
        a.history=b.history;
        if(current.stamp!=previous.stamp || a.history.empty())a.history.push_back(a.power);
        if(a.history.size()>24)a.history.erase(a.history.begin());
        break;
    }
}
} // namespace hud
