#include "full-map.hpp"
#include "phosphor.hpp"
#ifdef __APPLE__
#include "quartz.hpp"
#include <dispatch/dispatch.h>
#else
#include <objidl.h>
#include <gdiplus.h>
#endif
#include "map-symbols.hpp"
#include "counter.hpp"
#include "aero.hpp"
#include "amp.hpp"
#include "scope.hpp"
#include "quasar.hpp"
#include <set>
#include <atomic>
#include <cstring>

namespace hud {
bool StreetRaster::overlaps(const Place& place,double miles)const{
    // Keep local detail through small camera changes, never across a search
    // jump to an unrelated region. Compare with the original tile center.
    return center.valid() && radius>0 && distanceMiles(center.lat,center.lon,place.lat,place.lon)
        < radius*std::hypot(double(width)/(height-2*padY),1.)+miles;
}

// With a fixed center the map projection scales uniformly about the plot
// center. Take pixel centers into account, including on ultrawide displays.
unsigned char StreetRaster::preview(double x,double y,int w,int h,double miles) const{
    const double step=(height-2*padY)*miles/(h*radius);
    const double sx=(x+.5-w*.5)*step+(width-1)*.5;
    const double sy=(y+.5-h*.5)*step+(height-1)*.5;
    if(sx<-.5 || sx>=width-.5 || sy<-.5 || sy>=height-.5)return 0;
    int x0=std::max(0,int(sx)),y0=std::max(0,int(sy));
    int x1=std::min(x0+1,width-1),y1=std::min(y0+1,height-1);
    const auto* a=ink.data()+size_t(y0)*width;
    const auto* b=ink.data()+size_t(y1)*width;
    if(!(a[x0]|a[x1]|b[x0]|b[x1]))return 0;
    // Bit 7 distinguishes water from land. Interpolate the coverage of
    // each separately so a river edge never becomes a bright road.
    const double fx=std::max(0.,sx-x0),fy=std::max(0.,sy-y0);
    double land=0,water=0;
    auto add=[&](unsigned char v,double weight){
        (v&128?water:land)+=weight*(v&127);
    };
    add(a[x0],(1-fx)*(1-fy));add(a[x1],fx*(1-fy));
    add(b[x0],(1-fx)*fy);add(b[x1],fx*fy);
    int value=int(std::max(land,water)+.5);
    return static_cast<unsigned char>(value && water>land?128+value:value);
}

// Project a sparse mesh only while waiting for tiles at a new center.
// Extend it into the margin the user can expose with a second short drag.
static constexpr int meshCells=32,meshMargin=8,meshSide=meshCells+2*meshMargin+1;
void RasterView::bind(std::shared_ptr<const StreetRaster> raster,const Place& place,int width,int height,double miles){
    if(source==raster && w==width && h==height && miles==radius &&
       center.lat==place.lat && center.lon==place.lon)return;
    source=std::move(raster);grid.reset();
    w=width;h=height;radius=miles;center=place;
    if(!source || (source->center.lat==center.lat && source->center.lon==center.lon))return;
    auto mesh=std::make_shared<vector<Point>>(meshSide*meshSide);
    double scale=h/(2*radius);
    for(int j=0;j<meshSide;j++)for(int i=0;i<meshSide;i++){
        double x=(i-meshSide/2)*double(w)/meshCells;
        double y=(j-meshSide/2)*double(h)/meshCells;
        auto [lat,lon]=coordinatesAtOffset(center,x/scale,-y/scale);
        double d=distanceMiles(source->center.lat,source->center.lon,lat,lon)*scale;
        double a=bearingTo(source->center,lat,lon)*deg;
        (*mesh)[j*meshSide+i]={float(d*std::sin(a)-x),float(-d*std::cos(a)-y)};
    }
    grid=std::move(mesh);
}
unsigned char RasterView::sample(double x,double y)const{
    if(grid){
        double u=(x+.5)*meshCells/w+meshMargin,v=(y+.5)*meshCells/h+meshMargin;
        if(u<0 || v<0 || u>=meshSide-1 || v>=meshSide-1)return 0;
        auto p=grid->data()+int(v)*meshSide+int(u);
        double fx=u-int(u),fy=v-int(v);
        auto blend=[&](double a,double b,double c,double d){
            return (a+(b-a)*fx)*(1-fy)+(c+(d-c)*fx)*fy;
        };
        x+=blend(p->x,p[1].x,p[meshSide].x,p[meshSide+1].x);
        y+=blend(p->y,p[1].y,p[meshSide].y,p[meshSide+1].y);
    }
    return source->preview(x,y,w,h,radius);
}
unsigned char RasterView::at(int x,int y)const{
    if(grid || radius!=source->radius)return sample(x,y);
    auto& s=*source;
    int dw=s.width-2*s.padX,dh=s.height-2*s.padY;
    int a=s.padX+(w==dw?x:x*dw/w),b=s.padY+(h==dh?y:y*dh/h);
    return s.ink[size_t(b)*s.width+a];
}
unsigned RasterView::shoreColor(unsigned rgb,unsigned char value,size_t palette)const{
    // Outside the detailed patch keep the offline atlas. The low seven
    // bits hold shoreline coverage, the high bit identifies the sea.
    if(!value)return rgb;
    unsigned base=rgb&0xffffff;
    bool ocean=value&128;
    // The detailed and bundled shorelines must use the same water fill.
    const bool quasar=palette==Skin::Quasar,jet=palette==Skin::Jet;
    const unsigned sea=quasar?0x042e39:jet?0x0d0c24:0x051e2e;
    if(ocean && palette!=Skin::Techtronic && (base&255)<=31 && ((base>>8)&255)<24)rgb=sea;
    if(!ocean && base==sea)rgb=quasar?0x111111:jet?0x030308:0x050c12;
    int edge=(value&127)-1;
    return edge>0?mixRgb(rgb,quasar?0x00b2d1:jet?0x9189fa:0x68c7e9,edge*3/2):rgb;
}
unsigned RasterView::tint(unsigned rgb,unsigned char value,size_t palette)const{
    // Only tint bare terrain. Keep the stronger coastline and route colors.
    unsigned base=rgb&0xffffff;
    const bool quasar=palette==Skin::Quasar;
    if(value&128){
        if(base==(quasar?0x042e39u:palette==Skin::Jet?0x0d0c24u:0x051e2eu))
            return mixRgb(base,quasar?0x24b1cc:0x357692,value&127);
    }else if(value && (base&255)<=27 && ((base>>8)&255)<(quasar?25:21))
        return mixRgb(base,quasar?0x71b4c5:0x729581,quasar?value*5/4:value);
    return rgb;
}
unsigned RasterView::streetColor(unsigned rgb,unsigned char value,size_t palette)const{
    const bool quasar=palette==Skin::Quasar;
    if(value&128)return mixRgb(rgb,quasar?0x00a6c8:0x428fbd,(value&127)*2);
    // Waterways share the image but retain their own contrast.
    double fade=std::clamp((detailMapMiles-radius)/(detailMapMiles-4.),0.,1.);
    // Give major routes a little more contrast at regional scales.
    const double strength=.64+1.36*fade+std::max(0,int(value)-54)*.045*(1-fade);
    return mixRgb(rgb,quasar?0x81aabb:0xb3a083,unsigned(std::min(255.,value*strength)));
}

namespace {
constexpr double earthRadius=3958.76;
constexpr double worldEdge=earthRadius*180*deg; // antipode on the equidistant atlas
constexpr double spaceStart=3600;
float smooth(double t){
    t=std::clamp(t,0.,1.);
    return float(t*t*(3-2*t));
}
constexpr double nearRadius=12;
constexpr Tick dwell=4000;
constexpr Tick minimumStop=10000;
constexpr Tick flightHistory=FlightGrid::interval/1000;
// Keep the flight lead-in independent of the user's highlight count.
constexpr double flightPass=32.;
wstring upper(wstring value){
    CharUpperBuffW(value.data(),DWORD(value.size()));
    return value;
}
wstring distance(double d){
    return format(d<10?L"%.2f":d<100?L"%.1f":L"%.0f",d);
}
void atLocation(Contact& item,const Place& origin,double lat,double lon){
    item.miles=distanceMiles(origin.lat,origin.lon,lat,lon);
    item.bearing=bearingTo(origin,lat,lon);
}
}

// Back time is measured in report seconds. At nominal cadence there is
// still a short buffer left when the next fix arrives. Coast to a stop over
// the last two seconds if no further observation follows.
double FullMapView::Target::remaining(Tick now)const{
    if(!buffered || now<moveStart)return 0;
    // Stretch a single fix across the visit while waiting for a second
    // position. Once the burst delivers fixes, follow their native cadence.
    double span=type==Aircraft?(trail.size()==1?flightPass:12.):64.;
    double left=span-double(now-moveStart)/1000.;
    if(left<=-1)return 0;
    if(left<1)left=.25*(left+1)*(left+1);
    return buffered*left/span;
}

// First turn: use recent real fixes if available. Otherwise back up along
// the reported course for a short lead-in, never beyond the observation.
// The estimated point is separate from the recorded wake.
void FullMapView::Target::start(Tick now,Tick utc){
    buffered=0;lead={};moveStart=now;
    // A train can turn at a switch. Draw only measured fixes, never a
    // synthetic lead-in or an estimated position on another track.
    if(trail.empty() || item.speedKt==0 || type==Rail)return;
    auto& fix=trail.back();
    if(fix.stamp>utc || utc-fix.stamp>(type==Aircraft?flightHistory:120))return;
    const double span=type==Aircraft?(trail.size()==1?16.:12.):64.;
    if(trail.size()>=2){
        buffered=std::min(span,double(fix.stamp-trail[trail.size()-2].stamp));
    }else if(fix.stamp>Tick(span) && fix.heading>=0 && item.speedKt>0 && item.speedKt<=(type==Aircraft?950:100)){
        double d=item.speedKt*1.150779448*span/3600;
        lead={fix.east-d*std::sin(fix.heading*deg),fix.north-d*std::cos(fix.heading*deg),
              fix.stamp-Tick(span),fix.heading};
        buffered=span;
    }
}

// At harbor speeds several minutes of observations can still fit under
// the ship icon. Keep longer histories on the manual map, in RAM only.
static Tick historySeconds(Metric id){return id==Aircraft || id==AirEmergency?12*60:id==Rail?20*60:45*60;}
void FullMapView::Target::record(Tick now,Tick utc,bool active,bool watching){
    if(!item.trackId || !item.utc)return;
    const bool aircraft=type==Aircraft || type==AirEmergency;
    watching=watching && (aircraft || type==Marine || type==Rail);
    const Tick lifetime=type==Rail?1200:watching?historySeconds(type):type==Aircraft?flightHistory:300;
    while(!trail.empty() && trail.front().stamp+lifetime<utc)trail.erase(trail.begin());
    if(trail.empty()){buffered=0;flight={};segment=0;plotted={east,north,item.utc,heading};}
    if(item.utc+lifetime<utc || (!trail.empty() && item.utc<=trail.back().stamp))return;
    if(!trail.empty()){
        const auto& last=trail.back();
        double gap=std::hypot(east-last.east,north-last.north);
        if(gap<.001 && !(watching && aircraft))return;
        Tick dt=item.utc-last.stamp;
        // Cruise reports arrive about five minutes apart, often with
        // different AIS ages. Break the line on long gaps or jumps.
        Tick maximum=watching?(item.glyph==Glyph::Cruise?900:360):(type==Aircraft?30:180);
        if(type==Rail)maximum=660;
        if(dt>maximum || gap>.05+dt*(aircraft?.36:type==Rail?.10:.04))trail.clear();
        else if(type==Rail && heading<0 && gap>.02)
            heading=std::fmod(360.+std::atan2(east-last.east,north-last.north)/deg,360.);
    }
    if(trail.size()>=(watching?48u:8u))trail.erase(trail.begin());
    if(watching && aircraft){
        // Advance the old course to the exact arrival time. The first
        // frame of the new course starts at that same screen position.
        bool continuous=!trail.empty() && projecting();
        if(continuous)interpolate(now);
        const Fix fix{east,north,item.utc,heading};
        trail.push_back(fix);
        segment=trail.size()-1;buffered=0;moveStart=now;flight={};
        double age=double(utc-std::min(utc,item.utc));
        if(!active || age>=AirMotion::horizon || !(heading>=0 && heading<=360) ||
           !(item.speedKt>0 && item.speedKt<=950)){
            plotted=fix;lead={};return;
        }
        flight.speed=item.speedKt*1.150779448/3600.;
        flight.age=age;
        if(continuous){
            double distance=age*flight.speed;
            double miss=std::hypot(plotted.east-east-distance*std::sin(heading*deg),
                                   plotted.north-north-distance*std::cos(heading*deg));
            // Ease ordinary course corrections. A genuinely lost track
            // should reacquire at the new fix instead of racing across miles.
            if(miss<=std::max(.1,flight.speed*12)){
                lead=plotted;
                flight.blend=std::clamp(miss*6/flight.speed,4.,20.);
            }
        }
        interpolate(now);
        return;
    }
    // Add the unplayed fraction so an update never jumps to the end of
    // the previous segment. A late report cannot invent a path across a gap.
    double pending=remaining(now);
    trail.push_back({east,north,item.utc,heading});
    if(!active){buffered=0;segment=0;return;}
    if(trail.size()==1 || !pending || item.speedKt==0)start(now,utc);
    else{
        buffered=pending+double(item.utc-trail[trail.size()-2].stamp);
        moveStart=now;
    }
}

bool FullMapView::Target::interpolate(Tick now){
    if(orbital()){
        if(!ahead || orbitEnd<=moveStart)return false;
        double f=std::min(1.,double(now-std::min(now,moveStart))/(orbitEnd-moveStart));
        plotted.east=lead.east+(ahead->east-lead.east)*f;
        plotted.north=lead.north+(ahead->north-lead.north)*f;
        return now<orbitEnd;
    }
    if(trail.empty())return false;
    plotted=trail.back();segment=trail.size()-1;
    if(projecting()){
        // Knots to map miles once per fix, then integrate by wall time.
        // Freeze a missed update after two normal checks plus jitter.
        double elapsed=(now-std::min(moveStart,now))*.001;
        double age=std::min(AirMotion::horizon,flight.age+elapsed);
        double vx=flight.speed*std::sin(plotted.heading*deg);
        double vy=flight.speed*std::cos(plotted.heading*deg);
        if(elapsed<flight.blend){
            double u=elapsed/flight.blend;
            double residual=1-u*u*(3-2*u);
            plotted.east+=residual*(lead.east-plotted.east-flight.age*vx);
            plotted.north+=residual*(lead.north-plotted.north-flight.age*vy);
            plotted.heading=std::fmod(360.+plotted.heading+residual*
                std::remainder(lead.heading-plotted.heading,360.),360.);
        }
        plotted.east+=age*vx;plotted.north+=age*vy;
        return age<AirMotion::horizon || elapsed<flight.blend;
    }
    const double left=remaining(now);
    if(left<=0)return false;
    const double time=double(trail.back().stamp)-left;
    while(segment && time<trail[segment-1].stamp)--segment;
    auto& b=trail[segment];
    auto& a=segment?trail[segment-1]:lead;
    if(!segment && (!a.stamp || a.stamp>=b.stamp)){plotted=b;return false;}
    double t=std::clamp((time-a.stamp)/(b.stamp-a.stamp),0.,1.);
    plotted.east=a.east+(b.east-a.east)*t;
    plotted.north=a.north+(b.north-a.north)*t;
    plotted.heading=a.heading>=0 && b.heading>=0?
        std::fmod(360.+a.heading+t*std::remainder(b.heading-a.heading,360.),360.):b.heading;
    return true;
}

// Cable geometry changes daily, but zoom frames draw many times a second.
// Cache the projection in miles and apply only the camera scale per frame.
void FullMapView::prepareRoutes(){
    if(!routes.empty())return;
    for(const auto& path:cables){
        float x=0,y=0;bool have=false;
        for(auto p:path){
            double lat=p.y/10.,lon=p.x/10.;
            double d=distanceMiles(config.place.lat,config.place.lon,lat,lon);
            double angle=bearingTo(config.place,lat,lon)*deg;
            float xx=float(d*std::sin(angle)),yy=float(-d*std::cos(angle));
            if(have && (xx-x)*(xx-x)+(yy-y)*(yy-y)<850*850)
                routes.push_back({x,y,xx,yy});
            x=xx;y=yy;have=true;
        }
    }
}

void FullMapView::collect(const Model& model,const Config& c,Tick stamp,Tick now,bool forSearch){
    // A new search region may omit a selected ship or aircraft. Preserve
    // just its last observation until a report with the same ID returns.
    std::optional<Target> pin;
    if(windowed && manual.selected.type!=Count && c.readingOn(manual.selected.type)){
        for(const auto& t:targets)if(t.type==manual.selected.type && t.key()==manual.selected){
            pin=t;
            break;
        }
    }
    if(config.place.lat!=c.place.lat || config.place.lon!=c.place.lon){
        radius=0;
        comments.clear();cueRadius=0;
        if(windowed && config.place.valid()){
            // A pan changes the map origin, not the route a vessel sailed.
            // Reproject the stored fixes once, before matching track IDs.
            auto move=[&](Fix& fix){
                if(!fix.stamp)return;
                double miles=std::hypot(fix.east,fix.north);
                double bearing=std::atan2(fix.east,fix.north)/deg;
                relocateReport(config.place,c.place,miles,bearing);
                fix.east=miles*std::sin(bearing*deg);fix.north=miles*std::cos(bearing*deg);
            };
            if(pin){
                auto& t=*pin;
                relocateReport(config.place,c.place,t.item.miles,t.item.bearing);
                t.east=t.item.miles*std::sin(t.item.bearing*deg);
                t.north=t.item.miles*std::cos(t.item.bearing*deg);
                // Polygon vertices belong to the old projection.
                t.item.restriction.reset();t.item.park.reset();t.item.weatherArea.reset();
            }
            for(auto& t:targets)if(!t.trail.empty()){
                for(auto& fix:t.trail)move(fix);
                move(t.lead);move(t.plotted);
            }
            targets.erase(std::remove_if(targets.begin(),targets.end(),
                [](const Target& t){return t.trail.empty();}),targets.end());
            focus=SIZE_MAX;
        }else
        targets.clear();
        featured=previousType=Count;fade=1;
        stations.clear();skyChart={};passesAt=chartAt=0;routes.clear();globe={};globeActive=false;
    }
    // Start a fresh tour so a live edit cannot leave an old queue or
    // camera destination in place. Keep report histories for moving markers.
    if(config.mapStopLimit()!=c.mapStopLimit())radius=0;
    utc=stamp;config=c;
    bool wasSolo=singleCategory();
    auto old=std::move(targets);
    auto oldStations=std::move(orbitals);
    targets.clear();orbitals.clear();jupiter.clear();planets.clear();jovian.reset();
    size_t previous=focus;
    focus=SIZE_MAX;
    bool hasCables=false;pollution.reset();radar.clear();radarRange=0;
    clouds.reset();boundaries.reset();pollutionAt=0;
    auto expired=[&](Tick time){
        return windowed && time && time+(forSearch?mapLifetime:c.reportAge())<utc;
    };
    if(!c.alertsOnly && c.on(Radar) && model.layers.cloudsAt+7200>utc && !expired(model.layers.cloudsAt))
        clouds=model.layers.clouds;
    if(c.on(Wildfires) && model.layers.firesAt+3600>utc && !expired(model.layers.firesAt))
        boundaries=model.layers.fires;
    if(!config.place.valid()){cables.clear();routes.clear();return;}
    bool cleared=false;
    std::set<wstring> newsNames,newsLinks;
    auto add=[&](Metric id,Contact point,double heading=-1.,std::optional<Satellite::Offset> ahead={}){
        if(!newsReading(id) && expired(reportedAt(id,point)))return;
        if(c.alertsOnly && !alertObject(id,point,utc)){
            // A newer normal report supersedes a previously pinned emergency.
            if(windowed && manual.selected.type==id && trackedVehicle(id) &&
               (point.trackId?manual.selected.track==point.trackId:manual.selected.name==point.name))cleared=true;
            return;
        }
        if(!std::isfinite(point.miles) || !std::isfinite(point.bearing) ||
           point.miles<0 || point.miles>12438 || point.name.empty())return;
        double angle=point.bearing*deg;
        auto x=point.miles*std::sin(angle),y=point.miles*std::cos(angle);
        if(windowed && !point.trackId){
            // Stationary names may repeat. An absolute coordinate keeps
            // their keys stable even as the display origin moves.
            auto [lat,lon]=coordinatesAtOffset(c.place,x,y);
            point.lat=lat;point.lon=lon;
        }
        auto& destination=id==Orbitals?orbitals:targets;
        destination.push_back({id,std::move(point),x,y,heading});
        auto& t=destination.back();
        t.plotted={x,y,t.item.utc,heading};
        // Never bridge the antipodal seam, or extrapolate a stale fix.
        if(ahead && t.item.utc<=utc && utc-t.item.utc<Satellite::horizon &&
           std::hypot(ahead->east-x,ahead->north-y)<1000){
            double age=double(utc-t.item.utc)/Satellite::horizon;
            t.ahead=ahead;t.moveStart=now;
            t.orbitEnd=now+1000*(Satellite::horizon-(utc-t.item.utc));
            t.plotted.east+=(ahead->east-x)*age;
            t.plotted.north+=(ahead->north-y)*age;
            t.lead=t.plotted;
        }
    };
    auto continueOrbit=[now](Target& a,Target& b){
        if(!b.ahead || (!a.ahead && a.item.utc!=b.item.utc))return;
        b.interpolate(now);
        if(a.item.utc==b.item.utc){
            // A new UI snapshot must not reset the orbital clock.
            a.ahead=b.ahead;a.lead=b.lead;a.moveStart=b.moveStart;a.orbitEnd=b.orbitEnd;
        }else if(a.item.utc>b.item.utc && a.item.utc-b.item.utc<=Satellite::horizon &&
                 std::hypot(b.plotted.east-a.east,b.plotted.north-a.north)<100){
            a.lead=b.plotted;
        }
        a.interpolate(now);
    };
    const auto& planes=model.air.feed;
    const bool sameAir=model.air.matches(c.place);
    if((c.on(Aircraft) || c.on(AirEmergency)) && (sameAir || (windowed && model.air.center.valid())) && planes.ok){
        for(auto& flight:planes.mapPlanes.empty()?planes.planes:planes.mapPlanes){
            if(c.governmentAircraftOnly && !flight.government)continue;
            bool freshSignal=flight.age<=90 && model.air.stamp>=flight.age &&
                model.air.stamp-flight.age+120>utc;
            bool code=flight.emergencyCode() && freshSignal;
            bool emergency=code && c.on(AirEmergency);
            if(!c.on(Aircraft) && !emergency)continue;
            Contact p;p.name=flight.call;p.miles=flight.miles;p.bearing=flight.bearing;p.utc=model.air.stamp-std::min<Tick>(model.air.stamp,flight.age);
            p.glyph=flight.glyph;
            if(windowed){
                if(flight.address && flight.address<=0xffffff)p.more(L"ICAO",format(L"%06X",flight.address));
                p.more(L"Registration",flight.registration);p.more(L"Type code",flight.typeCode);
                p.more(L"Emergency",flight.emergency);
                p.more(L"Squawk",flight.squawk);p.more(L"Emitter class",flight.category);
                if(flight.airspeed)p.more(L"True airspeed",std::to_wstring(*flight.airspeed),L"KT");
                if(flight.selectedAltitude)p.more(L"Selected altitude",std::to_wstring(*flight.selectedAltitude),L"FT");
            }
            if(!sameAir)relocateReport(model.air.center,c.place,p.miles,p.bearing);
            if(flight.altitudeFt)p.fields.push_back({L"ALTITUDE",std::to_wstring(*flight.altitudeFt),L"FT"});
            if(flight.groundSpeedKt)p.fields.push_back({L"GRND SPEED",std::to_wstring(*flight.groundSpeedKt),L"KT"});
            if(flight.track>=0)p.fields.push_back({L"TRACK",format(L"%03u",unsigned(flight.track+.5)%360),L"°"});
            if(flight.verticalFpm)p.fields.push_back({L"VERT SPEED",format(L"%+d",*flight.verticalFpm),widget?L"FPM":L"FT/MIN"});
            p.subtitle=flight.description(c,widget && sideWidth<155);p.airPriority=flight.priority;
            p.responder=flight.emergencyService() && (freshSignal || (!flight.emergencyCode() && flight.emergency.empty()));
            p.trackId=flight.address;p.speedKt=flight.groundSpeedKt.value_or(-1);
            if(freshSignal && (code || !flight.emergency.empty()))p.cautionUntil=p.utc+120;
            if(code){
                p.more(L"Alert reason",L"Transponder "+flight.squawk+L" · reported signal, cause unconfirmed");
                if(emergency)p.fields.insert(p.fields.begin(),{L"SQUAWK",flight.squawk,L""});
            }else if(p.responder)p.more(L"Alert reason",flight.emergency.empty()?
                L"Emergency-service role · "+flight.role:L"Reported status · "+flight.emergency);
            add(emergency?AirEmergency:Aircraft,std::move(p),flight.track);
        }
    }
    const auto& sea=model.marine;
    const bool sameSea=sea.center.lat==c.place.lat && sea.center.lon==c.place.lon;
    if(c.on(Marine) && sea.feed.ok && (sameSea || (windowed && sea.center.valid()))){
        auto& all=c.hideStationary?sea.feed.mapMoving:sea.feed.mapShips;
        auto addShip=[&](const Vessel& ship){
            if(c.hideStationary && (ship.stationary || ship.speed<1))return;
            Contact p;p.name=ship.call;p.miles=ship.miles;p.bearing=ship.bearing;p.utc=ship.seen?ship.seen:sea.stamp;
            if(!sameSea)relocateReport(sea.center,c.place,p.miles,p.bearing);
            double course=ship.track>=0?ship.track:ship.heading;
            p.responder=ship.emergencyService();
            if(p.responder){
                auto prefix=ship.mmsi/1000000;
                bool beacon=prefix==970 || prefix==972 || prefix==974;
                if(beacon)p.cautionUntil=p.utc+1800;
                p.more(L"Alert reason",beacon?L"AIS emergency beacon identifier":L"Service vessel · AIS type or reported name");
            }
            shipDetails(p,ship);
            if(auto category=ship.category())p.subtitle=category;
            if(ship.speed>=0)p.fields.push_back({L"SPEED",format(L"%.1f",ship.speed),L"KT"});
            if(course>=0)p.fields.push_back({L"COURSE",format(L"%03u",unsigned(course+.5)%360),L"°"});
            if(ship.length)p.fields.push_back({L"LENGTH",std::to_wstring(ship.length),L"m"});
            p.fields.push_back({L"MMSI",format(L"%09u",ship.mmsi),L""});
            p.trackId=ship.mmsi;p.speedKt=ship.stationary?0:ship.speed;
            add(Marine,std::move(p),course);
        };
        for(auto& ship:all.empty()?sea.ships():all)addShip(ship);
        if(windowed)for(auto& ship:sea.feed.distantLiners){
            if(c.hideStationary && std::any_of(all.begin(),all.end(),
                [&](const Vessel& v){return v.mmsi==ship.mmsi;}))continue;
            addShip(ship);
        }
    }
    const auto& sky=model.satellites.sky;
    if(c.alertsOnly || (!c.on(CrewStations) && !c.on(Orbitals)) || !sky.crew || !sky.computed || utc<sky.computed || utc-sky.computed>3600){
        stations.clear();passesAt=0;
    }else{
        bool paths=c.on(Orbitals);
        if(!passesAt || utc<passesAt || utc-passesAt>=5 || (paths && !hasPaths)){
            stations=stationPasses(sky,c.place,utc,paths);
            passesAt=utc;hasPaths=paths;
        }
        for(auto& pass:stations){
            if(c.on(CrewStations)){
                Contact station=pass.contact;
                station.more(L"NORAD",std::to_wstring(station.trackId));
                add(CrewStations,std::move(station),-1,pass.ahead);
            }
            if(c.on(Orbitals))add(Orbitals,pass.contact,-1,pass.ahead);
        }
    }
    for(auto& a:orbitals)for(auto& b:oldStations)
        if(b.item.trackId==a.item.trackId)continueOrbit(a,b);
    const bool sameSky=sky.center.lat==c.place.lat && sky.center.lon==c.place.lon;
    if(c.on(Satellites) && (sameSky || (windowed && sky.center.valid())) &&
       sky.hideStarlink==c.hideStarlink && sky.hideNorad==c.hideNorad && sky.computed){
        for(const auto& sat:sky.mapObjects.empty()?sky.objects:sky.mapObjects){
            if(sat.elevation<=0)continue;
            if(c.on(CrewStations) && std::any_of(stations.begin(),stations.end(),[&](auto& v){return v.contact.trackId==sat.id;}))continue;
            Contact p;p.name=sat.name;p.miles=sat.groundMiles();p.bearing=sat.bearing;p.utc=sky.computed;
            if(auto purpose=sat.purpose())p.subtitle=purpose;
            p.fields.push_back({L"ELEVATION",format(L"%.1f",sat.elevation),L"°"});
            p.fields.push_back({L"RANGE",distance(sat.miles),L"MI"});
            p.fields.push_back({L"NORAD",std::to_wstring(sat.id),L""});
            if(windowed){
                double radius=std::hypot(earthRadius+sat.miles*std::sin(sat.elevation*deg),sat.miles*std::cos(sat.elevation*deg));
                p.more(L"Est. altitude",format(L"%.0f",(radius-earthRadius)*1.609344),L"km");
            }
            if(!sameSky)relocateReport(sky.center,c.place,p.miles,p.bearing);
            p.trackId=sat.id;add(Satellites,std::move(p),-1,sameSky?sat.ahead:std::nullopt);
        }
    }
    for(const auto& [id,data]:model.instruments){
        if(!extra(id) || !c.on(id) || data.offline)continue;
        if(id==Planets && data.kind==Instrument::Planetary && data.points.size()==8){
            for(auto body:data.points){
                body.utc=data.stamp;
                planets.push_back({Planets,std::move(body),0,0,-1});
            }
            continue;
        }
        if(id==Juno && data.jovian && data.jovian->radius>0){
            jovian=data.jovian;
            Contact p;p.name=c.tr(L"Jupiter");p.utc=data.stamp;p.fields=data.fields;
            if(jovian->nextObservation)p.subtitle=data.caption+L"  "+c.timeLabel(jovian->nextObservation,true);
            jupiter.push_back({Juno,std::move(p),0,0,-1});
            continue;
        }
        if(id==AirEmergency || (id==RoadCameras && !windowed))continue;
        if(newsReading(id)){
            // Use the named place only when the report passed geolocation
            // checks. Several enabled topics may return the same story.
            for(auto* list:{&data.points,&data.mapExtras})for(const auto& story:*list){
                if(!story.hasPin || !story.utc || story.utc+newsHorizon(c)<=utc || (forSearch && expired(story.utc)))continue;
                if(!windowed && areaNews(id) && distanceMiles(c.place.lat,c.place.lon,story.lat,story.lon)>50)continue;
                if(c.alertsOnly && !alertObject(id,story,utc))continue;
                if(!newsNames.insert(story.name).second ||
                   (!story.incidentId.empty() && !newsLinks.insert(story.incidentId).second))continue;
                // A city is an area, not an address. Give each report its
                // own stable spot within about a mile of the named center.
                auto p=story;
                unsigned seed=2166136261u;
                for(auto ch:p.sources.empty()?p.name:p.sources.front().url)seed=(seed^unsigned(ch))*16777619u;
                const double angle=(seed%360)*deg,r=.12+.65*((seed>>12)%1000)/1000.;
                auto [lat,lon]=coordinatesAtOffset({p.subtitle,p.lat,p.lon},r*std::cos(angle),r*std::sin(angle));
                atLocation(p,c.place,lat,lon);
                add(id,std::move(p));
            }
            continue;
        }
        if(id==Alerts){
            // The point endpoint answers "what affects this place?". Never
            // label the queried point as a storm's observed position.
            for(auto* list:{&data.points,&data.mapExtras})for(auto p:*list)if(p.utc>utc && !p.name.empty()){
                atLocation(p,c.place,p.lat,p.lon);
                add(id,std::move(p));
            }
            continue;
        }
        if(c.alertsOnly && (id==Radar || id==Cables ||
            (id==PollutionMap && (!data.airField || data.airField->values[data.airField->peak]<151))))continue;
        if((id==Radar || id==PollutionMap) && expired(data.stamp))continue;
        if(id==PollutionMap){pollution=data.airField;pollutionAt=data.stamp;continue;}
        if(id==Radar && !data.frames.empty() && data.frames.back().size()==256*256){
            radar=data.frames.back();radarRange=data.range*2;continue;
        }
        if(id==Cables){
            hasCables=true;
            if(!std::equal(cables.begin(),cables.end(),data.paths.begin(),data.paths.end(),
                [](const auto& a,const auto& b){
                    return a.size()==b.size() && (a.empty() || !std::memcmp(a.data(),b.data(),a.size()*sizeof(POINT)));
                })){
                cables=data.paths;routes.clear();
            }
        }
        if(id==CrewStations && data.station){
            if(!stations.empty())continue;
            Contact p;p.name=data.headline;p.fields=data.fields;p.utc=data.stamp;
            auto& here=data.station->center;
            atLocation(p,c.place,here.lat,here.lon);
            add(id,std::move(p));continue;
        }
        if(data.kind!=Instrument::Map && data.kind!=Instrument::World)continue;
        for(auto* list:{&data.points,&data.mapExtras})for(auto p:*list){
            if(windowed && id==Road && !p.utc)p.utc=data.stamp;
            if(windowed && id==FlightRestrictions && !p.utc && p.restriction){
                auto slot=p.restriction->next(utc);
                if(slot && slot->start<=utc)p.utc=slot->start;
            }
            if(id==Aprs && p.utc+900<=utc)continue;
            if(id==Fires && p.utc && p.utc+86400<=utc)continue;
            if(data.kind==Instrument::World)atLocation(p,c.place,p.lat,p.lon);
            double course=p.course;
            if(p.restriction){
                auto slot=p.restriction->next(utc);
                if(!slot)continue;
                bool live=slot->start<=utc;
                if(windowed && live)p.brief=p.restriction->id+L"  ·  "+p.restriction->altitude;
                p.extraFields.push_back({L"Starts",L"",L"",slot->start,true});
                p.extraFields.push_back({L"Ends",L"",L"",slot->end,true});
                p.fields={{live?L"ACTIVE":L"UPCOMING",remaining(live?slot->end:slot->start,utc),L""},
                          {L"ALTITUDE",p.restriction->altitude,L""},{L"ID",p.restriction->id,L""}};
            }
            if(p.fields.empty())p.fields=data.fields;
            add(id,std::move(p),course);
        }
    }
    if(!hasCables){cables.clear();routes.clear();}
    if(c.launches){
        std::set<wstring> sites;
        for(auto& launch:model.mapLaunches){
            if(launch.utc<utc || (c.alertsOnly && !launch.imminent(utc)) || !sites.insert(launch.site).second)continue;
            Contact p;p.name=launch.site;p.subtitle=launch.provider;
            if(launch.imminent(utc)){p.cautionUntil=launch.utc;p.brief=launch.vehicle+L"  ·  "+launch.mission;}
            atLocation(p,c.place,launch.lat,launch.lon);
            p.more(L"Status",launch.status);p.more(L"Precision",launch.precision);
            p.fields={{L"LAUNCH",L"",L"",launch.utc,true},{L"VEHICLE",launch.vehicle,L""},{L"MISSION",launch.mission,L""}};
            add(LaunchBar,std::move(p));
        }
    }
    if(windowed && manual.recent){
        // Missing vehicles are fixed observations, never predictions.
        // Other archived events are search-only and cannot revive an alert.
        for(auto& fix:*manual.recent){
            auto& p=*fix.item;
            if(!trackedVehicle(fix.type) && (!forSearch || c.alertsOnly))continue;
            if(!c.on(fix.type) || p.utc+(forSearch?mapLifetime:c.reportAge())<utc)continue;
            if(!forSearch && distanceMiles(c.place.lat,c.place.lon,p.lat,p.lon)>manual.miles*5)continue;
            Contact last=p;atLocation(last,c.place,p.lat,p.lon);
            if(last.cautionUntil && last.cautionUntil<=utc)last.responder=false;
            size_t index=targets.size();
            add(fix.type,std::move(last),p.course);
            if(targets.size()>index)targets.back().cachedPin=true;
        }
    }
    // A search snapshot includes names outside the current density cutoff.
    if(forSearch)return;
    if(windowed && manual.searchReport && c.readingOn(manual.selected.type) &&
       (!pin || (manual.selected.type==Marine && manual.searchReport->utc>pin->item.utc))){
        Contact p=*manual.searchReport;
        atLocation(p,c.place,p.lat,p.lon);
        double heading=p.course;
        pin=Target{manual.selected.type,std::move(p),0,0,heading};
        pin->east=pin->item.miles*std::sin(pin->item.bearing*deg);
        pin->north=pin->item.miles*std::cos(pin->item.bearing*deg);
    }
    // Count actual in-frame pins across all news switches after geocoding
    // and deduplication. Only the newest missing stories can exceed the
    // slider, and older reports never acquire a fresh alert timestamp.
    if(!forSearch && !newsNames.empty()){
        size_t fresh=0;
        vector<size_t> earlier;
        for(size_t i=0;i<targets.size();++i){
            auto& t=targets[i];
            if(!newsReading(t.type))continue;
            if(windowed && (std::abs(t.north)>manual.miles ||
               std::abs(t.east)*mapHeight>manual.miles*mapWidth))continue;
            if(t.item.utc+c.reportAge()>=utc)++fresh;
            else if(!c.alertsOnly)earlier.push_back(i);
        }
        std::stable_sort(earlier.begin(),earlier.end(),[&](size_t i,size_t j){
            return targets[i].item.utc>targets[j].item.utc;
        });
        std::set<wstring> include;
        for(auto i:earlier){
            if(fresh+include.size()>=newsGoal)break;
            include.insert(targets[i].item.name);
        }
        targets.erase(std::remove_if(targets.begin(),targets.end(),[&](const Target& t){
            return newsReading(t.type) && t.item.utc+c.reportAge()<utc &&
                   !include.count(t.item.name);
        }),targets.end());
    }
    // A pinned item normally survives brief gaps between snapshots. Never
    // resurrect a cleared warning or a service that has stopped matching.
    if(pin && (cleared || pin->type==Alerts || pin->type==FlightRestrictions || pin->type==AirEmergency || newsReading(pin->type) || (c.alertsOnly &&
       (!trackedVehicle(pin->type) || !alertObject(pin->type,pin->item,utc)))))pin.reset();
    if(pin && pin->item.utc){
        auto time=pin->item.utc;
        if((pin->type==Aprs && time+900<=utc) ||
           expired(reportedAt(pin->type,pin->item)))pin.reset();
    }
    // Preserve the selected object across new reports, even if its rank changed.
    if(old.empty() && !targets.empty() && !isScene(featured))radius=0;
    // Keep the nearest-first tour outside Windowed mode. In the map,
    // sort small indices instead of repeatedly moving contacts with all
    // their detail fields and track histories.
    if(!windowed){
        std::stable_sort(targets.begin(),targets.end(),[](const auto& a,const auto& b){
            return a.item.miles<b.item.miles;
        });
    }else{
        const auto limit=size_t(std::clamp(c.windowDensity,10,maxDensity));
        MapArea area(limit,mapHeight>0?manual.miles*mapWidth/mapHeight:0,manual.miles);
        std::array<vector<size_t>,ReadingEnd> layers;
        vector<unsigned> cells(targets.size());
        vector<size_t> chosen;
        chosen.reserve(targets.size());
        auto nearer=[&](size_t i,size_t j){return targets[i].item.miles<targets[j].item.miles;};
        size_t selected=SIZE_MAX;
        for(size_t i=0;i<targets.size();++i){
            auto& t=targets[i];
            if(selected==SIZE_MAX && t.type==manual.selected.type && t.key()==manual.selected){
                selected=i;chosen.push_back(i);continue;
            }
            cells[i]=area.cell(t.east,t.north);
            layers[t.type].push_back(i);
        }
        for(size_t id=0;id<layers.size();++id){
            auto& order=layers[id];
            if(order.empty())continue;
            // A clicked item occupies one slot, even when its latest fix
            // is temporarily missing and will be reinserted below.
            auto room=limit-size_t(id==size_t(manual.selected.type) && (selected!=SIZE_MAX || pin));
            if(order.size()>room){
                auto end=std::stable_partition(order.begin(),order.end(),[&](size_t i){
                    return cells[i]!=MapArea::outside;
                });
                auto visible=size_t(end-order.begin());
                if(visible>room){
                    order.resize(visible);
                    auto priority=[&](size_t i){
                        auto& t=targets[i];
                        const auto& p=t.item;
                        unsigned key=p.trackId;
                        if(!key)for(auto ch:p.name)key=(key^unsigned(ch))*16777619u;
                        return std::make_tuple(p.cautionUntil>utc,!t.cachedPin,p.responder || p.alertSignal,
                            newsReading(t.type)?p.utc:p.utc/120,MapArea::shuffle(key));
                    };
                    std::stable_sort(order.begin(),order.end(),[&](size_t i,size_t j){return priority(i)>priority(j);});
                    MapArea::spread(order,[&](size_t i){return cells[i];});
                    // Preserve the existing small allocation for visible
                    // cruise ships, without exceeding the layer budget.
                    if(id==Marine){
                        size_t liners=0;
                        for(size_t i=0;i<order.size() && liners<limit/8;++i)
                            if(targets[order[i]].item.glyph==Glyph::Cruise)std::swap(order[liners++],order[i]);
                    }
                }else if(visible<room){
                    // Fill spare slots with nearby offscreen pins for drags.
                    std::partial_sort(end,order.begin()+room,order.end(),nearer);
                }
                order.resize(room);
            }
            chosen.insert(chosen.end(),order.begin(),order.end());
        }
        std::stable_sort(chosen.begin(),chosen.end(),nearer);
        vector<Target> retained;
        retained.reserve(chosen.size());
        for(auto i:chosen)retained.push_back(std::move(targets[i]));
        targets.swap(retained);
    }
    // Matching every static marker to every other marker is expensive in
    // dense cities. Only mobile tracks and the current selection have history.
    std::map<std::pair<Metric,unsigned>,size_t> tracks;
    if(windowed)for(size_t i=0;i<old.size();++i)
        if(old[i].item.trackId)tracks[{old[i].type,old[i].item.trackId}]=i;
    for(size_t i=0;i<targets.size();++i){
        auto& a=targets[i];
        if(a.cachedPin)continue;
        size_t start=0,end=old.size();
        if(windowed){
            if(a.item.trackId){
                auto match=tracks.find({a.type,a.item.trackId});
                start=match==tracks.end()?end:match->second;
            }else start=previous;
            end=start<end?start+1:0;
        }
        for(size_t j=start;j<end;++j){
            auto& b=old[j];
            if(a.type!=b.type || a.item.trackId!=b.item.trackId)continue;
            if(!a.item.trackId && a.item.name!=b.item.name)continue;
            if(!a.item.trackId && (a.item.name==L"—" || a.type==Fires || a.type==Lightning || a.type==Quakes) &&
               std::hypot(a.east-b.east,a.north-b.north)>.1)continue;
            a.queued=b.queued;
            if(a.orbital()){
                continueOrbit(a,b);
            }else if(a.item.trackId){
                a.trail=std::move(b.trail);
                a.moveStart=b.moveStart;a.buffered=b.buffered;a.flight=b.flight;
                a.plotted=b.plotted;a.lead=b.lead;a.segment=b.segment;
            }
            if(j==previous){
                focus=i;
                // A new beacon from the same station can carry different text.
                // Unchanged comments must keep scrolling across snapshots.
                if(a.type==Aprs && !moving && a.item.aprs &&
                   (!b.item.aprs || a.item.aprs->text!=b.item.aprs->text))
                    focusAt=windowed?now:now+1000*a.item.aprs->duration(true);
            }
            b.type=Count;break;
        }
        if(a.item.trackId && !a.orbital())a.record(now,utc,windowed || a.type==featured,windowed);
    }
    if(pin && std::none_of(targets.begin(),targets.end(),[&](const Target& t){
        return t.type==manual.selected.type && t.key()==manual.selected;
    })){
        pin->cachedPin=true;
        pin->ahead.reset();pin->trail.clear();pin->segment=0;pin->buffered=0;pin->flight={};
        pin->plotted={pin->east,pin->north,pin->item.utc,pin->heading};
        targets.push_back(std::move(*pin));
    }
    if(wasSolo && !targets.empty() && !singleCategory())home=std::min(home,nearRadius);
}

void FullMapView::resize(int w,int h,int stripCount,int cell,bool multipleRows){
    width=w;height=h;
    if(windowed){
        // The native window provides the title and navigation. Use the
        // whole remaining client area for geography and the detail column.
        bars=0;stripHeight=0;
        // Keep labels compact on large monitors and respect Windows DPI.
        unit=std::clamp(std::min(h/680.f,w/1210.f),.82f,1.06f*manual.dpi);
        sideWidth=242*manual.dpi/unit;sideGap=17;
        left=0;top=std::max(3,int(5*unit));
        mapWidth=std::max(8,int((width-2*left-(sideWidth+sideGap)*unit)/2)*2);
        mapHeight=std::max(8,(height-2*top)/2*2);
        header.assign(size_t(width)*top,0x181818);
        return;
    }
    if(widget){
        // Preserve the chosen grid footprint. Scale type independently of
        // map width so an ultrawide desktop still has one compact strip row.
        unit=std::clamp(std::min(h/328.f,w/400.f),.39f,1.65f);
        // Use the desktop cell, including display DPI. A partial row keeps
        // its first column instead of centering or stretching across the map.
        Grid lane{cell>0?cell:w,1,multipleRows?2:1};
        bars=std::min(stripCount,std::clamp(w/lane.cell,1,maxGrid));
        stripHeight=bars?float(lane.px(multipleRows?58:53)):0;
        sideWidth=std::clamp(w/unit*.317f,125.f,180.f);sideGap=9;
        left=std::max(2,int(unit*4));
        top=bars?int(stripHeight):left;
        mapWidth=std::max(8,int((width-2*left-(sideWidth+sideGap)*unit)/2)*2);
        mapHeight=std::max(8,(height-top-left)/2*2);
        header.resize(size_t(width)*top);
        return;
    }
    sideWidth=180;sideGap=16;
    unit=std::max(.28f,std::min(h/526.f,w/(w>=h*2?1920.f:1280.f)));
    if(w<h*1.35)unit=std::max(.28f,std::min(w/820.f,h/600.f));
    // Wide screens can fit more normal-size strips below the clocks.
    const float band=cell>0?cell/320.f:unit;
    bars=std::min(stripCount,std::clamp(int(w/(320*band)),0,maxGrid));
    stripHeight=50*band;
    left=int(w*.027f);
    top=int(h*.114f+(bars?stripHeight+2*unit:0));
    mapWidth=std::max(8,int((w-2*left-198*unit)/2)*2);
    mapHeight=std::max(8,int((h*.904f-top)/2)*2);
    header.resize(size_t(w)*top);
}

// Distance to the smallest centered viewport containing the point, with
// enough space for the highlighted symbol. This includes ultrawide wings.
double FullMapView::extent(const Target& t)const{
    auto span=[&](double east,double north){
        return std::max(std::abs(north),std::abs(east)*mapHeight/mapWidth);
    };
    // A low orbit can cross the margin during the zoom itself. Include
    // the short, already computed ground track for this target only.
    if(t.ahead)return 1.1*std::max(span(t.plotted.east,t.plotted.north),
                                   span(t.ahead->east,t.ahead->north));
    return 1.1*span(t.east,t.north);
}

// Use the same frame as the symbols, including the wings of an ultrawide
// display. A refresh can change a contact's rank or move it out of view.
bool FullMapView::inFrame(const Target& t)const{
    double scale=mapHeight/(2*radius);
    return std::abs(t.plotted.east)*scale<=mapWidth*.5-5*unit &&
           std::abs(t.plotted.north)*scale<=mapHeight*.5-5*unit;
}

const FullMapView::Target* FullMapView::current()const{
    if(isScene(featured)){
        auto& list=subjects();
        return position && position<=list.size()?&list[position-1]:nullptr;
    }
    return focus<targets.size()?&targets[focus]:nullptr;
}

bool FullMapView::singleCategory()const{
    if(scenesAvailable())return targets.empty() && !pollution &&
        int(!orbitals.empty())+int(!jupiter.empty())+int(!planets.empty())==1;
    if(pollution)return targets.empty();
    return !targets.empty() && std::all_of(targets.begin(),targets.end(),
        [&](const auto& t){return t.type==targets.front().type;});
}

// Start with the densest neighborhood, then visit the smallest remaining
// footprints first. A late local feed may need a tighter view than the last
// stop. Neither the previous radius nor background markers set the scale.
Metric FullMapView::nextType(double& goal,const ReadingSet& done,double atRadius)const{
    constexpr double airRadius=AirField::spacing*(AirField::rows/2);
    auto nextScene=[&]{
        if(!done[Orbitals] && !orbitals.empty())return Orbitals;
        if(!done[Juno] && !jupiter.empty())return Juno;
        if(!done[Planets] && !planets.empty())return Planets;
        return Count;
    };
    // A report arriving during a space view belongs to the next local tour.
    if(done[Orbitals] || done[Juno] || done[Planets]){goal=atRadius;return nextScene();}
    const size_t stopLimit=config.mapStopLimit();
    struct Group {unsigned count=0,nearby=0;double span=1;};
    std::array<Group,ReadingEnd> groups{};
    double neighborhood=nearRadius;
    if(targets.size()>=stopLimit)neighborhood=std::clamp(targets[stopLimit-1].item.miles*1.1,2.,nearRadius);
    // collect() orders reports by distance. Fit only the first N per type,
    // even on solo tours. Leave room for the symbol and label at the edge.
    for(const auto& t:targets){
        if(done[t.type])continue;
        auto& group=groups[t.type];
        if(group.count++<stopLimit)group.span=std::max(group.span,extent(t)*1.06);
        if(t.item.miles<=neighborhood)++group.nearby;
    }
    Metric best=Count;
    if(done.none()){
        for(const auto& t:targets)
            if(groups[t.type].nearby && (best==Count || groups[t.type].nearby>groups[best].nearby))best=t.type;
        if(best!=Count){
            goal=groups[best].span;
            return best;
        }
    }
    goal=1e9;
    for(const auto& t:targets){
        const auto& g=groups[t.type];
        if(!done[t.type] && (g.span<goal || (g.span==goal && g.nearby>groups[best].nearby))){
            goal=g.span;best=t.type;
        }
    }
    // The AQI grid has a true geographic footprint, not a set of contacts.
    // Visit it once before the tour moves beyond the regional scale.
    if(pollution && !done[PollutionMap] && goal>=airRadius){
        goal=airRadius;
        return PollutionMap;
    }
    if(best==Count){
        // Finish every geographical category before leaving the map.
        // Space scenes do not have a terrestrial distance or camera scale.
        goal=atRadius;
        return nextScene();
    }
    return best;
}

// Simulate the same selection rules without consuming visits.
// A zoom already in progress has a committed destination. Wrap the preview to
// the next tour only as far as there are distinct available categories.
void FullMapView::previewQueue(){
    upcoming.fill(Count);
    if(featured==Count || singleCategory())return;
    ReadingSet done=completed,listed;
    done.set(featured);listed.set(featured);
    double at=radius;
    bool wrapped=false;
    size_t n=0;
    if(moving && incoming!=Count && incoming!=featured){
        upcoming[n++]=incoming;at=to;
        listed.set(incoming);done.set(incoming);
    }
    while(n<upcoming.size()){
        double goal=at;
        auto id=nextType(goal,done,at);
        if(id==Count){
            if(wrapped)break;
            wrapped=true;done.reset();at=home;continue;
        }
        if(listed[id])break;
        listed.set(id);done.set(id);
        upcoming[n++]=id;at=goal;
    }
}

// Rank the positions the user actually sees, including interpolated tracks.
// Equal distances keep the feed's existing order.
static bool nearer(const FullMapView::Target& a,const FullMapView::Target& b){
    auto squared=[](const auto& p){return p.east*p.east+p.north*p.north;};
    return squared(a.plotted)<squared(b.plotted);
}

// Keep the set fixed for this stop but pick the nearest remaining marker
// at each handoff. A new report cannot interrupt a visit or extend the stop.
bool FullMapView::selectContact(Tick now){
    if(isScene(featured)){
        size_t count=std::min(subjects().size(),config.mapStopLimit());
        if(position>=count)return false;
        ++position;focus=SIZE_MAX;
        focusAt=now+std::max<Tick>(dwell,minimumStop/count);
        return true;
    }
    size_t next=SIZE_MAX;
    unsigned total=position;
    for(size_t i=0;i<targets.size();++i){
        auto& t=targets[i];
        if(!t.queued)continue;
        if(t.type!=featured || !inFrame(t)){t.queued=false;continue;}
        ++total;
        if(next==SIZE_MAX || nearer(t,targets[next]))next=i;
    }
    if(next==SIZE_MAX)return false;
    targets[next].queued=false;
    const auto& note=targets[next].item.aprs;
    // Count only settled viewing time. Split the minimum evenly over sparse
    // stops, preserving the usual cadence on solo tours and longer APRS notes.
    Tick hold=note?note->duration(true)*1000:dwell;
    if(total<3 && !singleCategory())hold=std::max(hold,minimumStop/total);
    focus=next;focusAt=now+hold;++position;
    return true;
}

bool FullMapView::beginLayer(Metric id,Tick now){
    if(isScene(id)){
        if(id!=featured){priorQueue=upcoming;previousType=featured;featured=id;fadeStart=now;}
        position=0;
        return selectContact(now);
    }
    if(id==Count || (id==PollutionMap && !pollution))return false;
    vector<Target*> candidates;
    for(auto& t:targets){
        t.queued=false;
        if(t.type!=id)continue;
        const bool replay=id==Aircraft && !t.remaining(now) && t.item.utc+15<utc;
        if(t.item.trackId && !t.orbital() && (id!=featured || !position || replay)){
            t.start(now,utc);
            // Keep a fresh lead-in inside the view when its actual report
            // is on screen, including the first frame of a solo category.
            while(t.interpolate(now) && !inFrame(t) && t.buffered>.1)t.buffered*=.5;
            if(!inFrame(t)){t.buffered=0;t.interpolate(now);}
            if(t.remaining(now)>0 && inFrame(t))tracking=true;
        }
        if(inFrame(t))candidates.push_back(&t);
    }
    if(candidates.empty() && id!=PollutionMap)return false;
    const size_t stopLimit=config.mapStopLimit();
    if(candidates.size()>stopLimit){
        std::stable_sort(candidates.begin(),candidates.end(),[](auto a,auto b){return nearer(*a,*b);});
        candidates.resize(stopLimit);
    }
    for(auto* candidate:candidates)candidate->queued=true;
    if(id!=featured){
        priorQueue=upcoming;previousType=featured;featured=id;fadeStart=now;
    }
    position=0;
    if(id==PollutionMap){focus=SIZE_MAX;focusAt=now+12000;return true;}
    return selectContact(now);
}

void FullMapView::zoomTo(double goal,Tick now){
    from=radius;to=goal;phaseStart=now;
    moving=std::abs(std::log(to/from))>.001;
    // Travel at a similar perceived speed for a harbor and a continent.
    duration=Tick(std::min(14500.,1750+2650*std::abs(std::log(to/from))));
    if(!moving)radius=to;
}

MapKey FullMapView::Target::key() const {
    MapKey id;
    id.type=type;id.track=item.trackId;
    if(!id.track){
        id.name=item.incidentId.empty()?item.name:item.incidentId;
        if(item.incidentId.empty() && type!=Aircraft && type!=Marine && type!=Rail &&
           type!=Aprs && type!=CrewStations){
            id.longitude=int(std::round(std::remainder(item.lon,360.)*100000));
            id.latitude=int(std::round(item.lat*100000));
        }
    }
    return id;
}
const MapPicks::Mark* MapPicks::nearest(float x,float y,float tolerance) const {
    if(x<plot.left || y<plot.top || x>=plot.right || y>=plot.bottom)return nullptr;
    for(auto& card:callouts)if(PtInRect(&card.first,POINT{LONG(x),LONG(y)}))return &card.second;
    const Mark* best=nullptr;
    float distance=tolerance*tolerance;
    for(auto& m:marks){
        float dx=x-m.x,dy=y-m.y,d=dx*dx+dy*dy;
        if(d<=distance){best=&m;distance=d;}
    }
    return best;
}

// Only an actual report or a scheduled event can open a bulletin.
// Reference layers can remain visible without manufacturing activity.
static bool eventBulletin(Metric id,const Contact& p,Tick utc){
    switch(id){
    case FlightRestrictions:return alertObject(id,p,utc);
    case LaunchBar:case Chokepoints:return p.cautionUntil>utc;
    case Alerts:return p.utc>utc;
    case Quakes:return p.strength>3.0;
    case Wildfires:return !p.unmeasuredFire;
    case Lightning:case Disasters:case NaturalEvents:case Outages:return true;
    case Volcano:case Rail:case Road:case Ocean:case Metar:return alertObject(id,p,utc);
    case Fires:
        for(auto& f:p.fields)if(f.title==L"CONFIDENCE")return f.value==L"h" || f.value==L"H";
        return false;
    default:return false;
    }
}
static bool redBulletin(Metric id,const Contact& p,Tick utc){
    if(id==LaunchBar)return false; // A countdown is scheduled, not a warning.
    return alertObject(id,p,utc);
}

// Keep clocks independent of frame rate and provider poll boundaries. A
// position update alone never restarts a bulletin. The newest visible item
// leads after a camera move, even if it predates the current map session.
void FullMapView::placeComments(Tick now){
    comments.clear();
    // Pan and zoom can reveal new reports. Keep the clock of an open
    // headline if its marker remains in view.
    const bool changed=cueRadius!=radius;
    if(changed){
        nextCue=now+420+cueRandom()%320;cueRadius=radius;nextNews=0;
    }
    for(auto it=played.begin();it!=played.end();)
        if(it->second.until<=now)it=played.erase(it);else ++it;
    auto& history=*manual.bulletins;
    constexpr Tick quietTime=30000;
    if(now>=history.pruneAt){
        // Keep the distinction between new and replayable even after the
        // cooldown. One item per identity for the lifetime of a news story.
        for(auto it=history.lastEnd.begin();it!=history.lastEnd.end();)
            if(it->second+storyLifetime*1000<=now)it=history.lastEnd.erase(it);else ++it;
        history.pruneAt=now+60000;
    }
    const float s=std::max(.95f,unit),scale=float(mapHeight/(2*radius));
    if(mapWidth<155*s || mapHeight<160*s || (now<nextCue && played.empty()))return;
    auto group=[](Metric id){
        if(id==Aprs)return 0;
        if(newsReading(id))return 1;
        if(id==Aircraft || id==AirEmergency || id==Marine)return 2;
        return 3;
    };
    auto identity=[this](const Target& t){
        auto& p=t.item;
        if(newsReading(t.type))return L"N/"+(p.incidentId.empty()?p.name:p.incidentId);
        if(t.type==Aprs)return L"R/"+p.name+L"\n"+p.aprs->text;
        // Follow the physical craft across position fixes and layer changes.
        if(t.type==FlightRestrictions && p.restriction){
            auto slot=p.restriction->next(utc);
            return L"T/"+p.restriction->id+L"/"+std::to_wstring(slot?slot->start:0);
        }
        if(t.type==LaunchBar)return L"L/"+p.name+std::to_wstring(p.cautionUntil);
        // One card per local lightning or hotspot cluster, not per sensor pixel.
        if(t.type==Lightning || t.type==Fires)
            return format(L"%d/%.1f/%.1f/%llu",int(t.type),p.lat,p.lon,p.utc/1800);
        if(t.type==Road && p.incidentId.empty())return p.name+format(L"/%.3f/%.3f",p.lat,p.lon);
        auto type=t.type==AirEmergency?Aircraft:t.type;
        auto identity=p.trackId?std::to_wstring(p.trackId):p.incidentId.empty()?p.name:p.incidentId;
        return std::to_wstring(type)+L"/"+identity;
    };
    struct Candidate{size_t index;int group;Tick previous,stamp;wstring key;};
    vector<Candidate> pool,routine;
    const bool quietView=windowed && radius<=75 && !config.alertsOnly;
    struct Live {size_t index;std::map<wstring,Cue>::iterator entry;};
    vector<Live> live;
    bool active[4]{};
    auto fit=[&](size_t i,Tick opened,Tick until,bool probe=false){
        auto& t=targets[i];auto& p=t.item;
        int kind=group(t.type);
        if(!probe && comments.size()>=3)return false;
        float x=mapWidth*.5f+float(t.plotted.east)*scale;
        float y=mapHeight*.5f-float(t.plotted.north)*scale;
        if(x<3*s || x>mapWidth-3*s || y<5*s || y>mapHeight-6*s)return false;
        float w=std::min((kind==0?208:kind==1?298:240)*s,mapWidth-12*s);
        float h=kind==0?(30+16*std::min<size_t>(4,p.aprs->wideLines.size()))*s:
                (kind==1 || kind==3?(p.brief.empty()?66:103):82)*s;
        float l=std::clamp(x-w*.5f,6*s,mapWidth-w-6*s);
        for(auto sign:{1,-1}){
            float top=y+sign*21*s-(sign<0?h:0);
            if(top<24*s || top+h>mapHeight-36*s)continue;
            if(probe)return true;
            bool overlap=false;
            for(auto& other:comments){
                auto& target=targets[other.target];
                float a=mapWidth*.5f+float(target.plotted.east)*scale;
                float b=mapHeight*.5f-float(target.plotted.north)*scale;
                if((std::abs(x-a)<22*s && std::abs(y-b)<22*s) ||
                   (l<other.left+other.width+10*s && other.left<l+w+10*s &&
                   top<other.top+other.height+10*s && other.top<top+h+10*s) ||
                   (a>=l-10*s && a<=l+w+10*s && b>=top-10*s && b<=top+h+10*s) ||
                   (x>=other.left-10*s && x<=other.left+other.width+10*s &&
                    y>=other.top-10*s && y<=other.top+other.height+10*s))overlap=true;
            }
            if(overlap)continue;
            comments.push_back({i,l,top,w,h,opened,until});
            active[kind]=true;return true;
        }
        return false;
    };
    for(size_t i=0;i<targets.size();++i){
        auto& t=targets[i];auto& p=t.item;
        if(t.cachedPin || (!p.utc && t.type!=FlightRestrictions && t.type!=LaunchBar))continue;
        int kind=group(t.type);
        if(kind==0 && (!p.aprs || p.aprs->wideLines.empty() || p.utc+900<=utc ||
           p.aprs->text.find_first_not_of(L" \t\r\n")==wstring::npos))continue;
        bool secondary=false;
        if(kind==2){
            if(p.cautionUntil && p.cautionUntil<=utc)continue;
            secondary=!alertObject(t.type,p,utc);
            Tick ttl=t.type==Marine?(secondary?300:1800):(secondary?45:300);
            if(p.utc+ttl<utc || (secondary && (!quietView || t.type==AirEmergency)))continue;
        }
        if(!inFrame(t))continue;
        // Avoid rescanning alert text on every animation frame between cues.
        auto key=identity(t);
        auto it=played.find(key);
        if(now<nextCue && it==played.end())continue;
        if(kind==3 && !eventBulletin(t.type,p,utc)){
            // Quiet local views may feature recent, ordinary observations.
            // Don't revive expired notices or promote minor seismic events.
            if(!quietView || !((t.type==Rail && p.utc+600>utc) ||
               ((t.type==Metar || t.type==Ocean || t.type==Stations) && p.utc+3600>utc)))continue;
            secondary=true;
        }
        if(it!=played.end()){
            live.push_back({i,it});
            continue;
        }
        // An unplaceable pin at the edge cannot hold the queue open.
        if(now<nextCue || !fit(i,0,0,true))continue;
        auto found=history.lastEnd.find(key);
        Tick previous=found==history.lastEnd.end()?0:found->second;
        Tick stamp=reportedAt(t.type,p);
        if(t.type==FlightRestrictions)stamp=p.restriction->next(utc)->start;
        if(t.type==LaunchBar)stamp=utc;
        (secondary?routine:pool).push_back({i,kind,previous,stamp?stamp:std::min(p.utc,utc),std::move(key)});
    }
    if(pool.empty() && live.empty())pool.swap(routine);
    // Lay out the stationary headlines before moving craft, even when
    // a new snapshot changes the order of targets under the camera.
    std::sort(live.begin(),live.end(),[&](const Live& a,const Live& b){
        bool newsA=newsReading(targets[a.index].type),newsB=newsReading(targets[b.index].type);
        if(newsA!=newsB)return newsA;
        return a.entry->second.opened<b.entry->second.opened;
    });
    for(auto& card:live){
        auto& cue=card.entry->second;
        int kind=group(targets[card.index].type);
        if((kind!=1 && active[kind]) || !fit(card.index,cue.opened,cue.until))continue;
        if(cue.awaitingReveal && now>=cue.opened+CommentCard::reveal){
            // Start the reading time on the first fully open frame. A slow
            // map render or a late timer tick must not eat into that time.
            Tick late=now-(cue.opened+CommentCard::reveal);
            cue.awaitingReveal=false;
            cue.until+=late;
            comments.back().until=cue.until;
            history.lastEnd[card.entry->first]=cue.until;
            history.lastClose=std::max(history.lastClose,cue.until);
            if(nextNews)nextNews+=late;
            if(nextCue>=cue.until-late)nextCue+=late;
        }
    }
    if(changed){
        for(auto it=played.begin();it!=played.end();){
            bool visible=std::any_of(live.begin(),live.end(),[&](const Live& card){return card.entry==it;});
            if(!visible)it=played.erase(it);else ++it;
        }
    }
    if(now<nextCue || comments.size()>=3)return;
    // A moving vessel gets a newer timestamp every poll. Let available
    // news lead over routine vehicle updates, then fill the other slots.
    auto sector=[&](const Target& t){
        if(radius<=150)return t.item.subtitle;
        return format(L"%d/%d",int(std::floor(t.plotted.east*scale*4/mapWidth)),
                              int(std::floor(t.plotted.north*scale*3/mapHeight)));
    };
    auto rank=[&](const Candidate& a){
        auto& t=targets[a.index];
        bool repeat=a.group==3?t.type==history.lastEvent:
            a.group==1 && !t.item.sources.empty() && t.item.sources.front().title==history.lastPublisher;
        // Favor a different source for similarly recent reports. Never put
        // an old edition above a fresh one just to alternate publishers.
        bool different=(radius<=150 && (a.group!=1 || t.item.subtitle.empty())) || std::find(history.lastCities.begin(),history.lastCities.end(),
                                                sector(t))==history.lastCities.end();
        bool urgent=(a.group==1 && t.item.cautionUntil>utc) ||
                    (t.type==Alerts && (t.item.subtitle==L"Severe" || t.item.subtitle==L"Extreme"));
        bool current=a.group!=1 || t.item.utc+config.reportAge()>=utc;
        return std::make_tuple(urgent,current,a.group!=2,different,a.stamp/10800,!repeat,t.type!=GoogleNews,a.stamp);
    };
    nextCue=now+800;
    if(pool.empty())return;
    // Fresh reports can interrupt the pause or a replay at any time.
    auto old=std::stable_partition(pool.begin(),pool.end(),[](const Candidate& a){return !a.previous;});
    if(old!=pool.begin()){
        pool.erase(old,pool.end());
        std::stable_sort(pool.begin(),pool.end(),[&](const Candidate& a,const Candidate& b){
            return rank(a)>rank(b);
        });
        // Occasionally give an ordinary story outside the leading city a
        // turn ahead of other routine reports. Keep urgent reports first.
        if(radius>150 && pool.size()>1 && pool.front().group==1 &&
           !std::get<0>(rank(pool.front())) && cueRandom()%4==0){
            size_t choice=0;unsigned n=0;
            for(size_t i=0;i<pool.size();++i)if(pool[i].group==1 && std::get<3>(rank(pool[i])) &&
                    std::get<1>(rank(pool[i]))==std::get<1>(rank(pool.front())) &&
                    cueRandom()%(++n)==0)choice=i;
            if(choice)std::swap(pool.front(),pool[choice]);
        }
    }else{
        // Draw without replacement from the reports left in this round.
        // The pause starts only after the final visible card closes.
        auto done=std::partition(pool.begin(),pool.end(),[&](const Candidate& a){
            return a.previous<history.roundStart;
        });
        if(done==pool.begin()){
            if(!comments.empty())return;
            Tick resume=history.lastClose+quietTime;
            if(now<resume){nextCue=std::min(nextCue,resume);return;}
            history.roundStart=now;
        }else pool.erase(done,pool.end());
        std::shuffle(pool.begin(),pool.end(),cueRandom);
        // Avoid opening a new round with the card that just closed.
        if(pool.size()>1 && pool.front().previous==history.lastClose){
            auto other=std::find_if(pool.begin()+1,pool.end(),[&](const Candidate& a){
                return a.previous!=history.lastClose;
            });
            if(other!=pool.end())std::iter_swap(pool.begin(),other);
        }
    }
    auto open=[&](const Candidate& a){
        auto& p=targets[a.index].item;
        Tick duration;
        if(a.group==0)duration=std::clamp<Tick>(6000+3000*p.aprs->wideLines.size(),12000,30000);
        else if(a.group==1){
            auto length=std::min<size_t>(200,p.name.size()+p.brief.size());
            duration=CommentCard::reveal+10000+5*length+CommentCard::retract;
        }else duration=9000+cueRandom()%3001;
        if(!fit(a.index,now,now+duration))return false;
        if(a.group==3)history.lastEvent=targets[a.index].type;
        if(a.group==1 || radius>150){
            std::rotate(history.lastCities.begin(),history.lastCities.begin()+1,history.lastCities.end());
            history.lastCities.back()=sector(targets[a.index]);
            if(a.group==1 && !p.sources.empty())history.lastPublisher=p.sources.front().title;
        }
        played[a.key]={now,now+duration,a.group==1};
        // Without a separate news gap a backlog of headlines would
        // replace each card immediately, regardless of the global timer.
        if(a.group==1)nextNews=std::max<Tick>(nextNews,now+duration+300+cueRandom()%4201);
        history.lastEnd[a.key]=now+duration;
        history.lastClose=std::max(history.lastClose,now+duration);
        if(a.group==2)history.nextCraft=now+40000+cueRandom()%36000;
        return true;
    };
    // Prefer different kinds of report in a burst. When only news fits,
    // allow a second story if the two markers are well separated.
    int slots=comments.size()<=1 && pool.size()>1 && cueRandom()%4==0?2:1;
    auto before=comments.size();
    for(auto& a:pool){
        // Keep routine craft spaced out on a busy map. On a quiet map
        // their separate timer must not extend the end-of-round pause.
        if(a.group==2 && now<history.nextCraft && now<history.lastClose+quietTime)continue;
        if(active[a.group] || (a.group==1 && now<nextNews))continue;
        if(open(a) && !--slots)break;
    }
    if(comments.size()==before)return;
    if(!before && slots && active[1]){
        const auto& first=targets[comments.front().target];
        for(auto& a:pool){
            if(a.group!=1)continue;
            const auto& other=targets[a.index];
            if(std::hypot(first.plotted.east-other.plotted.east,
                          first.plotted.north-other.plotted.north)*scale<190*s)continue;
            if(open(a))break;
        }
    }
    // Occasionally let *every* card close before the next arrival.
    // Otherwise mix quick follow-ups with more widely spaced openings.
    if(cueRandom()%6==0){
        Tick end=0;
        for(auto& card:comments)end=std::max(end,card.until);
        nextCue=end+6000+cueRandom()%4001;
    }else nextCue=now+(cueRandom()%3==0?450+cueRandom()%1401:1900+cueRandom()%5501);
}

// The window never runs the tour. Reports and trails keep moving without
// changing the camera, the active layer, or the user's selected object.
void FullMapView::inspect(Tick now){
    radius=std::min(manual.miles,ManualMap::limit(mapWidth,mapHeight));
    moving=tracking=restarted=false;
    orbitInterval=0;fade=1;position=0;
    upcoming.fill(Count);
    previousType=incoming=Count;
    featured=manual.layer;
    size_t old=focus;
    focus=SIZE_MAX;visible=0;
    // Several advisories can apply at exactly the same point. Offset the
    // glyphs, never the reported geography, identity or warning boundary.
    std::set<std::pair<int,int>> warnings;
    for(size_t i=0;i<targets.size();++i){
        auto& t=targets[i];
        bool movingPoint=t.interpolate(now);
        if(t.type==Alerts && mapHeight>0 && radius>0){
            t.plotted.east=t.east;t.plotted.north=t.north;
            if(inFrame(t)){
                double step=20*unit*2*radius/mapHeight;
                for(int n=0;n<20;++n){
                    t.plotted.east=t.east+(n%2?1:-1)*((n+1)/2)*step;
                    if(!inFrame(t))continue;
                    if(warnings.emplace(int(std::round(t.plotted.east/step)),int(std::round(t.north/step))).second)break;
                }
                if(!inFrame(t))t.plotted.east=t.east;
            }
        }
        if(t.type==manual.selected.type && t.key()==manual.selected){
            focus=i;featured=t.type;
            if(old!=i)focusAt=now;
        }
        if(!inFrame(t))continue;
        ++visible;
        if(movingPoint){
            if(t.orbital())orbitInterval=66667;
            else tracking=true;
        }
    }
    placeComments(now);
    // A still map normally redraws once a second. Animate just the
    // transitions, then let it idle during the reading interval.
    animatingCard=std::any_of(comments.begin(),comments.end(),
        [now](const CommentCard& card){return card.transitioning(now);});
}

void FullMapView::advance(Tick now){
    if(windowed){inspect(now);return;}
    restarted=false;
    if(!radius || now<phaseStart){
        completed.reset();featured=previousType=incoming=Count;
        focus=SIZE_MAX;focusAt=0;position=0;fade=1;
        home=nearRadius;
        double initial=home;
        auto first=nextType(initial);
        if(first!=Count && !isScene(first)){
            bool local=!targets.empty() && targets.front().item.miles<=nearRadius;
            home=singleCategory() || local?initial:std::min(initial,nearRadius);
        }
        phaseStart=now;radius=from=to=home;moving=false;
    }
    tracking=false;orbitInterval=0;
    if(featured==Orbitals)for(auto& t:orbitals)if(t.interpolate(now))orbitInterval=66667;
    for(auto& t:targets){
        if(t.orbital()){
            if(isScene(featured) || !t.interpolate(now) || !inFrame(t) || opacity(t.type)<.01f)continue;
            // About a quarter pixel per frame. Keep very slow tracks on
            // the normal snapshot cadence rather than rendering idle frames.
            double speed=std::hypot(t.ahead->east-t.lead.east,t.ahead->north-t.lead.north)
                         *500.*mapHeight/(radius*(t.orbitEnd-t.moveStart));
            if(speed>.25){
                int delay=int(std::clamp(250000./speed,33333.,250000.));
                if(!orbitInterval || delay<orbitInterval)orbitInterval=delay;
            }
        }else if(t.type==featured && t.interpolate(now) && inFrame(t))tracking=true;
    }
    bool landed=false;
    if(moving){
        double u=std::min(1.,double(now-phaseStart)/duration);
        // Blend two zero-slope curves for a gentler middle speed on long zooms.
        double ease=u*u*(.55*(3-2*u)+.45*u*(10+u*(6*u-15)));
        radius=from*std::pow(to/from,ease);
        if(u>=1){
            radius=to;moving=false;phaseStart=now;landed=true;
        }
    }
    if(targets.empty() && !pollution && !scenesAvailable()){
        focus=SIZE_MAX;position=0;
        featured=previousType=incoming=Count;completed.reset();fade=1;
        if(radar.empty() && cables.empty() && !clouds){
            radius=home;moving=false;
        }
        if(!moving && radius>home)radius=home;
    }else{
        if(featured!=Count && (!config.readingOn(featured) || (featured==PollutionMap && !pollution) ||
                 (isScene(featured) && !current()))){
            featured=previousType=Count;focus=SIZE_MAX;fade=1;
        }
        // Keep the outgoing report in the sidebar during travel. Only start
        // a new dwell after the camera has come to a complete stop.
        bool choose=false;
        if(landed){
            choose=!beginLayer(incoming,now);
            incoming=Count;
        }else if(!moving && (featured==Count || now>=focusAt ||
                (featured!=PollutionMap && !isScene(featured) && (focus>=targets.size() || !inFrame(targets[focus]))))){
            choose=featured==Count || !selectContact(now);
            if(choose && featured!=Count)completed.set(featured);
        }
        if(choose){
            double goal=radius;
            Metric next=nextType(goal);
            if(next==Count && completed.any()){
                // Start a fresh local view directly. Never sweep backwards
                // through the scales that were just visited.
                completed.reset();
                restarted=!singleCategory();
                next=nextType(goal);
                if(!isScene(next) && next!=Count){
                    home=goal;
                    if(restarted)radius=home;
                }
            }
            if(next!=Count){
                if(!isScene(next))zoomTo(goal,now);
                if(moving){
                    incoming=next;
                    if(focus>=targets.size() && featured!=PollutionMap && !isScene(featured)){
                        // A remote-only feed has no outgoing local selection.
                        for(size_t i=0;i<targets.size();++i)if(targets[i].type==next){
                            focus=i;featured=next;position=0;break;
                        }
                    }
                }else if(!beginLayer(next,now)){
                    completed.set(next);focus=SIZE_MAX;
                }
            }
        }
    }
    previewQueue();
    visible=std::count_if(targets.begin(),targets.end(),[&](const auto& t){return inFrame(t) && opacity(t.type)>.01f;});
    if(restarted && previousType!=Count)fadeStart=now;
    if(!config.animate || previousType==Count || featured==Count || now<fadeStart)fade=1;
    else{
        float t=std::min(1.f,float(now-fadeStart)/(isScene(featured)||isScene(previousType)?650.f:360.f));
        fade=t*t*(3-2*t);
    }
}

int FullMapView::frameInterval()const{
    if(moving || fade<1)return mapWidth*mapHeight<=1600000?16667:22222;
    if(tracking && (windowed || featured==Aircraft))return 33333;
    if(tracking)return orbitInterval?std::min(orbitInterval,66667):66667;
    return orbitInterval?orbitInterval:33333;
}

float FullMapView::cloudOpacity()const{
    if(!clouds || mapHeight<=0)return 0;
    // The forecast grid spans 280 x 168 miles. Whichever axis gets
    // closest to its data limit first controls the entire layer.
    const double horizontal=2*radius*mapWidth/(mapHeight*double(AirField::span));
    const double vertical=2*radius/((AirField::rows-1)*AirField::spacing);
    return .5f*smooth((.96-std::max(horizontal,vertical))/.40);
}

float FullMapView::worldFade()const{
    return windowed?0.f:smooth((radius-spaceStart)/1800.);
}

// Convert a home-relative azimuth and surface distance into a unit
// vector in the east / north / up frame at home, then into camera space.
using Globe=FullMapView::Globe;
Globe::Vector Globe::direction(double east,double north){
    double d=std::hypot(east,north),angle=d/earthRadius;
    double k=d>0?std::sin(angle)/d:0;
    return {east*k,north*k,std::cos(angle)};
}
Globe::Vector Globe::project(double e,double n) const{
    auto p=direction(e,n);
    auto dot=[&](Vector v){return p.x*v.x+p.y*v.y+p.z*v.z;};
    return {dot(east),dot(north),dot(front)};
}
void Globe::orient(const Place& home,const vector<StationPass>& passes){
    auto unit=[](Vector v){
        double n=std::hypot(v.x,v.y,v.z);
        return n<1e-9?Vector{0,0,1}:Vector{v.x/n,v.y/n,v.z/n};
    };
    // Keep home centered whenever both craft fit well inside the limb.
    // Otherwise face the midpoint of their ground positions for this stop.
    Vector sum{};bool fits=true;
    for(auto& pass:passes){
        double a=pass.contact.bearing*deg,d=pass.contact.miles;
        auto p=direction(d*std::sin(a),d*std::cos(a));
        sum.x+=p.x;sum.y+=p.y;sum.z+=p.z;fits&=p.z>.32;
    }
    front=fits?Vector{0,0,1}:unit(sum);
    double phi=home.lat*deg,s=std::sin(phi),c=std::cos(phi);
    double dl=std::atan2(front.x,c*front.z-s*front.y);
    center={L"Earth",std::asin(std::clamp(c*front.y+s*front.z,-1.,1.))/deg,
            std::remainder(home.lon+dl/deg,360.)};
    east={std::cos(dl),s*std::sin(dl),-c*std::sin(dl)};
    north={front.y*east.z-front.z*east.y,front.z*east.x-front.x*east.z,
           front.x*east.y-front.y*east.x};
}
void FullMapView::prepareGlobe(){
    bool wanted=featured==Orbitals && !orbitals.empty() && !stations.empty();
    if(!wanted){
        if(globeActive){globe={};chartAt=0;}
        globeActive=false;return;
    }
    const int diameter=2*std::max(4,int(std::min(mapWidth,mapHeight)*.45));
    bool reset=!globeActive || globe.atlas.width!=diameter || globe.atlas.outlines!=config.selectedSkin().terminal ||
               globe.atlas.scope!=config.selectedSkin().scope;
    if(!reset && current()){
        const auto& fix=current()->plotted;
        reset=globe.project(fix.east,fix.north).z<0;
    }
    if(reset){
        globe.orient(config.place,stations);
        globeActive=globe.atlas.prepare(globe.center,6218,320,false,0,{},diameter,diameter,true,config.selectedSkin().terminal,config.selectedSkin().scope);
        chartAt=0;
    }
}

void FullMapView::prepareSpace(){
    if(!config.on(StarChart)){
        skyChart={};chartAt=0;
        return;
    }
    if(!globeActive && (!worldFade() || mapHeight*worldEdge/radius>std::hypot(mapWidth,mapHeight)+48*unit))return;
    if(!chartAt || utc<chartAt || utc-chartAt>=60){
        skyChart=worldSky(globeActive?globe.center:config.place,utc);
        chartAt=utc;
    }
}

float FullMapView::opacity(Metric type)const{
    if(windowed)return .78f;
    float weight=featured==Count?1:type==featured?fade:type==previousType?1-fade:0;
    // Keep the secondary contacts legible through Quasar's translucent plot.
    const float quiet=widget && config.skin==Skin::Quasar?.49f:.36f;
    if(type==Satellites)return (quiet+(1-quiet)*weight)*(1-worldFade());
    if(type==CrewStations)weight=std::max(weight,worldFade());
    if(type==Fires)return .55f+.45f*weight;
    if(type==Wildfires)return .82f+.18f*weight;
    return quiet+(1-quiet)*weight;
}


namespace {
using namespace Gdiplus;
const Color ice(144,216,246),signal(102,255,201);
Color dim(Color value,BYTE alpha){return Color(alpha,value.GetR(),value.GetG(),value.GetB());}
Color tint(Metric id,Color hot){
    switch(id){
    case Aircraft:return ice;
    case Marine:case Ocean:case Water:return signal;
    case Parks:return Color(140,226,156);
    case Satellites:case CrewStations:case LaunchBar:return Color(251,211,123);
    case Fires:case Wildfires:return Color(255,51,47);
    case Alerts:case Lightning:case Volcano:case Quakes:case FlightRestrictions:return Color(255,111,85);
    case Aprs:case Repeater:case Broadcast:case RadioWx:case Towers:return Color(172,160,255);
    default:return hot;
    }
}
struct Plot {
    Graphics& g;
    const FullMapView& view;
    MapPicks* picks;
    const Config& c;
    float width,height,cx,cy,scale,u;
    Color hot;
    const Skin* theme=nullptr;
    bool terminal=false,aero=false,amp=false,scope=false,quasar=false;
    Color ice{144,216,246},signal{102,255,201},paper{239,249,250};
    std::vector<RectF> reserved;
    // A dense map uses the same two label sizes dozens of times per frame.
    std::map<std::pair<bool,float>,Font> fonts;
    Plot(Graphics& graphics,const FullMapView& v,MapPicks* hitMap=nullptr):g(graphics),view(v),picks(hitMap),c(v.config),
        width(float(v.mapWidth)),height(float(v.mapHeight)),cx(width/2),cy(height/2),
        scale(float(cy/v.radius)),u(v.unit),hot(GetRValue(c.color),GetGValue(c.color),GetBValue(c.color)){
        if(auto skin=c.theme();skin && (skin->tacticalMap || skin->terminal || skin->aero || skin->amp || skin->scope || skin->quasar)){
            terminal=skin->terminal;
            aero=skin->aero;
            amp=skin->amp;
            scope=skin->scope;
            quasar=skin->quasar;
            if(!terminal && !aero && !amp && !scope && !quasar)theme=skin;
            auto ink=[&](Skin::Ink i){
                auto rgb=skin->colors[i];return Color(GetRValue(rgb),GetGValue(rgb),GetBValue(rgb));
            };
            ice=ink(Skin::Signal);signal=ink(Skin::Guide);paper=ink(Skin::Paper);
        }
    }
    Color tint(Metric id,Color primary)const{
        if(!quasar)return hud::tint(id,primary);
        switch(id){
        case Fires:case Wildfires:case Alerts:case Lightning:case Volcano:case Quakes:case FlightRestrictions:return signal;
        case Satellites:case CrewStations:case LaunchBar:return Color(237,231,175);
        case Marine:case Ocean:case Water:return Color(88,201,232);
        case Aircraft:return ice;
        default:return primary;
        }
    }
    Color layer(Metric type,Color ink,int alpha=255)const{
        return dim(ink,BYTE(alpha*view.opacity(type)+.5f));
    }
    void line(float x,float y,float xx,float yy,Color ink,float weight=1){
        Pen p(ink,weight);g.DrawLine(&p,x,y,xx,yy);
    }
    void box(float x,float y,float w,float h,Color ink){
        SolidBrush brush(ink);g.FillRectangle(&brush,x,y,w,h);
    }
    void circle(float x,float y,float r,Color ink,float stroke=1){
        Pen pen(ink,stroke);g.DrawEllipse(&pen,x-r,y-r,r*2,r*2);
    }
    void label(const wstring& value,float x,float y,float w,float size,Color ink,
               bool right=false,bool mono=false,bool wrap=false){
        if(value.empty() || w<=0)return;
        auto face=c.language==Language::Japanese || c.language==Language::Korean || c.language==Language::Chinese?
            c.locale().font:(theme || terminal || aero || amp || scope || quasar)?c.selectedSkin().fonts[mono?Skin::Digits:Skin::Body].c_str():
            mono?L"Consolas":L"Bahnschrift";
        if(scope && !wrap){
            // Consolas is monospaced. Fit complete radio identifiers and
            // frequencies before GDI+ applies its ellipsis trimming.
            if(value.size()>2)size=std::min(size,std::max(7.f,(w-1)/(value.size()*.59f)));
        }
        if(quasar)ink=quasarText(ink);
        if(!wrap && mono && drawCounter(g,value,face,FontStyleRegular,size,x,y,w,right?2:0,ink))return;
        auto& font=fonts.try_emplace(std::make_pair(mono,size),face,size,FontStyleRegular,UnitPixel).first->second;
        StringFormat fmt;
        fmt.SetFormatFlags(wrap?StringFormatFlagsLineLimit:StringFormatFlagsNoWrap);
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetAlignment(right?StringAlignmentFar:StringAlignmentNear);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        SolidBrush brush(ink);
        float h=size*(wrap?2.85f:1.66f);
        g.DrawString(value.c_str(),-1,&font,RectF(x,y-h*.5f,w,h),&fmt,&brush);
    }
    bool room(const RectF& r)const{
        if(r.X<3 || r.Y<3 || r.GetRight()>width-3 || r.GetBottom()>height-3)return false;
        for(auto& other:reserved)if(other.IntersectsWith(r))return false;
        return true;
    }
    void brackets(float x,float y,float w,float h,float len,float weight,Color ink){
        Pen pen(ink,weight);pen.SetLineJoin(LineJoinMiter);
        for(int i:{0,1})for(int j:{0,1}){
            float a=x+w*i,b=y+h*j;
            PointF points[]={{a+len*(1-2*i),b},{a,b},{a,b+len*(1-2*j)}};
            g.DrawLines(&pen,points,3);
        }
    }
    void radarGrid(){
        // Chart grid is screen-aligned. The calibrated rings move with the terrain.
        const float grid=1-.45f*view.worldFade();
        int nx=std::max(2,int(cx/(63*u))),ny=std::max(2,int(cy/(63*u)));
        g.SetSmoothingMode(SmoothingModeNone);
        for(int i=-nx;i<=nx;++i)line(cx+i*cx/nx,0,cx+i*cx/nx,height,dim(ice,BYTE(grid*(i?40:92))));
        for(int i=-ny;i<=ny;++i)line(0,cy+i*cy/ny,width,cy+i*cy/ny,dim(ice,BYTE(grid*(i?40:92))));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        double step=std::pow(2.,std::floor(std::log2(view.radius/2.1)));
        for(int i=1;i<=10;i++){
            if(view.moving && i%2)continue;
            float r=float(step*i*scale);
            if(r>std::hypot(cx,cy))break;
            circle(cx,cy,r,dim(ice,BYTE(grid*(i%2?43:79))));
            if(i==2)for(int a=0;a<360;a+=view.moving?30:5){
                float dx=float(std::sin(a*deg)),dy=float(std::cos(a*deg));
                float len=(a%30?2:5)*u;
                line(cx+r*dx,cy+r*dy,cx+(r+len)*dx,cy+(r+len)*dy,dim(ice,140));
            }
        }
        if(theme){
            // Six radar sectors, with a broken outer scale and a three-arc
            // reticle around home. No moving header marks.
            float r=std::min(cx,cy)*.78f;
            for(int k=0;k<6;k++){
                float a=float(k*60*deg);
                float x=std::cos(a),y=std::sin(a);
                line(cx+x*r*.43f,cy+y*r*.43f,cx+x*r,cy+y*r,dim(hot,79),u*.7f);
                Pen ring(dim(hot,130),u);
                g.DrawArc(&ring,cx-r,cy-r,2*r,2*r,k*60+2.f,9.f);
            }
        }
    }
    void background(){
        // The manual map keeps geographic overlays without the HUD reticle.
        if(scope)return;
        if(!view.windowed)radarGrid();
        if(!view.moving && !view.routes.empty()){
            Pen cable(layer(Cables,signal,73),1);
            // Draw the visible cable segments in batches of connected
            // polylines. Never bridge a clipped or discontinuous segment.
            vector<PointF> run;
            auto flush=[&](){
                if(run.size()>1)g.DrawLines(&cable,run.data(),int(run.size()));
                run.clear();
            };
            for(auto& q:view.routes){
                float x=cx+q.x*scale,y=cy+q.y*scale,xx=cx+q.xx*scale,yy=cy+q.yy*scale;
                if(std::min(x,xx)>=width || std::max(x,xx)<=0 ||
                   std::min(y,yy)>=height || std::max(y,yy)<=0)continue;
                if(!run.empty() && (run.back().X!=x || run.back().Y!=y))flush();
                if(run.empty())run.emplace_back(x,y);
                run.emplace_back(xx,yy);
            }
            flush();
        }
        // Perimeters are only drawn for matching, still active WFIGS reports.
        // Separate rings preserve islands. No size or radius is guessed.
        if(view.boundaries){
            Pen border(Color(235,255,55,51),std::max(1.3f,u*1.3f));
            border.SetLineJoin(LineJoinRound);
            for(const auto& t:view.targets)if(t.type==Wildfires && !t.item.incidentId.empty()){
                auto it=view.boundaries->find(t.item.incidentId);
                if(it==view.boundaries->end() || it->second.observed+14*86400<=view.utc)continue;
                vector<PointF> points;
                for(auto& ring:it->second.rings){
                    points.clear();
                    for(auto& pt:ring)points.emplace_back(cx+pt.east*scale,cy-pt.north*scale);
                    if(points.size()>=4)g.DrawLines(&border,points.data(),int(points.size()));
                }
            }
        }
        if(c.on(Parks)){
            vector<PointF> path;
            for(auto& t:view.targets)if(t.item.park){
                const bool focus=&t==view.current();
                Pen edge(dim(tint(Parks,hot),focus?240:158),u*(focus?1.7f:1.05f));
                for(auto& line:t.item.park->outlines){
                    path.clear();
                    for(auto& p:line)path.emplace_back(cx+p.east*scale,cy-p.north*scale);
                    if(path.size()>=2)g.DrawLines(&edge,path.data(),int(path.size()));
                }
            }
        }
        for(const auto& t:view.targets)if(auto shape=t.item.weatherArea){
            Pen edge(layer(t.type,Color(255,126,74),194),u);
            for(const auto& outline:shape->outlines){
                vector<PointF> poly;
                for(const auto& pt:outline)poly.push_back({cx+pt.east*scale,cy-pt.north*scale});
                if(poly.size()>=3)g.DrawPolygon(&edge,poly.data(),int(poly.size()));
            }
        }
        for(auto& t:view.targets)if(auto area=t.item.restriction){
            for(auto& outline:area->outlines){
                vector<PointF> poly;
                for(auto& pt:outline)poly.push_back({cx+pt.east*scale,cy-pt.north*scale});
                if(poly.size()<3)continue;
                bool active=std::any_of(area->windows.begin(),area->windows.end(),[&](auto& w){return w.start<=view.utc && view.utc<w.end;});
                Color color=active?Color(255,88,69):hot;
                Pen p(layer(t.type,color,185),u);SolidBrush b(layer(t.type,color,23));
                if(!active)p.SetDashStyle(DashStyleDash);
                g.FillPolygon(&b,poly.data(),int(poly.size()));
                g.DrawPolygon(&p,poly.data(),int(poly.size()));
            }
        }
    }
    void symbol(Metric id,float x,float y,float heading,Color color,float size,Glyph glyph=Glyph::Generic){
        marker(g,scope,id,x,y,heading,color,size,glyph);
    }
    static void marker(Graphics& g,bool scope,Metric id,float x,float y,float heading,Color color,float size,Glyph glyph){
        auto state=g.Save();
        g.TranslateTransform(x,y);
        g.ScaleTransform(size,size);
        if(heading>=0)g.RotateTransform(heading);
        if(scope && (id==Aircraft || id==Marine))g.SetSmoothingMode(SmoothingModeNone);
        Pen pen(color,1.25f);SolidBrush brush(color),dark(Color(4,14,23));
        if(glyph==Glyph::Train && heading<0){
            g.DrawRectangle(&pen,-2,-5,4,10);g.DrawLine(&pen,-2,0,2,0);
        }else if(!geography::vehicle(g,glyph,color))switch(id){
        case WorldNews:case LocalNews:case ConflictNews:case CyberNews:case GoogleNews:
            g.FillRectangle(&dark,-6,-5,12,10);g.DrawRectangle(&pen,-6,-5,12,10);
            g.DrawLine(&pen,-4,-3,4,-3);g.FillRectangle(&brush,-4,-1,4,4);
            g.DrawLine(&pen,1,0,4,0);g.DrawLine(&pen,1,3,4,3);break;
        case RoadCameras:
            g.FillRectangle(&dark,-6,-4,12,8);g.DrawRectangle(&pen,-6,-4,12,8);
            g.DrawEllipse(&pen,-2,-2,4,4);g.DrawLine(&pen,-3,-6,1,-6);break;
        case Chokepoints:
            for(int k:{-1,1}){
                g.DrawLine(&pen,6*k,-6,2*k,0);g.DrawLine(&pen,2*k,0,6*k,6);
            }break;
        case Disasters:case NaturalEvents:{
            PointF triangle[]={{0,-7},{7,5},{-7,5}};
            g.FillPolygon(&dark,triangle,3);g.DrawPolygon(&pen,triangle,3);
            g.DrawLine(&pen,0,-3,0,1);g.FillRectangle(&brush,-1,2,2,2);break;
        }
        case AirEmergency:case Aircraft:{
            PointF shape[]={{0,-7},{1,-5},{1,-2},{6,1},{6,2},{1,1},{1,4},{2.5f,5.5f},{2.5f,6},{0,5.5f},{-2.5f,6},{-2.5f,5.5f},{-1,4},{-1,1},{-6,2},{-6,1},{-1,-2},{-1,-5}};
            g.FillPolygon(&brush,shape,int(std::size(shape)));
            break;
        }
        case Parks:{
            PointF tree[]={{0,-7},{4,-1},{2,-1},{5,3},{-5,3},{-2,-1},{-4,-1}};
            g.FillPolygon(&brush,tree,7);g.DrawLine(&pen,0,2,0,6);break;
        }
        case Marine:{
            PointF hull[]={{0,-7},{3,-2},{3,5},{-3,5},{-3,-2}};
            g.FillPolygon(&brush,hull,5);
            break;
        }
        case CrewStations:
            g.RotateTransform(-24.f);
            g.DrawLine(&pen,-9,0,9,0);g.FillRectangle(&brush,-1,-4,2,8);
            for(int a:{-9,-5,2,6})for(int b:{-5,1})g.FillRectangle(&brush,a,b,3,4);
            break;
        case Satellites:
            g.RotateTransform(-38.f);
            g.FillRectangle(&brush,-2,-3,4,6);g.DrawLine(&pen,-7,0,7,0);
            for(int a:{-8,4})g.FillRectangle(&brush,a,-2,4,4);
            break;
        case Fires:g.FillEllipse(&brush,-3,-3,6,6);break;
        case Wildfires:
            g.DrawEllipse(&pen,-6,-6,12,12);g.FillRectangle(&brush,-3,-3,6,6);break;
        case Volcano:{
            PointF peak[]={{-6,5},{-2,-2},{2,-2},{6,5}};
            g.DrawPolygon(&pen,peak,4);g.FillEllipse(&brush,-1,-6,2,2);break;
        }
        case Alerts:{
            PointF triangle[]={{0,-7},{7,6},{-7,6}};
            g.DrawPolygon(&pen,triangle,3);g.DrawLine(&pen,0,-2,0,1);g.FillEllipse(&brush,-1,3,2,2);break;
        }
        case Quakes:
            g.DrawEllipse(&pen,-5,-5,10,10);g.FillEllipse(&brush,-2,-2,4,4);break;
        case Aprs:case Towers:case Repeater:case RadioWx:case Broadcast:
            g.DrawLine(&pen,0,-1,0,5);g.FillEllipse(&brush,-2,-3,4,4);
            g.DrawArc(&pen,-5,-6,10,10,130,100);g.DrawArc(&pen,-5,-6,10,10,-50,100);break;
        case LaunchBar:{
            PointF rocket[]={{0,-7},{2,-3},{2,1},{4,4},{-4,4},{-2,1},{-2,-3}};
            g.FillPolygon(&brush,rocket,7);g.DrawLine(&pen,0,5,0,7);break;
        }
        case Plants:case Lightning:{
            PointF bolt[]={{1,-6},{-4,1},{0,1},{-1,6},{4,-1},{1,-1}};
            g.FillPolygon(&brush,bolt,6);
            if(id==Plants)g.DrawEllipse(&pen,-7,-7,14,14);
            break;
        }
        case Ocean:case Water:
            g.DrawArc(&pen,-6,-3,12,8,10,160);g.DrawLine(&pen,-6,6,6,6);
            if(id==Ocean){g.DrawLine(&pen,0,-5,0,4);g.FillEllipse(&brush,-2,-6,4,4);}
            else g.DrawLine(&pen,-5,0,5,0);
            break;
        case FlightRestrictions:case Outages:
            g.DrawEllipse(&pen,-6,-6,12,12);
            if(id==Outages)g.DrawLine(&pen,-4,0,4,0);
            else g.DrawLine(&pen,-4,4,4,-4);
            break;
        case Radiation:
            for(int start:{0,120,240})g.DrawArc(&pen,-5,-5,10,10,start,60);
            g.FillEllipse(&brush,-2,-2,4,4);break;
        case Stations:case Metar:
            g.DrawEllipse(&pen,-3,-3,6,6);
            if(id==Metar){g.DrawLine(&pen,2,-2,6,-6);g.DrawLine(&pen,3,-6,6,-6);}
            else for(int a:{-1,1}){g.DrawLine(&pen,0,a*4,0,a*6);g.DrawLine(&pen,a*4,0,a*6,0);}
            break;
        case Road:
            for(int a:{-1,1})g.DrawLine(&pen,a*2,-5,a*5,5);
            g.DrawLine(&pen,0,0,0,3);break;
        case Cables:
            g.DrawLine(&pen,-4,3,4,-3);g.FillEllipse(&brush,-6,1,4,4);g.FillEllipse(&brush,2,-5,4,4);break;
        default:
            g.RotateTransform(45.f);g.FillRectangle(&dark,-3,-3,6,6);g.DrawRectangle(&pen,-3,-3,6,6);
        }
        g.Restore(state);
    }
    // The full chart has room for flight-level data next to each callsign.
    // Reserve only the successfully placed tags. Simpler labels can still
    // fit when several airframes share the same patch of sky.
    bool flightTag(float x,float y,const Contact& item,Color ink,bool active){
        if(!scope || view.featured!=Aircraft || item.name.empty())return false;
        wstring alt,speed;
        for(auto& field:item.fields){
            if(field.title==L"ALTITUDE")alt=field.value+L"'";
            if(field.title==L"GRND SPEED")speed=field.value+L" kt";
        }
        float w=std::clamp(float(std::max({item.name.size(),alt.size(),speed.size()}))*7.1f+8,47.f,85.f)*u;
        float h=(15+(alt.empty()?0:10)+(speed.empty()?0:10))*u;
        float gap=(active?20:10)*u;
        // Give the callsign its full width even when display scaling rounds
        // the native font advance up to the next device pixel.
        if(item.name.size()>10 || u<.95f)return false;
        for(float shift:{0.f,-.48f,.48f,-1.f,1.f})for(float side:{1.f,-1.f}){
            RectF r(x+(side>0?gap:-w-gap),y+h*(shift-.5f),w,h);
            if(!room(r))continue;
            Color rail=active?ink:dim(ink,171);
            float edge=side>0?r.X:r.GetRight();
            line(x+side*(active?13:5)*u,y,edge,y,rail,.8f*u);
            line(edge,y,edge,r.Y+h*.5f,rail,.8f*u);
            box(r.X,r.Y,w,h,Color(220,3,3,7));
            scopeplot::bracket(g,r,rail,u);
            label(item.name,r.X+2*u,r.Y+7*u,w-4*u,11*u,ink,false,true);
            float row=r.Y+17*u;
            for(auto s:{&alt,&speed})if(!s->empty()){
                label(*s,r.X+2*u,row,w-4*u,10*u,paper,false,true);
                row+=10*u;
            }
            r.Inflate(2*u,2*u);
            reserved.push_back(r);
            return true;
        }
        return false;
    }
    // Place tags using only reservations from the current label layer.
    bool tag(float x,float y,wstring value,Color color,int tier,float margin=0){
        if(value.empty())return false;
        float size=(tier==2?12.f:tier==1?9.4f:9.1f)*u;
        if(value.size()>26)value=value.substr(0,25)+L"…";
        bool wide=std::any_of(value.begin(),value.end(),[](auto ch){return ch>0x2fff;});
        float w=std::min(width*.44f,size*(value.size()*(wide?1.05f:.58f)+1.1f));
        float h=size*1.68f,gap=margin+(tier==2?22:tier==1?9:4)*u;
        for(float offset:{0.f,-1.f,1.f,-2.f,2.f})for(int side:{1,-1}){
            if(tier<2 && std::abs(offset)>1)continue;
            RectF r(x+(side>0?gap:-gap-w),y+h*(offset-.5f),w,h);
            if(!room(r))continue;
            reserved.push_back(r);
            if(tier==2){
                line(x+side*13*u,y,x+side*gap,r.Y+h*.5f,color,1.2f*u);
                if(terminal){
                    line(r.X,r.Y+h-1,r.X+w,r.Y+h-1,color,u);
                    label(value,r.X+2*u,r.Y+h*.5f,w-4*u,size,color,false,true);
                    return true;
                }
                box(r.X,r.Y,w,h,color);
                label(value,r.X+2*u,r.Y+h*.5f,w-4*u,size,Color(color.GetA(),0,9,14),false,true);
            }else{
                if(!terminal && (!scope || tier))box(r.X,r.Y,w,h,Color(tier==1?color.GetA()*188/225:188,3,12,18));
                label(value,r.X+u,r.Y+h*.5f,w-2*u,size,color,false,true);
            }
            return true;
        }
        return false;
    }

