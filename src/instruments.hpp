#pragma once
#include "hud.hpp"
#include <future>
#include <string_view>
namespace hud {
// Hold the longest available window in RAM. Changing the slider can
// reveal previously received news without fetching the edition again.
constexpr Tick storyLifetime=30*86400;
inline Tick newsHorizon(const Config& c){
    return c.browsingMap && !c.alertsOnly?storyLifetime:7*86400;
}
constexpr size_t newsGoal=22; // Roughly five minutes at the normal popup pace.
inline int localNewsMiles(const Config& c){
    if(!c.browsingMap)return 50;
    return int(std::clamp(std::ceil(c.windowRadius*std::hypot(1.,c.windowAspect)),2.,12450.));
}
// One query per scheduled check. This cursor belongs to the viewport,
// independent of the origin of the most recently returned snapshot.
struct MapSweep {
    Place origin;
    double radius=0,aspect=0;
    unsigned turn=0,pass=0;
    vector<Place> stops;
    bool matches(const Config& c)const;
    Place next(const Config& c,Metric id,double reach);
};
void mergeMapSamples(Instrument& next,const Instrument& previous,Metric id,const Config& c,Tick utc);
void retainMapStories(Instrument& next,const Instrument& previous,Tick utc);
constexpr Tick unixBase=11644473600ULL;
constexpr double deg=3.14159265358979323846/180.;
using std::string;
using std::string_view;
using Load=string (*)(const wchar_t*,const wstring&);
// A fixed, read-only request. The rail provider needs no local coordinates.
inline constexpr char railQuery[]=R"({"query":"{currentlyRunningTrains{trainNumber departureDate trainType{name trainCategory{name}} operator{shortCode} trainLocations(orderBy:{timestamp:DESCENDING},take:2){speed timestamp location}}}"})";
inline bool finnishRail(const Place& p){return p.lat>=57 && p.lat<=72.5 && p.lon>=15 && p.lon<=37;}
inline bool northAmericanRail(const Place& p){return p.lon>=-170 && p.lon<=-50 && p.lat>=22 && p.lat<=65;}
// A public number repeats each day. Prefix the service with the operator
// and date so another day's train cannot inherit this run's trail.
inline unsigned railId(const wstring& run){
    unsigned value=0;
    for(auto ch:run)value=value*131+unsigned(ch);
    return run.empty()?0:value?value:1;
}
string downloadFeed(const wchar_t* host,const wstring& path);
string terrainData(int z,int x,int y,unsigned& retry);
vector<uint32_t> terrainTile(int z,int x,int y,unsigned& retry);
wstring streetVersion(const string& json);
string streetData(const wstring& path,unsigned& retry);
string downloadLookup(const wchar_t* host,const wstring& path,unsigned& retry);
void recordReceipt(std::wstring_view host,std::wstring_view path,size_t bytes);
struct RegistryFacts {
    vector<FieldValue> fields;
    wstring source;
    unsigned retry=0;
};
RegistryFacts lookupFacts(Metric type,unsigned track,Load get=downloadFeed);
// A lookup receives only the public identity of a selected object. Never
// pass it packet text, a receiver's private notes or the user's location.
struct MapSubject {
    Metric type=Count;
    unsigned track=0;
    Place object;
    wstring code;
    Language language=Language::English;
    wstring cacheKey()const;
};
RegistryFacts objectFacts(const MapSubject& subject,Load get=downloadFeed);
string wikiData(const wstring& path,unsigned& retry);
bool cruiseMmsi(unsigned id);
wstring fromBytes(string_view s);
wstring remaining(Tick t,Tick utc);
double bearingTo(const Place& p,double lat,double lon);
std::pair<double,double> coordinatesAtOffset(const Place& origin,double east,double north);
Place offsetPlace(const Place& origin,double east,double north);
void relocateReport(const Place& from,const Place& to,double& miles,double& bearing);
vector<string> columns(string_view s,char sep=',');
string tile(char tag,const Place& p={},double range=470);
const vector<vector<POINT>>& continents();
struct PassData {Series series;};
void clocks(Series& cards,const Config& c,Tick utc);
void ephemeris(Series& cards,const Place& p,Tick utc);
struct StationView {
    static constexpr int radius=500;
    Place center;
    // Offsets in miles from the sub-satellite point, east and north positive.
    struct Point {float east,north;};
    std::array<Point,33> track{};
    unsigned id=0;
    double altitudeKm=0,speedKmS=0;
};
Instrument followStation(const SatelliteSky& sky,Tick utc);
struct StarView {
    // Zenith at (0,0), radius 1 at the horizon. East is left looking up.
    struct Dot {float x,y,mag;};
    struct Figure {
        wstring name;
        vector<std::pair<Dot,Dot>> lines;
        double score=0;
    };
    vector<Dot> stars;
    vector<Figure> figures;
    double sunAltitude=0;
};
Instrument starChart(const Place& place,Tick utc);

// Normalized full-sky panorama seen looking inward along the city's
// vertical. Separate from the local, upward-facing sky chart.
struct WorldSky {
    using Dot=StarView::Dot;
    struct Body {Dot point;const wchar_t* name;};
    vector<Dot> stars;
    vector<StarView::Figure> figures;
    vector<Body> bodies,bright;
};
WorldSky worldSky(const Place& place,Tick utc);

struct StationPass {
    Contact contact;
    Satellite::Offset ahead;
    vector<Satellite::Offset> path;
};
vector<StationPass> stationPasses(const SatelliteSky& sky,const Place& city,Tick utc,bool paths);
Series stationViews(Metric feed,const Config& c,Tick utc);
void appendDsnHistory(Instrument& current,const Instrument& previous);
Instrument readDsn(const string& xml,Tick utc);
struct JovianView {
    struct Position {double x=0,y=0,z=0;};
    struct State {Tick utc;Position km,velocity;};
    struct Marker {float x=0,y=0;bool hidden=false;};
    vector<State> orbit;
    vector<std::pair<int,Tick>> perijoves;
    Marker craft;
    std::array<Marker,4> moons{};
    bool tracked=false,outside=false;
    float northAngle=0,radius=0;
    Tick nextObservation=0;
    double lat=0,lon=0;
};
Instrument junoView(Load get,const Place& place,Tick utc);
void projectJuno(Instrument& view,const Place& place,Tick utc);
Series getViews(Metric feed,const Config& c,Tick utc,Load get=downloadFeed);
RegionalLayers fetchLayers(RegionalLayers current,const Place& place,Tick utc,bool clouds,
                           const vector<wstring>& incidents,Load get=downloadFeed);
Series parseTelemetry(const wstring& path,Metric feed,const Config& c,Tick utc);
wstring telemetryPath();
struct AprsReport {
    enum Source {World,Stream,Csv} source;
    static constexpr size_t visibleLines=5;
    static constexpr Tick lineSeconds=2, edgeSeconds=4;
    wstring title,text,packet;
    vector<wstring> lines,wideLines;
    AprsReport(Source source,wstring text,wstring packet={},wstring title=L"COMMENT");
    size_t scrollSteps(bool fullMap=false) const {
        size_t count=fullMap?wideLines.size():lines.size();
        return count>visibleLines?count-visibleLines:0;
    }
    Tick duration(bool fullMap=false) const {
        size_t count=fullMap?wideLines.size():lines.size();
        if(!count)return 4;
        auto steps=scrollSteps(fullMap);
        return steps?2*edgeSeconds+(steps-1)*lineSeconds:count<=3?5:7;
    }
    int firstLine(Tick elapsed,bool fullMap=false) const {
        if(lines.empty())return -1;
        if(elapsed<edgeSeconds)return 0;
        return int(std::min<Tick>(scrollSteps(fullMap),1+(elapsed-edgeSeconds)/lineSeconds));
    }
};
wstring aprsText(string_view bytes);
wstring recentAprsPackets(const wstring& call,Load get=downloadFeed);
Instrument aprsPositions(string_view packets,const Config& c,Tick utc);
Instrument readAprs(const Config& c,Tick utc);
void readUps(Instrument& v);
void sound(int kind);
struct EnergyMeter {
    struct Totals {double session=0,day=0,month=0;};
    std::array<Totals,4> wh{};
    unsigned date=0,source=0;
    Tick previous=0,lastWrite=0;
    double watts=0;
    vector<double> history;
    wstring path;
    bool dirty=false;
    void load(const wstring& file);
    void save();
    ~EnergyMeter(){save();}
    void update(Series& out,const Config& c,Tick utc,double cpu,double gpu);
};
Instrument powerPlants(const Place& place,MapArea capacity=0);
struct FlightArea : MapShape {
    struct Window { Tick start,end; };
    vector<Window> windows;
    wstring id,altitude;
    const Window* next(Tick utc) const {
        for(const auto& slot:windows)if(slot.end>utc)return &slot;
        return nullptr;
    }
};
MarineFeed parseCruiseReports(const string& body,const Place& center,Tick utc,const vector<unsigned>& ids);
MarineFeed cruiseShips(const Place& place,Tick utc,Load get=downloadFeed);
// The local box follows the camera. The passenger snapshot is global and
// remains usable while panning, so its timer is independent of local AIS.
struct CruiseService {
    std::future<MarineFeed> pending;
    MarineFeed local,global;
    Place requested,origin,localCenter;
    Tick next=0;
    void update(MarineGrid& sea,Tick now,bool showing,bool localChanged,size_t limit);
    MarineFeed combined(const Place& center,Tick utc,size_t limit) const;
};
Instrument flightRestrictions(const Place& place,Tick utc,Load get,MapArea area={});
void updateRestrictions(Instrument& v,Tick utc);
struct LocalReader {
    struct Impl;
    std::unique_ptr<Impl> impl;
    LocalReader();
    ~LocalReader();
    Series read(const Config& c,Tick utc,Metric selected,const ReadingSet* demand=nullptr);
};
// The full map has a fixed miles-per-pixel scale. Fit one circle to both
// the measured grid and the viewport, without stretching or repeating data.
// The compact card and an exact fit keep their original edge-to-edge field.
struct PollutionMask {
    float inverseSquare=0;
    PollutionMask(int width,int height,int range){
        constexpr float halfX=AirField::span/2.f,halfY=AirField::spacing*(AirField::rows/2);
        if(!range || !height || !width)return;
        float horizontal=float(range)*width/height;
        if(horizontal==halfX && range==halfY)return;
        float radius=std::min({horizontal,float(range),halfX,halfY});
        inverseSquare=1.f/(radius*radius);
    }
    float opacity(float east,float north)const{
        float r2=(east*east+north*north)*inverseSquare;
        // Smooth the outer 22 percent without a square root per pixel.
        float t=std::clamp((1-r2)*2.5f,0.f,1.f);
        return t*t*(3-2*t);
    }
};
bool mapSource(Metric id);
bool responseSymbol(wchar_t table,wchar_t code);
bool alertObject(Metric id,const Contact& point,Tick now);
struct Instruments {
    struct Task {
        std::future<Series> work;
        Metric feed=Count;
        Place origin;
        unsigned revision=0;
        bool browsing=false;
    };
    std::array<Task,2> tasks;
    std::future<RegionalLayers> layerTask;
    unsigned layerRevision=0;
    Tick nextClouds=0,nextBoundaries=0;
    std::array<Tick,EndMetric> due{},expires{};
    std::array<wstring,EndMetric> notices{};
    std::array<wstring,EndMetric> seen{};
    Place place;
    bool panned=false;
    ReadingSet mapFeeds,waitingForArea,loadingLayers,failedRequests,manualChecks;
    bool wasBrowsing=false;
    int lightningCoverage=0;
    std::array<int,EndMetric> newsCoverage{};
    std::array<unsigned,EndMetric> newsSweeps{};
    std::map<Metric,MapSweep> sweeps;
    std::array<Tick,EndMetric> areaBudget{};
    double nearParkRange=0;
    Language parkLanguage=Language::English;
    bool parkWindow=false;
    std::array<std::pair<double,double>,EndMetric> requestCenters{};
    ReadingSet waitingOnMap(const Config& c)const;
    std::array<Tick,EndMetric> lastRequest{};
    void refreshMapFeeds(const Config& c,Tick utc,bool moved);
    unsigned revision=0,filters=0;
    Metric requested=Count,last=Count;
    Tick requestedUntil=0,now=0,priorityAt=0,soundAt=0,clockAt=0;
    bool music=false,heat=false,useUtc=false;
    wstring launch,flight;
    SessionLog events;
    bool logChanged=false;
    LocalReader reader;
    std::future<Series> pcTask;
    void note(wstring title,wstring text,Tick utc,Tick eventAt=0);
    void collectReceipts();
    void show(Model& model,Metric id,Tick tick);
    ReadingSet demand;
    void plan(Model& model,const Config& c,Tick tick,bool hidden,const ReadingSet* wall);
    void update(Model& model,const Config& config,Settings& settings,Tick tick,const wstring& orbitPath,
                bool hidden=false,const ReadingSet* wall=nullptr);
    void transitions(Model& model,const Config& config,Tick tick);
};
} // namespace hud
