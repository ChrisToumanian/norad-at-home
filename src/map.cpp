#include "map-search.hpp"
#include <sstream>
#include <mutex>
#include <cstdlib>
#include <cstring>
#ifdef __APPLE__
#include "quartz.hpp"
#else
#include <objidl.h>
#include <gdiplus.h>
#endif

namespace hud {
namespace {
using namespace Gdiplus;
constexpr double rad=3.14159265358979323846/180,earth=3958.76;
constexpr int step=3,cols=360/step,rows=180/step,unit=4096,edge=step*unit;

struct Reader {
    const BYTE *p,*end;
    size_t left() const {return size_t(end-p);}
    unsigned word(){
        unsigned value=p[0]+256u*p[1];
        p+=2;
        return value;
    }
    bool delta(int& value){
        if(!left() || (p[0]>=128 && left()<2))return false;
        unsigned n=*p++;
        if(n&128)n=(n&127)+128u*(*p++);
        value+=n&1?-int(n/2)-1:int(n/2);
        return value>=0 && value<=edge;
    }
};

// Tile offsets are relative to the end of the index, all little-endian.
// Each world tile stores two lengths, two sets of delta-coded rings, then cities.
struct Atlas {
    const BYTE* index=nullptr;
    const BYTE* data=nullptr;
    size_t size=0;
    Atlas(int id=3,const char* magic="HUD1"){
#ifdef __APPLE__
        auto blob=mac::resource(id);
        constexpr size_t header=4+4*(rows*cols+1);
        auto bytes=blob.size();
        auto base=reinterpret_cast<const BYTE*>(blob.data());
#else
        auto module=GetModuleHandleW(nullptr);
        auto resource=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
        if(!resource)return;
        constexpr size_t header=4+4*(rows*cols+1);
        auto bytes=SizeofResource(module,resource);
        auto base=static_cast<const BYTE*>(LockResource(LoadResource(module,resource)));
#endif
        if(!base || bytes<header || std::memcmp(base,magic,4))return;
        index=base+4;data=base+header;size=bytes-header;
    }
    Reader tile(int id) const {
        uint32_t bounds[2];
        std::memcpy(bounds,index+4*id,sizeof(bounds));
        if(bounds[0]>bounds[1] || bounds[1]>size)return {data,data};
        return {data+bounds[0],data+bounds[1]};
    }
};

// Azimuthal equidistant. All bearings and great-circle distances from
// the observer use the same north-up scale as the flight markers.
struct Projection {
    double sl,cl,lon,scale;
    bool globe=false;
    PointF operator()(double latitude,double longitude) const {
        double phi=latitude*rad,dl=(longitude-lon)*rad;
        double s=std::sin(phi),c=std::cos(phi),z=c*std::cos(dl);
        double east=c*std::sin(dl),north=cl*s-sl*z;
        // Orthographic on the station globe. Push just the far-side
        // vertices of horizon tiles OUTSIDE the disc before clipping it.
        if(globe){
            double depth=sl*s+cl*z;
            double f=scale*(depth<0?1-depth:1);
            return {float(f*east),float(-f*north)};
        }
        double len=std::sqrt(east*east+north*north);
        double f=len>1e-12?scale*std::atan2(len,sl*s+cl*z)/len:scale;
        return {float(f*east),float(-f*north)};
    }
};

struct Vertex {
    int x,y;
    bool cut(const Vertex& b) const {
        return (x==b.x && (x==0 || x==edge)) || (y==b.y && (y==0 || y==edge));
    }
};

struct Coast {
    GraphicsPath land,lines;
    vector<PointF> points;
    bool add(Reader r,const Projection& project,int south,int west){
        while(r.left()){
            if(r.left()<2)return false;
            unsigned n=r.word();
            if(n<3 || n>r.left()/2)return false;
            points.clear();
            Vertex prev{},first{};
            for(unsigned i=0;i<n;++i){
                Vertex v=prev;
                if(!r.delta(v.x) || !r.delta(v.y))return false;
                auto point=project(south+double(v.y)/unit,west+double(v.x)/unit);
                if(!i){first=v;lines.StartFigure();}
                else if(prev.cut(v))lines.StartFigure();
                else lines.AddLine(points.back(),point);
                points.push_back(point);
                prev=v;
            }
            if(!prev.cut(first))lines.AddLine(points.back(),points.front());
            land.AddPolygon(points.data(),int(n));
        }
        return true;
    }
};

// Each town group has a country, optional US state and a bounded
// stream of ordinary city records. Read only tiles touching this view.
template<class Fn> void townGroups(int id,Fn emit){
    static const Atlas towns(22,"TWN1");
    if(!towns.data)return;
    auto tile=towns.tile(id);
    while(tile.left()>=6){
        const auto* region=tile.p;tile.p+=4;
        auto length=tile.word();
        if(length>tile.left())break;
        emit(Reader{tile.p,tile.p+length},region);
        tile.p+=length;
    }
}

void collect(Reader r,const Projection& project,int south,int west,int halfWidth,int halfHeight,vector<MapLayer::City>& cities,size_t limit){
    // Records are already in descending priority within each tile.
    while(r.left()>=6){
        int x=r.word(),y=r.word();
        unsigned rank=*r.p++,len=*r.p++;
        if(len>r.left() || (cities.size()>=limit && rank<=cities.back().rank))break;
        auto name=reinterpret_cast<const char*>(r.p);
        r.p+=len;
        auto pos=project(south+double(y)/unit,west+double(x)/unit);
        if(project.globe && pos.X*pos.X+pos.Y*pos.Y>project.scale*project.scale)continue;
        if(std::abs(pos.X)>halfWidth-3 || std::abs(pos.Y)>halfHeight-2)continue;
        wchar_t text[80];
        int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,len,text,80);
        if(count<=0)continue;
        auto where=std::upper_bound(cities.begin(),cities.end(),rank,
                                   [](unsigned a,const auto& b){return a>b.rank;});
        cities.insert(where,{pos.X,pos.Y,rank,wstring(text,count)});
        if(cities.size()>limit)cities.pop_back();
    }
}

// Apply colors before drawing. Quantizing the finished image by its blue
// channel erased warm roads and merged shipping lanes with the Jet coast.
struct MapInk {
    uint32_t road,rail,sea,coast,border;
    static Color tint(uint32_t rgb,BYTE alpha){return Color((uint32_t(alpha)<<24)|rgb);}
};
MapInk inks(const MapLayer& layer){
    if(layer.scope)return {0x9190ff,0xd0c8ff,0x55dbc9,0x786df5,0xa5a0ff};
    if(layer.outlines)return {0x61c58f,0xb1f1bd,0x75deb4,0x5dca96,0x77d899};
    switch(layer.palette){
        case Skin::Evangelion:return {0xffa343,0xf6d89e,0x69f3bf,0x79c6e7,0x83b8c9};
        case Skin::Polar:return {0x73d5c9,0xd2e5f4,0x74b9ff,0x55c0d2,0x98c3d7};
        case Skin::FrutigerAero:return {0xb6ed71,0xd7f6ff,0x5cf4e1,0x5acaff,0x92d3ea};
        case Skin::Quasar:return {0x8ebcd1,0xb8b8b8,0x58c9e8,0x0088a9,0x8ebcd1};
        case Skin::Amp:return {0xffd56a,0x94f786,0x70c8f6,0x77b9eb,0xa7adcc};
        default:return {0xdca05d,0xcac0f1,0x4fdbce,0x68c7e9,0x7ab7cf};
    }
}

// Each tile carries separate streams for country, major state and local
// boundaries. Decode only the levels useful at this atlas scale.
struct Borders {
    GraphicsPath countries,states;
    vector<PointF> points;
    bool add(Reader r,const Projection& project,int south,int west,MapLayer& map,int w,int h){
        if(!r.left())return true;
        if(r.left()<6)return false;
        unsigned lengths[]={r.word(),r.word(),r.word()};
        for(int layer=0;layer<3;++layer){
            if(lengths[layer]>r.left())return false;
            Reader lines{r.p,r.p+lengths[layer]};r.p=lines.end;
            if(layer && (project.globe || project.scale<(layer==1?200:950)))continue;
            auto& path=layer?states:countries;
            auto flush=[&](){
                if(points.size()>1){
                    path.StartFigure();
                    path.AddLines(points.data(),INT(points.size()));
                }
                points.clear();
            };
            while(lines.left()){
                if(lines.left()<2)return false;
                unsigned count=lines.word();
                if(count<2 || count>lines.left()/2)return false;
                int x=0,y=0;
                for(unsigned i=0;i<count;++i){
                    if(!lines.delta(x) || !lines.delta(y))return false;
                    auto p=project(south+double(y)/unit,west+double(x)/unit);
                    if(!points.empty()){
                        float dx=p.X-points.back().X,dy=p.Y-points.back().Y;
                        // Never draw a chord across the seam opposite home.
                        if(dx*dx+dy*dy>project.scale*project.scale*.25)flush();
                        else if(i+1<count && dx*dx+dy*dy<1.f)continue;
                    }
                    points.push_back(p);
                }
                flush();
            }
        }
        collect(r,project,south,west,w,h,map.regions,w>=250?128:32);
        return true;
    }
    void draw(Graphics& canvas,bool wall,const MapInk& ink){
        canvas.SetSmoothingMode(SmoothingModeAntiAlias);
        auto stroke=[&](GraphicsPath& path,BYTE opacity,float width){
            if(!path.GetPointCount())return;
            Pen pen(MapInk::tint(ink.border,opacity),width);
            pen.SetLineJoin(LineJoinRound);
            canvas.DrawPath(&pen,&path);
        };
        stroke(states,76,wall?1.f:.82f);
        stroke(countries,114,wall?1.18f:1.f);
    }
};

#include "map-context.inc"
}