    void wakes(){
        // A short, tapered wake drawn in map coordinates stays attached
        // during a zoom. Older observations fade in time as well as distance.
        for(size_t i=0;i<view.targets.size();++i){
            const auto& t=view.targets[i];
            if((!view.windowed && t.type!=view.featured) || !t.segment || t.segment>=t.trail.size())continue;
            const bool selected=i==view.focus;
            float x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
            const float limit=(view.windowed?(selected?180:115):(selected?80:53))*u;
            if(x<-limit || y<-limit || x>width+limit || y>height+limit)continue;
            float used=0;
            Color ink=t.item.responder?Color(255,61,51):scope?(selected?signal:hot):selected?paper:tint(t.type,hot);
            // Start at the latest measured dot when the icon has moved
            // beyond it. Do not save an estimate as a new breadcrumb.
            for(size_t j=t.segment+size_t(t.projecting());j>0 && used<limit;--j){
                const auto& f=t.trail[j-1];
                float xx=cx+float(f.east)*scale,yy=cy-float(f.north)*scale;
                float len=std::hypot(xx-x,yy-y);
                if(len<.35f)continue;
                float span=std::min(limit-used,len);
                float age=float(view.utc-std::min(view.utc,t.trail[std::min(j,t.trail.size()-1)].stamp));
                float lifetime=(view.windowed || t.type==Rail)?float(historySeconds(t.type)):(t.type==Aircraft?50.f:300.f);
                float strength=std::max(0.f,1-age/lifetime);
                // Leave a small fix dot at the previous report when it
                // clears the icon. Do not stretch short movements on screen.
                if(len<=span && used+len>(view.windowed?4:7)*u){
                    float r=u*(selected?1.35f:1.f);
                    box(xx-r,yy-r,2*r,2*r,layer(t.type,ink,int(165*strength*(1-(used+len)/limit))));
                }
                int steps=std::clamp(int(span/(4*u)),1,16);
                for(int k=0;k<steps;++k){
                    float a=span*k/steps,b=span*(k+1)/steps;
                    float fade=1-(used+(a+b)*.5f)/limit;
                    if(j==1)fade*=1-(a+b)*.5f/span;
                    fade=std::sqrt(std::max(0.f,fade));
                    auto color=layer(t.type,ink,int((selected?255:220)*strength*fade));
                    line(x+(xx-x)*a/len,y+(yy-y)*a/len,x+(xx-x)*b/len,y+(yy-y)*b/len,
                         color,u*(selected?1.9f:1.4f)*(.65f+.45f*fade));
                }
                used+=span;x=xx;y=yy;
            }
        }
    }
    // The chosen city stays attached to the fixed center, independently of
    // the atlas' zoom-dependent city list. Reserve the label before placing
    // moving callsigns, keeping the same position throughout a flyover.
    void locationLabel(const wstring& name){
        reserved.emplace_back(cx-7*u,cy-7*u,14*u,14*u);
        if(name.empty())return;
        Font font(c.locale().font,11.5f*u,FontStyleRegular,UnitPixel);
        StringFormat fmt;
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        RectF bounds;
        g.MeasureString(name.c_str(),-1,&font,PointF(0,0),&fmt,&bounds);
        float w=std::min(width*.44f,bounds.Width+12*u),h=18*u;
        RectF rect(cx-w*.5f,cy+12*u,w,h);
        auto clear=[&](){
            if(!room(rect))return false;
            for(const auto& t:view.targets)if(t.type==Wildfires){
                float x=cx+float(t.east)*scale,y=cy-float(t.north)*scale;
                if(rect.IntersectsWith(RectF(x-4*u,y-4*u,8*u,8*u)))return false;
            }
            return true;
        };
        for(float gap:{12.f,-12.f,21.f,-21.f,36.f,-36.f}){
            rect.Y=cy+gap*u-(gap<0?h:0);
            if(clear())break;
        }
        reserved.push_back(rect);
        if(!terminal)box(rect.X,rect.Y,w,h,Color(228,2,15,22));
        brackets(rect.X,rect.Y,w,h,3*u,u,dim(signal,175));
        fmt.SetAlignment(StringAlignmentCenter);
        fmt.SetLineAlignment(StringAlignmentCenter);
        SolidBrush text(signal);
        g.DrawString(name.c_str(),-1,&font,rect,&fmt,&text);
    }
    void contacts(){
        const auto& points=view.targets;
        auto selected=view.focus;
        const float world=view.worldFade();
        if(selected<points.size() && points[selected].type==Satellites && world>=1)selected=SIZE_MAX;
        auto highlight=[&](Color ink){
            return selected<points.size() && points[selected].type==Satellites?dim(ink,BYTE(ink.GetA()*(1-world))):ink;
        };
        int cap=std::clamp(int(width*height/(u*u*4400)),20,240);
        if(view.moving)cap=std::clamp(cap/2,15,54);
        if(view.widget)reserved.emplace_back(0,0,90*u,20*u);
        reserved.emplace_back(width-160*u,0,160*u,28*u);
        reserved.emplace_back(0,height-32*u,160*u,32*u);
        reserved.emplace_back(width-212*u,height-27*u,212*u,27*u);
        reserved.emplace_back(159*u,height-22*u,std::max(0.f,width-370*u),22*u);
        bool onMap=false;
        if(selected<points.size()){
            const auto& p=points[selected].plotted;
            onMap=std::abs(p.east)*scale<cx-18*u && std::abs(p.north)*scale<cy-18*u;
        }
        // Keep every in-frame report selectable. Where full symbols clash,
        // use small colored points below the label layer instead of discarding
        // the rest of the feed. This never uses the saver highlight limit.
        const float density=view.windowed?std::clamp((c.windowDensity-40)/472.f,0.f,1.f):0;
        const float symbolScale=u*(1-.28f*density);
        if(view.windowed){
            for(auto& t:points){
                float x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
                if(!view.inFrame(t)){
                    if(picks && std::abs(x-cx)<3*cx && std::abs(y-cy)<3*cy)
                        picks->neighbors.push_back({x-cx,y-cy,float(t.plotted.heading),t.type,t.item.responder,t.item.unmeasuredFire,t.item.glyph});
                    continue;
                }
                if(picks)picks->marks.push_back({x+view.left,y+view.top,float(t.plotted.heading),t.key(),t.item.responder,t.item.unmeasuredFire,t.item.glyph});
                if(t.type!=Fires && t.type!=Wildfires){
                    float r=std::max(1.1f,1.65f*symbolScale);
                    box(x-r,y-r,2*r,2*r,dim(t.item.responder?Color(255,61,51):scope?hot:tint(t.type,hot),144));
                }
            }
        }
        // A reported origin without measured acreage is a point only. Keep
        // it selectable, without a name plate, warning ring or estimated area.
        for(const auto& t:points)if(t.item.unmeasuredFire){
            float x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
            symbol(Fires,x,y,0,layer(Wildfires,tint(Wildfires,hot)),u);
        }
        // Hot pixels are context. Paint them before all labels, never as
        // collision obstacles, and merge clusters when they share a pixel.
        std::set<std::pair<int,int>> hotCells;
        float cell=std::max(1.f,(view.moving?5.f:3.f)*u);
        for(size_t i=0;i<points.size();++i){
            auto& t=points[i];
            if(t.type!=Fires || i==selected)continue;
            float x=cx+float(t.east)*scale,y=cy-float(t.north)*scale;
            if(x<0 || x>width || y<0 || y>height || !hotCells.emplace(int(x/cell),int(y/cell)).second)continue;
            float r=(view.featured==Fires?2.7f:2.15f)*u;
            box(x-r,y-r,2*r,2*r,layer(Fires,tint(Fires,hot)));
        }
        // Layout the ground first. A moving transponder, even the selected
        // one, must never move a city, landmark or a fixed contact. Permit
        // foreground symbols to cross dimmer layers without forcing a reflow.
        auto level=[&](Metric type){
            switch(type){
            case Aircraft:case Marine:case Rail:case Aprs:
            case Satellites:case CrewStations:return view.windowed?1:type==view.featured?2:1;
            default:return 0;
            }
        };
        auto location=upper(c.place.name);
        if(!view.windowed)locationLabel(location);
        const float zoom=view.base.height?float(view.base.range/view.radius)*height/view.base.height:1;
        size_t anchors=reserved.size();
        Color accent=view.windowed?Color(255,255,255):scope?highlight(signal):terminal?highlight(Color(255,61,49)):onMap && points[selected].type==CrewStations?
                     stationInk(points[selected].item.trackId):highlight(hot);
        if(view.windowed && view.manual.namedPin.valid()){
            const auto& p=view.manual.namedPin;
            double d=distanceMiles(c.place.lat,c.place.lon,p.lat,p.lon),a=bearingTo(c.place,p.lat,p.lon)*deg;
            float x=cx+float(d*sin(a))*scale,y=cy-float(d*cos(a))*scale;
            if(x>=0 && y>=0 && x<width && y<height){
                circle(x,y,8*u,accent,1.5f*u);box(x-2*u,y-2*u,4*u,4*u,accent);
                reserved.emplace_back(x-10*u,y-10*u,20*u,20*u);
                tag(x,y,upper(p.name),accent,2);anchors=reserved.size();
            }
        }
        // Give remote reports the same chance at a full glyph and a
        // label when the plot is crowded. Every pin stays selectable.
        vector<size_t> paintOrder;
        if(view.windowed && view.radius>150 && points.size()>40){
            MapArea area(points.size(),cx/scale,cy/scale);
            paintOrder.reserve(points.size());
            for(size_t i=0;i<points.size();++i)paintOrder.push_back(i);
            MapArea::spread(paintOrder,[&](size_t i){
                return area.cell(points[i].plotted.east,points[i].plotted.north);
            });
        }
        for(int z=0;z<3;++z){
            reserved.resize(anchors);
            if(onMap && !points[selected].item.unmeasuredFire && level(points[selected].type)==z){
                const auto& t=points[selected];
                float x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
                reserved.emplace_back(x-17*u,y-17*u,34*u,34*u);
                if(t.type!=Aircraft || !flightTag(x,y,t.item,accent,true))tag(x,y,newsReading(t.type)?t.item.subtitle:t.item.name,accent,2);
                anchors=reserved.size();
            }
            int budget=view.windowed?std::clamp(int(width*height/(symbolScale*symbolScale*2200)),60,1200):
                       z==1?std::max(10,cap/2):cap;
            int labels=0;
            if(z){
                // Each station belongs to the corresponding mobile layer.
                for(size_t i=0;i<points.size();++i){
                    const auto& t=points[i];
                    if(i==selected || t.type!=CrewStations || level(t.type)!=z)continue;
                    float x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
                    if(x<12*u || x>width-12*u || y<12*u || y>height-12*u)continue;
                    auto color=layer(t.type,stationInk(t.item.trackId));
                    circle(x,y,12*u,dim(color,BYTE(147*world)),u);
                    symbol(t.type,x,y,-1,color,u);
                    reserved.emplace_back(x-9*u,y-8*u,18*u,16*u);
                    tag(x,y,t.item.name,color,1,5*u);
                }
            }
            struct Mark {size_t i;float x,y;};
            vector<Mark> marks;
            // Offer one symbol per layer before filling the remaining space.
            ReadingSet seen;
            for(int pass=0;pass<2;pass++)for(size_t pos=0;pos<points.size();++pos){
                size_t i=paintOrder.empty()?pos:paintOrder[pos];
                auto& t=points[i];
                if(i==selected || t.item.unmeasuredFire || t.type==CrewStations || t.type==Fires || level(t.type)!=z || (t.type==Satellites && world>=1))continue;
                float x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
                if(x<5*u || x>width-5*u || y<5*u || y>height-5*u)continue;
                if(pass==0 && seen[t.type])continue;
                // Once one symbol per layer has been offered, skip unresolved
                // clusters at world scale instead of overpainting the same pixel.
                if(pass && (int(marks.size())>=budget || (view.moving &&
                    std::abs(x-cx)<8*u && std::abs(y-cy)<8*u)))continue;
                RectF r(x-6*symbolScale,y-6*symbolScale,12*symbolScale,12*symbolScale);
                if(int(marks.size())<budget && room(r)){
                    marks.push_back({i,x,y});reserved.push_back(r);
                    seen.set(t.type);
                }else if(pass==1 && !view.moving && !view.windowed){
                    bool overlap=false;
                    for(auto& m:marks)if(m.i==i){overlap=true;break;}
                    if(!overlap && room({x-u,y-u,2*u,2*u}))
                        box(x-u,y-u,2*u,2*u,layer(t.type,t.item.responder?Color(255,61,51):tint(t.type,hot),129));
                }
            }
            if(!z){
                // Establish geographic context before secondary contact labels.
                const PollutionMask coverage(view.base.width,view.base.height,view.base.range);
                int cities=0;
                auto cityLabel=[&](float x,float y,wstring caption){
                    if(!room({x-2*u,y-2*u,4*u,4*u}))return;
                    float east=(x-cx)/scale,north=(cy-y)/scale;
                    bool hasAqi=view.base.airField && coverage.opacity(east,north)>.25f;
                    if(hasAqi)caption+=format(L"  %.0f",view.base.airField->sample(east,north));
                    if(tag(x,y,caption,hasAqi?paper:scope?Color(146,143,232):Color(153,186,201),0)){
                        ++cities;box(x-u,y-u,2*u,2*u,ice);
                        reserved.emplace_back(x-2*u,y-2*u,4*u,4*u);
                    }
                };
                // Use an ordinary atlas label, even for a town missing from
                // the bundled gazetteer. A panned center is never a town.
                if(view.windowed){
                    const auto& start=view.manual.startingCity.valid()?view.manual.startingCity:c.place;
                    location=upper(start.name);
                    if(!c.mapPanned || view.manual.startingCity.valid()){
                        double miles=distanceMiles(c.place.lat,c.place.lon,start.lat,start.lon);
                        double bearing=bearingTo(c.place,start.lat,start.lon)*deg;
                        cityLabel(cx+float(miles*sin(bearing))*scale,cy-float(miles*cos(bearing))*scale,location);
                    }
                }
                // Reserve a few quiet labels for islands and landforms before
                // dense city names use up the space along the coast.
                int places=0;
                for(auto& feature:view.base.physical){
                    if(places>=std::clamp(cap/16,2,7))break;
                    if(upper(feature.name)==location)continue;
                    if(feature.rank<100 && view.radius>50)continue;
                    if(feature.rank<155 && view.radius>220)continue;
                    if(feature.rank<200 && view.radius>650)continue;
                    float x=cx+feature.x*zoom,y=cy+feature.y*zoom;
                    if(tag(x,y,upper(feature.name),scope?Color(144,147,211):Color(116,164,179),0))++places;
                }
                for(auto& city:view.base.cities){
                    if(cities>=std::max(6,cap/5))break;
                    auto caption=upper(city.name);
                    if(caption!=location)cityLabel(cx+city.x*zoom,cy+city.y*zoom,caption);
                }
                geography::regions(g,view.base,cx,cy,zoom,u,float(scale*earthRadius),std::clamp(cap/9,2,16),
                                   reserved,[&](const RectF& r){return room(r);});
            }
            for(auto& mark:marks){
                auto& t=points[mark.i];
                auto color=t.item.responder || t.item.cautionUntil>view.utc?Color(255,73,53):scope?hot:tint(t.type,hot);
                if(t.cachedPin)color=dim(color,106);
                if(!view.windowed || t.type!=Alerts)symbol(t.type,mark.x,mark.y,float(t.plotted.heading),layer(t.type,color),symbolScale,t.item.glyph);
                if(labels<budget/3){
                    if(t.type==Aircraft && flightTag(mark.x,mark.y,t.item,layer(t.type,color),false))++labels;
                    else if(tag(mark.x,mark.y,newsReading(t.type)?t.item.subtitle:t.item.name,layer(t.type,color,225),1))++labels;
                }
            }
            if(!z && !view.moving){
                auto peaks=view.windowed?geography::windowSummits(width,height,u,density,view.visible):geography::SummitStyle{};
                geography::landmarks(g,view.base,cx,cy,zoom,u,true,std::clamp(cap/19,3,9),reserved,
                    [&](const RectF& r){return room(r);},
                    [&](float x,float y,const wstring& s,Color color){return tag(x,y,s,color,0);},peaks);
            }
        }
        if(!view.windowed){
            brackets(cx-5*u,cy-5*u,10*u,10*u,4*u,1.3f*u,signal);
            box(cx-u,cy-u,2*u,2*u,paper);
        }
        // A closing card must never take its warning icon with it. Paint
        // these last so label crowding cannot reduce them to a single pixel.
        if(view.windowed)for(auto& t:points)if(t.type==Alerts && view.inFrame(t)){
            float x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
            auto color=Color(255,128,92);
            if(t.east!=t.plotted.east)line(cx+float(t.east)*scale,y,x,y,dim(color,130),u);
            symbol(Alerts,x,y,-1,color,u*1.22f);
            if(picks)picks->marks.push_back({x+view.left,y+view.top,-1,t.key()});
        }
        // Named active fires remain prominent. Hotspots are under the text.
        for(auto& t:points)if(t.type==Wildfires && !t.item.unmeasuredFire){
            float x=cx+float(t.east)*scale,y=cy-float(t.north)*scale;
            if(x<0 || x>width || y<0 || y>height)continue;
            float r=3.2f*u;
            box(x-r,y-r,2*r,2*r,layer(t.type,tint(t.type,hot)));
        }
        if(onMap){
            const auto& t=points[selected];
            if(t.item.unmeasuredFire)return;
            float x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
            circle(x,y,13*u,accent,1.4f*u);
            if(!view.windowed)brackets(x-16*u,y-16*u,32*u,32*u,6*u,1.2f*u,highlight(signal));
            symbol(t.type,x,y,float(t.plotted.heading),t.item.responder?Color(255,61,51):t.type==Wildfires || t.type==Fires?tint(t.type,hot):highlight(scope?signal:paper),1.26f*u,t.item.glyph);
        }else if(selected<points.size()){
            // A distant subject can be beyond the frame during travel.
            // Point along its bearing without giving it a false map position.
            const auto& t=points[selected];
            double dist=std::max(.0001,std::hypot(t.plotted.east,t.plotted.north));
            float dx=float(t.plotted.east/dist),dy=float(-t.plotted.north/dist);
            float r=1/std::max(std::abs(dx)/std::max(1.f,cx-18*u),
                               std::abs(dy)/std::max(1.f,cy-36*u));
            for(int k:{0,1}){
                float x=cx+dx*(r-k*6*u),y=cy+dy*(r-k*6*u);
                for(int sign:{-1,1})line(x,y,x-(6*dx+sign*5*dy)*u,y-(6*dy-sign*5*dx)*u,
                                         highlight(k?dim(hot,144):hot),1.8f*u);
            }
        }
    }
    void craftCard(const FullMapView::Target& t,const FullMapView::CommentCard& r){
        auto& p=t.item;
        const float s=std::max(.95f,u),x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
        const bool emergency=alertObject(t.type,p,view.utc);
        const Color tintColor=emergency?Color(255,96,86):ice;
        const Color soft=emergency?Color(255,190,180):Color(192,206,215);
        float l=r.left+10*s,w=r.width-20*s;
        line(x,y,std::clamp(x,l,l+w),y<r.top?r.top:r.top+r.height,dim(tintColor,175),s);
        circle(x,y,11*s,tintColor,1.2f*s);
        symbol(t.type,x,y,float(t.plotted.heading),tintColor,s*1.2f,p.glyph);
        if(picks)picks->marks.push_back({x+view.left,y+view.top,float(t.plotted.heading),t.key(),emergency,false,p.glyph});
        GraphicsPath path;hud::aero::rounded(path,{r.left,r.top,r.width,r.height},6*s);
        SolidBrush fill(emergency?Color(246,38,15,21):Color(246,14,21,29));Pen border(dim(tintColor,175),s);
        g.FillPath(&fill,&path);g.DrawPath(&border,&path);
        bool sea=t.type==Marine;
        wstring heading=emergency?(sea?L"MARINE SERVICE":L"AIR SERVICE"):
            (sea?L"MARINE TRAFFIC":L"FLIGHT GRID");
        if(emergency)for(auto& field:p.extraFields){
            if(field.title==L"Squawk" && (field.value==L"7500" || field.value==L"7600" || field.value==L"7700"))
                heading=L"SQUAWK "+field.value;
            if(field.title==L"Emergency")heading=upper(field.value);
        }
        if(sea && p.cautionUntil>view.utc)heading=L"AIS BEACON";
        label(heading,l,r.top+13*s,w-45*s,11*s,tintColor,false,true);
        label(c.timeLabel(p.utc),l,r.top+13*s,w,10*s,soft,true,true);
        label(p.name,l,r.top+32*s,w,14*s,paper);
        label(p.subtitle.empty()?(emergency && sea?L"Rescue / service vessel":L"Reported signal"):p.subtitle,
              l,r.top+50*s,w,11.4f*s,soft);
        wstring stats;
        for(auto& f:p.fields)if(f.title==L"ALTITUDE" || f.title==L"SPEED" || f.title==L"GRND SPEED" ||
            f.title==L"TRACK" || f.title==L"COURSE"){
            if(!stats.empty())stats+=L"   ";
            stats+=f.value+L" "+f.unit;
        }
        if(stats.empty())stats=distance(p.miles)+L" MI";
        label(stats,l,r.top+68*s,w,11*s,paper,false,true);
    }
    void headlineCard(const FullMapView::Target& t,const FullMapView::CommentCard& r){
        const auto& p=t.item;
        float s=std::max(.95f,u),x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
        const bool warning=redBulletin(t.type,p,view.utc);
        const auto accent=warning?Color(255,112,91):ice;
        float end=std::clamp(x,r.left+8*s,r.left+r.width-8*s);
        line(x,y,end,y<r.top?r.top:r.top+r.height,dim(accent,176),s);
        symbol(t.type,x,y,-1,accent,s*1.22f);
        // The visible newspaper wins hit testing for co-located reports.
        if(picks)picks->marks.push_back({x+view.left,y+view.top,-1,t.key()});
        GraphicsPath shape;
        hud::aero::rounded(shape,{r.left,r.top,r.width,r.height},6*s);
        SolidBrush fill(warning?Color(246,38,15,21):Color(246,14,21,29));Pen border(dim(accent,134),s);
        g.FillPath(&fill,&shape);g.DrawPath(&border,&shape);
        float l=r.left+10*s,w=r.width-20*s;
        wstring source=newsReading(t.type) && !p.sources.empty()?p.sources.front().title:
            t.type==LaunchBar?L"LAUNCH":channel(t.type).name;
        auto stamp=t.type==Alerts?L"EXP "+c.timeLabel(p.utc):c.timeLabel(p.utc,newsReading(t.type) || view.utc>p.utc+86400);
        if(t.type==FlightRestrictions && p.restriction){
            source=L"ACTIVE TFR";
            if(auto slot=p.restriction->next(view.utc))stamp=L"END "+c.timeLabel(slot->end,true);
        }
        if(t.type==LaunchBar)stamp=L"T−"+remaining(p.cautionUntil,view.utc);
        if(!p.subtitle.empty())source+=(newsReading(t.type)?L"  /  ≈ ":L"  /  ")+p.subtitle;
        label(source,l,r.top+13*s,w-std::max(54.f,stamp.size()*6.2f)*s,11*s,accent);
        label(stamp,l,r.top+13*s,w,10*s,accent,true,true);
        label(p.name,l,r.top+42*s,w,13*s,paper,false,false,true);
        if(!p.brief.empty())label(p.brief,l,r.top+80*s,w,11.8f*s,Color(192,206,215),false,false,true);
    }
    void radioCard(Tick now,const FullMapView::Target& t,const FullMapView::CommentCard& r){
        const float s=std::max(.95f,u);
        const Color accent=redBulletin(t.type,t.item,view.utc)?Color(255,112,91):scope?signal:terminal?hot:Color(183,172,255);
        const auto& lines=t.item.aprs->wideLines;
        float x=cx+float(t.plotted.east)*scale,y=cy-float(t.plotted.north)*scale;
        bool below=y<r.top;
        float edge=below?r.top:r.top+r.height;
        line(x,y+(below?7:-7)*s,x,edge,accent,1.1f*s);
        GraphicsPath shape;
        hud::aero::rounded(shape,{r.left,r.top,r.width,r.height},5*s);
        SolidBrush fill(Color(243,17,21,29));
        Pen border(dim(accent,122),s);
        g.FillPath(&fill,&shape);g.DrawPath(&border,&shape);
        float l=r.left+9*s,w=r.width-18*s;
        label(t.item.name,l,r.top+12*s,w-46*s,11.5f*s,accent,false,true);
        label(c.timeLabel(t.item.utc),l,r.top+12*s,w,10*s,ice,true,true);
        // Preview several lines. The pinned sidebar can scroll the full packet.
        size_t rows=std::min<size_t>(4,lines.size());
        size_t first=std::min<size_t>(lines.size()-rows,(now-r.opened)/3000);
        for(size_t i=0;i<rows;i++){
            bool more=i+1==rows && first+rows<lines.size();
            label(lines[first+i]+(more?L"…":L""),l,r.top+(30+16*i)*s,w,12*s,paper,false,true);
        }
    }
    void commentCards(Tick now){
        for(auto& r:view.comments){
            auto& t=view.targets[r.target];
            auto saved=g.Save();
            // Reveal from the marker, then retract. The placement itself
            // stays still during the reading interval.
            float mix=std::min({1.f,float(now-r.opened)/r.reveal,float(r.until-now)/r.retract});
            if(mix<1){
                mix=mix*mix*(3-2*mix);
                float anchor=cy-float(t.plotted.north)*scale;
                float edge=anchor<r.top?r.top+r.height+2:r.top-2;
                float end=anchor+(edge-anchor)*mix;
                g.SetClip(RectF(0,std::min(anchor,end),width,std::abs(end-anchor)),CombineModeIntersect);
            }
            if(picks && mix>.5f){
                RECT box{view.left+int(r.left),view.top+int(r.top),view.left+int(r.left+r.width),view.top+int(r.top+r.height)};
                MapPicks::Mark mark{cx+float(t.plotted.east)*scale+view.left,cy-float(t.plotted.north)*scale+view.top,
                    float(t.plotted.heading),t.key(),t.item.responder,t.item.unmeasuredFire,t.item.glyph};
                picks->callouts.emplace_back(box,std::move(mark));
            }
            if(t.type==Aprs)radioCard(now,t,r);
            else if(t.type==Aircraft || t.type==Marine || t.type==AirEmergency)craftCard(t,r);
            else headlineCard(t,r);
            g.Restore(saved);
        }
    }
    void surround(){
        const Color legend=view.windowed?Color(208,208,208):ice;
        auto state=g.Save();g.ScaleTransform(u,u);
        float w=width/u,h=height/u;
        if(theme){
            for(int i=0;i<4;i++){
                float x=7+i*6.f;
                PointF slash[]={{x,13},{x+4,5},{x+8,5},{x+4,13}};
                SolidBrush brush(i==3?signal:hot);g.FillPolygon(&brush,slash,4);
            }
            if(view.widget && w<550)label(format(L"%03u",unsigned(view.visible)),36,9,32,11,signal,false,true);
        }
        if(view.globeActive){
            label(L"CelesTrak / SGP4",9,h-10,w-18,9.2f,ice,false,true);
            label(L"↑ N",w-50,10,42,10.5f,legend,true,true);
            g.Restore(state);return;
        }
        if(view.widget && w<550){
            auto radius=distance(view.radius)+L" "+c.tr(L"MI");
            box(w-76,1,75,17,Color(215,1,10,16));
            label(radius,w-75,9,70,10.3f,legend,true,true);
            if(!theme)label(format(L"%u ",unsigned(view.visible))+upper(c.tr(L"In view")),5,10,w-87,9.8f,legend,false,true);
        }else{
        box(w-151,0,151,22,Color(219,1,10,16));
        label(format(L"%u  /  ",unsigned(view.visible))+upper(c.tr(L"In view")),w-148,11,138,11,legend,true,true);
        double d=80*u/scale;
        double base=std::pow(10.,std::floor(std::log10(d)));
        d=base*(d/base<1.5?1:d/base<3.5?2:d/base<7.5?5:10);
        float end=12+float(d*scale/u);
        box(0,h-30,155,30,Color(198,1,10,16));
        line(12,h-8,end,h-8,legend,u);
        for(float x:{12.f,end,(end+12)/2})line(x,h-12,x,h-6,legend,u);
        label(distance(d)+L" "+c.tr(L"MI"),10,h-20,127,10,legend,false,true);
        }
        wstring attribution;
        auto addCredit=[&](const wchar_t* name){
            if(!attribution.empty())attribution+=L"   /   ";
            attribution+=name;
        };
        if(std::any_of(view.targets.begin(),view.targets.end(),[&](auto& t){
            return t.type==Marine && t.item.shipSource==ShipSource::Aishub && view.extent(t)<=view.radius*1.1;
        }))addCredit(shipCredit(ShipSource::Aishub));
        if(auto* active=view.current();active && active->type==Marine && active->item.shipSource!=ShipSource::Aishub)
            addCredit(shipCredit(active->item.shipSource));
        if(view.streetView.source ||
           (c.on(Parks) && std::any_of(view.targets.begin(),view.targets.end(),[](const auto& t){return t.type==Parks;})))
            addCredit(L"OpenFreeMap · © OpenMapTiles · © OpenStreetMap contributors");
        if(c.on(Rail) && finnishRail(c.place))addCredit(L"Fintraffic / digitraffic.fi · CC BY 4.0");
        if(view.contourView.source)addCredit(L"Mapzen Terrain");
        if(view.cloudOpacity()>0)addCredit(L"Open-Meteo");
        if(!view.radar.empty() && view.radarRange>0)addCredit(L"RainViewer");
        if(!view.cables.empty())addCredit(L"TeleGeography");
        if(view.widget && w<550 && attribution.empty()){
            label(format(L"%+.3f°  %+.3f°  ↑ N",c.place.lat,c.place.lon),6,h-10,w-12,9.6f,legend,true,true);
            g.Restore(state);return;
        }
        if((view.windowed || view.widget) && !attribution.empty()){
            // Keep every provider visible alongside the scale and coordinates.
            // A narrow plot gets a separate row just above the two legends.
            const bool narrow=w<650;
            float span=std::max(1.f,w-(narrow?12.f:370.f));
            float center=narrow?w*.5f:w*.5f-23;
            float bottom=h-(narrow && !(view.widget && w<550)?31.f:1.f);
            const float creditSize=view.widget?8.6f:10.2f;
            auto& face=fonts.try_emplace(std::make_pair(false,creditSize),
                L"Segoe UI",creditSize,FontStyleRegular,UnitPixel).first->second;
            StringFormat fmt;
            fmt.SetAlignment(StringAlignmentCenter);
            fmt.SetLineAlignment(StringAlignmentCenter);
            RectF measured;
            g.MeasureString(attribution.c_str(),-1,&face,RectF(0,0,span,h),&fmt,&measured);
            float rows=std::ceil(measured.Height)+4;
            float back=std::min(span+6,std::ceil(measured.Width)+12);
            box(center-back*.5f,bottom-rows,back,rows,Color(200,1,10,16));
            SolidBrush text(ice);
            g.DrawString(attribution.c_str(),-1,&face,RectF(center-span*.5f,bottom-rows,span,rows),&fmt,&text);
            if(view.widget && w<550){g.Restore(state);return;}
        }else if(!attribution.empty()){
            float span=std::min(w-385,12+float(attribution.size())*5.5f);
            if(span>0){
                float x=(w-span)*.5f-24;
                box(x,h-20,span,20,Color(200,1,10,16));
                label(attribution,x+4,h-10,span-8,8.8f,ice,false,true);
            }
        }
        box(w-201,h-25,201,25,Color(198,1,10,16));
        label(format(L"%07.3f°%lc  %08.3f°%lc   ↑ N",std::abs(c.place.lat),c.place.lat<0?L'S':L'N',
              std::abs(c.place.lon),c.place.lon<0?L'W':L'E'),w-199,h-12,190,10.5f,legend,true,true);
        g.Restore(state);
    }
    // The APRS text window is the only scrolling region. Fit the actual
    // glyphs (including fallback fonts) without trimming packet contents.
    float aprsComment(const AprsReport& note,Tick now,float w,float top){
        Tick span=note.duration(true)*1000;
        Tick remain=view.focusAt>now?view.focusAt-now:0;
        Tick elapsed=view.windowed?((now-std::min(now,view.focusAt))%std::max<Tick>(1,span))/1000:
                     view.position?(span-std::min(span,remain))/1000:0;
        int first=note.firstLine(elapsed,true);
        size_t steps=note.scrollSteps(true);
        size_t count=std::min(note.wideLines.size(),AprsReport::visibleLines);
        label(upper(c.tr(note.title)),0,top+11,w,10.4f,hot,false,true);
        const float textWidth=w-(steps?8:1),start=top+23,spacing=15;
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsNoClip);
        fmt.SetLineAlignment(StringAlignmentCenter);
        Font font(L"Consolas",11.8f,FontStyleRegular,UnitPixel);
        SolidBrush ink(paper);
        for(size_t i=0;i<count;++i){
            const auto& s=note.wideLines[first+i];
            RectF bounds;
            g.MeasureString(s.c_str(),-1,&font,PointF(0,0),&fmt,&bounds);
            auto saved=g.Save();
            g.TranslateTransform(1.f,start+(i+.5f)*spacing);
            float fit=std::min(1.f,(textWidth-2)/std::max(1.f,bounds.Width));
            g.ScaleTransform(fit,fit);
            g.DrawString(s.c_str(),-1,&font,PointF(0,0),&fmt,&ink);
            g.Restore(saved);
        }
        if(steps){
            float length=spacing*count,thumb=std::max(10.f,length*count/note.wideLines.size());
            box(w-3,start,2,length,dim(ice,65));
            box(w-3,start+(length-thumb)*first/steps,2,thumb,hot);
        }
        float bottom=start+spacing*count+6;
        line(0,bottom,w,bottom,dim(ice,125),u);
        return bottom+6;
    }
    float queueRows(float w,Metric current){
        const auto& next=view.upcoming;
        int rows=int(std::count_if(next.begin(),next.end(),[](Metric id){return id!=Count;}));
        if(!rows)return 0;
        // One row rolls out into the fixed title as the new last item enters.
        constexpr float pitch=14,top=24;
        float offset=view.priorQueue[0]==current?(1-view.fade)*pitch:0;
        auto saved=g.Save();
        g.SetClip(RectF(0,top,w,pitch*rows),CombineModeIntersect);
        auto row=[&](int index,Metric id){
            float y=top+(index+.5f)*pitch+offset;
            auto name=upper(c.tr(readingName(id)));
            auto ink=dim(amp?hot:ice,BYTE(std::clamp(235.f-52*(index+offset/pitch),90.f,255.f)));
            label(name,20,y,w-20,std::min(10.3f,213.f/std::max<size_t>(1,name.size())),ink);
        };
        if(offset>0)row(-1,current);
        for(int i=0;i<rows;++i){
            label(format(L"+%d",i+1),0,top+(i+.5f)*pitch,19,9.2f,dim(signal,218-i*38),false,true);
            row(i,next[i]);
        }
        g.Restore(saved);
        line(0,top+pitch*rows+2,w,top+pitch*rows+2,dim(ice,96));
        return pitch*rows+6;
    }
    // The widget, screen saver and app inspector share the same telemetry.
    vector<FieldValue> details(const FullMapView::Target* active,Metric id,bool air)const{
        vector<FieldValue> fields;
        if(active && (id==Planets || id==Juno || newsReading(id)))fields=active->item.fields;
        else if(active){
            double miles=std::hypot(active->plotted.east,active->plotted.north);
            double bearing=std::fmod(std::atan2(active->plotted.east,active->plotted.north)/deg+360.,360.);
            fields=active->item.fields;
            if(fields.size()>4)fields.resize(4);
            if(fields.size()<=2 || view.windowed){
                const double d=miles/earthRadius,a=bearing*deg,lat=c.place.lat*deg;
                double phi=std::asin(std::clamp(std::sin(lat)*std::cos(d)+std::cos(lat)*std::sin(d)*std::cos(a),-1.,1.));
                double lon=c.place.lon+std::atan2(std::sin(a)*std::sin(d)*std::cos(lat),std::cos(d)-std::sin(lat)*std::sin(phi))/deg;
                fields.push_back({L"LATITUDE",format(L"%+.3f",phi/deg),L"°"});
                fields.push_back({L"LONGITUDE",format(L"%+.3f",std::remainder(lon,360.)),L"°"});
            }
            fields.push_back({L"DISTANCE",distance(miles),L"MI"});
            fields.push_back({L"BEARING",format(L"%03u",unsigned(bearing+.5)%360),L"°"});
        }
        if(air){
            auto& data=*view.pollution;
            fields.push_back({L"US AQI",std::to_wstring(data.values[AirField::count/2]),L""});
            fields.push_back({L"PEAK AQI",std::to_wstring(data.values[data.peak]),L""});
            fields.push_back({L"UPDATED",L"",L"",view.pollutionAt});
        }
        return fields;
    }
    wstring reportSource(const FullMapView::Target& target,Metric id,const AprsReport* note,Tick now)const{
        if(target.cachedPin)return c.tr(L"Cached");
        if(id==Rail){
            for(const auto& row:target.item.extraFields)if(row.title==L"Source")
                return row.value==L"trains.csv"?row.value:L"Fintraffic / digitraffic.fi";
            return L"Amtraker";
        }
        wstring source=id==Aircraft?L"adsb.lol":id==Satellites?L"CelesTrak":id==Marine?L"AISHub contributors":
            id==LaunchBar?L"The Space Devs":channel(id).source;
        if(note)source=note->source==AprsReport::World?L"APRS World":
            note->source==AprsReport::Stream?L"APRS-IS":L"aprs.csv";
        // The timestamp remains the actual report time. The automatic
        // tour replays past observations. Windowed estimates are labeled.
        if(target.projecting())return upper(c.tr(L"Estimated"));
        if(view.windowed && (id==Aircraft || id==AirEmergency))return source;
        if(id==Aircraft && target.item.utc && target.item.utc+15<view.utc){
            bool playing=target.remaining(now)>0;
            source=upper(c.tr(playing?L"Replay":L"Cached"));
        }
        return source;
    }
#include "map-inspector.inc"
    void side(Tick now){
        auto state=g.Save();
        g.TranslateTransform(width+view.sideGap*u,0);
        g.ScaleTransform(u,u);
        float w=view.sideWidth,h=height/u;
        if(view.windowed){
            inspector(now,w,h);
            g.Restore(state);
            return;
        }
        if(amp){
            deck::casework(g,-4,0,w+6,h);
            deck::well(g,-2,22,w+2,h-25,Color(4,5,9));
            g.TranslateTransform(3,0);
            w-=8;
        }else if(aero){
            auto rgb=c.selectedSkin().colors[Skin::Dark];
            hud::aero::body(g,{-3,.5f,w+5,h-1},9,Color(GetRValue(rgb),GetGValue(rgb),GetBValue(rgb)),hot,true);
            box(0,4,w,h-8,Color(155,0,35,93));
        }else if(view.widget && !terminal)box(-3,0,w+5,h,scope?Color(3,3,7):Color(255,5,14,21));
        auto active=view.current();
        const bool air=view.featured==PollutionMap && view.pollution;
        auto id=active?active->type:air?PollutionMap:Count;
        auto color=scope?signal:active?tint(id,hot):ice;
        auto title=upper(c.tr(id!=Count?readingName(id):L"Regional map"));
        PointF ribbon[]={{0,0},{w,0},{w-9,21},{0,21}};
        SolidBrush ink(hot);
        if(quasar){
            line(0,20,w,20,dim(paper,92),.6f);
            line(0,20,w*.18f,20,signal,1.5f);
        }else if(scope){
            box(0,0,w,20,hot);
        }else if(amp){
            deck::rail(g,-2,10,9);
            deck::well(g,w-49,3,48,15,Color(3,4,7));
        }else if(aero){
            line(2,21,w-1,21,ice,.7f);
        }else if(terminal){
            line(0,1,w,1,hot,.7f);line(0,20,w,20,hot,.7f);
        }else if(theme){
            box(0,0,w,21,Color(255,46,23,8));
            box(0,0,2,21,hot);
            line(2,20,w-11,20,hot);line(w-11,20,w,12,hot);
            for(int i=0;i<3;i++)line(w-9+i*3.f,3,w-12+i*3.f,9,signal,1.5f);
        }else g.FillPolygon(&ink,ribbon,4);
        bool progress=active && id!=Juno && view.position>0;
        float room=w-17-(progress?39:0);
        if(amp && !progress)deck::rail(g,w-48,10,46);
        if(amp)room=w-60;
        label(title,amp?10:aero?6:4,aero?12:10,room,std::clamp(room*1.65f/std::max<size_t>(1,title.size()),8.7f,12.f),quasar||aero||amp?paper:(theme || terminal)?hot:Color(0,0,0));
        if(progress){
            unsigned total=view.position+unsigned(std::count_if(view.targets.begin(),view.targets.end(),
                [&](auto& t){return t.queued && t.type==id && (view.moving || view.inFrame(t));}));
            if(view.isScene(id))total=unsigned(std::min(view.subjects().size(),c.mapStopLimit()));
            label(format(L"%02u/%02u",view.position,total),w-(amp?48:54),aero?12:10,39,10.3f,amp?hot:(quasar || aero)?signal:(theme || terminal)?paper:Color(0,0,0),true,true);
        }
        float shift=(view.widget && h<310 && id==Aprs)?0:queueRows(w,id);
        const auto& place=c.place;
        auto name=active?active->item.name:place.name;
        if(id==Planets)name=c.tr(name);
        auto description=active?active->item.description(c):wstring(c.tr(c.alertsOnly?L"No matching alerts":L"No reports"));
        if(air){
            Instrument local;local.aqi=view.pollution->values[AirField::count/2];
            description=c.tr(local.airCategory());
        }
        auto note=active && id==Aprs?active->item.aprs.get():nullptr;
        bool comment=note && !note->wideLines.empty();
        bool tight=view.widget && h<345;
        float nameSize=std::min(name.size()>16?13.5f:17.5f,w/8);
        if(amp)box(-2,shift+(comment||tight?27:33),w+4,24,Color(23,45,169));
        if(theme && !comment){
            box(0,shift+28,2,26,signal);
            label(name,5,shift+41,w-5,nameSize,paper,false,false,true);
        }else label(name,0,shift+(comment||tight?39:45),w,nameSize,paper,false,false,true);
        if(!description.empty() && description!=name)
            label(description,0,shift+(comment?62:tight?65:77),w,10.6f,theme?signal:color,false,false,true);
        float rule=shift+(comment?76:tight?80:96);
        line(0,rule,w,rule,dim(color,155),u);
        auto fields=details(active,id,air);
        float y=comment?aprsComment(*note,now,w,rule):rule+6;
        float step=std::clamp((h-65-y)/std::max(4.f,float(fields.size())),28.f,64.f);
        // On very wide, short displays use compact rows for all the stats.
        bool compact=!fields.empty() && y+step*fields.size()>h-56;
        if(compact)step=(h-56-y)/fields.size();
        for(auto& field:fields){
            if(theme){
                box(0,y,w,step-2,Color(255,27,17,9));
                box(0,y,2,std::max(2.f,step*.45f),hot);
            }
            if(!compact && y+step>h-56)break;
            auto text=field.text(c),unit=c.tr(field.unit);
            if(compact){
                label(upper(c.tr(field.title)),theme?4:0,y+step*.46f,w*.47f-2,9.4f,ice,false,true);
                if(!unit.empty())text+=L" "+unit;
                float size=std::clamp((w*.53f-3)*1.65f/std::max<size_t>(1,text.size()),8.8f,11.f);
                label(text,w*.47f,y+step*.46f,w*.53f,size,theme || quasar?paper:hot,true,true);
                y+=step;
                continue;
            }
            if(quasar){
                label(upper(c.tr(field.title)),1,y+6,w-2,9.4f,dim(paper,193),false,true);
                float pad=unit.empty()?0:std::max(24.f,7.f*unit.size()+4);
                label(text,1,y+step*.64f,w-pad-3,std::min(19.f,step*.46f),paper);
                if(pad)label(unit,w-pad,y+step*.64f,pad,10,ice,true,true);
                line(0,y+step-2,w,y+step-2,dim(paper,55),.65f);
                y+=step;
                continue;
            }
            if(scope && step>=30){
                auto key=upper(c.tr(field.title));
                float tw=std::min(w,6.8f*key.size()+10.f);
                box(0,y,tw,12,hot);
                label(key,3,y+6,tw-5,10,Color(3,3,7),false,true);
                float top=y+12,bottom=std::min(y+step-3,y+34);
                Pen pen(hot,.85f);
                g.DrawRectangle(&pen,.4f,top,w-.8f,bottom-top);
                float pad=unit.empty()?0:std::max(22.f,6.5f*unit.size()+5);
                label(text,3,(top+bottom)/2,w-pad-7,15,hot,false,true);
                if(pad)label(unit,w-pad-3,(top+bottom)/2,pad,10.5f,hot,true,true);
                y+=step;
                continue;
            }
            if(aero)hud::aero::bead(g,7,y+6,3.2f,signal);
            label(upper(c.tr(field.title)),aero?14:theme?5:0,y+6,w-(aero?18:5),9.4f,theme?signal:ice,false,true);
            float pad=unit.empty()?0:std::max(24.f,7.f*unit.size()+4);
            float size=std::min(16.f,std::max(10.f,(w-pad)*1.65f/std::max<size_t>(1,text.size())));
            label(text,(theme||aero)?4:0,y+step*.64f,w-pad-4,size,(theme||aero)?paper:hot,false,true);
            if(pad)label(unit,w-pad,y+step*.64f,pad,10,signal,true,true);
            line(0,y+step-2,w,y+step-2,dim(ice,48));
            y+=step;
        }
        if(active){
            auto source=reportSource(*active,id,note,now);
            label(source,0,h-38,w-47,9.3f,ice);
            bool timed=note && std::any_of(fields.begin(),fields.end(),[&](const auto& f){
                return f.instant==active->item.utc;
            });
            if(active->item.utc && !timed)label(c.timeLabel(active->item.utc),w-50,h-38,50,10,signal,true,true);
        }
        line(0,h-24,w,h-24,dim(hot,160),u);
        if(view.isScene(id)){
            label(id==Planets?c.tr(L"Sun"):id==Juno?c.tr(L"Jupiter"):c.tr(L"Earth"),0,h-10,w-45,10,hot,false,true);
            label(c.timeLabel(view.utc),w-56,h-10,56,11,signal,true,true);
        }else{
            label(upper(c.tr(L"Map objects")),0,h-10,w-40,10,hot,false,true);
            label(format(L"%03u",unsigned(view.targets.size())),w-40,h-10,40,13,signal,true,true);
        }
        g.Restore(state);
    }
#include "map-space.inc"
    void draw(Tick now,[[maybe_unused]] const uint32_t* pixels){
        auto saved=g.Save();
        g.SetClip(RectF(0,0,width,height),CombineModeIntersect);
        if(view.featured==Planets)solarSystem();
        else if(view.featured==Juno)jupiterView();
        else if(view.globeActive){
            space();
            globeContacts();
        }else{
            background();
            space();
            wakes();
            contacts();
            if(view.windowed)commentCards(now);
        }
        if(view.windowed && picks){
            // Keep clean strips under the fixed readouts. A drag can then
            // move only the geography without an extra full-frame copy.
            g.Flush(FlushIntentionSync);
            int w=view.mapWidth,h=view.mapHeight;
            int band=picks->band=std::min(h/2,int(std::ceil(32*u))+2);
            picks->underlay.resize(size_t(w)*band*2);
            for(int i=0;i<band*2;++i){
                int y=i<band?i:h-2*band+i;
                std::copy_n(pixels+size_t(view.top+y)*view.width+view.left,w,picks->underlay.data()+size_t(i)*w);
            }
        }
        if(view.featured!=Planets && view.featured!=Juno)surround();
        g.Restore(saved);
        if(view.windowed){side(now);return;}
        Pen border(quasar?dim(ice,120):dim(hot,156),1);
        if(!aero && !amp)g.DrawRectangle(&border,0.f,0.f,width,height);
        if(quasar){
            for(int i=1;i<80;i++){
                float x=width*i/80,y=height*i/80;
                float d=(i%5?2.f:5.f)*u;
                Color c=i==40?signal:dim(ice,145);
                line(x,0,x,d,c,.65f*u);line(x,height,x,height-d,c,.65f*u);
                if(i%2==0){
                    line(0,y,d,y,c,.65f*u);line(width,y,width-d,y,c,.65f*u);
                }
            }
            brackets(0,0,width,height,7*u,1.1f*u,ice);
        }else if(amp){
            deck::bevel(g,0,0,width,height,Color(132,134,161),Color(61,64,98),2*u);
            deck::bevel(g,2*u,2*u,width-4*u,height-4*u,Color(21,21,32),Color(113,115,148),u);
            deck::rail(g,6*u,3*u,std::min(width*.22f,132*u));
        }else if(aero){
            GraphicsPath frame;
            hud::aero::rounded(frame,{u,u,width-2*u,height-2*u},10*u);
            Pen chrome(hot,1.65f*u);
            g.DrawPath(&chrome,&frame);
            if(!view.widget || width/u>=550)for(int i=0;i<3;++i)hud::aero::bead(g,(13+i*11)*u,11*u,3.8f*u,
                i==0?Color(255,107,177):i==1?Color(255,199,41):signal);
        }else if(terminal){
            for(float x=cx;x<width;x+=24*u)for(float pos:{x,width-x}){
                line(pos,0,pos,4*u,ice,.55f*u);line(pos,height,pos,height-4*u,ice,.55f*u);
            }
            for(float y=cy;y<height;y+=24*u)for(float pos:{y,height-y}){
                line(0,pos,4*u,pos,ice,.55f*u);line(width,pos,width-4*u,pos,ice,.55f*u);
            }
        }else if(theme){
            float d=10*u;
            for(int i:{0,1})for(int j:{0,1}){
                float x=i*width,y=j*height,a=(1-2*i)*d,b=(1-2*j)*d;
                PointF clip[]={{x,y},{x+a,y},{x,y+b}};
                SolidBrush brush(hot);g.FillPolygon(&brush,clip,3);
                line(x+1.5f*a,y,x+3.5f*a,y,signal,1.6f*u);
            }
        }else if(!scope)brackets(0,0,width,height,14*u,2.3f*u,hot);
        side(now);
    }
};
}

