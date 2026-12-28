// Direct regional RSS supplements the global index. Read only feed metadata
// and publisher-supplied teasers. No article requests, remote HTML or scripts.
namespace localRss {
struct Source {
    const wchar_t *publisher,*host,*path;
    double lat,lon,coverage;
    bool japan=false,ny=false;
};
constexpr Source outlets[]{
    {L"ABC7 NY",L"abc7ny.com",L"/feed/",40.71,-74.01,55,false,true},
    {L"PIX11",L"pix11.com",L"/news/local-news/feed/",40.71,-74.01,55,false,true},
    {L"ABC7",L"abc7.com",L"/feed/",34.05,-118.24,110},
    {L"ABC30",L"abc30.com",L"/feed/",36.74,-119.79,85},
    {L"Mariposa Gazette",L"www.mariposagazette.com",L"/feed/",37.48494,-119.96628,32},
    {L"Sierra News Online",L"sierranewsonline.com",L"/feed/",37.328,-119.65,40},
    {L"KTLA",L"ktla.com",L"/news/local-news/feed/",34.05,-118.24,110},
    {L"LA Times",L"www.latimes.com",L"/local/rss2.0.xml",34.05,-118.24,120},
    {L"FOX 5",L"fox5sandiego.com",L"/news/local-news/feed/",32.72,-117.16,65},
    {L"10News",L"www.10news.com",L"/news/local-news.rss",32.72,-117.16,65},
    {L"The Japan Times",L"www.japantimes.co.jp",L"/feed/",35.68,139.69,120,true},
    {L"Tokyo Reporter",L"www.tokyoreporter.com",L"/feed/",35.68,139.69,75,true}
};
struct Item {
    wstring title,link,published,description,publisher,language;
    vector<wstring> tags;
};
#ifndef __APPLE__
struct Release {void operator()(IUnknown* o)const{o->Release();}};
#endif
wstring plain(wstring s){
    // XmlLite already decodes XML entities. Some CDATA snippets still have
    // HTML tags and escaped punctuation. Keep plain text only.
    size_t n=0;bool tag=false;
    for(auto ch:s){
        if(ch==L'<')tag=true;
        if(!tag)s[n++]=iswspace(ch)?L' ':ch;
        if(ch==L'>'){tag=false;s[n++]=L' ';}
    }
    s.resize(n);
    s.erase(std::unique(s.begin(),s.end(),[](auto a,auto b){return a==L' ' && b==L' ';}),s.end());
    auto first=s.find_first_not_of(L' ');
    if(first==wstring::npos)return {};
    s=s.substr(first,s.find_last_not_of(L' ')-first+1);
    for(auto [key,value]:{std::pair{L"&amp;",L"&"},{L"&#8217;",L"’"},{L"&#039;",L"'"},{L"&quot;",L"\""},{L"&nbsp;",L" "}}){
        for(auto at=s.find(key);at!=wstring::npos;at=s.find(key,at+1))s.replace(at,wcslen(key),value);
    }
    return s;
}
Tick published(const wstring& date){
    // RFC 822. Respect explicit offsets including Japan Standard Time.
    auto d=date.find(L',');
    if(d==wstring::npos)return 0;
    int day,year,h,m,s;wchar_t month[4]{},zone[8]{};
    if(swscanf(date.c_str()+d+1,L"%d %3ls %d %d:%d:%d %7ls",&day,month,&year,&h,&m,&s,zone)!=7)return 0;
    wstring suffix=L"Z";
    if(wcscmp(zone,L"GMT") && wcscmp(zone,L"UTC")){
        if(wcslen(zone)!=5 || (*zone!=L'+' && *zone!=L'-') || wcsspn(zone+1,L"0123456789")!=4)return 0;
        suffix=wstring(zone,3)+L":"+wstring(zone+3);
    }
    auto i=std::wstring_view(L"JanFebMarAprMayJunJulAugSepOctNovDec").find(month);
    if(i==std::wstring_view::npos || i%3 || year<2000 || year>2200)return 0;
    return iso(format(L"%04d-%02d-%02dT%02d:%02d:%02d",year,int(i/3)+1,day,h,m,s)+suffix);
}
vector<Item> parse(const string& xml){
    if(xml.empty() || xml.size()>1024*1024)return {};
#ifdef __APPLE__
    auto reader=std::make_unique<IXmlReader>(xml,24);
#else
    std::unique_ptr<IStream,Release> input(SHCreateMemStream(
        reinterpret_cast<const BYTE*>(xml.data()),UINT(xml.size())));
    IXmlReader* raw=nullptr;
    if(!input || FAILED(CreateXmlReader(__uuidof(IXmlReader),reinterpret_cast<void**>(&raw),nullptr)))return {};
    std::unique_ptr<IXmlReader,Release> reader(raw);
    if(FAILED(reader->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit)) ||
       FAILED(reader->SetProperty(XmlReaderProperty_MaxElementDepth,24)) ||
       FAILED(reader->SetInput(input.get())))return {};
#endif
    vector<Item> items;
    Item current;wstring field,body;bool inItem=false;
    XmlNodeType node;
    while(reader->Read(&node)==S_OK && items.size()<120){
        UINT depth=0;reader->GetDepth(&depth);
#ifndef __APPLE__
        // XmlLite counts the element itself on the closing tag.
        if(node==XmlNodeType_EndElement && depth)--depth;
#endif
        const wchar_t* value=nullptr;UINT count=0;
        if(node==XmlNodeType_Element || node==XmlNodeType_EndElement){
            if(reader->GetQualifiedName(&value,&count)!=S_OK)continue;
            std::wstring_view key(value,count);
            if(depth==2 && key==L"item"){
                if(node==XmlNodeType_Element){current={};inItem=!reader->IsEmptyElement();}
                else if(inItem){
                    if(newsLanguage::tag(current.language)!=newsLanguage::Match::Other)
                        items.push_back(std::move(current));
                    inItem=false;
                }
            }else if(inItem && depth==3){
                if(node==XmlNodeType_Element){
                    field.clear();body.clear();
                    if(!reader->IsEmptyElement() && (key==L"title" || key==L"link" || key==L"pubDate" ||
                       key==L"description" || key==L"source" || key==L"category" || key==L"language"))field=key;
                }else if(!field.empty()){
                    auto s=plain(std::move(body));
                    if(field==L"title")current.title=clean(s,220);
                    else if(field==L"link")current.link=s;
                    else if(field==L"pubDate")current.published=s;
                    else if(field==L"source")current.publisher=clean(s,90);
                    else if(field==L"language")current.language=s;
                    else if(field==L"description")current.description=clean(s,220);
                    else if(current.tags.size()<24)current.tags.push_back(words(s));
                    field.clear();
                }
            }
        }else if(!field.empty() && depth==4 && (node==XmlNodeType_Text || node==XmlNodeType_CDATA) &&
                 reader->GetValue(&value,&count)==S_OK && body.size()<4096){
            body.append(value,std::min<size_t>(count,4096-body.size()));
        }
    }
    return items;
}

