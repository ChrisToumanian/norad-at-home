#pragma once
#include "instruments.hpp"
#include <future>

namespace hud {
// Interpolate packed RGB without a per-channel loop. Weight runs from 0 to 256.
inline unsigned mixRgb(unsigned a,unsigned b,unsigned t){
    constexpr unsigned rb=0xff00ff;
    return ((((a&rb)*(256-t)+(b&rb)*t)>>8)&rb) |
           ((((a&0xff00)*(256-t)+(b&0xff00)*t)>>8)&0xff00);
}

// The same one-pixel field border stays put during a drag. Blend only
// the corner arcs, keeping the straight parts crisp at every DPI.
constexpr unsigned fieldBorder=0x343436;
inline void outlinePlot(uint32_t* first,int stride,int w,int h,int radius){
    constexpr uint32_t edge=0xff000000|fieldBorder;
    int r=std::min({radius,w/2,h/2});
    for(int y=0;y<h;y++){
        auto* row=first+size_t(y)*stride;
        if(y==0 || y==h-1)std::fill(row+r,row+w-r,edge);
        int dy=std::min(y,h-1-y);
        if(dy>=r){row[0]=row[w-1]=edge;continue;}
        for(int x=0;x<r;x++){
            double d=std::hypot(r-.5-x,r-.5-dy)-r+.5;
            if(d<=-1)continue;
            for(int i:{x,w-1-x}){
                unsigned base=d>0?0x181818:row[i];
                row[i]=0xff000000|mixRgb(base,fieldBorder,unsigned(256*std::max(0.,1-std::abs(d))));
            }
        }
    }
}

// The window sends a fixed camera and an optional selection. Track IDs
// survive moving reports and reordering. Stationary reports without an ID
// also include their location to distinguish repeated names.
struct MapKey {
    Metric type=Count;
    unsigned track=0;
    wstring name;
    int longitude=0,latitude=0;
    bool operator==(const MapKey& other) const {
        return type==other.type && track==other.track && name==other.name &&
               longitude==other.longitude && latitude==other.latitude;
    }
};
struct LastFix {
    Metric type;
    std::shared_ptr<const Contact> item;
};
using RecentFixes=std::shared_ptr<const vector<LastFix>>;
// Full-size maps share immutable coverage masks with the tile workers.
struct StreetRaster {
    int width=0,height=0;
    vector<unsigned char> ink;
    // Keep the source scale through a burst of wheel input. Every interim
    // frame samples this original mask, never an already stretched copy.
    double radius=0;
    Place center{};
    int padX=0,padY=0;
    std::shared_ptr<const StreetRaster> shore{};
    bool overlaps(const Place& place,double miles)const;
    unsigned char preview(double x,double y,int w,int h,double miles) const;
};
// The view shares the original pixels. Only a change of center needs a
// projection mesh, reused by the map worker and the mouse-drag preview.
struct RasterView {
    struct Point {float x,y;};
    std::shared_ptr<const StreetRaster> source;
    std::shared_ptr<const vector<Point>> grid;
    Place center;
    double radius=0;
    int w=0,h=0;
    void bind(std::shared_ptr<const StreetRaster> raster,const Place& place,int width,int height,double miles);
    unsigned char sample(double x,double y)const;
    unsigned char at(int x,int y)const;
    unsigned shoreColor(unsigned rgb,unsigned char value,size_t palette=Skin::Default)const;
    unsigned tint(unsigned rgb,unsigned char value,size_t palette=Skin::Default)const;
    unsigned streetColor(unsigned rgb,unsigned char value,size_t palette=Skin::Default)const;
};
// One session per interactive window. Only its renderer thread touches
// this ledger. Recreating a renderer for resize or minimize preserves it.
struct BulletinHistory {
    std::map<wstring,Tick> lastEnd;
    Tick pruneAt=0,nextCraft=0,roundStart=0,lastClose=0;
    Metric lastEvent=Count;
    wstring lastPublisher;
    std::array<wstring,3> lastCities{};
};
struct ManualMap {
    std::shared_ptr<BulletinHistory> bulletins=std::make_shared<BulletinHistory>();
    std::shared_ptr<const StreetRaster> streets,contours;
    RecentFixes recent{};
    static constexpr double homeRadius=homeMapMiles;
    double miles=homeRadius;
    float dpi=1;
    Metric layer=Count;
    Place startingCity; // Stays at its geographic position while the camera moves.
    MapKey selected;
    Place namedPin;
    wstring catalogShip{}; // A known vessel can have no reported position.
    // A remote hit can arrive before the regular area feed has caught up.
    std::shared_ptr<const Contact> searchReport;
    int scroll=0;
    vector<FieldValue> registry{};
    wstring attribution{};
    // A new selection starts at the top. Refreshes of the same report
    // leave the reader's place alone, including when registry data arrives.
    void setSelection(MapKey next={}){
        selected=std::move(next);namedPin={};searchReport.reset();catalogShip.clear();
        scroll=0;registry.clear();attribution.clear();
    }
    // Keep the farthest corner short of the antipode on ultrawide screens.
    static double limit(double w,double h){
        return std::min(2000.,12000./std::hypot(1.,w/std::max(1.,h)));
    }
    void zoom(double steps,double maximum=2000.){
        miles=std::clamp(miles*std::pow(1.25,-steps),1.,std::clamp(maximum,1.,2000.));
    }
};
// Hit coordinates travel with the actual pixels, not the next feed sample.
struct MapPicks {
    struct Mark {
        float x,y,heading;
        MapKey key;
        bool responder=false,unmeasuredFire=false;
        Glyph glyph=Glyph::Generic;
#ifndef __APPLE__
        void highlight(HDC dc,float x,float y,float size,bool scope) const;
#endif
    };
    vector<Mark> marks;
    vector<std::pair<RECT,Mark>> callouts;
    MapKey selected;
    MapSubject subject;
    // Clean rows beneath the stationary map legend, plus a bounded atlas
    // beyond the visible crop. Only the manual map needs a drag preview.
    struct Neighbor {float x,y,heading; Metric type; bool responder=false,unmeasuredFire=false; Glyph glyph=Glyph::Generic;};
    RECT inspector{},scrollTrack{},scrollThumb{};
    vector<std::pair<RECT,wstring>> links;
    int maxScroll=0,scrollPage=0;
    vector<Neighbor> neighbors;
    vector<uint32_t> underlay;
    std::shared_ptr<const MapLayer> vicinity;
    RasterView streets,contours,shore;
    double lat=0,lon=0,miles=0;
    float unit=1;
    int band=0;
    void drawNeighbors(vector<uint32_t>& pixels,double scale) const;
    RECT plot{};
    const Mark* nearest(float x,float y,float tolerance) const;
};

// Owned entirely by the renderer worker. Geographic offsets in miles,
// clockwise from true north, share the atlas' azimuthal projection.
struct FullMapView {
    struct Fix {double east=0,north=0; Tick stamp=0;double heading=-1;};
    struct Target {
        Metric type;
        Contact item;
        double east,north,heading;
        bool queued=false; // Still eligible for a highlight during this stop.
        vector<Fix> trail{};
        Fix plotted{},lead{};
        size_t segment=0;
        Tick moveStart=0;
        std::optional<Satellite::Offset> ahead{};
        Tick orbitEnd=0;
        bool cachedPin=false;
        bool orbital()const{return type==Satellites || type==CrewStations || type==Orbitals;}
        double buffered=0;
        // Windowed aircraft only. The trail remains measured positions.
        struct AirMotion {
            double speed=0,age=0,blend=0;
            static constexpr double horizon=2*FlightGrid::windowPoll/1000.+5.;
        } flight{};
        bool projecting()const{return flight.speed>0;}
        MapKey key() const;
        double remaining(Tick now) const;
        void start(Tick now,Tick utc);
        void record(Tick now,Tick utc,bool active,bool watching=false);
        bool interpolate(Tick now);
    };
    Config config;
    vector<Target> targets;
    // Non-geographic stops never participate in zoom bounds or map counts.
    vector<Target> orbitals,jupiter,planets;
    std::shared_ptr<const JovianView> jovian;
    static bool isScene(Metric id){return id==Orbitals || id==Juno || id==Planets;}
    const vector<Target>& subjects()const{return featured==Orbitals?orbitals:featured==Juno?jupiter:planets;}
    const Target* current()const;
    bool scenesAvailable()const{return !orbitals.empty() || !jupiter.empty() || !planets.empty();}
    vector<uint32_t> priorMap;
    bool restarted=false;
    vector<vector<POINT>> cables;
    struct CableSegment {float x,y,xx,yy;};
    vector<CableSegment> routes;
    void prepareRoutes();
    vector<uint32_t> radar;
    double radarRange=0;
    std::shared_ptr<const AirField> pollution,clouds;
    std::shared_ptr<const RegionalLayers::Boundaries> boundaries;
    Tick pollutionAt=0;
    std::array<Metric,3> upcoming{Count,Count,Count},priorQueue{Count,Count,Count};
    MapLayer base;
    std::shared_ptr<const MapLayer> vicinity;
    void prepareVicinity(MapPicks& picks);
    // One camera for the entire station stop, independent of live marker updates.
    struct Globe {
        struct Vector {double x,y,z;};
        Place center;
        Vector east{},north{},front{};
        MapLayer atlas;
        static Vector direction(double east,double north);
        Vector project(double east,double north) const;
        void orient(const Place& home,const vector<StationPass>& passes);
    } globe;
    bool globeActive=false;
    void prepareGlobe();