// The map worker prepares a wider, lower resolution projection only
// when the camera changes. A whole viewport of travel in each direction
// costs at most about 7 MiB, and never triggers extra network requests.
void FullMapView::prepareVicinity(MapPicks& picks){
    picks.neighbors.clear();
    picks.lat=config.place.lat;picks.lon=config.place.lon;
    picks.miles=radius;picks.unit=unit;
    picks.streets=streetView;picks.contours=contourView;picks.shore=shoreView;
    int range=int(std::ceil(3*radius));
    double res=std::min(1.25,std::sqrt(1800000./(mapWidth*double(mapHeight))));
    int w=std::max(8,int(mapWidth*res)&~1),h=std::max(8,int(mapHeight*res)&~1);
    // Use the same atlas switches outside the plot as inside. Otherwise a
    // drag reveals both the offline highway and the new street in its margin.
    const auto networks=base.transport;
    if(!vicinity || vicinity->width!=w || vicinity->height!=h ||
       vicinity->lat!=picks.lat || vicinity->lon!=picks.lon || vicinity->range!=range || vicinity->transport!=networks){
        auto layer=std::make_shared<MapLayer>();
        if(layer->prepare(config.place,range,320,false,0,{},w,h,false,false,false,networks))vicinity=std::move(layer);
        else vicinity.reset();
    }
    picks.vicinity=vicinity;
}
void MapPicks::drawNeighbors(vector<uint32_t>& pixels,double scale)const{
    if(!vicinity || pixels.empty())return;
    using namespace Gdiplus;
    auto& m=*vicinity;
    Bitmap bitmap(m.width,m.height,m.width*4,PixelFormat32bppRGB,reinterpret_cast<BYTE*>(pixels.data()));
    Graphics canvas(&bitmap);
    canvas.SetPageUnit(UnitPixel);
    canvas.TranslateTransform(m.width*.5f,m.height*.5f);
    canvas.SetSmoothingMode(SmoothingModeAntiAlias);
    float size=std::max(.32f,float(unit*scale));
    for(auto& mark:neighbors){
        Color color=mark.responder?Color(255,61,51):tint(mark.type,Color(255,137,24));
        Plot::marker(canvas,false,mark.unmeasuredFire?Fires:mark.type,float(mark.x*scale),float(mark.y*scale),
                     mark.heading,dim(color,185),size,mark.glyph);
    }
    SolidBrush dot(Color(144,216,246));
    for(auto& c:m.cities)canvas.FillRectangle(&dot,c.x-.6f,c.y-.6f,1.2f,1.2f);
}
// Redraw just the hovered glyph over the completed frame. Pointer motion
// does not enqueue a model copy, a new atlas, or a network request.
#ifndef __APPLE__
void MapPicks::Mark::highlight(HDC dc,float x,float y,float size,bool scope)const{
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Plot::marker(g,scope,unmeasuredFire?Fires:key.type,x,y,heading,
                 responder || unmeasuredFire?Gdiplus::Color(255,61,51):Gdiplus::Color(250,250,250),size,glyph);
}
#endif

