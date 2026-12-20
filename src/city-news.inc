// Personal RSS reader. Select cities locally, send only public names to
// Google News and keep the supplied publisher credit and article link.
namespace cityNews {
struct Area {
    Place city;
    search::Edition edition;
    wstring query;
    bool smallTown=false;
};
wstring escape(const wstring& s){
    auto bytes=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    string data(bytes,0);
    WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),data.data(),bytes,nullptr,nullptr);
    wstring encoded;
    for(unsigned char ch:data){
        if((ch>='A' && ch<='Z') || (ch>='a' && ch<='z') || (ch>='0' && ch<='9'))encoded+=ch;
        else encoded+=format(L"%%%02X",unsigned(ch));
    }
    return encoded;
}
// Use the map's actual azimuthal projection. A circle through the
// corners is useful for fetching, but it also encloses off-screen cities.
bool visible(const Config& c,double miles,double bearing,double inset=1.){
    if(!c.browsingMap)return miles<=50;
    return std::abs(miles*std::sin(bearing*deg))<=c.windowRadius*c.windowAspect*inset &&
           std::abs(miles*std::cos(bearing*deg))<=c.windowRadius*inset;
}
vector<Area> nearby(const Config& c){
    search::Atlas cities;
    int miles=localNewsMiles(c);
    search::addPlaces(cities,{L"",c.place.lat,c.place.lon},miles,c.browsingMap && c.windowRadius<=detailMapMiles);
    bool wide=c.browsingMap && (miles>300 || (miles>=25 && c.newsSweep%4));
    // Each populated sector gets a turn. Alternate the most prominent
    // place with a different town so a dense metro can't own the batch.
    struct Pick {const Place* city;double score;};
    std::array<vector<Pick>,12> bins;
    for(auto& label:cities){
        auto& p=label.place;
        if(p.name.size()<3 || p.name.size()>70)continue;
        double d=distanceMiles(c.place.lat,c.place.lon,p.lat,p.lon),b=bearingTo(c.place,p.lat,p.lon);
        if(!visible(c,d,b,wide?.97:1.))continue;
        int bin=0;
        double score=-d;
        if(wide){
            double x=d*std::sin(b*deg)/(c.windowRadius*c.windowAspect),y=d*std::cos(b*deg)/c.windowRadius;
            bin=4*std::clamp(int((1+y)*1.5),0,2)+std::clamp(int((1+x)*2),0,3);
            score=label.rank;
        }else if(c.browsingMap){
            score=label.rank-28.*std::log2(1+d/(1+std::min(40,miles)*.075))+(d<.5?65:0);
        }
        bins[bin].push_back({&p,score});
    }
    vector<Area> areas;
    // Open-Meteo selections and the close-up atlas both include a
    // region. Qualify these towns without sending raw user input.
    auto town=[&](const Place& p){
        if(p.region.size()<4 || p.region.rfind(L", ",0)!=0)return;
        auto last=p.region.rfind(L", ");
        auto country=p.region.substr(last+2);
        auto state=last?p.region.substr(2,last-2):wstring();
        auto name=search::cityQuery(p.name);
        if(country.size()!=2 || country.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=wstring::npos ||
           name.empty() || name.find(L',')!=wstring::npos || !IsCharAlphaW(name.front()))return;
        if(!state.empty() && search::cityQuery(state)!=state)state.clear();
        auto query=name+L"\" \""+(state.empty()?country:state);
        areas.push_back({p,{country,state,L"",false},query,true});
    };
    // A geocoded town may be smaller than either atlas. Keep using it
    // when panning nearby, until its center leaves the visible rectangle.
    const auto& picked=c.newsTown.valid()?c.newsTown:c.place;
    if(picked.valid() && !picked.region.empty() && picked.name.size()>=3 && picked.name.size()<=70 &&
       (!c.browsingMap || c.windowRadius<=detailMapMiles) &&
       visible(c,distanceMiles(c.place.lat,c.place.lon,picked.lat,picked.lon),
                 bearingTo(c.place,picked.lat,picked.lon))){
        auto key=search::fold(picked.name);
        bool major=std::any_of(cities.begin(),cities.end(),[&](const auto& label){
            auto& p=label.place;
            return p.region.empty() && label.folded==key &&
                   distanceMiles(p.lat,p.lon,picked.lat,picked.lon)<2;
        });
        if(!major)town(picked);
    }
    auto add=[&](const Place& p){
        for(auto& a:areas)if(search::fold(a.city.name)==search::fold(p.name) ||
            distanceMiles(a.city.lat,a.city.lon,p.lat,p.lon)<
                (!c.browsingMap?0.:wide?c.windowRadius*.13:std::min(8.,miles*.15)))return;
        if(!p.region.empty()){town(p);return;}
        auto edition=search::newsEdition(p);
        if(edition.country.empty())return;
        // Search the English map name even where the local alias uses
        // a different script, so Tokyo still gets English reports.
        wstring query=p.name;
        if(edition.ambiguous && !edition.state.empty())query+=L"\" \""+edition.state;
        areas.push_back({p,edition,query});
    };
    for(auto& bin:bins){
        if(bin.empty())continue;
        std::stable_sort(bin.begin(),bin.end(),[](auto& a,auto& b){return a.score>b.score;});
        if(!wide){
            for(auto& p:bin){add(*p.city);if(areas.size()>=2)break;}
        }else{
            size_t cycle=c.newsSweep/4;
            size_t index=cycle%2 && bin.size()>1?1+((cycle/2*17+bin.size()/3)%(bin.size()-1)):0;
            for(size_t i=0;i<bin.size();++i){
                auto size=areas.size();
                add(*bin[(index+i)%bin.size()].city);
                if(areas.size()>size)break;
            }
        }
    }
    return areas;
}
// Pick widely separated places in one search. Cycling through a compact
// list of populated cells also works when half the map is ocean.
vector<Area> editionForView(const Config& c){
    auto cells=nearby(c);
    if(cells.size()<2)return cells;
    vector<Area> group;
    auto n=cells.size();
    for(size_t i=0;i<std::min<size_t>(4,n);++i){
        size_t index=(c.newsSweep+i*n/std::min<size_t>(4,n))%n;
        group.push_back(cells[index]);
    }
    return group;
}
wstring request(const vector<Area>& areas,int days,bool community){
    auto code=areas.front().edition.country;
    for(auto& a:areas)if(a.edition.country!=code)code=L"US";
    if(!contains(L" US GB CA AU NZ IN IE SG MY PH PK NG KE ZA IL GH UG BW ZW TZ ",
                 {code.c_str()}))code=L"US";
    wstring terms;
    for(auto& a:areas){
        if(!terms.empty())terms+=L" OR ";
        terms+=L"\""+a.query+L"\"";
    }
    if(community)terms=L"("+terms+L") (community OR school OR council OR festival OR library)";
    return L"/rss/search?q="+escape(terms+L" when:"+std::to_wstring(days)+L"d")+L"&hl=en-"+code+
           L"&gl="+code+L"&ceid="+code+L"%3Aen";
}
bool located(const wstring& title,const wstring& original,const Area& a){
    auto city=words(a.city.name);
    if(title.find(city)==wstring::npos || title.find(city+L"COUNTY ")!=wstring::npos ||
       title.find(city+L"STATE ")!=wstring::npos)return false;
    // A search hit alone is not evidence of an event location.
    if(a.edition.ambiguous && (a.edition.state.empty() ||
       title.find(city+a.edition.state+L" ")==wstring::npos))return false;
    for(auto suffix:{L"FC ",L"UNITED ",L"CITY FC ",L"VS ",L"LAKERS ",L"DODGERS ",L"PADRES ",
                     L"CHARGERS ",L"YANKEES ",L"NETS ",L"METS ",L"TIMES ",L"UNIVERSITY "})
        if(title.find(city+suffix)!=wstring::npos)return false;
    for(auto suffix:{L"ROAD ",L"RD ",L"STREET ",L"ST ",L"AVENUE ",L"AVE ",L"BOULEVARD ",
                     L"BLVD ",L"DRIVE ",L"LANE ",L"HIGHWAY ",L"AND HIGHWAY ",L"COUNTY "})
        if(title.find(city+suffix)!=wstring::npos)return false;
    if(a.smallTown){
        if(contains(title,{L"VS",L"VERSUS",L"DEFEATS",L"BEATS"}))return false;
        // "near <town>, <different city>" can refer to a street in that
        // other city. Keep a state, postal abbreviation or ordinary clause.
        auto upper=[](wstring s){CharUpperBuffW(s.data(),DWORD(s.size()));return s;};
        auto text=upper(original);
        auto pos=text.find(upper(a.city.name)+L", ");
        if(pos!=wstring::npos){
            size_t start=pos+a.city.name.size()+2;
            auto end=text.find_first_of(L" ,:.;!?",start);
            auto word=original.substr(start,end-start);
            if(word.size()>2 && IsCharUpperW(word.front()) &&
               (a.edition.state.empty() || text.compare(start,a.edition.state.size(),upper(a.edition.state))!=0))
                return false;
        }
    }
    for(auto lead:{L" IN",L" NEAR",L" AROUND",L" ACROSS",L" DOWNTOWN",L" AT",L" OUTSIDE",L" OUT OF"})
        if(title.find(lead+city)!=wstring::npos)return true;
    if(a.smallTown){
        // A lone town name may also be a product, movie or person.
        for(auto suffix:{L"S ",L"HIGH SCHOOL ",L"ELEMENTARY ",L"FIRE ",L"POLICE ",L"RESIDENTS ",
                         L"SCHOOL ",L"SCHOOLS ",L"COUNCIL ",L"LIBRARY ",L"FESTIVAL ",L"NONPROFITS ",
                         L"COMMUNITY ",L"HOSPITAL ",L"MARKET ",L"DISTRICT ",L"MUSEUM ",L"PARKS ",
                         L"FARMERS ",L"BUSINESSES ",L"HOSTS ",L"OPENS ",L"PLANS ",L"VOTES "})
            if(title.find(city+suffix)!=wstring::npos)return true;
        return !a.edition.state.empty() && title.find(city+words(a.edition.state).substr(1))!=wstring::npos;
    }
    return title.find(city)<=1 && !contains(title,{L"VS",L"VERSUS",L"BEATS",L"DEFEATS",L"TRANSFER"});
}

