// Included by instruments.cpp. Only constant labels, byte counts and the
// arrival time cross the worker boundary. Never store a URL or response.
namespace {
struct FeedLabel {const wchar_t *host,*match,*provider,*topic;};
constexpr FeedLabel feeds[]{
    {L"www.japantimes.co.jp",L"/feed/",L"The Japan Times",L"Local news"},
    {L"www.tokyoreporter.com",L"/feed/",L"Tokyo Reporter",L"Local news"},
    {L"news.google.com",L"/rss/search",L"Google News RSS",L"Google News"},
    {L"abc7ny.com",L"/feed/",L"ABC7 NY",L"Local news"},
    {L"pix11.com",L"/news/",L"PIX11",L"Local news"},
    {L"abc7.com",L"/feed/",L"ABC7",L"Local news"},
    {L"abc30.com",L"/feed/",L"ABC30",L"Local news"},
    {L"www.mariposagazette.com",L"/feed/",L"Mariposa Gazette",L"Local news"},
    {L"sierranewsonline.com",L"/feed/",L"Sierra News Online",L"Local news"},
    {L"ktla.com",L"/news/",L"KTLA",L"Local news"},
    {L"www.latimes.com",L"/local/",L"LA Times",L"Local news"},
    {L"fox5sandiego.com",L"/news/",L"FOX 5",L"Local news"},
    {L"www.10news.com",L"/news/",L"10News",L"Local news"},
    {L"api.fairgazette.com",L"within",L"FairGazette",L"Local news"},
    {L"api.fairgazette.com",L"conflict",L"FairGazette",L"Conflict reports"},
    {L"api.fairgazette.com",L"cybersecurity",L"FairGazette",L"Cyber incidents"},
    {L"api.fairgazette.com",L"",L"FairGazette",L"World headlines"},
    {L"www.gdacs.org",L"",L"GDACS",L"Global disasters"},
    {L"api.worldbank.org",L"",L"World Bank",L"National economies"},
    {L"services9.arcgis.com",L"hokepoints",L"IMF PortWatch",L"Maritime chokepoints"},
    {L"eonet.gsfc.nasa.gov",L"",L"NASA EONET",L"Natural events"},
    {L"cwwp2.dot.ca.gov",L"",L"Caltrans",L"Traffic cams"},
    {L"api.open511.gov.bc.ca",L"",L"DriveBC",L"Highway incidents"},
    {L"api.adsbdb.com",L"",L"ADSBdb",L"Aircraft details"},
    {L"www.wikidata.org",L"",L"Wikidata",L"Map"},
    {L"ais.openwaters.io",L"/v1/vessels/",L"Open Waters",L"Ship details"},
    {L"api.adsb.lol",L"",L"adsb.lol",L"Flight grid"},
    {L"www.adsb.lol",L"",L"adsb.lol",L"World flights"},
    {L"ais.openwaters.io",L"",L"OpenWaters",L"Marine traffic"},
    {L"celestrak.org",L"",L"CelesTrak",L"Satellites"},
    {L"ll.thespacedevs.com",L"",L"Space Devs",L"Rocket launches"},
    {L"lldev.thespacedevs.com",L"",L"Space Devs",L"Rocket launches"},
    {L"api.ipify.org",L"",L"ipify",L"Public IP"},
    {L"api6.ipify.org",L"",L"ipify",L"Public IP"},
    {L"api.open-meteo.com",L"cloud_cover",L"Open-Meteo",L"Cloud cover"},
    {L"api.open-meteo.com",L"pressure_msl",L"Open-Meteo",L"Air pressure"},
    {L"api.open-meteo.com",L"",L"Open-Meteo",L"Weather"},
    {L"air-quality-api.open-meteo.com",L"pm2_5",L"Open-Meteo",L"Air quality"},
    {L"air-quality-api.open-meteo.com",L"",L"Open-Meteo",L"Air pollution map"},
    {L"geocoding-api.open-meteo.com",L"",L"Open-Meteo",L"Location"},
    {L"earthquake.usgs.gov",L"",L"USGS",L"Earthquakes"},
    {L"volcanoes.usgs.gov",L"",L"USGS",L"Volcanoes"},
    {L"www.hamqsl.com",L"",L"HamQSL",L"HF propagation"},
    {L"api.aprs.world",L"",L"APRS World",L"APRS traffic"},
    {L"APRS-IS",L"",L"APRS-IS",L"APRS traffic"},
    {L"services.swpc.noaa.gov",L"",L"NOAA SWPC",L"Solar activity"},
    {L"aviationweather.gov",L"/metar",L"NOAA AWC",L"Airport weather"},
    {L"aviationweather.gov",L"",L"NOAA AWC",L"Weather stations"},
    {L"services.arcgis.com",L"",L"CA DWR",L"Reservoirs"},
    {L"services1.arcgis.com",L"CellularTowers",L"HIFLD",L"Cell towers"},
    {L"services1.arcgis.com",L"",L"HIFLD",L"AM / FM radio"},
    {L"services3.arcgis.com",L"Perimeters",L"NIFC",L"Fire boundaries"},
    {L"services3.arcgis.com",L"",L"NIFC",L"Active fires"},
    {L"firms.modaps.eosdis.nasa.gov",L"",L"NASA FIRMS",L"Fire hotspots"},
    {L"api.wxalerts.org",L"",L"WxAlerts",L"Lightning"},
    {L"api.wildfiredata.dev",L"",L"Wildfire",L"Smoke"},
    {L"api.rainviewer.com",L"",L"RainViewer",L"Weather radar"},
    {L"tilecache.rainviewer.com",L"",L"RainViewer",L"Weather radar"},
    {L"www.ndbc.noaa.gov",L"",L"NOAA NDBC",L"Ocean buoys"},
    {L"api.tidesandcurrents.noaa.gov",L"",L"NOAA CO-OPS",L"Tides"},
    {L"api.weather.gov",L"",L"NWS",L"Weather alerts"},
    {L"www.imis.bfs.de",L"",L"BfS",L"Radiation"},
    {L"ssd-api.jpl.nasa.gov",L"",L"NASA JPL",L"Asteroids"},
    {L"ssd.jpl.nasa.gov",L"VECTORS",L"NASA JPL",L"Juno"},
    {L"ssd.jpl.nasa.gov",L"",L"NASA JPL",L"Voyager"},
    {L"naif.jpl.nasa.gov",L"",L"NASA NAIF",L"Juno"},
    {L"eyes.nasa.gov",L"",L"NASA JPL",L"Deep Space Network"},
    {L"sicto.si",L"",L"SIS",L"Reentries"},
    {L"api.ioda.inetintel.cc.gatech.edu",L"",L"IODA",L"Internet outages"},
    {L"www.submarinecablemap.com",L"",L"TeleGeog.",L"Subsea cables"},
    {L"www.caiso.com",L"fuelsource",L"CAISO",L"Generation mix"},
    {L"www.caiso.com",L"stats.txt",L"CAISO",L"Grid capacity"},
    {L"www.caiso.com",L"",L"CAISO",L"Grid load"},
    {L"api-v3.amtraker.com",L"",L"Amtraker",L"Trains"},
    {L"rata.digitraffic.fi",L"",L"Fintraffic",L"Trains"},
    {L"media.chp.ca.gov",L"",L"CHP",L"Highway incidents"},
    {L"tfr.faa.gov",L"",L"FAA",L"Flight restrictions"},
    {L"local",L"/api/ps",L"Ollama",L"Local inference"},
    {L"local",L"/prompt",L"ComfyUI",L"Local inference"},
    {L"local",L"/metrics",L"llama.cpp",L"Local inference"},
    {L"NUT",L"",L"NUT",L"UPS telemetry"},
};
struct Receipt {const FeedLabel* feed; Tick utc; size_t bytes;};
struct Inbox {
    std::array<Receipt,SessionLog::limit> items;
    uint64_t count=0,bytes=0;
};
std::mutex inboxMutex;
Inbox inbox;
}
void recordReceipt(std::wstring_view host,std::wstring_view path,size_t bytes){
    if(!bytes)return;
    for(auto& feed:feeds){
        if(host!=feed.host || (*feed.match && path.find(feed.match)==path.npos))continue;
        std::lock_guard lock(inboxMutex);
        inbox.items[inbox.count++%inbox.items.size()]={&feed,utcSeconds(),bytes};
        inbox.bytes+=bytes;
        return;
    }
}
void Instruments::note(wstring title,wstring text,Tick utc,Tick eventAt){
    auto& rows=events.entries;
    if(rows.size()==SessionLog::limit)rows.pop_back();
    rows.insert(rows.begin(),{std::move(title),std::move(text),utc,eventAt,0});
    logChanged=true;
}
void Instruments::collectReceipts(){
    Inbox batch;
    {
        std::lock_guard lock(inboxMutex);
        if(!inbox.count)return;
        batch=inbox;
        inbox.count=inbox.bytes=0;
    }
    events.responses+=batch.count;
    events.bytes+=batch.bytes;
    auto& rows=events.entries;
    auto start=batch.count>batch.items.size()?batch.count-batch.items.size():0;
    for(auto i=start;i<batch.count;++i){
        auto& receipt=batch.items[i%batch.items.size()];
        auto& feed=*receipt.feed;
        // A mosaic of radar tiles or a set of FAA schedules is one update.
        // Combine its receipts even if another worker finished between them.
        auto bytes=receipt.bytes;
        for(auto it=rows.begin();it!=rows.end();++it){
            if(receipt.utc>it->utc+5)break;
            if(it->bytes && it->utc<=receipt.utc && it->source==feed.provider && it->detail==feed.topic){
                bytes+=it->bytes;
                rows.erase(it);
                break;
            }
        }
        note(feed.provider,feed.topic,receipt.utc);
        rows.front().bytes=bytes;
    }
}