void drawOrbitals(Gdiplus::Graphics& g,Surface& surface,const Model& model,const Config& c,
                  unsigned station,float width,float height){
    if(!surface.orbitalPanel)surface.orbitalPanel=std::make_shared<FullMapView>();
    auto& v=*surface.orbitalPanel;
    Config only=c;
    only.setAllReadings(false);
    only.setReading(Orbitals,true);
    only.setReading(StarChart,c.on(StarChart));
    v.collect(model,only,model.viewUtc?model.viewUtc:model.satellites.sky.computed,GetTickCount64());
    v.featured=Orbitals;v.radius=worldEdge;v.position=1;
    for(size_t i=0;i<v.orbitals.size();++i)if(v.orbitals[i].item.trackId==station)v.position=unsigned(i+1);
    v.mapWidth=int(width*2);v.mapHeight=int(height*2);v.unit=2*std::clamp(height/156.f,.63f,1.f);
    v.prepareGlobe();
    if(!v.globeActive)return;
    v.prepareSpace();
    auto state=g.Save();
    g.ScaleTransform(.5f,.5f);
    g.SetClip(Gdiplus::RectF(0,0,float(v.mapWidth),float(v.mapHeight)),Gdiplus::CombineModeIntersect);
    auto& atlas=v.globe.atlas;
    Gdiplus::Bitmap globe(atlas.width,atlas.height,atlas.width*4,atlas.outlines?PixelFormat32bppPARGB:PixelFormat32bppRGB,
                          reinterpret_cast<BYTE*>(atlas.pixels.data()));
    g.DrawImage(&globe,(v.mapWidth-atlas.width)/2,(v.mapHeight-atlas.height)/2,atlas.width,atlas.height);
    Plot plot(g,v);
    plot.space();plot.globeContacts();
    g.Restore(state);
}