// Look up only the chosen city's edition. No online reverse geocoding.
search::Edition search::newsEdition(const Place& city){
    const hud::Atlas places(21,"NWS1");
    if(!places.data || !city.valid())return {};
    int row=std::min(rows-1,int((city.lat+90)/step)),col=std::min(cols-1,int((city.lon+180)/step));
    int x=int(std::round((city.lon+180-col*step)*unit)),y=int(std::round((city.lat+90-row*step)*unit));
    auto r=places.tile(row*cols+col);
    while(r.left()>=5){
        int a=r.word(),b=r.word(),flags=*r.p++,len=flags&127;
        if(len<2 || size_t(len)>r.left())break;
        if(x==a && y==b){
            auto code=fromBytes({reinterpret_cast<const char*>(r.p),size_t(len)});
            if(code.size()>=2){
                bool us=code.substr(0,2)==L"US";
                return {code.substr(0,2),us?code.substr(2):L"",us?L"":code.substr(2),bool(flags&128)};
            }
        }
        r.p+=len;
    }
    return {};
}

bool MapSweep::matches(const Config& c)const{
    return origin.lat==c.place.lat && origin.lon==c.place.lon && origin.valid() &&
           radius==c.windowRadius && std::abs(aspect-c.windowAspect)<.01;
}

