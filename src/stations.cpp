#include "instruments.hpp"
#ifdef __APPLE__
#include "catalog.hpp"
#else
#include <compressapi.h>
#endif
#include <cstring>
#include <sstream>
#include <fstream>
#include <filesystem>
namespace hud {
vector<string> columns(string_view s,char sep){
    vector<string> v(1);
    bool quoted=false;
    for(size_t i=0;i<s.size();++i){
        if(s[i]=='"'){
            if(quoted && i+1<s.size() && s[i+1]=='"'){v.back().push_back('"');i++;}
            else quoted=!quoted;
        }else if(s[i]==sep && !quoted)v.emplace_back();
        else if(s[i]!='\r')v.back().push_back(s[i]);
    }
    return v;
}
string tile(char tag,const Place& p,double range){
#ifdef __APPLE__
    auto blob=mac::resource(4);
    if(blob.empty())return {};
    auto data=reinterpret_cast<const BYTE*>(blob.data());
    auto end=data+blob.size();
#else
    auto module=GetModuleHandleW(nullptr);
    auto r=FindResourceW(module,MAKEINTRESOURCEW(4),RT_RCDATA);
    if(!r)return {};
    auto data=static_cast<const BYTE*>(LockResource(LoadResource(module,r)));
    if(!data)return {};
    auto end=data+SizeofResource(module,r);
    DECOMPRESSOR_HANDLE h{};
    if(!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&h))return {};
#endif
    string result;
    while(end-data>=11){
        char type=data[0];
        double lat=(data[1]-90)*4+2,lon=(data[2]-90)*4+2;
        uint32_t n=0,m=0;
        memcpy(&n,data+3,4);memcpy(&m,data+7,4);data+=11;
        if(n>size_t(end-data) || m>1024*1024 || !n)break;
        if(type==tag && (!p.valid() || distanceMiles(p.lat,p.lon,lat,lon)<range)){
            auto len=result.size();
            result.resize(len+m);
#ifdef __APPLE__
            if(!mac::unpack(data,n,result.data()+len,m))result.resize(len);
#else
            size_t actual=0;
            if(!Decompress(h,const_cast<BYTE*>(data),n,result.data()+len,m,&actual)||actual!=m)result.resize(len);
#endif
        }
        data+=n;
    }
#ifndef __APPLE__
    CloseDecompressor(h);
#endif
    return result;
}
const vector<vector<POINT>>& continents(){
    static const auto paths=[]{
        std::istringstream file(tile('e'));
        string line;
        vector<vector<POINT>> out;
        while(std::getline(file,line)){
            auto& ring=out.emplace_back();
            for(auto& field:columns(line,'\t')){
#ifdef __APPLE__
                int x,y;
                if(sscanf(field.c_str(),"%d %d",&x,&y)==2)ring.push_back({x,y});
#else
                POINT pt;
                if(sscanf(field.c_str(),"%ld %ld",&pt.x,&pt.y)==2)ring.push_back(pt);
#endif
            }
        }
        return out;
    }();
    return paths;
}
wstring telemetryPath(){
    auto p=settingsPath(false);
#ifdef __APPLE__
    return p.substr(0,p.find_last_of(L"/")+1)+L"HUD-sources/";
#else
    return p.substr(0,p.find_last_of(L"\\/")+1)+L"HUD-sources\\";
#endif
}
namespace {
bool number(const string& value,double& n){
    char* end=nullptr;n=strtod(value.c_str(),&end);
    return end!=value.c_str() && !*end && std::isfinite(n);
}
void repeater(Instrument& card,const Config& config,Contact pt,double hz,double offset,const wstring& tone,wstring mode){
    if(!(hz>0 && hz<1e11) || !std::isfinite(offset))return;
    unsigned band=hz>=144e6 && hz<148e6?1:hz>=420e6 && hz<450e6?2:4;
    for(auto& c:mode)c=towupper(c);
    unsigned flags=0;
    if(mode.find(L"FM")!=wstring::npos)flags|=1;
    if(mode.find(L"DMR")!=wstring::npos)flags|=2;
    if(mode.find(L"D-STAR")!=wstring::npos||mode.find(L"DSTAR")!=wstring::npos)flags|=4;
    if(mode.find(L"YSF")!=wstring::npos||mode.find(L"FUSION")!=wstring::npos)flags|=8;
    if(!(config.radioBands&band) || (flags?!(flags&config.radioModes):config.radioModes!=15))return;
    pt.fields={{L"FREQUENCY",format(L"%.4f",hz/1e6),L"MHz"},{L"OFFSET",format(L"%+.3f",offset/1e6),L"MHz"}};
    if(!tone.empty() && tone!=L"0")pt.fields.push_back({L"TONE",tone,L"Hz"});
    pt.fields.push_back({L"MODE",mode,L""});
    if(offset && hz+offset>0)pt.more(L"Input",format(L"%.4f",(hz+offset)/1e6),L"MHz");
    if(band!=4)pt.more(L"Band",band==1?L"2 m":L"70 cm");
    card.nearby(config.place,std::move(pt),10,std::max(125,localNewsMiles(config)),config.extraCapacity());
}
}
Series parseTelemetry(const wstring& path,Metric feed,const Config& c,Tick utc){
    // Optional local files only. The parser never evaluates formulas or follows links.
    std::ifstream file{std::filesystem::path(path),std::ios::binary};
    Series out;
    if(!file)return out;
    file.seekg(0,std::ios::end);
    if(file.tellg()>4*1024*1024)return out;
    file.seekg(0);
    string line;
    if(!std::getline(file,line))return out;
    if(line.substr(0,3)=="\xef\xbb\xbf")line.erase(0,3);
    auto headers=columns(line);
    std::map<string,size_t> lookup;
    for(size_t i=0;i<headers.size();i++){
        auto key=headers[i];
        for(auto& ch:key)ch=char(tolower((unsigned char)ch));
        lookup[key]=i;
    }
    while(std::getline(file,line)){
        if(line.size()>4096)continue;
        auto row=columns(line);
        auto get=[&](string key){
            auto found=lookup.find(key);
            return found==lookup.end() || found->second>=row.size()?string{}:row[found->second];
        };
        auto text=[&](string key){return fromBytes(get(key));};
        Contact pt;pt.localOnly=true;pt.name=text("name");pt.subtitle=text("description");
        if(pt.name.empty())pt.name=text("callsign");
        if(pt.name.empty())continue;
        pt.utc=parseLaunchTime(text("utc"));
        if(feed==Reentry){
            if(pt.utc<=utc || pt.utc>utc+86400*60)continue;
            pt.fields={{L"WINDOW",text("window"),L""},{L"NORAD",text("norad"),L""}};
            pt.subtitleAt=pt.utc;pt.withDate=true;
            auto& v=out[feed];v.kind=Instrument::Table;
            v.points.push_back(pt);
            std::sort(v.points.begin(),v.points.end(),[](auto& a,auto& b){return a.utc<b.utc;});
            if(v.points.size()>10)v.points.pop_back();
            v.deadline=v.points[0].utc;
            continue;
        }
        if(!pt.utc || pt.utc>utc+60 || utc>pt.utc+(feed==Rail && c.browsingMap?3600:std::max<Tick>(300,channel(feed).seconds*2))){
            if(feed!=Repeater && feed!=Broadcast && feed!=Towers)continue;
        }
        if(feed==Ups || feed==LocalAI || feed==TotalPlanes || feed==Health || feed==Vram){
            Metric id=feed;
            if(feed==Vram){
                if(get("sensor")=="cpu")id=CpuWatts;
                else if(get("sensor")=="gpu")id=GpuWatts;
            }
            auto& v=out[id];v.headline=pt.name;v.caption=pt.subtitle;v.stamp=pt.utc;
            for(auto key:{"load","input","runtime","tokens/s","vram","watts","health","life","queue","progress"})
                if(!get(key).empty())v.add(fromBytes(key),text(key));
            continue;
        }
        if(!number(get("latitude"),pt.lat) || !number(get("longitude"),pt.lon))continue;
        if(feed==Repeater){
            double hz=0,shift=0;
            if(!number(get("frequency"),hz))continue;
            number(get("offset"),shift);
            if(hz<100000){hz*=1e6;shift*=1e6;}
            if(get("duplex")=="-")shift=-std::abs(shift);
            auto tone=text("tone");if(!get("rtonefreq").empty())tone=text("rtonefreq");
            repeater(out[feed],c,pt,hz,shift,tone,text("mode"));continue;
        }
        if(feed==Rail){
            auto id=text("id");
            if(id.empty() || id.size()>100 || std::abs(pt.lat)>90 || std::abs(pt.lon)>180)continue;
            pt.trackId=railId(L"CSV/"+id);pt.glyph=Glyph::Train;
            double course=0,speed=0;
            if(number(get("speed"),speed) && speed>=0 && speed<=400)
                pt.fields.push_back({L"SPEED",format(L"%.1f",speed),L"mph"});
            if(number(get("course"),course) && course>=0 && course<360){
                pt.course=course;pt.fields.push_back({L"TRACK",format(L"%.0f",course),L"°"});
            }
            if(!get("type").empty())pt.fields.push_back({L"TYPE",text("type"),L""});
            if(!get("destination").empty())pt.fields.push_back({L"TO",text("destination"),L""});
            pt.more(L"Operator",text("operator"));pt.more(L"Source",L"trains.csv");
            out[Rail].nearby(c.place,std::move(pt),10,c.browsingMap?12438:175,c.extraCapacity());continue;
        }
        for(auto key:{"frequency","power","format","carrier","technology","speed","course","temperature","dose","status"})
            if(!get(key).empty() && pt.fields.size()<4)pt.fields.push_back({fromBytes(key),text(key),L""});
        if(feed==Aprs){
            auto message=aprsText(get("message"));
            bool comment=message.empty();
            if(comment){message=aprsText(get("description"));pt.subtitle=L"APRS";}
            auto symbol=text("symbol");
            if(symbol.size()==2)pt.alertSignal=responseSymbol(symbol[0],symbol[1]);
            if(pt.subtitle.empty())pt.subtitle=L"APRS";
            pt.aprs=std::make_shared<AprsReport>(AprsReport::Csv,std::move(message),aprsText(get("packet")),
                                                 comment?L"COMMENT":L"MESSAGE");
        }
        out[feed].nearby(c.place,pt,10,c.browsingMap?12438:feed==Aprs?500:175,c.extraCapacity());
    }
    return out;
}
Series stationViews(Metric feed,const Config& c,Tick){
    Series out;
    if(feed==Repeater){
        auto local=parseTelemetry(telemetryPath()+L"repeaters.csv",feed,c,utcSeconds());
        if(!local.empty() && !local[feed].empty())return local;
    }
    if(feed!=Repeater && feed!=RadioWx)return out;
    std::istringstream file(tile(feed==Repeater?'h':'w',c.place,std::max(470,localNewsMiles(c)+205)));
    string line;
    while(std::getline(file,line)){
        auto row=columns(line,'\t');
        if(row.size()<5)continue;
        auto val=[&](size_t i){return i<row.size()?fromBytes(row[i]):wstring();};
        Contact pt;
        if(!number(row[0],pt.lat)||!number(row[1],pt.lon))continue;
        pt.name=val(2);
        if(feed==Repeater){
            double hz=0,shift=0;
            if(!number(row[3],hz) || !number(row[4],shift))continue;
            pt.subtitle=val(7);
            repeater(out[feed],c,pt,hz,shift,val(5),val(6));
            continue;
        }
        pt.subtitle=val(4)+L" / "+val(6);
        if(!val(3).empty())pt.fields.push_back({L"FREQUENCY",val(3),L"MHz"});
        if(!val(5).empty())pt.fields.push_back({L"ERP",val(5),L"W"});
        pt.fields.push_back({L"BEARING",format(L"%03d",int(bearingTo(c.place,pt.lat,pt.lon)+.5)%360),L"°"});
        out[feed].nearby(c.place,std::move(pt),10,std::max(180,localNewsMiles(c)),c.extraCapacity());
    }
    return out;
}
} // namespace hud