// Sample uniform land and water directly. Interpolate coastlines, roads
// and relief at the current camera scale.
static void terrainRows(const FullMapView& v,vector<uint32_t>& dst,int first,int last){
    const auto& b=v.base;
    if(!b.range || b.pixels.empty() || b.width!=v.mapWidth || b.height!=v.mapHeight)return;
    const double factor=v.radius/b.range;
    bool glass=v.config.selectedSkin().aero && !b.airField;
    int64_t x0=int64_t((1-factor)*v.mapWidth*32768);
    int dx=int(factor*65536+.5);
    for(int y=first;y<last;++y){
        int sy=std::min(int(((y-v.mapHeight/2)*factor+v.mapHeight/2)*256),(b.height-1)*256-1);
        auto src=b.pixels.data()+size_t(sy>>8)*b.width;
        auto row=dst.data()+size_t(v.top+y)*v.width+v.left;
        int64_t sx=x0;
        // Tint the cached geography under the observations. Leave modeled
        // pollution colors, weather overlays and warning layers untouched.
        unsigned sky=glass?mixRgb(0x166ba0,0x013065,unsigned(255*y/v.mapHeight)):0;
        for(int x=0;x<v.mapWidth;++x,sx+=dx){
            int a=std::min(int(sx>>16),b.width-2);
            auto p=src+a;
            if(p[0]==p[1] && p[0]==p[b.width] && p[0]==p[b.width+1])row[x]=p[0];
            else{
                auto t=(sx>>8)&255;
                row[x]=mixRgb(mixRgb(p[0],p[1],t),mixRgb(p[b.width],p[b.width+1],t),sy&255);
            }
            if(v.shoreView.source)row[x]=v.shoreView.shoreColor(row[x],v.shoreView.at(x,y),b.palette);
            if(v.contourView.source)row[x]=v.contourView.tint(row[x],v.contourView.at(x,y),b.palette);
            if(glass)row[x]=mixRgb(row[x],sky,111);
        }
    }
    // A sparse screen of blue-white stipples follows modeled cloud cover.
    // Fade out before a forecast edge enters the frame, even on ultrawides.
    if(float opacity=v.cloudOpacity()){
        float miles=float(2*v.radius/v.mapHeight);
        int w=v.mapWidth/2,h=v.mapHeight/2;
        int dx=std::min(w,int((AirField::span/2)/miles));
        int dy=std::min(h,int((AirField::rows/2)*AirField::spacing/miles));
        for(int y=std::max(-dy,first-h);y<std::min(dy,last-h);++y){
            auto row=dst.data()+size_t(v.top+h+y)*v.width+v.left+w;
            int sy=y-(y%3+3)%3;
            if(y!=sy && y!=first-h && y!=-dy)continue;
            for(int x=-dx+dx%4;x<dx;x+=4){
                float cover=v.clouds->sample(x*miles,-sy*miles);
                unsigned strength=unsigned(cover*(.28f*opacity)+.5f);
                if(!strength)continue;
                int n=std::min(4,dx-x);
                for(int j=0;j<std::min({sy+3-y,dy-y,last-h-y});++j){
                    auto p=row+j*v.width+x;
                    for(int k=0;k<n;++k)p[k]=mixRgb(p[k],0x9bbacf,strength);
                }
                if(y==sy && cover>=30 && n==4){
                    auto& px=row[x+((y/3)&1)*2];
                    px=mixRgb(px,0xc4ddff,strength*2);
                }
            }
        }
    }
    // RainViewer's latest local tile spans four times the reader radius.
    // Blend its premultiplied colors underneath traffic and place labels.
    if(v.radarRange>0 && !v.radar.empty()){
        const float half=float(v.radarRange/v.radius)*v.mapHeight*.5f;
        const float pixel=1/half;
        int w=v.mapWidth/2,h=v.mapHeight/2;
        const int dx=std::min(w,int(half)),dy=std::min(h,int(half));
        for(int y=std::max(-dy,first-h);y<std::min(dy,last-h);++y){
            auto row=dst.data()+size_t(v.top+y+h)*v.width+v.left+w;
            const float ry=y*pixel;
            const auto src=v.radar.data()+std::clamp(int((ry+1)*128),0,255)*256;
            for(int x=-dx;x<dx;++x){
                const float rx=x*pixel;
                auto px=src[std::clamp(int((rx+1)*128),0,255)];
                if(px>>24){
                    // Radar has its own coverage. Keep nearby returns visible
                    // as the surrounding square tile recedes into the map.
                    const float d2=rx*rx+ry*ry;
                    if(d2>=.96f*.96f)continue;
                    const unsigned strength=d2<=.74f*.74f?82u:
                        unsigned(82*smooth((.96f*.96f-d2)/(.96f*.96f-.74f*.74f)));
                    const auto alpha=((px>>24)*strength)>>8;
                    row[x]=mixRgb(row[x],0,alpha)+mixRgb(0,px,strength);
                }
            }
        }
    }
}
// Split only the independent raster rows. Text, contacts and the final
// reflection are still drawn once, after every band has finished.
static void terrain(const FullMapView& view,vector<uint32_t>& pixels){
    constexpr int bands=4;
    if(view.mapWidth*view.mapHeight<1500000){
        terrainRows(view,pixels,0,view.mapHeight);
        return;
    }
    struct Job {
        const FullMapView& view;
        vector<uint32_t>& pixels;
        std::atomic<int> next{0};
        void run(){
            for(int i=next.fetch_add(1);i<bands;i=next.fetch_add(1)){
                int height=view.mapHeight;
                terrainRows(view,pixels,height*i/bands,height*(i+1)/bands);
            }
        }
    } job{view,pixels};
#ifdef __APPLE__
    dispatch_apply_f(bands,dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),&job,
                     [](void* state,size_t){static_cast<Job*>(state)->run();});
