// Synthetic reports use reserved domains. The tests never open a browser.
static int testRegionalFeeds(){
    const auto pathTraffic=settingsPath(false)+format(L".traffic-test-%lu",GetCurrentProcessId());
    {
        auto f=_wfopen(pathTraffic.c_str(),L"wb");CHECK(f);
        fputs(R"({"instruments":{"Highway traffic":false,"Road cameras":true,"Local news":true}})",f);
        fclose(f);
        Config upgraded;
        CHECK(loadConfig(pathTraffic,upgraded));
        CHECK(!upgraded.on(Road) && !upgraded.on(Roads) && upgraded.on(RoadCameras));
        CHECK(upgraded.on(GoogleNews));
        upgraded.setReading(GoogleNews,false);
        upgraded.setReading(Roads,true);upgraded.setReading(RoadCameras,false);
        CHECK(saveConfig(pathTraffic,upgraded));
        Config restored;
        CHECK(loadConfig(pathTraffic,restored));
        CHECK(!restored.on(Road) && restored.on(Roads) && !restored.on(RoadCameras) && !restored.on(GoogleNews));
        DeleteFileW(pathTraffic.c_str());
    }
    Config c;c.selectMode(NewsMode);c.place={L"Port City",33.4,-117.2};
    c.browsingMap=c.fullMap=true;
    CHECK(c.enabled.count()==5 && c.on(GoogleNews) && c.on(WorldNews) && c.on(LocalNews) && c.on(CyberNews) && c.on(ConflictNews));
    CHECK(!reportUrl(L"file:///x") && !reportUrl(L"https://bad.test@other.test/url") &&
          !reportUrl(L"https://127.0.0.1/a") && !reportUrl(L"https://bad.test/a b") &&
          !reportUrl(L"https://bad.test\\share") && reportUrl(L"https://paper.example/path?a=1&b=2"));
    Tick utc=parseLaunchTime(L"2026-12-20T12:00:00Z");
    // A publisher can have local stories even when the general index
    // returns no matches. Require a city, a dated item and a trusted link.
    {
        auto rss=[](const wchar_t* h,const wstring&)->string{
            if(wstring(h)==L"abc7.com")return R"(<rss><channel>
                <item><title>Street fair in Los Angeles</title><description><![CDATA[<p>Arts &amp; music</p>]]></description>
                <pubDate>Sun, 20 Dec 2026 10:00:00 +0000</pubDate><link>https://abc7.com/post/test/</link></item>
                <item><title>Las autoridades cierran una carretera en Los Angeles</title>
                <pubDate>Sun, 20 Dec 2026 10:00:00 GMT</pubDate><link>https://abc7.com/post/es/</link></item>
                <item><title>Officials announce new roads in Los Angeles</title><language>es-MX</language>
                <pubDate>Sun, 20 Dec 2026 10:00:00 GMT</pubDate><link>https://abc7.com/post/lang/</link></item>
                <item><title>Overseas</title><pubDate>Sun, 20 Dec 2026 10:00:00 GMT</pubDate><link>https://abc7.com/post/elsewhere/</link></item>
                <item><title>Los Angeles</title><pubDate>Sun, 20 Dec 2026 10:00:00 GMT</pubDate><link>https://abc7.com.invalid/foo</link></item>
                </channel></rss>)";
            if(wstring(h)==L"www.japantimes.co.jp")return R"(<rss><channel><item>
                <title>Concert in Tokyo</title><pubDate>Sun, 20 Dec 2026 19:00:00 +0900</pubDate>
                <link>https://www.japantimes.co.jp/test/</link></item></channel></rss>)";
            return {};
        };
        auto region=c;
        region.windowAspect=1.42;region.windowRadius=62;
        region.place={L"Coast",33.399,-117.557};
        auto edition=getViews(LocalNews,region,utc,rss);
        CHECK(edition.count(LocalNews) && edition.at(LocalNews).points.size()==1);
        auto& la=edition.at(LocalNews).points.front();
        CHECK(la.hasPin && la.utc==utc-7200 && la.brief==L"Arts & music" && la.subtitle==L"LOS ANGELES, CA");
        region.place={L"Tokyo",35.337,139.499};region.windowRadius=110;
        auto japan=getViews(LocalNews,region,utc,rss);
        CHECK(japan.count(LocalNews) && japan.at(LocalNews).points.size()==1);
        CHECK(japan.at(LocalNews).points[0].utc==la.utc && japan.at(LocalNews).points[0].subtitle==L"TOKYO, JP");
        auto filtered=std::make_unique<FullMapView>();filtered->windowed=true;
        Model snapshot;snapshot.instruments=edition;region.place={L"Coast",33.399,-117.557};
        filtered->manual.miles=region.windowRadius=62; // Match the viewport used to fetch the LA article.
        for(int hours:{1,24,48,72}){
            region.windowMinutes=hours*60;
            filtered->collect(snapshot,region,utc+47*3600,1000);
            CHECK(filtered->targets.size()==1); // Sparse area can use earlier news.
            filtered->collect(snapshot,region,utc+24*3600,1000);
            CHECK(filtered->targets.size()==1);
        }
    }
    // Synthetic personal RSS. The query must contain public city names
    // only. Feed labels do not identify a story's location by themselves.
    {
        static wstring path;
        static string xml;
        auto rss=[](const wchar_t* host,const wstring& q)->string{
            if(wstring(host)!=L"news.google.com")return {};
            path=q;return xml;
        };
        auto item=[](string title,string id,string date="20 Dec 2026 10:00:00 GMT"){
            return "<item><title>"+title+" - Paper</title><pubDate>Sun, "+date+
                "</pubDate><source url=\"https://paper.example\">Paper</source>"
                "<link>https://news.google.com/rss/articles/"+id+"</link></item>";
        };
        xml="<rss><channel>"+item("Fair in Nairobi","1")+item("Fair in Nairobi","2")+
            item("Nairobi United wins","3")+item("Unclear report","4")+
            item("Event in Nairobi","5","19 Dec 2026 02:00:00 GMT")+
            "<item><title>In Nairobi</title><pubDate>Sun, 20 Dec 2026 09:00:00 GMT</pubDate>"
            "<source>Bad</source><link>https://news.google.com.evil.test/rss/articles/6</link></item></channel></rss>";
        auto area=c;area.windowRadius=50;area.place={L"PRIVATE INPUT",-1.283,36.817};
        auto google=getViews(GoogleNews,area,utc,rss);
        CHECK(path.find(L"NAIROBI")!=wstring::npos && path.find(L"gl=KE")!=wstring::npos);
        CHECK(path.find(L"PRIVATE")==wstring::npos && path.find(L"36.817")==wstring::npos);
        auto& list=google.at(GoogleNews).points;
        CHECK(path.find(L"when%3A30d")!=wstring::npos);
        CHECK(list.size()==4 && list.back().utc+86400<utc && list[0].hasPin && list[0].name==L"Fair in Nairobi");
        CHECK(list[0].sources.front().title==L"Paper" && !list[1].hasPin && !list[2].hasPin);
        area.place={L"Japan",35.68,139.69};
        area.language=Language::Japanese;
        xml="<rss><channel>"+item("東京で交通規制","7")+item("La police ferme plusieurs rues à Tokyo","71")+
            item("The city opens a new park in Tokyo","72")+"</channel></rss>";
        auto tokyo=getViews(GoogleNews,area,utc,rss);
        CHECK(tokyo.at(GoogleNews).points.size()==1 && tokyo.at(GoogleNews).points.front().hasPin);
        CHECK(path.find(L"TOKYO")!=wstring::npos && path.find(L"hl=en-US&gl=US&ceid=US%3Aen")!=wstring::npos);
        // Search can find a place with no matching built-in city point.
        area.place={L"Mariposa",37.48494,-119.96628,L", California, US"};
        area.windowRadius=2.7;
        xml="<rss><channel>"+item("Mariposa residents gather for the annual market","12","26 Nov 2026 10:00:00 GMT")+
            item("Officials close a lane on Mariposa Road","13")+
            item("New funding for schools in Mariposa County","14")+
            item("Reports of a traffic collision near Mariposa, Stockton on Sunday","16")+
            item("Mariposa residents gather for a parade","15","19 Nov 2026 10:00:00 GMT")+"</channel></rss>";
        auto small=getViews(GoogleNews,area,utc,rss);
        auto& town=small.at(GoogleNews).points;
        CHECK(path.find(L"Mariposa")!=wstring::npos && path.find(L"California")!=wstring::npos);
        CHECK(town.size()==4 && town.front().utc>town.back().utc && town.back().hasPin);
        CHECK(!town[0].hasPin && !town[1].hasPin && !town[2].hasPin && town.back().utc+7*86400<utc);
        area.newsTown=area.place;
        area.place=offsetPlace(area.place,.2,.25);area.newsSweep=1;
        CHECK(getViews(GoogleNews,area,utc,rss).at(GoogleNews).points.size()==4);
        CHECK(path.find(L"community")!=wstring::npos && path.find(L"Mariposa")!=wstring::npos);
        // No prior selection. Panning alone should discover the same town.
        area.newsTown={};area.newsSweep=0;
        auto pan=getViews(GoogleNews,area,utc,rss);
        CHECK(path.find(L"MARIPOSA")!=wstring::npos && path.find(L"%22CA%22")!=wstring::npos);
        CHECK(pan.at(GoogleNews).points.back().hasPin);
        area.sparseNews=false;
        getViews(GoogleNews,area,utc,rss);
        CHECK(path.find(L"when%3A1d")!=wstring::npos);
        area.newsTown={};area.sparseNews=true;
        area.windowRadius=25;area.place={L"map",37.485,-119.966};area.windowAspect=1.4;
        std::set<wstring> towns;
        for(area.newsSweep=0;area.newsSweep<6;++area.newsSweep){
            getViews(GoogleNews,area,utc,rss);
            towns.insert(path);
        }
        CHECK(towns.size()>=3);
        area.newsSweep=0;
        area.place={L"Texas",33.744,-96.187};area.windowRadius=2000;area.windowAspect=1.33;
        CHECK(localNewsMiles(area)>3300);
        std::set<wstring> queries;
        for(area.newsSweep=0;area.newsSweep<12;++area.newsSweep){
            getViews(GoogleNews,area,utc,rss);
            queries.insert(path);
        }
        CHECK(queries.size()>=6);
        area.browsingMap=false;
        CHECK(localNewsMiles(area)==50);
        area.place={L"NYC",40.711,-74.027};
        xml="<rss><channel>"+item("Bridge in Hoboken, NJ","8")+item("Fair in New York City","9")+"</channel></rss>";
        auto widget=getViews(GoogleNews,area,utc,rss);
        auto& nearby=widget.at(GoogleNews).points;
        CHECK(nearby.size()==2 && nearby[0].hasPin && nearby[1].hasPin && nearby[0].miles<nearby[1].miles);
        CHECK(nearby[0].subtitle==L"NEW YORK CITY, US");
        xml="<rss><channel>"+item("Bridge in Hoboken","10")+"</channel></rss>";
        CHECK(!getViews(GoogleNews,area,utc,rss).at(GoogleNews).points.front().hasPin);
    }
    // Same projection and viewing area as a continental US map. Check
    // the query planner without spending the user's network allowance.
    {
        Config area=c;area.place={L"US",37.685,-97.158};
        area.windowAspect=1544./1126;area.windowRadius=1280;area.windowDensity=512;
        for(auto id:{Aircraft,Marine,Aprs}){
            double reach=id==Aircraft?250:id==Marine?marineRadius(area.place,1280):500;
            MapSweep sweep;
            bool west=false,east=false,south=false;
            std::set<unsigned> cells;
            for(int i=0;i<18;++i){
                auto p=sweep.next(area,id,reach);
                CHECK(p.valid() && sweep.matches(area));
                double distance=distanceMiles(area.place.lat,area.place.lon,p.lat,p.lon);
                if(!i)CHECK(distance<.1);
                unsigned cell=area.extraCapacity().polar(distance,bearingTo(area.place,p.lat,p.lon));
                CHECK(cell!=MapArea::outside);
                cells.insert(cell);
                west|=p.lon< -114;
                east|=p.lon> -84;
                south|=p.lat<34;
            }
            CHECK(west && east && south && cells.size()>=7);
            auto pan=area;pan.place={L"Pacific",36,179.8};
            CHECK(!sweep.matches(pan) && sweep.next(pan,id,reach).lon==pan.place.lon);
            for(int i=0;i<10;++i)CHECK(sweep.next(pan,id,reach).valid());
            pan.browsingMap=false;
            for(int i=0;i<4;++i)CHECK(sweep.next(pan,id,reach).lon==pan.place.lon);
        }
        auto snapshots=std::make_unique<Model>();
        area.setAllReadings(false);
        for(auto id:{Aircraft,Marine,Aprs})area.setReading(id,true);
        auto& air=snapshots->air;air.center=area.place;air.feed.ok=true;air.stamp=utc;
        auto& sea=snapshots->marine;sea.center=area.place;sea.feed.ok=true;sea.stamp=utc;
        auto& radio=snapshots->instruments[Aprs];radio.kind=Instrument::Map;radio.stamp=utc;
        // Verify that a sparse region survives an overloaded central feed
        // even when the last input is much farther away than the 512th.
        for(int i=0;i<904;++i){
            double miles=i<900?1+i*.02:900,bearing=i<900?90:(i-900)*90;
            auto name=std::to_wstring(i);
            Flight a;a.call=name;a.address=i+1;a.miles=miles;a.bearing=bearing;
            air.feed.mapPlanes.push_back(a);
            Vessel b;b.call=name;b.mmsi=100000000+i;b.speed=15;b.miles=miles;b.bearing=bearing;b.seen=utc;
            sea.feed.mapShips.push_back(b);
            Contact p;p.name=name;p.utc=utc;p.miles=miles;p.bearing=bearing;radio.points.push_back(p);
        }
        auto v=std::make_unique<FullMapView>();v->windowed=true;v->manual.miles=1280;
        v->resize(1800,1126,0);v->collect(*snapshots,area,utc,1000);
        for(auto id:{Aircraft,Marine,Aprs}){
            int shown=0,distant=0;
            for(auto& t:v->targets)if(t.type==id){++shown;distant+=t.item.miles>800;}
            CHECK(shown==512 && distant==4);
        }
        auto pin=v->targets.front().key();v->manual.selected=pin;
        area.windowDensity=10;v->collect(*snapshots,area,utc,2000);
        CHECK(v->targets.size()==30);
        CHECK(std::count_if(v->targets.begin(),v->targets.end(),[&](auto& t){return t.key()==pin;})==1);
        Instrument next;next.kind=Instrument::Map;
        Contact updated;updated.name=L"12";updated.utc=utc+5;updated.miles=1020;
        next.points.push_back(updated);
        mergeMapSamples(next,radio,Aprs,area,utc+5);
        CHECK(next.points.size()+next.mapExtras.size()==512);
        int matches=0;
        for(auto* list:{&next.points,&next.mapExtras})for(auto& pt:*list)if(pt.name==updated.name){
            CHECK(pt.utc==updated.utc && pt.miles==1020);++matches;
        }
        CHECK(matches==1);
        Instrument expired;mergeMapSamples(expired,next,Aprs,area,utc+905);
        CHECK(expired.points.empty() && expired.mapExtras.empty());
    }
    // Three independent traffic sources must keep their earlier fixes
    // even when following checks fill the cache with other regions.
    {
        auto traffic=c;traffic.place={L"US",37.685,-97.158};
        traffic.windowRadius=1280;traffic.windowAspect=1.37;traffic.windowDensity=512;
        traffic.setAllReadings(false);traffic.setReading(Aircraft,true);traffic.setReading(Marine,true);
        auto m=std::make_unique<Model>();auto& air=m->air;auto& sea=m->marine;
        search::History history;ManualMap screen;screen.miles=1280;
        for(int i=0;i<7;++i){
            double x=i==0?-1150:i==1?1150:0,y=i==2?-640:0;
            air.center=sea.center=offsetPlace(traffic.place,x,y);
            air.feed.ok=sea.feed.ok=true;air.stamp=sea.stamp=utc+20*i;
            air.feed.mapPlanes.clear();sea.feed.mapShips.clear();
            for(int j=0;j<512;++j){
                Flight f;f.call=L"TEST";f.address=i*512+j+1;f.miles=10;f.bearing=10;
                air.feed.mapPlanes.push_back(f);
                Vessel b;b.call=L"TEST";b.mmsi=100000000+f.address;b.seen=sea.stamp;b.speed=5;b.miles=10;
                sea.feed.mapShips.push_back(b);
            }
            history.refresh(*m,traffic,screen,air.stamp);
        }
        auto view=std::make_unique<FullMapView>();view->windowed=true;view->manual=screen;
        view->resize(1800,1126,0);view->collect(*m,traffic,utc+121,123000);
        for(auto id:{Aircraft,Marine}){
            int west=0,east=0,south=0,center=0;
            for(auto& t:view->targets)if(t.type==id){
                if(t.east< -800)++west;else if(t.east>800)++east;
                else if(t.north< -400)++south;else ++center;
            }
            CHECK(west==128 && east==128 && south==128 && center==128);
        }
    }
    // Even with density at minimum a crowd of central headlines must not
    // push all the visible outlying locations off a wide map.
    {
        auto area=c;area.windowDensity=10;area.windowRadius=2000;area.place={L"US",33.744,-96.187};
        Model batch;
        auto& reports=batch.instruments[GoogleNews];
        for(int i=0;i<24;++i){
            Contact p;p.name=std::to_wstring(i);p.utc=utc-i;p.hasPin=true;
            p.lat=area.place.lat;p.lon=i<22?area.place.lon:i==22?-117:-75;
            reports.points.push_back(p);
        }
        auto view=std::make_unique<FullMapView>();view->windowed=true;view->manual.miles=2000;
        view->resize(1500,900,0);view->collect(batch,area,utc,1000);
        CHECK(view->targets.size()==10);
        CHECK(std::count_if(view->targets.begin(),view->targets.end(),
            [](auto& t){return std::abs(t.east)>800;})==2);
    }
    // Count the shortfall once across the whole News group. Old pins
    // from other regions never count, and 30 days is the hard ceiling.
    {
        Config region=c;region.windowDensity=512;
        Model data;
        int n=0;
        for(auto id:{WorldNews,LocalNews,GoogleNews,CyberNews,ConflictNews}){
            for(int j=0;j<13;++j){
                Contact p;p.name=std::to_wstring(++n);p.hasPin=true;
                p.lat=region.place.lat;p.lon=region.place.lon;
                p.utc=utc-(j==0?120:j==12?storyLifetime:86400+n*100);
                data.instruments[id].points.push_back(p);
            }
        }
        auto v=std::make_unique<FullMapView>();v->windowed=true;v->resize(1240,740,0);
        v->collect(data,region,utc,100);
        CHECK(v->targets.size()==newsGoal);
        for(auto& t:v->targets)CHECK(t.item.utc+86400+2000>=utc);
        region.windowMinutes=48*60;
        v->collect(data,region,utc,200);
        CHECK(v->targets.size()==60);
        region.alertsOnly=true;region.windowMinutes=60;
        v->collect(data,region,utc,300);
        CHECK(v->targets.empty());
    }
    // Use repeatable seeds to exercise both paired and solo starts.
    {
        bool pair=false,solo=false;
        for(unsigned n=1;n<=40;++n){
            auto view=std::make_unique<FullMapView>();view->windowed=true;
            view->cueRandom.seed(n);view->resize(1240,740,0);view->utc=utc;
            Contact p;p.name=L"Report";p.utc=utc;
            view->targets.push_back({LocalNews,p,0,0,0});
            p.name=L"Watch";p.utc=utc+3600;
            view->targets.push_back({Alerts,p,0,0,0});
            view->targets[0].plotted.east=-30;view->targets[1].plotted.east=30;
            view->inspect(1);view->inspect(1000);
            CHECK(!view->comments.empty());
            if(view->comments.size()==2){
                pair=true;CHECK(view->comments[0].opened==view->comments[1].opened);
                CHECK(view->comments[0].target!=view->comments[1].target);
            }else solo=true;
        }
        CHECK(pair && solo);
    }
    // A news-only backlog used to open each story as soon as the last
    // one closed. Exercise both short gaps and complete pauses with a
    // nonempty queue, including the final animation frames.
    {
        auto v=std::make_unique<FullMapView>();v->windowed=true;
        v->resize(1240,740,0);v->utc=utc;v->cueRandom.seed(51);
        for(int i=0;i<40;++i){
            Contact p;p.name=L"Headline "+std::to_wstring(i);p.utc=utc-i;
            v->targets.push_back({LocalNews,p,0,0,0});
        }
        Tick lastClose=0,firstOpen=0;
        unsigned count=0,quick=0,pauses=0;
        for(Tick now=100;count<40 && now<1000000;now+=100){
            v->inspect(now);
            if(now<lastClose)CHECK(v->comments.size()==1 && v->comments.front().opened==firstOpen);
            if(v->comments.empty())continue;
            auto& card=v->comments.front();
            if(card.opened==now){
                if(lastClose){
                    auto gap=now-lastClose;
                    CHECK(gap<=10100);
                    quick+=gap<2000;
                    pauses+=gap>=6000;
                }
                ++count;
                firstOpen=now;
            }
            lastClose=card.until;
            if(now==firstOpen+400)CHECK(!card.transitioning(now) && lastClose>=now+10360);
        }
        CHECK(count==40 && quick && pauses);
    }
    // News alone can still arrive in pairs. With a second kind of report
    // available, prefer that over a second headline.
    for(bool mixed:{false,true}){
        bool paired=false;
        for(unsigned seed=1;seed<=40 && !paired;++seed){
            auto v=std::make_unique<FullMapView>();v->windowed=true;
            v->manual.miles=50; // Keep both test positions in frame.
            v->resize(1580,830,0);v->utc=utc;v->cueRandom.seed(seed);
            Contact a;a.name=L"West";a.utc=utc;
            Contact b;b.name=L"East";b.utc=utc-1;
            v->targets={{LocalNews,a,0,0,0},{WorldNews,b,0,0,0}};
            v->targets[0].plotted.east=-53;v->targets[1].plotted.east=53;
            if(mixed){
                Contact quake;quake.name=L"Quake";quake.utc=utc-2;quake.strength=4.5;
                v->targets.push_back({Quakes,quake,0,0,0});
            }
            v->inspect(100);v->inspect(1000);
            if(v->comments.size()!=2)continue;
            paired=true;
            CHECK(v->comments[0].target==0 && v->comments[1].target==size_t(mixed?2:1));
            v->inspect(1400);
            CHECK(v->comments.size()==2);
            if(!mixed){
                v->inspect(11400);
                CHECK(v->comments.size()==2 && !v->animating());
            }
        }
        CHECK(paired);
    }
    // A nearer moving marker can cross a headline after both have opened.
    // Even if the feed reorders, the headline keeps its original clock.
    {
        auto v=std::make_unique<FullMapView>();v->windowed=true;
        v->resize(1240,740,0);v->utc=utc;v->cueRandom.seed(1);
        Contact report;report.name=L"Local story";report.utc=utc;
        Contact boat;boat.name=L"Rescue";boat.utc=utc;boat.responder=true;
        v->targets={{LocalNews,report,0,0,0},{Marine,boat,0,0,0}};
        v->manual.miles=50;
        v->targets[1].plotted.east=45;
        v->inspect(100);v->inspect(1000);
        v->inspect(1380);
        if(v->comments.size()==1)v->inspect(v->nextCue);
        CHECK(v->comments.size()==2);
        std::swap(v->targets[0],v->targets[1]);
        v->targets[0].plotted.east=0;
        v->manual.miles=51;
        v->inspect(9500);
        CHECK(v->comments.size()==1 && v->comments[0].target==1 && v->comments[0].opened==1000);
    }
    // Replay a full backlog without replacement. A late story takes
    // the next slot even midway through a shuffled round.
    {
        std::set<size_t> firstReplays;
        for(unsigned seed=1;seed<=12;++seed){
            auto v=std::make_unique<FullMapView>();v->windowed=true;
            v->resize(1240,740,0);v->utc=utc;v->cueRandom.seed(seed);
            auto addStory=[&](int n){
                Contact p;p.name=L"Story "+std::to_wstring(n);p.utc=utc-n;
                v->targets.push_back({LocalNews,p,0,0,0});
            };
            for(int n=0;n<6;++n)addStory(n);
            std::set<size_t> seen;
            Tick end=0;
            int round=0;
            for(Tick t=100;t<600000 && round<3;t+=100){
                v->inspect(t);
                if(v->comments.empty())continue;
                auto card=v->comments.front();
                if(card.opened==t){
                    if(seen.empty() && round){
                        CHECK(t>=end+30000 && t<end+30100);
                        if(round==1)firstReplays.insert(card.target);
                    }
                    if(round==1 && seen.size()==1)CHECK(card.target==6);
                    CHECK(seen.insert(card.target).second);
                    if(round==1 && seen.size()==1)addStory(6);
                    if(seen.size()==size_t(round?7:6)){++round;seen.clear();}
                }
                end=card.until;
            }
            CHECK(round==3);
        }
        CHECK(firstReplays.size()>1);
    }
    // The same service craft must not preempt a new story. Silence is
    // counted from the last card of the entire round, including late news.
    {
        auto view=std::make_unique<FullMapView>();
        view->windowed=true;view->resize(1240,740,0);view->utc=utc;
        CHECK(std::abs(view->sideWidth*view->unit-242)<1);
        view->cueRandom.seed(21);
        Contact boat;boat.name=L"CG TEST";boat.responder=true;boat.trackId=321;boat.utc=utc-20;
        view->targets.push_back({Marine,boat,0,0,0});
        view->inspect(100);view->inspect(1000);
        CHECK(view->comments.size()==1);
        view->targets[0].item.utc=utc;view->manual.miles=62;
        view->inspect(21000);view->inspect(23000);
        CHECK(view->comments.empty());
        Contact article;article.name=L"Local report";article.utc=utc-1800;
        view->targets.push_back({LocalNews,article,0,0,0});
        view->inspect(25000);
        CHECK(view->comments.size()==1 && view->comments.front().target==1);
        view->inspect(25400);
        Tick closed=view->comments[0].until;
        view->inspect(closed+29999);CHECK(view->comments.empty());
        view->inspect(closed+30000);CHECK(view->comments.size()==1 && view->comments[0].target==0);
    }
    {
        auto view=std::make_unique<FullMapView>();
        view->windowed=true;view->resize(1240,740,0);view->utc=utc;
        Contact q;q.name=L"Quake";q.strength=3.0;q.utc=utc;
        view->targets.push_back({Quakes,q,0,0,0});
        view->inspect(100);view->inspect(1000);CHECK(view->comments.empty());
        view->targets.front().item.strength=3.1;view->inspect(2200);CHECK(view->comments.size()==1);
        auto area=std::make_shared<FlightArea>();area->id=L"1/0001";
        area->windows={{utc+60,utc+600}};
        Contact tfr;tfr.restriction=area;tfr.name=L"Restriction";
        view->targets={{FlightRestrictions,tfr,0,0,0}};
        view->inspect(22000);CHECK(view->comments.empty());
        view->utc=utc+60;view->inspect(24000);CHECK(view->comments.size()==1);
        view->utc=utc+600;view->inspect(25000);CHECK(view->comments.empty());
    }
    // Routine observations can fill an empty close-up but never take
    // priority over a story, supply an alert, or fill a continent-wide map.
    for(int mode=0;mode<4;mode++){
        auto view=std::make_unique<FullMapView>();
        view->windowed=true;view->resize(1240,740,0);view->utc=utc;
        view->manual.miles=mode==2?500:3;view->config.alertsOnly=mode==1;
        Contact plane;plane.name=L"TEST";plane.utc=utc;
        view->targets={{Aircraft,plane,0,0,0}};
        if(mode==3){
            Contact story;story.name=L"News";story.utc=utc-180;
            view->targets.push_back({LocalNews,story,0,0,0});
        }
        view->inspect(100);view->inspect(1000);
        if(mode==1 || mode==2)CHECK(view->comments.empty());
        else{
            CHECK(view->comments.size()==1);
            CHECK(view->targets[view->comments.front().target].type==(mode==3?LocalNews:Aircraft));
        }
    }
    // Two notices at the same location must remain independently clickable
    // even when all transient headline cards are gone.
    {
        auto wall=std::make_unique<SaverFrame>();auto& map=wall->survey;
        map.windowed=true;Model sampleAlerts;auto area=c;area.setAllReadings(false);area.setReading(Alerts,true);
        Contact wind;wind.name=L"Wind advisory";wind.incidentId=L"wind";wind.utc=utc+3600;
        wind.lat=area.place.lat;wind.lon=area.place.lon;wind.fields.push_back({L"ISSUED",L"",L"",utc-7200,true});
        auto& warnings=sampleAlerts.instruments[Alerts];warnings.kind=Instrument::Table;
        warnings.points.push_back(wind);wind.name=L"Flood watch";wind.incidentId=L"flood";warnings.points.push_back(wind);
        for(auto stamp:{100,1000,22000,43000})CHECK(wall->render(sampleAlerts,area,1240,740,utc,stamp));
        CHECK(map.comments.empty() && map.targets.size()==2 && wall->picks.callouts.empty());
        for(auto& t:map.targets){
            auto hit=wall->picks.nearest(map.left+map.mapWidth/2.f+float(t.plotted.east*map.mapHeight/(2*map.radius)),
                                         map.top+map.mapHeight/2.f,6);
            CHECK(hit && hit->key==t.key());
        }
        area.windowMinutes=60;
        CHECK(wall->render(sampleAlerts,area,1240,740,utc,45000) && map.targets.empty());
        area.windowMinutes=1440;
        CHECK(wall->render(sampleAlerts,area,1240,740,utc+3600,46000) && map.targets.empty());
    }
    static std::string sample;
    static wstring path;
    auto read=[](const wchar_t*,const wstring& request){
        if(request.find(L"/v1/stories")==0)path=request;
        return sample;
    };
    auto article=[](std::string name,bool located){
        return std::string(R"({"headline":")")+name+R"(","summary":"A Port City event","fairgazette_url":"https://fairgazette.com/s/example)"+std::to_string(name.size())+R"(",
            "articles":[{"source_id":"a","source_name":"A","canonical_url":"https://a.example/1"},
                        {"source_id":"b","source_name":"B","canonical_url":"https://b.example/2"},
                        {"source_id":"c","source_name":"C","canonical_url":"https://c.example/3"}],
            "primary_lat":33.4,"primary_lng":-117.2,
            "last_updated_at":"2026-12-20T11:55:15.678Z","locations":)"+
            (located?R"([{"role":"incident","text":"Port City, US","is_primary":true,"granularity":"city","confidence":0.9,"lat":33.4,"lng":-117.2}])":"[]")+"}";
    };
    sample="{\"stories\":["+article("Port City evacuation order issued",true)+","+
        article("Port City parade",true)+","+article("Forecast",false)+"]}";
    auto world=getViews(WorldNews,c,utc,read);
    CHECK(world.at(WorldNews).points.size()==3);
    auto& cards=world.at(WorldNews).points;
    CHECK(cards.front().hasPin && !cards.back().hasPin && cards[0].sources.size()==4);
    CHECK(alertObject(WorldNews,cards[0],utc) && !alertObject(WorldNews,cards[1],utc));
    CHECK(!alertObject(WorldNews,cards[0],utc+10800));
    CHECK(getViews(CyberNews,c,utc,read).at(CyberNews).points.empty());
    auto local=c;local.browsingMap=false;
    CHECK(getViews(LocalNews,local,utc,read).at(LocalNews).points.size()==2);
    CHECK(path.find(L"50mi")!=wstring::npos);
    local.place={L"Other",48,-120};
    CHECK(getViews(LocalNews,local,utc,read).at(LocalNews).points.empty());
    // Headlines and excerpts can have different languages even when
    // several publishers all contributed to the same story.
    {
        auto english=article("Officials report a data breach in Port City",true);
        english.replace(english.find("A Port City event"),17,"Los vecinos reciben ayuda tras las inundaciones");
        english.insert(english.find("\"source_id\""),"\"language\":\"en-GB\",");
        english.insert(english.rfind("\"source_id\""),"\"language\":\"es\",");
        auto foreign=article("Los residentes denuncian los cortes de luz en Port City",true);
        foreign.insert(foreign.find("\"source_id\""),"\"language\":\"en\",");
        auto tagged=article("Officials report a data breach on Friday in Port City",true);
        tagged.insert(tagged.find("\"source_id\""),"\"language\":\"en\",");
        tagged.insert(tagged.find("\"source_id\":\"b\""),"\"language\":\"de\",");
        tagged.insert(tagged.find("\"source_id\":\"c\""),"\"language\":\"de\",");
        sample="{\"stories\":["+foreign+","+tagged+","+english+","+article("地元の最新ニュース",false)+"]}";
        for(auto id:{WorldNews,LocalNews,ConflictNews,CyberNews}){
            auto edition=getViews(id,c,utc,read);
            auto& items=edition.at(id).points;
            CHECK(items.size()==1 && items.front().brief.empty() && items.front().hasPin);
            CHECK(items.front().name==L"Officials report a data breach in Port City");
        }
    }
    // The map uses all placeable items and the original report times.
    // Refreshing a topic must not silently reset a story's age.
    auto recent=article("Port City event",true);
    recent.replace(recent.find("2026-12-20"),10,"2026-12-19");
    sample="{\"stories\":["+recent+"]}";
    auto prior=getViews(WorldNews,c,utc,read);
    CHECK(prior.at(WorldNews).points.size()==1);
    CHECK(getViews(WorldNews,c,utc+86400,read).at(WorldNews).points.size()==1);
    CHECK(getViews(WorldNews,c,utc+storyLifetime,read).at(WorldNews).points.empty());
    auto merged=world.at(WorldNews);
    retainMapStories(merged,prior.at(WorldNews),utc);
    retainMapStories(merged,prior.at(WorldNews),utc);
    CHECK(merged.mapExtras.size()==1);
    auto expired=world.at(WorldNews);
    retainMapStories(expired,prior.at(WorldNews),utc+storyLifetime);
    CHECK(expired.mapExtras.empty());
    sample="{\"stories\":[";
    for(int i=1;i<=16;++i)sample+=(i>1?",":"")+article("Port City "+std::string(i,'x'),true);
    sample+="]}";
    auto batch=getViews(WorldNews,c,utc,read);
    CHECK(batch.at(WorldNews).points.size()==12 && batch.at(WorldNews).mapExtras.size()==4);
    auto city=article("Street fair in Port City",true);
    city.replace(city.find("0.9"),3,"0.7");
    sample="{\"stories\":["+city+"]}";
    CHECK(getViews(LocalNews,c,utc,read).at(LocalNews).points.front().hasPin);
    Model m;m.instruments=world;
    auto frame=std::make_unique<SaverFrame>();
    auto& v=frame->survey;v.windowed=true;v.manual.miles=30;
    v.cueRandom.seed(7);
    auto render=[&](Tick now){return frame->render(m,c,1100,650,utc,now);};
    CHECK(render(100) && v.comments.empty());
    CHECK(render(1000) && v.targets.size()==2 && v.comments.size()==1);
    CHECK(v.animating() && frame->picks.callouts.empty());
    auto name=v.targets[v.comments[0].target].item.name;
    auto first=v.targets.front().item;
    CHECK(first.miles>.1 && first.miles<.8 && first.lat!=v.targets.back().item.lat);
    m.instruments[WorldNews]=merged;c.windowMinutes=5;
    CHECK(render(1500) && v.targets.size()==3 && v.targets.front().item.lat==first.lat);
    c.windowMinutes=72*60;
    CHECK(render(1600) && v.targets.size()==3);
    m.instruments=world;
    CHECK(v.comments.size()==1);
    auto end=v.comments.front().until;
    // The first fully open frame was late (1500). It gets ten whole
    // seconds with the same hit target before the exit animation begins.
    CHECK(end>=1500+10000+360 && end<=1500+11000+360);
    CHECK(!v.animating() && frame->picks.callouts.size()==1);
    auto hit=frame->picks.callouts.front().second.key;
    CHECK(render(11500) && v.comments.size()==1 && !v.comments.front().transitioning(11500));
    CHECK(frame->picks.callouts.size()==1 && frame->picks.callouts.front().second.key==hit);
    CHECK(render(end-50) && v.comments.size()==1 && v.comments[0].opened==1000 && v.animating());
    CHECK(render(end) && v.comments.empty());
    Tick secondStart=end;
    while(v.comments.empty() && secondStart<end+10000){
        secondStart+=250;
        CHECK(render(secondStart));
    }
    CHECK(v.comments.size()==1 && name!=v.targets[v.comments[0].target].item.name);
    v.manual.selected=v.targets[v.comments[0].target].key();
    CHECK(render(secondStart+500) && v.current() && !frame->picks.links.empty());
    auto pinned=v.current()->item.name;
    CHECK(render(43500) && v.current() && v.current()->item.name==pinned);
    // With sources far apart, enter one at a time. No second card
    // from the same category may appear while the first is open.
    c.setReading(Aprs,true);c.setReading(AirEmergency,true);c.place.lon+=.01;
    auto& radio=m.instruments[Aprs];radio.kind=Instrument::Map;
    Contact packet;packet.name=L"TEST";packet.miles=27;packet.bearing=90;packet.utc=utc-45;
    packet.aprs=std::make_shared<AprsReport>(AprsReport::World,L"Harbor report");
    radio.points.push_back(packet);
    Flight plane;plane.call=L"MEDICAL";plane.squawk=L"7700";plane.miles=27;plane.bearing=270;
    m.air.center=c.place;m.air.feed.ok=true;m.air.stamp=utc;
    m.air.feed.mapPlanes={plane};
    CHECK(render(44000) && v.comments.empty());
    CHECK(render(45000) && !v.comments.empty() && v.targets[v.comments[0].target].type==Aprs);
    auto initialCards=v.comments.size();
    CHECK(render(45350) && v.comments.size()==initialCards);
    if(initialCards==1){
        auto second=v.nextCue;
        CHECK(render(second) && v.comments.size()==2);
    }
    CHECK(v.comments.size()<=3);
    std::set<Metric> groups;
    for(auto& card:v.comments)CHECK(groups.insert(v.targets[card.target].type).second);
    c.setReading(Aprs,false);c.setReading(AirEmergency,false);
    c.alertsOnly=true;
    CHECK(render(65000) && v.targets.size()==1);
    c.alertsOnly=false;c.setAllReadings(false);c.setReading(AirEmergency,true);
    m.air.center=c.place;m.air.feed.ok=true;m.air.stamp=utc;
    Flight flight;flight.call=L"SAMPLE";flight.squawk=L"7700";flight.miles=5;
    m.air.feed.mapPlanes={flight,Flight{}};
    CHECK(render(66000) && v.targets.size()==1 && v.targets[0].type==AirEmergency);
    c.setReading(Aircraft,true);
    CHECK(render(67000) && v.targets.size()==1);
    m.air.stamp-=121;
    CHECK(render(67500) && std::none_of(v.targets.begin(),v.targets.end(),
        [&](auto& t){return t.type==AirEmergency || t.item.responder;}));
    c.setReading(Aircraft,false);
    CHECK(render(68000) && v.targets.empty());
    sample=R"({"features":[{"geometry":{"type":"Point","coordinates":[-117.2,33.4]},
        "properties":{"name":"Flood","alertlevel":"Orange","datemodified":"2026-12-20T10:00:00","eventtype":"FL"}}]})";
    auto hazards=getViews(Disasters,c,utc,read);
    {
        Config mapConfig;mapConfig.setAllReadings(false);mapConfig.setReading(Disasters,true);
        mapConfig.place=c.place;
        Model regions;regions.instruments=hazards;regions.viewUtc=utc;
        regions.instruments[Disasters].stamp=utc;
        ManualMap manual;
        search::History reports;
        reports.refresh(regions,mapConfig,manual,utc);
        regions.instruments.clear();
        reports.refresh(regions,mapConfig,manual,utc+1);
        CHECK(manual.recent && manual.recent->size()==1);
        CHECK(!search::reports(regions,mapConfig,L"Flood",manual.recent).empty());
        mapConfig.alertsOnly=true;
        CHECK(search::reports(regions,mapConfig,L"Flood",manual.recent).empty());
        reports.refresh(regions,mapConfig,manual,utc+storyLifetime+1);
        CHECK(reports.saved.empty());
    }
    CHECK(alertObject(Disasters,hazards.at(Disasters).points.front(),utc));
    CHECK(getViews(Disasters,c,utc+86400*8,read).empty());
    sample=R"({"events":[{"title":"Storm","categories":[{"id":"severeStorms","title":"Storms"}],
        "geometry":[{"type":"Point","coordinates":[-117,32],"date":"2026-12-20T09:00:00Z"},
                    {"type":"Point","coordinates":[-117,33],"date":"2026-12-20T11:00:00Z"}]}]})";
    auto events=getViews(NaturalEvents,c,utc,read);
    CHECK(events.at(NaturalEvents).points[0].lat==33);
    CHECK(alertObject(NaturalEvents,events.at(NaturalEvents).points[0],utc));
    std::cout<<"Regional feeds, article links, headline rotation, emergency filters and pinning passed."<<std::endl;
    return 0;
}
