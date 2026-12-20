// Windowed close-up detail. Only one download runs at a time. The
// worker owns decoded tiles and publishes immutable, screen-sized masks.
namespace street {
struct Line { int16_t x,y,xx,yy;unsigned char weight;bool water,area=false,ocean=false; };
using Lines=vector<Line>;
struct Key {
    int z,x,y;
    bool operator<(const Key& b) const {return std::tie(z,x,y)<std::tie(b.z,b.x,b.y);}
};
struct Camera {
    Place origin;double radius;int w,h;
    bool roads=false,water=false;
    // Render about an eighth of a viewport beyond each edge, bounded on
    // large monitors. Expanding the radius equally preserves pixel scale.
    Camera padded()const{
        Camera c=*this;
        c.w+=2*std::min(w/8,160);c.h+=2*std::min(h/8,144);
        c.radius*=double(c.h)/h;
        return c;
    }
    void describe(StreetRaster& mask,const Camera& padded)const{
        mask.width=padded.w;mask.height=padded.h;
        mask.padX=(padded.w-w)/2;mask.padY=(padded.h-h)/2;
        mask.radius=radius;mask.center=origin;
    }
    bool samePlot(const Camera& b)const{
        return origin.lat==b.origin.lat && origin.lon==b.origin.lon &&
            w==b.w && h==b.h && roads==b.roads && water==b.water;
    }
    bool operator==(const Camera& b)const{
        return radius==b.radius && samePlot(b);
    }
};
static double tileY(double lat,int count){
    return (1-std::asinh(std::tan(std::clamp(lat,-85.05,85.05)*deg))/(180*deg))*count/2;
}
vector<Key> coverage(const Camera& camera){
    auto& p=camera.origin;
    vector<Key> keys;
    if(!(camera.radius>=1 && camera.radius<=100 && std::abs(p.lat)<85) || camera.w<1 || camera.h<1)return keys;
    // Include just the visible rectangle, in order from the center out.
    int z=camera.radius<=2.5?13:camera.radius<=6?12:camera.radius<=15?11:
          camera.radius<=26?10:camera.radius<=40?9:camera.radius<=80?8:7;
    const auto padded=camera.padded();
    double span=padded.radius/69.*1.015;
    double dx=span*padded.w/padded.h/std::cos((std::abs(p.lat)+span)*deg);
    for(;z>=6;--z){
        int n=1<<z;
        double x=(180+p.lon)/360*n,y=tileY(p.lat,n);
        int a=int(std::floor(x-dx/360*n)),b=int(std::floor(x+dx/360*n));
        int top=int(tileY(p.lat+span,n)),bottom=int(tileY(p.lat-span,n));
        if((b-a+1)*(bottom-top+1)>24)continue;
        for(int j=top;j<=bottom;j++)for(int i=a;i<=b;i++)keys.push_back({z,i,j});
        auto gap=[&](Key k){return std::hypot(k.x+.5-x,k.y+.5-y);};
        std::stable_sort(keys.begin(),keys.end(),[&](Key a,Key b){return gap(a)<gap(b);});
        break;
    }
    return keys;
}

// Read road, river and inland water geometry only. No tile-supplied URLs, fonts or styles are loaded.
static void layer(string_view data,Lines& lines){
    vector<string_view> keys,values,features;
    string_view name;
    uint64_t extent=4096;
    if(!mvt::fields(data,[&](unsigned tag,uint64_t number,string_view part){
        if(tag==10)name=part;
        if(tag==18 && features.size()<16000)features.push_back(part);
        if(tag==26 && keys.size()<256)keys.push_back(part);
        if(tag==34 && values.size()<32768){
            string_view value;
            mvt::fields(part,[&](unsigned k,uint64_t,string_view str){if(k==10)value=str;});
            values.push_back(value);
        }
        if(tag==40)extent=number;
    }) || !extent || extent>65536 || (name!="transportation" && name!="waterway" && name!="water"))return;
    bool area=name=="water",water=area || name=="waterway";
    for(auto f:features){
        string_view geom,tags,kind;
        uint64_t type=0;
        if(!mvt::fields(f,[&](unsigned tag,uint64_t number,string_view part){
            if(tag==18)tags=part;
            if(tag==24)type=number;
            if(tag==34)geom=part;
        }) || type!=(area?3u:2u))continue;
        while(!tags.empty()){
            uint64_t k,v;
            if(!mvt::varint(tags,k) || !mvt::varint(tags,v) || k>=keys.size() || v>=values.size())break;
            if(keys[k]=="class")kind=values[v];
        }
        unsigned char weight=0;
        if(area){
            if(kind=="ocean")weight=252;
            else if(kind=="lake" || kind=="reservoir" || kind=="river" || kind=="canal" ||
                    kind=="pond" || kind=="dock")weight=98;
        }else if(water){
            if(kind=="river" || kind=="canal")weight=188;
            if(kind=="stream")weight=115;
        }else if(kind=="motorway" || kind=="trunk")weight=143;
        else if(kind=="primary" || kind=="secondary")weight=118;
        else if(kind=="tertiary")weight=88;
        else if(kind=="minor" || kind=="residential" || kind=="unclassified")weight=62;
        else if(kind=="service")weight=36;
        if(!weight)continue;
        int x=0,y=0,startX=0,startY=0;
        auto coord=[&](int v){return int16_t(std::lround(v*4096./extent));};
        auto diff=[](uint64_t v){return v&1?-1-int(v>>1):int(v>>1);};
        bool started=false;
        while(!geom.empty()){
            uint64_t code;
            if(!mvt::varint(geom,code))break;
            auto op=code&7,n=code>>3;
            if(area && op==7 && started && n==1){
                lines.push_back({coord(x),coord(y),coord(startX),coord(startY),weight,true,true,kind=="ocean"});
                started=false;
                if(lines.size()>=48000)return;
                continue;
            }
            if(!n || n>geom.size()/2 || (op!=1 && op!=2) || (op==2 && !started))break;
            for(;n;--n){
                uint64_t dx,dy;
                if(!mvt::varint(geom,dx) || !mvt::varint(geom,dy) || dx>extent*6 || dy>extent*6)return;
                int xx=x+diff(dx),yy=y+diff(dy);
                if(std::abs(xx)>int(extent)*2 || std::abs(yy)>int(extent)*2)return;
                if(op==1){startX=xx;startY=yy;}
                else lines.push_back({coord(x),coord(y),coord(xx),coord(yy),weight,water,area,kind=="ocean"});
                if(lines.size()>=48000)return;
                x=xx;y=yy;started=true;
            }
        }
    }
}
Lines decode(string_view tile){
    Lines lines;
    if(!mvt::fields(tile,[&](unsigned tag,uint64_t,string_view data){
        if(tag==26 && lines.size()<48000)layer(data,lines);
    }))lines.clear();
    return lines;
}

// Rasterize on the fetch worker once per camera, never on an animation tick.
// The high bit separates blue water from warm streets. Keep the strongest
// coverage at intersections and buffered tile seams.
static bool paint(const Lines& lines,Key key,const Camera& c,StreetRaster& raster,bool ocean=false){
    double count=1<<key.z;
    double scale=c.h/(2*c.radius);
    auto project=[&](int x,int y){
        double lon=(key.x+x/4096.)*360/count-180;
        double lat=std::atan(std::sinh((1-2*(key.y+y/4096.)/count)*180*deg))/deg;
        double d=distanceMiles(c.origin.lat,c.origin.lon,lat,lon)*scale;
        double a=bearingTo(c.origin,lat,lon)*deg;
        return std::pair<double,double>{c.w*.5+d*std::sin(a),c.h*.5-d*std::cos(a)};
    };
    vector<vector<float>> spans(c.water?c.h:0);
    // Keep even pathological polygons bounded. If the tile is too complex,
    // draw its shoreline alone instead of filling a partially decoded ring.
    int crossingsLeft=512*1024;
    for(auto& line:lines){
        if(line.ocean!=ocean || (line.water?!c.water:!c.roads))continue;
        auto [x,y]=project(line.x,line.y);
        auto [xx,yy]=project(line.xx,line.yy);
        // Fill the rings by parity, including islands inside lakes. Keep
        // crossings outside the plot for water bodies spanning the viewport.
        if(line.area && y!=yy && crossingsLeft>=0){
            int first=std::max(0,int(std::ceil(std::min(y,yy)-.5)));
            int end=std::min(c.h,int(std::ceil(std::max(y,yy)-.5)));
            crossingsLeft-=std::max(0,end-first);
            if(crossingsLeft>=0)
                for(int j=first;j<end;++j)spans[j].push_back(float(x+(xx-x)*(j+.5-y)/(yy-y)));
        }
        if(std::min(x,xx)>c.w || std::max(x,xx)<-1 || std::min(y,yy)>c.h || std::max(y,yy)<-1)continue;
        // Omit the artificial polygon closures at buffered tile boundaries.
        if(line.area && ((line.x==line.xx && (line.x<=0 || line.x>=4096)) ||
                         (line.y==line.yy && (line.y<=0 || line.y>=4096))))continue;
        auto ink=[&](int i,int j,double coverage){
            if(unsigned(i)>=unsigned(c.w) || unsigned(j)>=unsigned(c.h))return;
            auto& prev=raster.ink[size_t(j)*c.w+i];
            int power=int(line.weight*coverage/2);
            if(ocean){
                if(power+1>(prev&127))prev=static_cast<unsigned char>((prev&128)+power+1);
            }else if(power>(prev&127))prev=static_cast<unsigned char>(power+(line.water?128:0));
        };
        double dx=xx-x,dy=yy-y;
        bool vertical=std::abs(dy)>std::abs(dx);
        int steps=std::clamp(int(std::ceil(std::max(std::abs(dx),std::abs(dy)))),1,2*(c.w+c.h));
        for(int k=0;k<=steps;k++){
            double t=double(k)/steps,px=x+dx*t,py=y+dy*t;
            int a=int(std::floor(px)),b=int(std::floor(py));
            double f=vertical?px-a:py-b;
            ink(a,b,1-f);ink(a+int(vertical),b+int(!vertical),f);
        }
    }
    if(crossingsLeft<0)return false;
    for(int y=0;y<int(spans.size());y++){
        auto& row=spans[y];std::sort(row.begin(),row.end());
        for(size_t k=1;k<row.size();k+=2){
            int x0=std::max(0,int(std::ceil(row[k-1]-.5)));
            int end=std::min(c.w,int(std::ceil(row[k]-.5)));
            for(int x=x0;x<end;x++){
                auto& pixel=raster.ink[size_t(y)*c.w+x];
                if(ocean)pixel|=128;
                else if((pixel&127)<19)pixel=128+19;
            }
        }
    }
    return true;
}

} // namespace street