Place MapSweep::next(const Config& c,Metric id,double reach){
    if(!c.browsingMap || !c.place.valid()){*this={};return c.place;}
    if(!matches(c)){
        origin=c.place;radius=c.windowRadius;aspect=c.windowAspect;
        stops.clear();turn=pass=0;
    }
    if(reach<=0 || radius*std::hypot(1.,aspect)<=reach || radius<=0 || aspect<=0)return origin;
    if(turn<stops.size())return stops[turn++];

    // Read just the visible atlas tiles. Coastal queries use a shoreline
    // vertex, skipping artificial edges where a land polygon was tiled.
    // Other queries favor populated areas in different parts of the plot.
    const Atlas atlas;
    if(!atlas.data)return origin;
    const double width=radius*aspect;
    const int nx=std::clamp(int(std::ceil(width/reach)),2,9);
    const int ny=std::clamp(int(std::ceil(radius/reach)),2,7);
    const Projection project{std::sin(origin.lat*rad),std::cos(origin.lat*rad),origin.lon,earth};
    struct Anchor {Place place;double x=0,y=0,score=0;};
    vector<Anchor> grid(nx*ny);
    unsigned state=unsigned(GetCurrentProcessId())+7919u*++pass+unsigned(id);
    auto consider=[&](double lat,double lon){
        auto pt=project(lat,lon);
        double x=pt.X,y=pt.Y;
        if(std::abs(x)>=width || std::abs(y)>=radius || std::hypot(x,y)<reach*.55)return;
        bool ca=lon< -112 && lon> -127 && lat>30 && lat<44;
        if((id==Water || id==RoadCameras) && !ca)return;
        if(id==Road && !ca && !(lon> -140 && lon< -114 && lat>=48 && lat<61))return;
        if((id==Towers || id==Broadcast) && !(lat>16 && lat<73 && lon< -60))return;
        double u=(1+x/width)*nx*.5,v=(1+y/radius)*ny*.5;
        auto& cell=grid[std::min(ny-1,int(v))*nx+std::min(nx-1,int(u))];
        state=1664525u*state+1013904223u;
        double score=1.0+double(state>>8)/16777216.-std::hypot(u-int(u)-.5,v-int(v)-.5);
        if(score>cell.score)cell={{L"Map",lat,lon},x,y,score};
    };
    for(int i=0;i<rows*cols;++i){
        int south=i/cols*step-90,west=i%cols*step-180;
        if(distanceMiles(origin.lat,origin.lon,south+1.5,west+1.5)>std::hypot(width,radius)+155)continue;
        Reader r=atlas.tile(i);
        if(r.left()<4)continue;
        unsigned nearBytes=r.word(),farBytes=r.word();
        if(nearBytes+farBytes>r.left())continue;
        if(id==Marine){
            if(farBytes)r.p+=nearBytes;
            r.end=r.p+(farBytes?farBytes:nearBytes);
            bool found=false;
            while(!found && r.left()>=2){
                unsigned n=r.word();
                int x=0,y=0;
                for(unsigned j=0;j<n;++j){
                    if(!r.delta(x) || !r.delta(y)){found=true;break;}
                    if(x>0 && x<edge && y>0 && y<edge){
                        consider(south+double(y)/unit,west+double(x)/unit);
                        found=true;break;
                    }
                }
            }
        }else{
            r.p+=nearBytes+farBytes;
            while(r.left()>=6){
                int x=r.word(),y=r.word();
                ++r.p;
                unsigned n=*r.p++;
                if(n>r.left())break;
                consider(south+double(y)/unit,west+double(x)/unit);
                r.p+=n;
            }
        }
    }
    // Broad views start with opposite sides and the lower and upper
    // bands. Starting at the four extreme corners missed busy coasts
    // for the first few minutes. Then fill the largest remaining gaps.
    stops.clear();stops.push_back(origin);
    vector<double> gaps(grid.size(),1e12);
    double x=0,y=0;
    for(;;){
        double best=0;size_t pick=grid.size();
        const double side=pass%2?1.:-1.;
        const double targets[][2]={{-.69*side,.05},{.69*side,-.05},{.12,.5},{-.12,-.5}};
        size_t stage=stops.size()-1;
        for(size_t i=0;i<grid.size();++i)if(grid[i].score){
            gaps[i]=std::min(gaps[i],std::hypot(grid[i].x-x,grid[i].y-y));
            if(gaps[i]<=reach*.55)continue;
            double score=gaps[i];
            if(stage<std::size(targets)){
                double dx=grid[i].x/width-targets[stage][0],dy=grid[i].y/radius-targets[stage][1];
                score=1./(.01+dx*dx+dy*dy);
            }
            if(score>best){best=score;pick=i;}
        }
        if(pick==grid.size())break;
        auto& a=grid[pick];stops.push_back(a.place);x=a.x;y=a.y;a.score=0;
    }
    turn=1;
    return stops.front();
}

