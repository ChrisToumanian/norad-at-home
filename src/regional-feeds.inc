// Shared parsers for the opt-in regional readings. They run on the existing
// two feed workers. The only area queries here are Local news, roads and cameras.
namespace reports {
Tick instant(wstring stamp){
    if(stamp.size()==10)stamp+=L"T00:00:00Z";
    if(stamp.size()>20 && stamp[19]==L'.'){
        auto zone=stamp.find_first_of(L"Z+-",20);
        stamp.erase(19,zone==wstring::npos?zone:zone-19);
    }
    return iso(stamp);
}
wstring clean(wstring s,size_t limit=720){
    for(auto& ch:s)if(ch<32 || (ch>=0x202a && ch<=0x202e) || (ch>=0x2066 && ch<=0x2069))ch=L' ';
    if(s.size()>limit){
        auto last=s.rfind(L' ',limit);
        s.resize(last!=wstring::npos && last>limit*2/3?last:limit);
        if(!s.empty() && IS_HIGH_SURROGATE(s.back()))s.pop_back();
        s+=L"…";
    }
    return s;
}
void link(Contact& p,wstring label,const wstring& address){
    if(!reportUrl(address) || p.sources.size()>=64)return;
    for(auto& l:p.sources)if(l.url==address)return;
    auto domain=address.substr(8,address.find_first_of(L"/?#",8)-8);
    if(domain.rfind(L"www.",0)==0)domain.erase(0,4);
    if(label==L"FairGazette" || label==L"Open camera")p.sources.push_back({label,address});
    else p.sources.push_back({clean(label,50)+L" · "+domain,address});
}
void reason(Contact& p,wstring why,Tick until){
    p.cautionUntil=until;
    p.more(L"Alert reason",std::move(why));
}
void prioritize(Instrument& v,Tick now){
    for(auto& p:v.points)if(p.cautionUntil>now){
        v.event=p.name;v.alertUntil=p.cautionUntil;break;
    }
}
bool point(Contact& p,const J& geo){
    auto& xy=at(geo,"coordinates");
    p.lon=val(nth(xy,0));p.lat=val(nth(xy,1));
    return str(geo,"type")==L"Point" && std::abs(p.lon)<=180 && std::abs(p.lat)<=90;
}
wstring words(wstring s){
    CharUpperBuffW(s.data(),DWORD(s.size()));
    for(auto& ch:s)if(!iswalnum(ch) && ch<256)ch=L' ';
    auto last=std::unique(s.begin(),s.end(),[](auto a,auto b){return a==L' ' && b==L' ';});
    s.erase(last,s.end());
    return L" "+s+L" ";
}
bool contains(const wstring& s,std::initializer_list<const wchar_t*> phrases){
    for(auto phrase:phrases)if(s.find(wstring(L" ")+phrase+L" ")!=wstring::npos)return true;
    return false;
}
// Headlines are secondary evidence. Avoid inferring alerts from a category,
// a single uncorroborated story, a denial or a retrospective.
wstring urgentHeadline(const wstring& h){
    if(contains(h,{L"NO",L"NOT",L"DENIES",L"DENIED",L"FALSE",L"TEST",L"DRILL",L"EXERCISE",
       L"LIFTED",L"CANCELLED",L"CANCELED",L"EXPIRED",L"ENDS",L"ENDED",L"OVER",L"COULD",L"MAY",
       L"POSSIBLE",L"AFTER",L"LAST",L"PAST",L"ANNIVERSARY",L"HOAX",L"RECALLS",L"REVOKED"}))return {};
    if(contains(h,{L"MANDATORY EVACUATION",L"EVACUATION ORDER ISSUED",L"ORDERED TO EVACUATE",
       L"SHELTER IN PLACE ORDER"}))return L"Reported evacuation or shelter order";
    if(contains(h,{L"TSUNAMI WARNING ISSUED",L"TORNADO WARNING ISSUED",L"FLASH FLOOD WARNING ISSUED",
       L"HURRICANE WARNING ISSUED"}))return L"Reported severe weather warning";
    if(contains(h,{L"ONGOING ATTACK",L"ACTIVE SHOOTER",L"UNDER ATTACK",L"AIR RAID ALERT",
        L"ONGOING CYBERATTACK",L"ONGOING RANSOMWARE ATTACK"}))return L"Reported ongoing attack";
    return {};
}
bool storyPlace(Contact& p,const J& s,bool local){
    auto title=words(p.name),summary=words(p.brief);
    for(auto& l:arr(at(s,"locations"))){
        auto& primary=at(l,"is_primary");
        auto role=str(l,"role"),detail=str(l,"granularity");
        if(!primary.is<bool>() || !primary.get<bool>() || (role!=L"incident" && role!=L"affected_area") ||
           (detail!=L"city" && detail!=L"neighborhood"))continue;
        auto full=str(l,"text");
        auto comma=full.find(L',');
        if(comma==wstring::npos || comma<3 || comma+2>=full.size())continue;
        auto city=words(full.substr(0,comma));
        bool head=title.find(city)!=wstring::npos,body=summary.find(city)!=wstring::npos;
        std::set<wstring> named;
        for(auto& a:arr(at(s,"articles")))if(words(str(a,"title")).find(city)!=wstring::npos)
            named.insert(str(a,"source_id"));
        if(!head && !body && named.empty())continue;
        double lat=num(l,"lat"),lon=num(l,"lng");
        if(!(std::abs(lat)<=90 && std::abs(lon)<=180 && std::abs(lat-num(s,"primary_lat"))<=.01 &&
             std::abs(lon-num(s,"primary_lng"))<=.01))continue;
        p.subtitle=clean(full,85);p.lat=lat;p.lon=lon;
        // A team, company or school can carry a city's name while the
        // story happens elsewhere. Ask for place context on weaker matches.
        auto mentionsPlace=[&](const wstring& text){
            for(auto lead:{L" IN",L" NEAR",L" AROUND",L" OUTSIDE",L" ACROSS",L" THROUGHOUT"})
                if(text.find(lead+city)!=wstring::npos)return true;
            return false;
        };
        p.hasPin=named.size()>=2 || (num(l,"confidence")>=.85 && (head||body)) ||
                 (local && num(l,"confidence")>=.65 && (mentionsPlace(title) || mentionsPlace(summary) ||
                  (head && body && title.find(city)<=1)));
        return true;
    }
    return false;
}
#include "news-language.inc"
#include "local-news.inc"
// Keep the current edition first. Older stories can fill a short list,
// and the map independently chooses its fallback from all enabled feeds.
void trimEdition(Instrument& v,const Config& c,Tick now,size_t limit){
    auto older=std::stable_partition(v.points.begin(),v.points.end(),[&](const Contact& p){
        return p.utc+c.reportAge()>=now;
    });
    const auto fresh=size_t(older-v.points.begin());
    const auto keep=std::min({limit,v.points.size(),std::max(fresh,newsGoal)});
    for(size_t i=keep;i<v.points.size();++i)if(v.points[i].hasPin)v.mapExtras.push_back(std::move(v.points[i]));
    v.points.resize(keep);
}
#include "city-news.inc"
void stories(Series& out,Load get,Metric id,const Config& c,Tick utc){
    bool local=id==LocalNews;
    int miles=localNewsMiles(c);
    Place origin=c.place;
    int queryMiles=miles;
    // The index returns nearby clusters first, even for continent-wide
    // searches. Revisit the center and sample a new sector between pulls.
    if(local && c.browsingMap && miles>300 && c.newsSweep%5){
        auto cities=cityNews::nearby(c);
        if(!cities.empty()){
            unsigned turn=c.newsSweep-1-c.newsSweep/5;
            origin=cities[turn%cities.size()].city;
            queryMiles=std::clamp(int(c.windowRadius*.55),100,900);
        }
    }
    wstring q=local?format(L"within%%3A%dmi%%28%.2f%%2C%.2f%%29",queryMiles,origin.lat,origin.lon):
        id==WorldNews?L"sources%3E%3D3":id==CyberNews?L"topic%3Acybersecurity":L"topic%3Aconflict";
    auto root=json(get(L"api.fairgazette.com",L"/v1/stories?q="+q+L"&limit=40"));
    if(!at(root,"stories").is<Arr>() && !local)return;
    Instrument v;v.kind=Instrument::Table;v.caption=L"FairGazette";
    std::set<wstring> seen;
    if(local){
        localRss::append(v,get,c,miles,utc,seen,origin);
        if(!v.points.empty() || !v.mapExtras.empty())v.caption=L"Local RSS / FairGazette";
        else if(!at(root,"stories").is<Arr>())return;
    }
    for(auto& s:arr(at(root,"stories"))){
        Contact p;p.utc=instant(str(s,"last_updated_at"));
        auto firstSeen=instant(str(s,"first_seen_at"));
        if(firstSeen && (!p.utc || firstSeen<p.utc))p.utc=firstSeen;
        if(!recent(p.utc,utc,newsHorizon(c)) || p.utc+newsHorizon(c)<=utc)continue;
        p.name=clean(reportText(s,"headline"),220);
        if(!newsLanguage::eligible(s) || !newsLanguage::english(p.name))continue;
        auto head=words(p.name);
        if(!seen.insert(head).second)continue;
        p.brief=clean(reportText(s,"summary"),620);
        if(!newsLanguage::english(p.brief))p.brief.clear();
        if(id==CyberNews && (!contains(head,{L"BREACH",L"BREACHED",L"CYBERATTACK",L"CYBER ATTACK",L"DDOS",
           L"RANSOMWARE",L"HACKED",L"DATA LEAK",L"DATA THEFT",L"STOLEN DATA",L"DATA STOLEN",L"HACKERS STEAL"}) ||
           contains(head,{L"HOW TO",L"PREPARE",L"COULD",L"PREVENT",L"RISK OF",L"SIMULATION"})))continue;
        auto url=str(s,"fairgazette_url");
        if(url.rfind(L"https://fairgazette.com/s/",0)!=0)continue;
        link(p,L"FairGazette",url);
        p.incidentId=url;
        std::set<wstring> publishers;
        for(auto& a:arr(at(s,"articles"))){
            auto source=str(a,"source_name"),address=reportText(a,"canonical_url",2048);
            if(source.empty() || !reportUrl(address))continue;
            link(p,source,address);publishers.insert(source);
        }
        if(p.sources.size()<2 || (id==WorldNews && publishers.size()<3))continue;
        bool located=storyPlace(p,s,local);
        if(located){
            p.miles=distanceMiles(c.place.lat,c.place.lon,p.lat,p.lon);
            p.bearing=bearingTo(c.place,p.lat,p.lon);
        }
        if(local && (!located || !cityNews::visible(c,p.miles,p.bearing)))continue;
        if(!located)p.subtitle=clean(str(s,"primary_location_text"),85);
        if(p.subtitle.empty())p.subtitle=p.sources[1].title;
        p.strength=double(publishers.size());
        putTime(p,L"UPDATED",instant(str(s,"last_updated_at")),true);
        put(p,L"OUTLETS",digits(p.strength));
        putTime(p,L"FIRST SEEN",instant(str(s,"first_seen_at")),true);
        auto why=urgentHeadline(head);
        if(!why.empty() && publishers.size()>=2 && recent(p.utc,utc,10800))
            reason(p,why+L" · news report, unverified",p.utc+10800);
        p.more(L"Headline",p.name);
        p.more(L"FairGazette · automated summary",p.brief);
        p.more(L"Reported area",p.subtitle);
        p.more(L"Location quality",p.hasPin?L"Approximate · spread around the reported city for display":L"Uncertain · list only");
        wstring tags;
        for(auto& tag:arr(at(s,"topics")))if(tag.is<string>() && tags.size()<100){
            if(!tags.empty())tags+=L" · ";
            tags+=fromBytes(tag.get<string>());
        }
        p.more(L"Topics",clean(tags,115));p.more(L"Articles",digits(num(s,"article_count")));
        v.points.push_back(std::move(p));
    }
    std::stable_sort(v.points.begin(),v.points.end(),[&](auto& a,auto& b){
        if(local && !c.browsingMap && a.miles!=b.miles)return a.miles<b.miles;
        if(id==WorldNews){
            auto rank=[&](auto& p){return p.strength/(1+double(utc-std::min(utc,p.utc))/21600);};
            return rank(a)>rank(b);
        }
        return a.utc>b.utc;
    });
    trimEdition(v,c,utc,id==WorldNews?12:v.points.size());
    if(v.points.empty())v.headline=L"No recent reports";
    prioritize(v,utc);out[id]=std::move(v);
}
void disasters(Series& out,Load get,const Config& c,Tick utc){
    auto root=json(get(L"www.gdacs.org",L"/gdacsapi/api/events/geteventlist/events4app"));
    auto& v=out[Disasters];v.caption=L"GDACS";
    for(auto& f:arr(at(root,"features"))){
        auto& a=at(f,"properties");
        Contact p;
        if(!point(p,at(f,"geometry")) || str(a,"iscurrent")==L"false")continue;
        p.utc=instant(str(a,"datemodified"));
        if(!recent(p.utc,utc,7*86400))continue;
        auto level=str(a,"alertlevel"),type=str(a,"eventtype"),name=str(a,"name");
        bool high=level==L"Red" || level==L"Orange";
        if(!high && ((type==L"EQ" && c.on(Quakes)) || (type==L"WF" && c.on(Wildfires))))continue;
        p.name=name;p.subtitle=level+L" · "+str(a,"country");
        p.brief=str(at(a,"severitydata"),"severitytext");
        p.strength=num(a,"alertscore",0);
        put(p,L"LEVEL",level);put(p,L"TYPE",type);
        put(p,L"AGENCY",str(a,"source"));putTime(p,L"UPDATED",p.utc,true);
        if(high && recent(p.utc,utc,86400))reason(p,L"GDACS · "+level,p.utc+86400);
        auto description=clean(str(a,"description"));
        if(description!=name)p.more(L"Report",description);
        p.more(L"Impact",str(at(a,"severitydata"),"severitytext"));
        p.more(L"Event",str(a,"eventname"));
        wstring areas;
        for(auto& country:arr(at(a,"affectedcountries"))){
            if(!areas.empty())areas+=L", ";
            areas+=str(country,"countryname");
        }
        p.more(L"Affected areas",clean(areas.empty()?str(a,"country"):areas));
        p.more(L"From (UTC)",str(a,"fromdate"));p.more(L"Through (UTC)",str(a,"todate"));
        p.more(L"Location quality",str(a,"polygonlabel"));
        p.more(L"Event ID",digits(num(a,"eventid")));
        link(p,L"GDACS report",str(at(a,"url"),"report"));
        v.nearby(c.place,std::move(p),10,12500,c.extraCapacity());
    }
    v.kind=Instrument::World;prioritize(v,utc);
}
void nature(Series& out,Load get,const Config& c,Tick utc){
    auto root=json(get(L"eonet.gsfc.nasa.gov",L"/api/v3/events?status=open&days=30&category=severeStorms,seaLakeIce,floods,landslides,dustHaze,snow,waterColor,volcanoes&limit=100"));
    auto& v=out[NaturalEvents];v.caption=L"NASA EONET";
    for(auto& e:arr(at(root,"events"))){
        auto& category=nth(at(e,"categories"),0);
        auto kind=str(category,"id");
        if((kind==L"volcanoes" && c.on(Volcano)) || !at(e,"closed").is<picojson::null>())continue;
        const J* latest=nullptr;
        Contact p;
        for(auto& geo:arr(at(e,"geometry"))){
            auto t=instant(str(geo,"date"));
            if(t>p.utc && t<=utc+300 && str(geo,"type")==L"Point"){p.utc=t;latest=&geo;}
        }
        if(!latest || !point(p,*latest) || !recent(p.utc,utc,30*86400))continue;
        p.name=str(e,"title");p.subtitle=str(category,"title");
        p.brief=clean(reportText(e,"description"),280);
        auto value=num(*latest,"magnitudeValue");auto unit=str(*latest,"magnitudeUnit");
        putTime(p,L"OBSERVED",p.utc,true);put(p,L"SIZE",digits(value,1),unit);
        put(p,L"TYPE",p.subtitle);put(p,L"REPORTS",digits(arr(at(e,"geometry")).size()));
        if(recent(p.utc,utc,86400) && (kind==L"floods" || kind==L"landslides" || kind==L"severeStorms"))
            reason(p,L"Recent open EONET event · "+p.subtitle,p.utc+86400);
        p.more(L"Observation",clean(str(e,"description")));p.more(L"EONET ID",str(e,"id"));
        for(auto& src:arr(at(e,"sources")))link(p,str(src,"id"),str(src,"url"));
        link(p,L"NASA EONET",str(e,"link"));
        v.nearby(c.place,std::move(p),10,12500,c.extraCapacity());
    }
    v.kind=Instrument::World;prioritize(v,utc);
}
void passages(Series& out,Load get,const Config& c,Tick utc){
    const auto host=L"services9.arcgis.com";
    const wstring base=L"/weJ1QsnbMYJlCHdG/arcgis/rest/services/";
    auto gates=json(get(host,base+L"PortWatch_chokepoints_database/FeatureServer/0/query?where=1%3D1&outFields=*&outSR=4326&f=geojson"));
    if(arr(at(gates,"features")).empty())return;
    auto records=json(get(host,base+L"Daily_Chokepoints_Data/FeatureServer/0/query?where=1%3D1&outFields=*&orderByFields=date%20DESC&resultRecordCount=252&returnGeometry=false&f=json"));
    auto& v=out[Chokepoints];v.caption=L"IMF PortWatch";
    for(auto& f:arr(at(gates,"features"))){
        auto& a=at(f,"properties");auto id=str(a,"portid");
        Contact p;p.name=str(a,"portname");p.subtitle=L"PortWatch";
        if(id.empty() || !point(p,at(f,"geometry")))continue;
        const J* last=nullptr;double sum=0;int count=0;
        for(auto& row:arr(at(records,"features"))){
            auto& r=at(row,"attributes");
            auto t=instant(str(r,"date"));auto n=num(r,"n_total");
            if(str(r,"portid")!=id || !(n>=0) || !t || t>utc)continue;
            if(!last){last=&r;p.utc=t;}
            else if(t<p.utc && t+7*86400>=p.utc && count<7){sum+=n;++count;}
        }
        if(last){
            auto total=num(*last,"n_total");
            p.subtitle=str(*last,"date")+L" · "+digits(total)+L" transits";
            put(p,L"PASSAGES",digits(total));put(p,L"TANKERS",digits(num(*last,"n_tanker")));
            put(p,L"CONTAINER",digits(num(*last,"n_container")));put(p,L"DATE",str(*last,"date"));
            p.more(L"Dry bulk",digits(num(*last,"n_dry_bulk")));p.more(L"General cargo",digits(num(*last,"n_general_cargo")));
            p.more(L"Roll-on / roll-off",digits(num(*last,"n_roro")));
            if(count==7 && sum>0){
                p.more(L"Prior 7-day mean",digits(sum/7,1));
                p.more(L"Change vs mean",digits(100*(total*7/sum-1),1),L"%");
                if(!total && sum>=70 && p.utc+14*86400>utc)
                    reason(p,L"No recorded transits vs ≥10/day last week. Closure unconfirmed.",p.utc+14*86400);
            }
        }
        p.more(L"Primary trade",str(a,"industry_top1"));p.more(L"Other trade",str(a,"industry_top2"));
        p.more(L"Coverage",last?L"Daily estimates, published with a delay":L"Reference location only · daily counts unavailable");
        link(p,L"PortWatch",L"https://portwatch.imf.org/");
        v.nearby(c.place,std::move(p),10,12500,c.extraCapacity());
    }
    v.kind=Instrument::World;
}
void economies(Series& out,Load get,const Config& c){
    std::map<wstring,std::pair<double,double>> centers;
    std::istringstream input(tile('c'));string line;
    while(std::getline(input,line)){
        auto a=columns(line,'\t');if(a.size()>=3)centers[fromBytes(a[2])]={decimal(a[0]),decimal(a[1])};
    }
    auto root=json(get(L"api.worldbank.org",L"/v2/country/all/indicator/NY.GDP.MKTP.CD?format=json&mrnev=1&per_page=330"));
    auto& v=out[Economies];v.caption=L"World Bank";
    for(auto& r:arr(nth(root,1))){
        auto& nation=at(r,"country");auto code=str(nation,"id");
        double gdp=num(r,"value");
        if(!centers.count(code) || !(gdp>0))continue;
        auto xy=centers.at(code);
        Contact p;p.name=str(nation,"value");p.lat=xy.first;p.lon=xy.second;
        p.subtitle=digits(gdp/1e9,2)+L" B USD · "+str(r,"date");
        put(p,L"GDP",digits(gdp/1e9,2),L"B USD");put(p,L"YEAR",str(r,"date"));
        p.more(L"GDP · current US dollars",digits(gdp));p.more(L"Geography",L"National total · approximate country center");
        link(p,L"World Bank",L"https://data.worldbank.org/indicator/NY.GDP.MKTP.CD?locations="+code);
        v.nearby(c.place,std::move(p),10,12500,c.extraCapacity());
    }
    v.kind=Instrument::World;
}
// Request only the two closest California districts. A small hourly
// directory cache avoids reloading thousands of links for every short pan.
void cameras(Series& out,Load get,const Config& c,Tick utc){
    auto& home=c.place;
    if(!c.browsingMap || home.lat<31 || home.lat>43 || home.lon< -126 || home.lon> -113)return;
    struct District {int number;double lat,lon;};
    static constexpr District hubs[]={{1,40.6,-124},{2,40.6,-121},{3,38.65,-121.3},{4,37.7,-122.2},
        {5,35.6,-120.65},{6,36.25,-119.5},{7,34.1,-118.35},{8,33.95,-117.25},{9,37.3,-118.4},
        {10,37.8,-120.9},{11,32.85,-117.1},{12,33.7,-117.85},{8,33.55,-116.95},{5,36.85,-121.65},
        {6,35.4,-119.0},{11,32.8,-115.55},{7,34.25,-119.1},{8,34.6,-116.2},{3,39.3,-120.2}};
    vector<std::pair<double,int>> ranks;
    for(auto hub:hubs)ranks.emplace_back(distanceMiles(home.lat,home.lon,hub.lat,hub.lon),hub.number);
    std::sort(ranks.begin(),ranks.end());
    struct StationList{Tick at=0;vector<Contact> list;};
    // The worker itself is short lived, so keep the live cache across workers.
    static std::map<int,StationList> cache;
    static std::mutex gate;
    auto& v=out[RoadCameras];v.caption=L"Caltrans";
    std::set<int> queried;
    for(auto [distance,d]:ranks){
        if(distance>175 || queried.size()==2)break;
        if(!queried.insert(d).second)continue;
        auto add=[&](const StationList& data){
            for(auto& p:data.list)v.nearby(home,p,10,350,c.extraCapacity());
        };
        if(get==downloadFeed){
            std::lock_guard<std::mutex> lock(gate);
            if(cache.count(d) && cache.at(d).at+3600>utc){add(cache.at(d));continue;}
        }
        auto root=json(get(L"cwwp2.dot.ca.gov",format(L"/data/d%d/cctv/cctvStatusD%02d.json",d,d)));
        StationList data{utc,{}};
        for(auto& row:arr(at(root,"data"))){
            auto& a=at(row,"cctv");auto& loc=at(a,"location");
            if(str(a,"inService")!=L"true")continue;
            Contact p;
            auto& image=at(at(a,"imageData"),"static");
            auto address=str(image,"currentImageURL");
            if(address.rfind(L"https://cwwp2.dot.ca.gov/",0))continue;
            link(p,L"Open camera",address);
            p.name=str(loc,"locationName");p.subtitle=str(loc,"nearbyPlace");
            p.lat=num(loc,"latitude");p.lon=num(loc,"longitude");
            put(p,L"ROUTE",str(loc,"route"));put(p,L"DIRECTION",str(loc,"direction"));
            p.more(L"County",str(loc,"county"));p.more(L"Caltrans district",str(loc,"district"));
            p.more(L"Elevation",str(loc,"elevation"),L"ft");
            p.more(L"Camera",L"In service at directory refresh · image age varies");
            if(!p.sources.empty())data.list.push_back(std::move(p));
        }
        add(data);
        if(get==downloadFeed && !data.list.empty()){
            std::lock_guard<std::mutex> lock(gate);
            if(cache.size()>=3)cache.erase(std::min_element(cache.begin(),cache.end(),
                [](auto& a,auto& b){return a.second.at<b.second.at;}));
            cache[d]=std::move(data);
        }
    }
}
void bcTraffic(Series& out,Load get,const Place& home,MapArea capacity){
    Area bounds(home,1.4);
    auto root=json(get(L"api.open511.gov.bc.ca",L"/events?format=json&status=ACTIVE&bbox="+bounds.box()+L"&limit=500"));
    for(auto& event:arr(at(root,"events"))){
        Contact p;
        auto& geo=at(event,"geography");
        if(!point(p,geo)){
            if(str(geo,"type")!=L"LineString")continue;
            auto& path=arr(at(geo,"coordinates"));
            if(path.empty())continue;
            auto& xy=path[path.size()/2];
            p.lat=val(nth(xy,1));p.lon=val(nth(xy,0));p.more(L"Location",L"Approximate point on affected road");
        }
        auto& r=nth(at(event,"roads"),0);
        p.name=str(event,"headline");if(p.name.empty())p.name=str(event,"event_type");
        p.subtitle=str(r,"name");auto severity=str(event,"severity");
        put(p,L"SEVERITY",severity);put(p,L"DIRECTION",str(r,"direction"));
        p.utc=instant(str(event,"updated"));
        put(p,L"STATUS",str(r,"state"));putTime(p,L"UPDATED",p.utc,true);
        p.more(L"DriveBC",clean(reportText(event,"description"),980));
        if(severity==L"MAJOR" || str(r,"state")==L"CLOSED"){
            p.alertSignal=true;p.more(L"Alert reason",L"DriveBC · major event or closure");
        }
        link(p,L"DriveBC event",str(event,"url"));
        out[Road].nearby(home,std::move(p),10,110,capacity);
    }
}
} // namespace reports