struct City {Place place;wstring key;};
vector<City> coverage(const Source& source){
    search::Atlas catalog;
    search::addPlaces(catalog,{L"",source.lat,source.lon},source.coverage,true);
    vector<City> cities;
    std::map<wstring,unsigned> best;
    if(source.japan){
        // National reports may name a city whose name is also used by a
        // much smaller neighborhood. Prefer the most prominent namesake.
        search::Atlas nationwide;
        search::addPlaces(nationwide,{L"",source.lat,source.lon},900);
        for(auto& label:nationwide)best[label.place.name]=std::max(best[label.place.name],label.rank);
    }
    for(auto& label:catalog){
        auto& p=label.place;
        if(p.name.size()<4 || (!source.japan && !source.ny && (p.lat<32.54 || p.lon> -114.6)))continue;
        // A Tokyo neighborhood can share the name of a distant city.
        // National and regional headlines don't reliably disambiguate it.
        if(source.japan && (label.rank<135 || best[p.name]>label.rank))continue;
        if(source.ny && p.name==L"NEW YORK CITY")cities.push_back({p,L" NYC "});
        if(source.ny && label.rank<135)continue;
        cities.push_back({p,words(p.name)});
    }
    std::stable_sort(cities.begin(),cities.end(),[](auto& a,auto& b){return a.key.size()>b.key.size();});
    return cities;
}
const Place* match(const Item& item,const vector<City>& cities){
    auto title=words(item.title),text=words(item.description);
    // A wire dateline alone says where a report was filed.
    if(text.rfind(L" TOKYO TR ",0)==0)text.erase(0,9);
    const Place* picked=nullptr;
    int best=0;
    for(auto& city:cities){
        const auto& k=city.key;
        auto named=[&](const wstring& s){
            auto pos=s.find(k);
            if(pos==wstring::npos || s.find(k+L"COUNTY ")==pos || s.find(k+L"PREFECTURE ")==pos ||
               s.find(k+L"ROAD ")==pos || s.find(k+L"STREET ")==pos || s.find(k+L"AVENUE ")==pos ||
               s.find(k+L"PREFECTURES ")==pos || (s.find(k+L"AND ")==pos && s.find(L" PREFECTURES ")!=wstring::npos))return false;
            if(s.find(k+L"S DEFENSE ")==pos || s.find(k+L"S FOREIGN POLICY ")==pos)return false;
            if(k==L" VISTA " && (s.find(L" CHULA VISTA ")!=wstring::npos ||
               s.find(L" BELLA VISTA ")!=wstring::npos))return false;
            // Avoid painting a city's namesake sports team at home.
            for(auto team:{L"LAKERS ",L"DODGERS ",L"CHARGERS ",L"PADRES ",L"RAMS ",L"DUCKS ",L"NETS ",L"YANKEES ",L"METS "})
                if(s.find(k+team)==pos)return false;
            if(k==L" ORANGE " || k==L" COMMERCE " || k==L" INDUSTRY " || k==L" BELL " ||
               k==L" CORONA " || k==L" VISTA " || k==L" HIGHLAND ")
                return s.find(L" IN"+k)!=wstring::npos || s.find(L" NEAR"+k)!=wstring::npos;
            return true;
        };
        bool tag=std::find(item.tags.begin(),item.tags.end(),k)!=item.tags.end();
        bool head=named(title),body=named(text);
        if(!tag && !head && !body)continue;
        auto score=8*int(head)+4*int(tag)+2*int(body);
        if(score>best){best=score;picked=&city.place;}
    }
    return picked;
}
vector<Contact> reports(const Source& source,const string& xml,Tick utc){
    auto items=parse(xml);
    if(items.empty())return {};
    auto cities=coverage(source);
    vector<Contact> result;
    for(auto& item:items){
        auto stamp=published(item.published);
        if(!stamp || stamp>utc+300 || stamp+storyLifetime<=utc || item.title.empty() ||
           item.link.rfind(wstring(L"https://")+source.host+L"/",0)!=0 || !reportUrl(item.link))continue;
        if(!newsLanguage::english(item.title))continue;
        if(!newsLanguage::english(item.description))item.description.clear();
        auto place=match(item,cities);
        if(!place)continue;
        Contact p;p.utc=stamp;p.name=item.title;p.brief=item.description;
        p.lat=place->lat;p.lon=place->lon;p.hasPin=true;
        p.subtitle=place->name+(source.japan?L", JP":source.ny?L", US":L", CA");
        p.incidentId=item.link;
        p.sources.push_back({source.publisher,item.link});
        putTime(p,L"PUBLISHED",stamp,true);
        p.more(L"Publisher",source.publisher);
        p.more(L"Headline",p.name);
        p.more(L"Feed excerpt",p.brief);
        p.more(L"Location quality",L"Approximate · matched city in the local feed");
        result.push_back(std::move(p));
    }
    return result;
}
void append(Instrument& v,Load get,const Config& c,int miles,Tick utc,std::set<wstring>& seen,const Place& origin){
    // Cache only parsed local reports. A pan can reuse the same metro
    // feeds without sending any coordinates or downloading another copy.
    struct Cache {Tick retry=0;vector<Contact> reports;};
    static Cache cache[std::size(outlets)];
    static std::mutex gate;
    for(size_t i=0;i<std::size(outlets);++i){
        const auto& source=outlets[i];
        if(distanceMiles(origin.lat,origin.lon,source.lat,source.lon)>source.coverage+std::min(source.coverage<50?40:300,miles))continue;
        auto add=[&](const vector<Contact>& stories){
            for(auto& story:stories){
                if(story.utc+newsHorizon(c)<=utc)continue;
                auto distance=distanceMiles(c.place.lat,c.place.lon,story.lat,story.lon);
                // The feed already included nearby cities. Keep their pins ready
                // for the next pan, outside the current widget's shortlist.
                if((distance>miles && !c.browsingMap) || !seen.insert(words(story.name)).second)continue;
                auto& p=(distance<=miles?v.points:v.mapExtras).emplace_back(story);
                p.miles=distance;p.bearing=bearingTo(c.place,p.lat,p.lon);
            }
        };
        if(get==downloadFeed){
            std::lock_guard<std::mutex> lock(gate);
            if(cache[i].retry>utc){add(cache[i].reports);continue;}
            cache[i].retry=utc+900;
        }
        auto xml=get(source.host,source.path);
        auto stories=reports(source,xml,utc);
        if(get!=downloadFeed){add(stories);continue;}
        std::lock_guard<std::mutex> lock(gate);
        // A missed poll must not blank the last good edition.
        if(xml.empty())cache[i].retry=utc+300;
        else if(!stories.empty())cache[i].reports=std::move(stories);
        add(cache[i].reports);
    }
}
}