#else
    auto work=CreateThreadpoolWork([](PTP_CALLBACK_INSTANCE,void* state,PTP_WORK){
        static_cast<Job*>(state)->run();
    },&job,nullptr);
    if(work)for(int i=1;i<bands;i++)SubmitThreadpoolWork(work);
    job.run();
    if(work){
        WaitForThreadpoolWorkCallbacks(work,FALSE);
        CloseThreadpoolWork(work);
    }
#endif
}

// Project one scale ahead on a worker. A job owns its input and bitmap,
// so the active camera never reads a partially rendered layer. Memory stays
// bounded to the current atlas and one spare, even on a world-scale zoom.
// During a zoom these are faint, one-pixel context lines. Clip each
// segment to the plot and blend it directly into the finished terrain.
// This avoids thousands of path operations competing with the atlas worker.
static void zoomRoutes(const FullMapView& v,vector<uint32_t>& pixels){
    if(v.routes.empty())return;
    auto skin=v.config.theme();
    auto rgb=skin && skin->tacticalMap?skin->colors[Skin::Guide]:RGB(102,255,201);
    unsigned ink=(GetRValue(rgb)<<16)|(GetGValue(rgb)<<8)|GetBValue(rgb);
    unsigned weight=unsigned(52*v.opacity(Cables)+.5f);
    int w=v.mapWidth,h=v.mapHeight;
    float scale=float(h/(2*v.radius));
    for(auto& q:v.routes){
        float x=w*.5f+q.x*scale,y=h*.5f+q.y*scale;
        float dx=(q.xx-q.x)*scale,dy=(q.yy-q.y)*scale;
        float a=0,b=1;
        auto clip=[&](float start,float delta,int size){
            if(std::abs(delta)<1e-6f)return start>=0 && start<size;
            float lo=-start/delta,hi=(size-start)/delta;
            if(lo>hi)std::swap(lo,hi);
            a=std::max(a,lo);b=std::min(b,hi);
            return a<b;
        };
        if(!clip(x,dx,w) || !clip(y,dy,h))continue;
        float length=(b-a)*std::max(std::abs(dx),std::abs(dy));
        if(length<.6f)continue;
        int steps=int(std::ceil(length));
        float step=(b-a)/steps;
        for(int k=0;k<steps;++k){
            float t=a+(k+.5f)*step;
            int i=int(x+t*dx),j=int(y+t*dy);
            if(unsigned(i)>=unsigned(w) || unsigned(j)>=unsigned(h))continue;
            auto& p=pixels[size_t(v.top+j)*v.width+v.left+i];
            constexpr unsigned rb=0xff00ff,green=0x00ff00;
            p=((((p&rb)*(256-weight)+(ink&rb)*weight)>>8)&rb)|
              ((((p&green)*(256-weight)+(ink&green)*weight)>>8)&green);
        }
    }
}