// Cache a bounded number of editions in RAM. Zooming and panning often
// select the exact same city pair. Failed attempts get a shorter cooldown.
using Items=vector<localRss::Item>;
Items read(Load get,const wstring& path,Tick now,bool archive){
    constexpr auto host=L"news.google.com";
    if(get!=downloadFeed)return localRss::parse(get(host,path));
    struct Edition {Tick next=0;Items items;};
    static std::mutex gate;
    static std::map<wstring,Edition> cache;
    {
        std::lock_guard<std::mutex> lock(gate);
        for(auto i=cache.begin();i!=cache.end();)
            if(i->second.next+86400<now)i=cache.erase(i);else ++i;
        if(auto i=cache.find(path);i!=cache.end() && now<i->second.next)return i->second.items;
        if(cache.size()>=16 && !cache.count(path))
            cache.erase(std::min_element(cache.begin(),cache.end(),[](auto& a,auto& b){return a.second.next<b.second.next;}));
        cache[path].next=now+60;
    }
    auto xml=get(host,path);
    auto items=localRss::parse(xml);
    std::lock_guard<std::mutex> lock(gate);
    auto& entry=cache[path];
    if(xml.find("<rss")!=string::npos){
        entry.next=now+(archive?3600:channel(GoogleNews).seconds);
        entry.items=std::move(items);
    }
    return entry.items;
}
}