// Search the same labels the renderer uses, including tiles well outside
// the current viewport. Skip the polygon and road streams entirely.
void search::addPlaces(search::Atlas& out,const Place& origin,double cityMiles,bool towns){
    const hud::Atlas world,admin(15,"ADM1"),context(9,"GEO1"),physical(20,"PHY1");
    auto add=[&](Place p,Kind kind,unsigned rank=0){
        if(!p.valid() || (cityMiles && distanceMiles(origin.lat,origin.lon,p.lat,p.lon)>cityMiles))return;
        auto key=fold(p.name+p.region);
        if(!key.empty())out.push_back({std::move(p),kind,std::move(key),rank});
    };
    add(origin,City,256);
    for(int id=0;id<rows*cols;++id){
        int south=id/cols*step-90,west=id%cols*step-180;
        // A regional RSS source only needs nearby city labels.
        if(cityMiles && distanceMiles(origin.lat,origin.lon,south+step*.5,west+step*.5)>cityMiles+155)continue;
        // Include nearby small towns in instant searches without copying
        // the entire world index into the dropdown. News asks for its own
        // geographic reach, independent of the map's label collision limit.
        if(towns || (!cityMiles && distanceMiles(origin.lat,origin.lon,south+1.5,west+1.5)<240)){
            townGroups(id,[&](Reader r,const BYTE* code){
                wstring region=L", ";
                if(code[2]!=' '){region.append(code+2,code+4);region+=L", ";}
                region.append(code,code+2);
                while(r.left()>=6){
                    int x=r.word(),y=r.word();
                    unsigned rank=*r.p++,len=*r.p++;
                    if(len>r.left())break;
                    double lat=south+double(y)/unit,lon=west+double(x)/unit;
                    if(cityMiles || distanceMiles(origin.lat,origin.lon,lat,lon)<=75)
                        add({fromBytes({reinterpret_cast<const char*>(r.p),len}),lat,lon,region},City,rank);
                    r.p+=len;
                }
            });
        }
        auto labels=[&](const hud::Atlas& atlas,Kind kind,unsigned streams){
            if(!atlas.data)return;
            Reader r=atlas.tile(id);
            if(r.left()<2*streams)return;
            unsigned skip=0;
            for(unsigned i=0;i<streams;++i)skip+=r.word();
            if(skip>r.left())return;
            r.p+=skip;
            bool summit=kind==Peak;
            if(summit && r.left()<2)return;
            unsigned left=summit?r.word():65536;
            double scale=summit?3./2048:1./unit;
            while(left-- && r.left()>=(summit?7u:6u)){
                int x=r.word(),y=r.word();
                unsigned rank=summit?r.word():*r.p++,len=*r.p++;
                if(len>r.left())return;
                add({fromBytes({reinterpret_cast<const char*>(r.p),len}),south+y*scale,west+x*scale},kind,rank);
                r.p+=len;
            }
        };
        labels(world,City,2);
        if(cityMiles)continue;
        labels(admin,Region,3);labels(context,Peak,1);labels(physical,Region,0);
    }
    if(cityMiles)return;
    // Airports are useful by both code and full name. The detailed US
    // lookout and summit catalogs are regional, like their map symbols.
    for(char type:{'a','p','l'}){
        std::istringstream lines(tile(type,type=='a'?Place{}:origin));
        std::string line;
        while(std::getline(lines,line)){
            auto f=columns(line,'\t');
            if(f.size()<4)continue;
            Place p{fromBytes(f[2]),std::strtod(f[0].c_str(),nullptr),std::strtod(f[1].c_str(),nullptr)};
            if(type=='a' && !f[3].empty())p.region=L" · "+fromBytes(f[3]);
            add(std::move(p),type=='a'?Airport:type=='p'?Peak:Lookout);
        }
    }
}