void FullMapView::prepareTerrain(bool aheadOnly){
    auto level=[](double r){return int(std::ceil(std::log(r)/std::log(1.6)));};
    auto scale=[](int step){return int(std::ceil(std::pow(1.6,step)));};
    int step=level(radius);
    auto air=(windowed?manual.layer:featured)==PollutionMap && !moving?pollution:nullptr;
    int range=air?int(std::ceil(radius)):scale(step);
    // The 1.6x cache steps straddle the town-label threshold. Give the
    // last close-up its own scale so 30 miles is inclusive at any aspect.
    if(radius<=detailMapMiles)range=std::min(range,detailMapMiles);
    const bool wire=config.selectedSkin().terminal,pixelMap=config.selectedSkin().scope;
    unsigned networks=MapLayer::layers(config);
    if(shoreView.source)networks|=MapLayer::FineShore;
    // Once local streets cover the plot, avoid drawing the older, displaced
    // highway a second time along it.
    if(streetView.source && config.on(Roads) && (radius<=10 || shoreView.source) &&
       radius<=streetView.source->radius*1.25 && streetView.source->radius<=detailMapMiles)
        networks=(networks&~MapLayer::Highways)|MapLayer::HideRoads;
    auto matches=[&](const MapLayer& b){
        return b.width==mapWidth && b.height==mapHeight && b.lat==config.place.lat &&
               b.lon==config.place.lon && b.range==range && b.airField==air && b.outlines==wire && b.scope==pixelMap && b.transport==networks && b.palette==config.skin;
    };
    if(!aheadOnly){
        if(matches(base))return;
        if(preparing.valid() && nextRange==range && nextAir==air){
            auto ready=preparing.get();
            if(matches(ready))base=std::move(ready);
        }
        if(!matches(base))base.prepare(config.place,range,320,false,0,air,mapWidth,mapHeight,false,wire,pixelMap,networks,config.skin);
        return;
    }

    double target=to;
    bool toAir=incoming==PollutionMap,restart=false;
    if(!moving){
        if(singleCategory() || featured==Count || upcoming[0]==Count)return;
        auto done=completed;done.set(featured);
        auto id=nextType(target,done,radius);
        if(id==Count){
            restart=true;
            id=nextType(target,ReadingSet{},home);
        }
        toAir=id==PollutionMap;
    }
    int end=level(target);
    // A restart cuts straight home. Regular transitions can travel in
    // either direction, so prefetch the next scale along the actual path.
    int ahead=0;
    if(restart && !toAir)ahead=scale(end);
    else if(!restart && air)ahead=scale(step);
    else if(!restart && step!=end)ahead=scale(step+(end>step?1:-1));
    std::shared_ptr<const AirField> overlay;
    if(!ahead && toAir && pollution){ahead=int(std::ceil(target));overlay=pollution;}
    if(!ahead || (ahead==range && overlay==air))return;
    if(preparing.valid()){
        if((nextRange==ahead && nextAir==overlay) ||
           preparing.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
        preparing.get(); // The live tour changed while we were preparing a scale.
    }
    nextRange=ahead;nextAir=overlay;
    try{
        preparing=std::async(std::launch::async,[p=config.place,w=mapWidth,h=mapHeight,ahead,overlay,wire,pixelMap,networks,skin=config.skin]{
            MapLayer next;
            try{next.prepare(p,ahead,320,false,0,overlay,w,h,false,wire,pixelMap,networks,skin);}catch(...){next.range=0;}
            return next;
        });
    }catch(const std::system_error&){ /* The synchronous path still works. */ }
}

void FullMapView::paint(vector<uint32_t>& pixels,Tick now,MapPicks* picks){
    if(picks){
        picks->marks.clear();picks->callouts.clear();
        picks->links.clear();picks->inspector={};picks->scrollTrack={};picks->scrollThumb={};
        picks->maxScroll=picks->scrollPage=0;
        picks->plot={left,top,left+mapWidth,top+mapHeight};
    }
    auto before=featured;
    advance(now);
    if(windowed && picks){
        picks->selected=manual.selected;
        picks->subject={};
        if(auto* t=current();t && !t->item.localOnly && t->type<RoadCameras){
            auto& item=t->item;
            auto& s=picks->subject;
            s.type=t->type;s.track=item.trackId;s.object={item.name,item.lat,item.lon};
            for(auto& field:item.extraFields)
                if(field.title==L"Registration" || field.title==L"Volcano ID" || field.title==L"IMO")
                    s.code=field.value;
        }else if(!manual.catalogShip.empty()){
            picks->subject.type=Marine;
            picks->subject.track=manual.selected.track;
        }
    }
    if(fade<1 && (restarted || (before!=featured && (isScene(before) || isScene(featured)))) &&
       pixels.size()==size_t(width)*height)priorMap=pixels;
    prepareGlobe();
    if(featured!=Planets && featured!=Juno)prepareSpace();
    if(!isScene(featured)){
        prepareRoutes();
        // A widget may have cached a local stop before a long zoom. Never
        // stamp that small patch onto a regional map or a new home city.
        auto covers=[&](const auto& layer,double limit){
            if(!layer || radius>limit)return false;
            return windowed || (widget && layer->center.lat==config.place.lat &&
                layer->center.lon==config.place.lon && radius<=layer->radius*1.2 && radius>=layer->radius*.5);
        };
        auto streets=(config.on(Roads) || config.waterways) && covers(manual.streets,detailMapMiles)
            ?manual.streets:nullptr;
        auto contours=config.topography && covers(manual.contours,500)?manual.contours:nullptr;
        // Only complete Waterways coverage replaces the offline shore.
        auto shore=config.waterways && streets && radius<=streets->radius*1.25?streets->shore:nullptr;
        shoreView.bind(shore,config.place,mapWidth,mapHeight,radius);
        streetView.bind(streets,config.place,mapWidth,mapHeight,radius);
        contourView.bind(contours,config.place,mapWidth,mapHeight,radius);
        prepareTerrain(false);
        if(windowed && picks)prepareVicinity(*picks);
    }
    pixels.resize(size_t(width)*height);
    std::copy(header.begin(),header.end(),pixels.begin());
    const auto bg=windowed?0x181818u:widget?0u:config.saverStyle().background;
    std::fill(pixels.begin()+header.size(),pixels.end(),bg);
    if(globeActive){
        auto& image=globe.atlas;
        int x=left+(mapWidth-image.width)/2,y=top+(mapHeight-image.height)/2;
        for(int j=0;j<image.height;++j)
            std::copy_n(image.pixels.data()+j*image.width,image.width,pixels.data()+(y+j)*width+x);
    }else if(!isScene(featured)){
        terrain(*this,pixels);
        if(streetView.source){
            for(int j=0;j<mapHeight;++j){
                auto* dst=pixels.data()+size_t(j+top)*width+left;
                for(int i=0;i<mapWidth;++i)
                    if(auto alpha=streetView.at(i,j);alpha && ((alpha&128)?config.waterways:config.on(Roads)))
                        dst[i]=streetView.streetColor(dst[i],alpha,base.palette);
            }
        }
        if(moving)zoomRoutes(*this,pixels);
    }
    {
        Bitmap image(width,height,width*4,PixelFormat32bppRGB,reinterpret_cast<BYTE*>(pixels.data()));
        Graphics g(&image);
        g.SetPageUnit(UnitPixel);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.TranslateTransform(float(left),float(top));
        Plot(g,*this,picks).draw(now,pixels.data());
    }
    if(windowed)outlinePlot(pixels.data()+size_t(top)*width+left,width,mapWidth,mapHeight,int(8*manual.dpi+.5f));
    const bool terminal=config.selectedSkin().terminal;
    if(terminal)phosphor(pixels.data()+header.size(),size_t(width)*mapHeight,config.color,bg,true);
    // GDI+ serializes some work across graphics contexts. Launch the next
    // atlas only after the live frame releases its drawing context, leaving
    // the interval before presentation free for the projection worker.
    if(!windowed && (!isScene(featured) || (!isScene(upcoming[0]) && upcoming[0]!=Count)))prepareTerrain(true);
    // Keep a dim, compressed floor reflection below the map, with no
    // reserved row of panels. Use packed channels to avoid a second bitmap.
    int floor=(widget||windowed)?height:top+mapHeight+int(height*.022f);
    for(int y=floor;y<height;++y){
        int row=top+mapHeight-1-2*(y-floor);
        if(row<top)break;
        unsigned alpha=unsigned(88.*(height-y-1)/std::max(1,height-floor-1));
        for(int x=0;x<width;++x){
            uint32_t p=pixels[size_t(row)*width+x];
            pixels[size_t(y)*width+x]=mixRgb(bg,p,alpha);
        }
    }
    if(widget && !terminal){
        // UpdateLayeredWindow requires premultiplied BGRA. Keep the
        // desktop visible through the plot, with clear space around it.
        for(int y=top;y<top+mapHeight;++y){
            auto row=pixels.data()+size_t(y)*width;
            for(int x=0;x<width;++x){
                unsigned rgb=row[x]&0xffffff;
                bool plot=x>=left && x<left+mapWidth;
                unsigned opacity=plot?222:rgb?std::min(255u,152+std::max({rgb>>16,(rgb>>8)&255,rgb&255})):0;
                row[x]=(opacity<<24)|(((rgb&0xff00ff)*(opacity+1)>>8)&0xff00ff)|
                       (((rgb&0xff00)*(opacity+1)>>8)&0xff00);
            }
        }
    }else if(!widget && !windowed && config.brightness<100){
        unsigned gain=unsigned(std::clamp(config.brightness,20,100)*2.56);
        for(auto& p:pixels)p=mixRgb(bg,p,gain);
    }
    // Crossfade the old plot into the new projection. The clocks and top
    // strips keep running. Retain the extra frame only during the dissolve.
    if(fade>=1 || priorMap.size()!=pixels.size()){
        if(!priorMap.empty())vector<uint32_t>().swap(priorMap);
    }else{
        unsigned w=unsigned(256*fade);
        auto blend=[w](unsigned a,unsigned b){
            return ((a*(256-w)+b*w)>>8)&0xff00ff;
        };
        for(size_t i=header.size();i<pixels.size();++i){
            unsigned a=priorMap[i],b=pixels[i];
            pixels[i]=blend(a&0xff00ff,b&0xff00ff)|
                (blend((a>>8)&0xff00ff,(b>>8)&0xff00ff)<<8);
        }
    }
}
}
