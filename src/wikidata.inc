// Included in feeds.cpp so lookups use the same bounded parser and HTTP
// policy as the rest of the map. No requests are made from the paint loop.
wstring MapSubject::cacheKey()const{
    auto prefix=std::to_wstring(unsigned(language))+L"/";
    switch(type){
        case Aircraft:if(track>0xffffff)return {};break;
        case Marine:if(track<100000000 || track>999999999)return {};break;
        case Satellites:case CrewStations:break;
        case Parks:case Volcano:case Metar:case Water:case Plants:case LaunchBar:
        case Stations:case Radiation:case Count:case Wildfires:case RadioWx:case Broadcast:
        case Cables:case Outages:case Rail:
            if(!object.valid() || object.name.size()>96 || object.name.size()<2)return {};
            return prefix+object.name+format(L"/%.4f/%.4f",object.lat,object.lon);
        default:return {}; // No reliable identity on a weather pixel, local packet or anonymous event.
    }
    return track?prefix+std::to_wstring(track):wstring{};
}
namespace {
wstring wikiEscape(const wstring& value){
    int n=WideCharToMultiByte(CP_UTF8,0,value.data(),int(value.size()),nullptr,0,nullptr,nullptr);
    string bytes(n,0);
    if(n)WideCharToMultiByte(CP_UTF8,0,value.data(),int(value.size()),bytes.data(),n,nullptr,nullptr);
    wstring out;
    for(unsigned char c:bytes){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-')out+=wchar_t(c);
        else out+=format(L"%%%02X",unsigned(c));
    }
    return out;
}
bool entityId(const wstring& id){
    return id.size()>=2 && id.size()<=14 && id[0]==L'Q' && id.find_first_not_of(L"0123456789",1)==wstring::npos;
}
const J& claimValue(const J& claim){
    return at(at(at(claim,"mainsnak"),"datavalue"),"value");
}
wstring asText(const J& value){
    return value.is<string>()?fromBytes(value.get<string>()):wstring{};
}
}
RegistryFacts objectFacts(const MapSubject& s,Load get){
    RegistryFacts out;
    if(s.cacheKey().empty())return out;
    if(s.type==Aircraft || s.type==Marine){
        out=lookupFacts(s.type,s.track,get);
        // The marine provider supplies verified Wikidata fields already.
        if(out.retry || (s.type==Marine && !out.fields.empty()))return out;
    }
    wstring prop,code=s.code,name=s.object.name;
    vector<wstring> ids;
    auto identifier=[&](const wchar_t* key,wstring value){prop=key;code=std::move(value);};
    if(s.type==Satellites || s.type==CrewStations){
        // Station modules can share an SCN with their parent station.
        if(s.track==25544)ids.push_back(L"Q25271");
        else if(s.track==48274)ids.push_back(L"Q5100935");
        else identifier(L"P377",std::to_wstring(s.track));
    }else if(s.type==Marine){
        if(code.size()==7)identifier(L"P458",code);
        else identifier(L"P587",std::to_wstring(s.track));
    }else if(s.type==Aircraft){
        if(code.empty())for(auto& f:out.fields)if(f.title==L"Registration")code=f.value;
        identifier(L"P426",code);
    }else if(s.type==Volcano && !code.empty())identifier(L"P1886",code);
    else if(s.type==Metar || (s.type==Count && !s.object.region.empty() && name.size()<=4)){
        identifier(name.size()==3?L"P238":L"P239",name);
    }else if(s.type==Rail){
        auto first=name.find(L' ');
        if(first==wstring::npos || name.find_first_not_of(L"0123456789")!=first)return out;
        name.erase(0,first+1); // Public route name, never a train number or a private CSV record.
    }
    if(!prop.empty() && (code.empty() || code.size()>16 ||
        code.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-")!=wstring::npos))return out;
    const wstring lang=locales[size_t(s.language)].code;
    auto start=GetTickCount64();
    auto fetch=[&](const wstring& query){
        if(out.retry || GetTickCount64()-start>4500)return J{};
        wstring path=L"/w/api.php?format=json&"+query;
        return json(get==downloadFeed?wikiData(path,out.retry):get(L"www.wikidata.org",path));
    };
    if(ids.empty()){
        if(!prop.empty()){
            auto response=fetch(L"action=query&list=search&srprop=&srlimit=3&srsearch=haswbstatement%3A"+prop+L"%3D"+code);
            auto& matches=at(at(response,"query"),"search");
            if(arr(matches).size()!=1)return out;
            auto id=str(nth(matches,0),"title");
            if(entityId(id))ids.push_back(id);
        }else{
            auto response=fetch(L"action=wbsearchentities&language="+lang+L"&uselang="+lang+L"&limit=5&search="+wikiEscape(name));
            for(auto& r:arr(at(response,"search"))){
                auto id=str(r,"id");
                if(entityId(id) && search::fold(str(r,"label"))==search::fold(name))ids.push_back(id);
                if(ids.size()==3)break;
            }
        }
    }
    if(ids.empty())return out;
    auto retrieve=[&](const vector<wstring>& list,bool claims){
        wstring all;
        for(auto& id:list){if(!all.empty())all+=L"%7C";all+=id;}
        auto data=fetch(L"action=wbgetentities&languages="+lang+(lang==L"en"?L"":L"%7Cen")+
            L"&props=labels"+(claims?L"%7Cdescriptions%7Cclaims":L"")+L"&ids="+all);
        return at(data,"entities");
    };
    auto localized=[&](const J& entity,const char* key){
        auto& translations=at(entity,key);
        auto value=str(at(translations,string(lang.begin(),lang.end()).c_str()),"value");
        return value.empty()?str(at(translations,"en"),"value"):value;
    };
    auto records=retrieve(ids,true);
    const J* best=nullptr;
    double nearest=1e6,runnerUp=1e6;
    for(auto& id:ids){
        auto& record=at(records,string(id.begin(),id.end()).c_str());
        if(str(record,"id")!=id)continue;
        auto& claims=at(record,"claims");
        double proximity=1e6;
        bool verified=s.track && (s.type==CrewStations || s.type==Satellites) && prop.empty();
        if(!prop.empty()){
            for(auto& claim:arr(at(claims,string(prop.begin(),prop.end()).c_str()))){
                if(str(claim,"rank")==L"deprecated" || !arr(at(at(claim,"qualifiers"),"P582")).empty())continue;
                if(asText(claimValue(claim))==code)verified=true;
            }
        }else if(!verified){
            // Geographic checks are local. The request contains the public
            // name only. Never accept the first Springfield by default.
            if(search::fold(localized(record,"labels"))!=search::fold(name))continue;
            for(auto& claim:arr(at(claims,"P625"))){
                if(str(claim,"rank")==L"deprecated")continue;
                auto& p=claimValue(claim);
                double lat=num(p,"latitude"),lon=num(p,"longitude");
                if(std::abs(lat)<=90 && std::abs(lon)<=180)
                    proximity=std::min(proximity,distanceMiles(s.object.lat,s.object.lon,lat,lon));
                if(proximity<(s.type==Parks?55.:6.))verified=true;
            }
            if(s.type==Cables || s.type==Rail){
                // A route has no single fixed location. Require both its
                // exact name and a matching public type description.
                auto about=search::fold(str(at(at(record,"descriptions"),"en"),"value"));
                verified=about.find(s.type==Cables?L"SUBMARINECABLE":L"PASSENGERTRAIN")!=wstring::npos;
            }
        }
        if(!verified)continue;
        if(best && (nearest==1e6 || proximity==1e6))return out;
        if(!best || proximity<nearest){
            runnerUp=nearest;nearest=proximity;best=&record;
        }else runnerUp=std::min(runnerUp,proximity);
    }
    // Nearby places can share a name. Only break a tie for a very close
    // geographic match with clear separation from every other candidate.
    if(!best || (runnerUp<1e6 && !(nearest<.4 && runnerUp>2.)))return out;
    auto& claims=at(*best,"claims");
    auto value=[&](const char* key)->const J&{
        const J* v=nullptr;
        for(auto& claim:arr(at(claims,key))){
            auto rank=str(claim,"rank");
            if(rank==L"deprecated" || !arr(at(at(claim,"qualifiers"),"P582")).empty())continue;
            if(!v || rank==L"preferred")v=&claimValue(claim);
            if(rank==L"preferred")break;
        }
        static const J empty;
        return v?*v:empty;
    };
    auto count=out.fields.size();
    auto add=[&](const wchar_t* key,wstring text,wstring units=L""){
        if(text.empty() || text.size()>250)return;
        for(auto& f:out.fields)if(f.title==key || f.value==text)return;
        out.fields.push_back({key,std::move(text),std::move(units)});
    };
    auto label=localized(*best,"labels");
    if(search::fold(label)!=search::fold(name))add(L"Name",label);
    add(L"About",localized(*best,"descriptions"));
    auto date=[&](const char* key,const wchar_t* title){
        auto& v=value(key);
        auto d=str(v,"time");int precision=int(num(v,"precision",0));
        if(d.size()>=11 && d[0]==L'+' && precision>=9)add(title,d.substr(1,precision>=11?10:precision==10?7:4));
    };
    date("P619",L"Launch date");date("P571",L"Inception");date("P729",L"In service");
    auto quantity=[&](const char* key,const wchar_t* title,const wchar_t* unit,const wchar_t* symbol){
        auto& v=value(key);
        double n=num(v,"amount");
        if(str(v,"unit")!=wstring(L"http://www.wikidata.org/entity/")+unit || !std::isfinite(n) || std::abs(n)>1e12)return;
        add(title,digits(n,std::floor(n)==n?0:1),symbol);
    };
    quantity("P2067",L"Mass",L"Q11570",L"kg");
    quantity("P2044",L"Elevation",L"Q11573",L"m");
    quantity("P2046",L"Area",L"Q712226",L"km²");
    quantity("P2043",L"Length",L"Q11573",L"m");
    if(s.type==Satellites || s.type==CrewStations)add(L"COSPAR ID",asText(value("P247")));
    // Resolve related entities with one small batched request.
    vector<wstring> related;
    vector<const wchar_t*> titles;
    for(auto [key,title]:{std::pair{"P137",L"Operator"},{"P176",L"Manufacturer"},{"P17",L"Country"},{"P31",L"Type"}}){
        auto id=str(value(key),"id");
        if(entityId(id)){titles.push_back(title);related.push_back(id);}
    }
    if(!related.empty()){
        auto labels=retrieve(related,false);
        for(size_t i=0;i<related.size();++i){
            auto& record=at(labels,string(related[i].begin(),related[i].end()).c_str());
            add(titles[i],localized(record,"labels"));
        }
    }
    if(out.fields.size()>count){
        if(!out.source.empty())out.source+=L" / ";
        out.source+=L"Wikidata";
    }
    return out;
}