// The orbit feed gives slant range, not distance along the surface.
// Resolve the line of sight into radial and horizontal components.
double Satellite::groundMiles() const {
    double angle=elevation*rad;
    return earth*std::atan2(miles*std::cos(angle),earth+miles*std::sin(angle));
}

float AirField::sample(float east,float north) const {
    float x=std::clamp(east/spacing+cols/2,0.f,float(cols-1));
    float y=std::clamp(rows/2-north/spacing,0.f,float(rows-1));
    int i=std::min(int(x),cols-2),j=std::min(int(y),rows-2);
    auto row=[&](int n){
        auto p=values.data()+n*cols+i;
        return p[0]+(x-i)*(p[1]-p[0]);
    };
    return row(j)+(y-j)*(row(j+1)-row(j));
}

namespace {
// Render the honeycomb once per model run or viewport change. Coastline
// alpha distinguishes the original land, water and antialiased shore ink.
void pollutionRaster(MapLayer& map,const AirField& field,int w,int h,int halfWidth,int halfHeight,int wallRange){
    struct Stop {float aqi,r,g,b;};
    // Discrete color bands follow whole hexagons, with a little shading
    // within each band. City labels still use the unquantized model field.
    constexpr Stop tones[]={{30,1,36,21},{50,1,55,39},{71,36,15,82},
        {100,99,5,63},{150,156,5,34},{200,209,13,34},{300,161,15,114},{500,95,6,84}};
    float scale=2.f*halfWidth/w,radius=halfWidth>200?4.25f:2.6f;
    if(wallRange)radius=std::clamp(halfHeight/68.f,3.6f,9.f);
    float pitch=radius*1.7320508f,step=radius*1.5f;
    float miles=wallRange?float(wallRange)/halfHeight:AirField::span/(2.f*halfWidth);
    const PollutionMask mask(w,h,wallRange);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        float u=(x+.5f)*scale-halfWidth,v=(y+.5f)*2*halfHeight/h-halfHeight;
        float opacity=wallRange?mask.opacity(u*miles,v*miles):1.f;
        if(opacity<=0)continue;
        int row=int(std::floor(v/step));
        float dy=v-row*step;
        float rel=u/pitch-(row&1)*.5f;
        float dx=(rel-std::round(rel))*pitch;
        float dx2=dx+(dx>0?-.5f:.5f)*pitch,dy2=dy-step;
        if(dx2*dx2+dy2*dy2<dx*dx+dy*dy){dx=dx2;dy=dy2;}
        float edge=pitch*.5f-std::max(std::abs(dx),.5f*std::abs(dx)+.8660254f*std::abs(dy));
        float rim=std::clamp(.82f-edge/scale,0.f,1.f);
        float aqi=std::min(500.f,field.sample((u-dx)*miles,(dy-v)*miles));
        int k=0;
        while(tones[k].aqi<aqi)++k;
        const auto& tone=tones[k];
        float low=k?tones[k-1].aqi:0;
        float t=(aqi-low)/(tone.aqi-low);
        auto& pixel=map.pixels[size_t(y)*w+x];
        if(map.outlines){
            // Keep coastlines and show the field as a matrix of individual
            // plotted samples. No painted backing under the AQI symbols.
            float mark=std::clamp((radius*(.24f+.048f*k)-std::hypot(dx,dy))/scale+.55f,0.f,1.f);
            unsigned level=unsigned(mark*opacity*(92+18*k));
            if(level>(pixel>>24))pixel=(level<<24)|(aqi>100?(level<<16):(level<<8));
            continue;
        }
        float alpha=float(pixel>>24),sea=std::min(1.f,alpha/54);
        float coast=std::clamp((alpha-54)/110.f,0.f,1.f);
        // Full-screen charts have an opaque navy sea and cyan outlines.
        if(wallRange){
            float blue=float(pixel&255);
            sea=std::clamp((blue-18)/28.f,0.f,1.f);
            coast=std::clamp((blue-46)/120.f,0.f,1.f);
        }
        float fy=v/halfHeight;
        float bright=(1.f-.34f*sea)*(.88f+.23f*t-.13f*fy*fy);
        auto color=[&](float value,float water,float shore,float border,float haze){
            float base=value*bright+water*sea+haze*std::max(0.f,-fy)+border*rim;
            return unsigned(std::clamp(base+(shore-base)*coast,0.f,255.f));
        };
        auto paint=0xff000000|(color(tone.r,0,113,42,6)<<16)|
                   (color(tone.g,0,197,26,0)<<8)|color(tone.b,21,233,45,31);
        if(opacity>=1){pixel=paint;continue;}
        // Fade into the cached geography, preserving the sea and coastline.
        unsigned a=unsigned(opacity*256+.5f);
        auto mix=[&](unsigned channels){
            return (((paint&channels)*a+(pixel&channels)*(256-a))>>8)&channels;
        };
        pixel=0xff000000|mix(0xff00ff)|mix(0x00ff00);
    }
}
}