struct StreetLoader {
    struct Tile {street::Lines lines;Tick used;};
    std::map<street::Key,Tile> tiles;
    size_t bytes=0;
    wstring prefix;
    Tick retryAt=0,manifestUntil=0; // These caches belong to the single worker.
    std::atomic<unsigned> generation{0};
    std::shared_ptr<const StreetRaster> result;
    std::future<void> worker;
    street::Camera camera{};
    Tick settle=0;
    bool active=false;
    ~StreetLoader(){
        ++generation;
        if(worker.valid())worker.wait();
    }
    bool busy()const{
        return worker.valid() && worker.wait_for(std::chrono::seconds(0))!=std::future_status::ready;
    }
    bool changed(const std::shared_ptr<const StreetRaster>& current)const{
        if(!active)return false;
        if(settle)return GetTickCount64()>=settle && !busy();
        return !busy() || current!=std::atomic_load(&result);
    }
    void render(street::Camera c,unsigned serial,bool replacing){
        auto keys=street::coverage(c);
        if(keys.empty())return;
        unsigned retry=0;
        if(GetTickCount64()>=manifestUntil && GetTickCount64()>=retryAt && serial==generation){
            auto path=streetVersion(streetData(L"/planet",retry));
            if(path.empty()){retryAt=GetTickCount64()+std::max(120u,retry)*1000ULL;return;}
            if(prefix!=path){tiles.clear();bytes=0;}
            prefix=path;manifestUntil=GetTickCount64()+86400000;
        }
        auto mask=std::make_shared<StreetRaster>();
        // Water, shoreline and streets come from a single tile pass.
        auto padded=c.padded();
        c.describe(*mask,padded);
        mask->ink.resize(size_t(padded.w)*padded.h);
        std::shared_ptr<StreetRaster> shore;
        if(c.water && c.radius<=25){
            shore=std::make_shared<StreetRaster>();
            c.describe(*shore,padded);
            shore->ink.assign(mask->ink.size(),1);
        }
        Tick published=0;
        bool drawn=false;
        for(auto k:keys){
            if(serial!=generation)return;
            int n=1<<k.z;
            street::Key key{k.z,(k.x+n)%n,k.y};
            auto it=tiles.find(key);
            if(it==tiles.end()){
                if(GetTickCount64()<retryAt || prefix.empty()){
                    shore.reset();
                    if(replacing)return;
                    continue;
                }
                auto body=streetData(prefix+format(L"%d/%d/%d.pbf",key.z,key.x,key.y),retry);
                if(body.empty()){
                    retryAt=GetTickCount64()+std::max(30u,retry)*1000ULL;
                    shore.reset();
                    if(!retry)manifestUntil=0;
                    if(replacing)return;
                    continue;
                }
                auto lines=street::decode(body);
                lines.shrink_to_fit();
                bytes+=lines.capacity()*sizeof(street::Line);
                while(!tiles.empty() && (tiles.size()>=36 || bytes>4*1024*1024)){
                    auto oldest=std::min_element(tiles.begin(),tiles.end(),[](auto& a,auto& b){return a.second.used<b.second.used;});
                    bytes-=oldest->second.lines.capacity()*sizeof(street::Line);
                    tiles.erase(oldest);
                }
                it=tiles.emplace(key,Tile{std::move(lines),GetTickCount64()}).first;
            }
            if(serial!=generation)return;
            it->second.used=GetTickCount64();
            if(it->second.lines.empty())continue;
            street::paint(it->second.lines,k,padded,*mask);
            if(shore && (it->second.lines.size()>=48000 ||
               !street::paint(it->second.lines,k,padded,*shore,true)))shore.reset();
            drawn=true;
            // The first tile is useful on a cold start. On zoom it would
            // erase every previously visible road outside that one tile.
            if(!replacing && GetTickCount64()>published+250){
                published=GetTickCount64();
                std::atomic_store(&result,std::make_shared<const StreetRaster>(*mask));
            }
        }
        mask->shore=std::move(shore);
        if((drawn || replacing) && serial==generation)std::atomic_store(&result,std::shared_ptr<const StreetRaster>(mask));
    }
};