    std::future<MapLayer> preparing;
    int nextRange=0;
    std::shared_ptr<const AirField> nextAir;
    void prepareTerrain(bool aheadOnly);
    vector<uint32_t> header;
    int width=0,height=0,top=0,left=0,mapWidth=0,mapHeight=0,bars=0;
    bool widget=false;
    bool windowed=false;
    ManualMap manual;
    RasterView streetView,contourView,shoreView;
    void inspect(Tick now);

    // A single short-lived timeline, shared by all the window's callouts.
    struct CommentCard {
        size_t target;
        float left,top,width,height;
        Tick opened,until;
        static constexpr Tick reveal=320,retract=360;
        bool transitioning(Tick now)const{return now<opened+reveal || now+retract>=until;}
    };
    struct Cue {Tick opened=0,until=0;bool awaitingReveal=false;};
    std::map<wstring,Cue> played;
    Tick nextCue=0,nextNews=0;
    bool animatingCard=false;
    double cueRadius=0;
    std::minstd_rand cueRandom{unsigned(GetTickCount64())};
    vector<CommentCard> comments;
    void placeComments(Tick now);

    float unit=1,sideWidth=180,sideGap=16,stripHeight=0;
    Tick utc=0,phaseStart=0,focusAt=0,duration=0;
    double radius=0,from=0,to=0,home=0;
    bool moving=false;
    size_t focus=0,visible=0;
    unsigned position=0;
    Metric featured=Count,previousType=Count,incoming=Count;
    Tick fadeStart=0;
    float fade=1;
    bool tracking=false;
    WorldSky skyChart;
    vector<StationPass> stations;
    Tick chartAt=0,passesAt=0;
    bool hasPaths=false;
    int orbitInterval=0;
    float worldFade() const;
    float cloudOpacity() const;
    void prepareSpace();
    bool animating() const {return moving || fade<1 || tracking || orbitInterval || animatingCard;}
    int frameInterval() const;
    float opacity(Metric type) const;
    ReadingSet completed;
    bool singleCategory() const;
    bool inFrame(const Target& t)const;
    Metric nextType(double& goal,const ReadingSet& done,double atRadius)const;
    Metric nextType(double& goal)const {return nextType(goal,completed,radius);}
    void previewQueue();
    bool selectContact(Tick now);
    bool beginLayer(Metric id,Tick now);
    void zoomTo(double goal,Tick now);
    void collect(const Model& model,const Config& c,Tick utc,Tick now,bool forSearch=false);
    void resize(int w,int h,int stripCount,int cell=0,bool multipleRows=false);
    void advance(Tick now);
    double extent(const Target& t) const;
    void paint(vector<uint32_t>& pixels,Tick now,MapPicks* picks=nullptr);
};
}