// Individual cards have a single subject. Enabling another reading should
// never add its overlays to this card or invalidate the card's cached tile.
unsigned MapLayer::panelLayers(Metric reading){
    constexpr unsigned base=PanelMap|HideRoads;
    switch(reading){
        case Satellites:return base|CitiesOnly;
        case Marine:return base|Shipping;
        case Rail:return base|RailLines;
        case Road:return PanelMap|Highways;
        case Aircraft:case FlightRestrictions:case Metar:return base|AirportSites;
        case Fires:case Wildfires:return base|FireSites;
        case Parks:case Volcano:return base|Terrain;
        default:return base;
    }
}
bool MapLayer::prepare(const Place& place,int miles,int cell,bool satellite,int extraWidth,
                       std::shared_ptr<const AirField> air,int viewW,int viewH,bool globe,bool wire,bool pixelMap,unsigned networks,size_t skin){
    using namespace Gdiplus;
    static const Atlas atlas,context(9,"GEO1"),admin(15,"ADM1"),routes(16,"NET1"),shipping(17,"SEA1"),names(20,"PHY1");
    if(!atlas.data || !place.valid() || miles<1 || cell<1)return false;
    // The larger viewport keeps the same geographic range and aspect
    // ratio around the observer, including the extra area at each side.
    const int extraHalf=extraWidth>=320?88:0;
    const bool wall=viewW>0 && viewH>0;
    const int halfWidth=wall?viewW/2:(air?94:86)+extraWidth/2;
    const int extent=wall?viewH/2:air?halfWidth:(satellite?43:48)+extraHalf;
    const int halfHeight=wall?viewH/2:(air?82:satellite?47:54)+extraHalf;
    const int resolution=wall?320:std::min(cell,960);
    const int w=std::max(1,MulDiv(2*halfWidth,resolution,320)),h=std::max(1,MulDiv(halfHeight*2,resolution,320));
    if(!globe && width==w && height==h && lat==place.lat && lon==place.lon && range==miles && air==airField && outlines==wire && scope==pixelMap && transport==networks && palette==skin)return true;
    transport=networks;palette=skin;
    scope=pixelMap;
    outlines=wire;
    range=0;cities.clear();regions.clear();physical.clear();summits.clear();lookouts.clear();airports.clear();
    double phi=place.lat*rad;
    Projection project{std::sin(phi),std::cos(phi),place.lon,globe?double(extent):earth*extent/miles,globe};
    Context detail(project,halfWidth,halfHeight,miles,wall,*this);
    const bool panel=networks&PanelMap;
    const bool citiesOnly=networks&CitiesOnly;
    const bool contextVisible=!air || wall;
    if(contextVisible && (!panel || (networks&(AirportSites|FireSites|Terrain))))detail.local(place);
    // Reject tiles outside the enclosing circle, allowing for half a tile
    // diagonal. The spherical test wraps naturally at the international date line.
    double angle=(globe?90*rad:std::hypot(double(halfWidth),double(halfHeight))/project.scale) + step*.71*rad;
    double bound=std::cos(std::min(angle,175*rad));
    double dx[cols];
    for(int col=0;col<cols;++col)dx[col]=std::cos(((col+.5)*step-180-place.lon)*rad);
    Coast coast;
    Borders borders;
    for(int row=0;row<rows;++row){
        int south=row*step-90;
        double latCenter=(south+step*.5)*rad;
        if(std::abs(phi-latCenter)>angle)continue;
        double a=project.sl*std::sin(latCenter),b=project.cl*std::cos(latCenter);
        for(int col=0;col<cols;++col){
            if(a+b*dx[col]<bound)continue;
            if(miles<=1500 && contextVisible && (!panel || (networks&(Terrain|Highways))) && context.data)
                detail.add(context.tile(row*cols+col),row,col);
            if((networks&Shipping) && shipping.data && miles<(wall?3600:1150) && (!air || wall))
                detail.addTransport(shipping.tile(row*cols+col),row,col,true);
            if((networks&(RailLines|Highways|Shipping)) && routes.data && miles<(wall?950:350) && contextVisible)
                detail.addTransport(routes.tile(row*cols+col),row,col);
            int west=col*step-180;
            if(!panel && !globe && names.data && contextVisible)
                collect(names.tile(row*cols+col),project,south,west,halfWidth,halfHeight,physical,48);
            if(!panel && admin.data && contextVisible &&
               !borders.add(admin.tile(row*cols+col),project,south,west,*this,halfWidth,halfHeight))return false;
            if(!globe && miles<=detailMapMiles){
                townGroups(row*cols+col,[&](Reader group,const BYTE*){
                    collect(group,project,south,west,halfWidth,halfHeight,cities,wall?192:48);
                });
            }
            auto r=atlas.tile(row*cols+col);
            if(r.left()<4)continue;
            unsigned fine=r.word(),coarse=r.word();
            if(fine+coarse>r.left())return false;
            auto mid=r.p+fine,end=mid+coarse;
            if(!citiesOnly && !coast.add(miles<240?Reader{r.p,mid}:Reader{mid,end},project,south,west))return false;
            collect({end,r.end},project,south,west,halfWidth,halfHeight,cities,wall?192:48);
        }
    }

    detail.finishSummits();
    // Satellite cards use just projected city labels over the skin's own grid.
    if(citiesOnly){
        pixels.assign(w*h,0);
        airField.reset();
        width=w;height=h;lat=place.lat;lon=place.lon;range=miles;
        return true;
    }
    // Build only the patch under the plot. Cover water first, then clear
    // land using a single even-odd path so adjacent tiles share clean edges.
    pixels.resize(w*h);
    Bitmap image(w,h,w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pixels.data()));
    Graphics canvas(&image);
    canvas.SetPageUnit(UnitPixel);
    Color ocean=palette==Skin::Quasar?(wall?Color(4,46,57):Color(99,0,89,114)):
                scope?(wall?Color(13,12,36):Color(63,53,45,141)):
                      (wall?Color(5,30,46):Color(54,25,108,156));
    canvas.Clear(wire?Color(0,0,0,0):ocean);
    canvas.TranslateTransform(w*.5f,h*.5f);
    canvas.ScaleTransform(w/(2.f*halfWidth),h/(2.f*halfHeight));
    detail.drawSea(canvas);
    if(!wire && coast.land.GetPointCount()){
        canvas.SetCompositingMode(CompositingModeSourceCopy);
        SolidBrush clear(wall?Color(detail.landColor):Color(0,0,0,0));
        canvas.FillPath(&clear,&coast.land);
        canvas.SetCompositingMode(CompositingModeSourceOver);
    }
    if(!air || wall)detail.draw(canvas,coast.land,pixels);
    if(!(networks&FineShore) && coast.lines.GetPointCount()){
        canvas.SetSmoothingMode(SmoothingModeAntiAlias);
        Pen coastline(MapInk::tint(detail.ink.coast,scope?226:185),wall?1.25f:1.f);
        coastline.SetLineJoin(LineJoinRound);
        canvas.DrawPath(&coastline,&coast.lines);
    }
    borders.draw(canvas,wall,detail.ink);
    canvas.Flush(FlushIntentionSync);
    airField=std::move(air);
    if(airField)pollutionRaster(*this,*airField,w,h,halfWidth,halfHeight,wall?miles:0);
    else if(!wall)for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        float u=x*(2.f*halfWidth)/w,v=y*(halfHeight*2.f)/h;
        float gap=std::min(std::max(u-10,v-26),std::max(134+extraWidth-u,std::min(v,halfHeight*2.f-v)-12));
        if(gap>=5)continue;
        auto& px=pixels[y*w+x];
        unsigned factor=unsigned(64+192*std::max(0.f,gap)/5);
        px=((((px&0xff00ff)*factor)>>8)&0xff00ff)|((((px>>8)&0xff00ff)*factor)&0xff00ff00);
    }
    width=w;height=h;lat=place.lat;lon=place.lon;range=miles;
    return true;
}
} // namespace hud