void googleNews(Series& out,Load get,const Config& c,Tick utc){
    auto areas=cityNews::editionForView(c);
    Instrument v;v.kind=Instrument::Table;v.caption=L"Google News RSS";
    std::set<wstring> seen;
    auto append=[&](int days,bool community=false){
      auto path=cityNews::request(areas,days,community);
      for(auto& item:cityNews::read(get,path,utc,days>1)){
        auto stamp=localRss::published(item.published);
        if(!stamp || stamp>utc+300 || stamp+Tick(days)*86400<=utc || item.publisher.empty() ||
           item.link.rfind(L"https://news.google.com/rss/articles/",0)!=0 || !reportUrl(item.link))continue;
        auto suffix=L" - "+item.publisher;
        if(item.title.size()>suffix.size() && item.title.compare(item.title.size()-suffix.size(),suffix.size(),suffix)==0)
            item.title.resize(item.title.size()-suffix.size());
        auto head=words(item.title);
        if(seen.count(head) || !newsLanguage::english(item.title))continue;
        seen.insert(head);
        Contact p;p.name=item.title;p.utc=stamp;p.incidentId=item.link;
        p.sources.push_back({item.publisher,item.link});
        p.subtitle=L"Location uncertain";
        const cityNews::Area* match=nullptr;
        for(auto& area:areas)if(cityNews::located(head,item.title,area)){
            if(match){match=nullptr;break;}
            match=&area;
        }
        if(match){
            p.hasPin=true;p.lat=match->city.lat;p.lon=match->city.lon;
            p.subtitle=match->city.name+L", "+match->edition.country;
            p.miles=distanceMiles(c.place.lat,c.place.lon,p.lat,p.lon);
            p.bearing=bearingTo(c.place,p.lat,p.lon);
        }
        putTime(p,L"PUBLISHED",stamp,true);
        p.more(L"Publisher",item.publisher);
        p.more(L"Headline",p.name);
        p.more(L"Location quality",p.hasPin?L"Approximate · city mentioned in headline":L"Uncertain · list only");
        p.more(L"Feed",L"Google News RSS · personal, non-commercial use");
        v.points.push_back(std::move(p));
      }
    };
    if(!areas.empty()){
        append(1);
        // One extra request at most. A still, narrow map can try a
        // different angle on its next sweep without delaying live news.
        auto placed=std::count_if(v.points.begin(),v.points.end(),[&](auto& p){
            return p.hasPin && p.utc+c.reportAge()>=utc;
        });
        if(c.sparseNews && !c.alertsOnly && placed<int(newsGoal)){
            bool narrow=c.browsingMap && c.windowRadius<=75;
            if(narrow && c.newsSweep%3!=2)append(30,c.newsSweep%3==1);
            else append(7);
        }
    }
    std::stable_sort(v.points.begin(),v.points.end(),[](auto& a,auto& b){return a.utc>b.utc;});
    if(!c.browsingMap)std::stable_sort(v.points.begin(),v.points.end(),[](auto& a,auto& b){
        if(a.hasPin!=b.hasPin)return a.hasPin;
        return a.hasPin && a.miles<b.miles;
    });
    trimEdition(v,c,utc,newsGoal);
    if(v.points.empty())v.headline=L"No recent reports";
    out[GoogleNews]=std::move(v);
}