void MapWindow::stopStreets(){
    if(window)KillTimer(window,5);
    manual.streets.reset();
    if(streets && streets->active){
        ++streets->generation;streets->active=false;
        std::atomic_store(&streets->result,std::shared_ptr<const StreetRaster>{});
    }
}
void MapWindow::updateStreets(const Config& c){
    auto plot=plotRect();
    int w=plot.right-plot.left,h=plot.bottom-plot.top;
    bool roads=c.on(Road) && manual.miles<=26;
    bool water=c.waterways && manual.miles<=100;
    if(!c.browsingMap || (!roads && !water) || !c.place.valid() ||
       w<=0 || h<=0 || std::abs(c.place.lat)>=85){
        stopStreets();
        if(streets && !streets->busy())streets.reset();
        return;
    }
    if(!streets)streets=std::make_shared<StreetLoader>();
    auto& loader=*streets;
    double scale=std::min({1.,3200./w,1800./h});
    street::Camera next{c.place,manual.miles,std::max(1,int(w*scale)),std::max(1,int(h*scale)),roads,water};
    auto now=GetTickCount64();
    if(!loader.active || !(loader.camera==next)){
        if(!loader.active || loader.camera.water!=water || loader.camera.roads!=roads ||
           (manual.streets && !manual.streets->overlaps(c.place,manual.miles)))manual.streets.reset();
        ++loader.generation;loader.active=true;loader.camera=next;
        loader.settle=now+180; // Wheel and pan gestures often cross several tile levels.
        SetTimer(window,5,80,nullptr);
    }
    if(loader.settle){
        if(now<loader.settle || loader.busy())return;
        loader.settle=0;
        // Keep the previous mask until the entire replacement is ready.
        // A cancelled or failed download leaves that mask intact.
        std::atomic_store(&loader.result,manual.streets);
        try{
            loader.worker=std::async(std::launch::async,&StreetLoader::render,&loader,next,
                                     loader.generation.load(),bool(manual.streets));
        }catch(...){KillTimer(window,5);}
    }
    bool done=!loader.busy();
    manual.streets=std::atomic_load(&loader.result);
    if(done){
        KillTimer(window,5);
        if(loader.worker.valid())try{loader.worker.get();}catch(...){}
    }
}
