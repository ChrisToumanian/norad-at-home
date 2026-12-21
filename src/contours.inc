// Generate an 8-bit coverage image at rest. Fine relief comes from
// Terrarium PNGs. The coarser level retains the ETOPO seabed even where
// the higher resolution land tiles contain flat water or missing cells.
namespace contours {
using street::Key;
using street::Camera;
using Heights=vector<int16_t>;
constexpr int missing=-32768;
Heights decode(const vector<uint32_t>& pixels){
    if(pixels.size()!=256*256)return {};
    Heights heights;heights.reserve(pixels.size());
    for(auto pixel:pixels){
        int meters=int((pixel>>8)&65535)-32768;
        if(!(pixel>>24) || meters< -11000 || meters>9000)meters=missing;
        heights.push_back(int16_t(meters));
    }
    return heights;
}

struct Grid {
    int z=0,n=0;
    double x0=0;
    struct Cell {int x,y;const Heights* sample=nullptr;};
    vector<Cell> cells;
    int lowX=0,lowY=0,stride=0;
    vector<const int16_t*> pointers;

    std::pair<double,double> position(double lat,double lon)const{
        double x=(180+lon)*n/360;
        return {x0+std::remainder(x-x0,double(n)),street::tileY(lat,n)};
    }
    void prepare(const Camera& c,int level){
        z=level;n=1<<level;x0=(180+c.origin.lon)*n/360;
        cells.clear();
        double left=x0,right=x0,top=n,bottom=0;
        // Sample the projected perimeter, including the long edges of
        // ultrawide windows. A one-cell gutter enables bilinear sampling.
        for(int i=0;i<=8;++i)for(int j=0;j<=8;j++){
            if(i && i<8 && j && j<8)continue;
            auto ll=coordinatesAtOffset(c.origin,c.radius*(i*.25-1)*c.w/c.h,c.radius*(1-j*.25));
            auto [x,y]=position(ll.first,ll.second);
            left=std::min(left,x);right=std::max(right,x);
            top=std::min(top,y);bottom=std::max(bottom,y);
        }
        lowX=int(std::floor(left-1./256));
        lowY=std::max(0,int(std::floor(top-1./256)));
        int highX=int(std::floor(right+1./256)),highY=std::min(n-1,int(bottom+1./256));
        stride=highX-lowX+1;
        for(int y=lowY;y<=highY;y++)for(int x=lowX;x<=highX;x++)cells.push_back({x,y});
        double y0=street::tileY(c.origin.lat,n);
        auto gap=[&](Cell a){return std::hypot(a.x+.5-x0,a.y+.5-y0);};
        std::sort(cells.begin(),cells.end(),[&](Cell a,Cell b){return gap(a)<gap(b);});
        pointers.assign(cells.size(),nullptr);
    }
    int at(int x,int y)const{
        if(x<0 || y<0 || x>=stride*256)return missing;
        size_t i=size_t(y>>8)*stride+(x>>8);
        auto p=i<pointers.size()?pointers[i]:nullptr;
        return p?p[(y&255)*256+(x&255)]:missing;
    }
    float sample(double x,double y)const{
        x=(x-lowX)*256-.5;y=(y-lowY)*256-.5;
        int col=int(std::floor(x)),row=int(std::floor(y));
        int a=at(col,row),b=at(col+1,row),d=at(col,row+1),e=at(col+1,row+1);
        if(std::min({a,b,d,e})==missing)return missing;
        double dx=x-col,dy=y-row;
        return float((a+(b-a)*dx)*(1-dy)+(d+(e-d)*dx)*dy);
    }
};
struct Cache {
    struct Entry {std::shared_ptr<const Heights> heights;Tick touched;};
    std::map<Key,Entry> items;
    Tick blocked=0;
    // A decoded tile is 128 KiB. Limit the shared low/high cache to 4 MiB.
    std::shared_ptr<const Heights> load(Key k){
        auto now=GetTickCount64();
        auto hit=items.find(k);
        if(hit!=items.end()){hit->second.touched=now;return hit->second.heights;}
        if(now<blocked)return {};
        unsigned retry=0;
        auto data=decode(terrainTile(k.z,k.x,k.y,retry));
        if(data.empty()){blocked=now+std::max(30u,retry)*1000ULL;return {};}
        if(items.size()>=32){
            auto oldest=std::min_element(items.begin(),items.end(),[](auto& a,auto& b){return a.second.touched<b.second.touched;});
            items.erase(oldest);
        }
        auto ptr=std::make_shared<const Heights>(std::move(data));
        items.emplace(k,Entry{ptr,now});return ptr;
    }
};

// One major contour every five intervals. Wide contour spacing and muted
// bands keep the map readable even at a steep ridge or continental shelf.
unsigned char shade(float h,float gradient,double step){
    if(!std::isfinite(h) || h==missing || std::abs(h)<1)return 0;
    bool water=h<0;
    if(water)step=std::max(50.,step*2);
    double bands=std::abs(h)/step;
    int i=int(bands+.5);
    int value=2+std::min(9,int(bands)/2)+(int(bands)%2)*2;
    if(i && gradient>.001f && gradient<step*2){
        double px=std::abs(bands-i)*step/gradient;
        bool major=i%5==0;
        double cover=std::clamp((major?1.32:1.03)-px,0.,1.);
        cover*=std::clamp((major?1.5:.38)*step/gradient,0.,1.);
        value+=int(cover*(major?47:28));
    }
    return static_cast<unsigned char>((water?128:0)+value);
}
} // namespace contours

struct ContourLoader {
    contours::Cache cache;
    using Raster=std::shared_ptr<const StreetRaster>;
    using Camera=street::Camera;
    Camera camera{};
    std::atomic<unsigned> generation{0};
    std::future<Raster> job;
    Tick start=0;
    bool active=false;
    ~ContourLoader(){++generation;if(job.valid())job.wait();}
    bool ready()const{
        return !job.valid() || job.wait_for(std::chrono::seconds(0))==std::future_status::ready;
    }
    Raster draw(Camera c,unsigned serial){
        using namespace contours;
        int z=std::clamp(int(std::round(std::log2(24901*std::cos(c.origin.lat*deg)/(c.radius*1.65)))),3,14);
        contours::Grid land,sea;
        auto padded=c.padded();
        // Cover small pans, but keep a hard limit on the number of tiles
        // and use the same contour interval as the visible viewport.
        do{land.prepare(padded,z--);}while(land.cells.size()>16 && z>=2);
        bool separate=land.z>10;
        if(separate)sea.prepare(padded,10);
        // Hold only the tiles used by this pass while older ones are evicted.
        vector<std::shared_ptr<const Heights>> held;
        auto fetch=[&](contours::Grid& grid){
            for(auto& cell:grid.cells){
                if(serial!=generation)return;
                auto p=cache.load({grid.z,(cell.x+grid.n)%grid.n,cell.y});
                if(!p)continue;
                grid.pointers[(cell.y-grid.lowY)*grid.stride+cell.x-grid.lowX]=p->data();
                held.push_back(std::move(p));
            }
        };
        if(separate)fetch(sea);
        fetch(land);
        if(held.empty() || serial!=generation)return {};
        int w=padded.w,h=padded.h;
        vector<float> elevations(size_t(w)*h);
        double factor=separate?double(sea.n)/land.n:1;
        double miles=2*padded.radius/h;
        double step=c.radius<2?10:c.radius<7?20:c.radius<18?50:c.radius<60?100:c.radius<160?200:500;
        // Project small runs of pixels together. Longitude unwraps at the date line.
        for(int j=0;j<h;++j){
            if(serial!=generation)return {};
            auto position=[&](int i){
                auto ll=coordinatesAtOffset(c.origin,(i+.5-w*.5)*miles,(h*.5-j-.5)*miles);
                return land.position(ll.first,ll.second);
            };
            auto a=position(0);
            for(int i=0;i<w;i+=32){
                auto b=position(i+32);
                for(int k=0;k<32 && i+k<w;k++){
                    double x=a.first+(b.first-a.first)*k/32,y=a.second+(b.second-a.second)*k/32;
                    float height=land.sample(x,y);
                    if(separate && height<=0){
                        float depth=sea.sample(x*factor,y*factor);
                        height=depth<0 || height==missing?depth:0;
                    }
                    elevations[size_t(j)*w+i+k]=height;
                }
                a=b;
            }
        }
        auto result=std::make_shared<StreetRaster>();c.describe(*result,padded);
        result->ink.resize(elevations.size());
        for(int y=1;y<h-1;y++)for(int x=1;x<w-1;x++){
            auto i=size_t(y)*w+x;
            auto p=&elevations[i];
            auto gradient=.5f*std::hypot(p[-1]-p[1],p[-w]-p[w]);
            result->ink[i]=shade(*p,gradient,step);
        }
        return result;
    }
};

void MapDetails::stopContours(HWND window,ManualMap& manual){
    if(window)KillTimer(window,6);
    manual.contours.reset();
    if(contours && contours->active){++contours->generation;contours->active=false;}
}
void MapDetails::updateContours(HWND window,ManualMap& manual,const Config& c,int w,int h){
    if(!c.topography){
        stopContours(window,manual);
        if(contours && contours->ready())contours.reset();
        return;
    }
    if(!c.place.valid() || w<=0 || h<=0 || std::abs(c.place.lat)>84 ||
       manual.miles>500){stopContours(window,manual);return;}
    if(!contours)contours=std::make_shared<ContourLoader>();
    auto& layer=*contours;
    double factor=std::min({1.,2400./w,1400./h});
    street::Camera next{c.place,manual.miles,std::max(1,int(w*factor)),std::max(1,int(h*factor))};
    auto now=GetTickCount64();
    if(!layer.active || !(layer.camera==next)){
        if(!layer.active || (manual.contours && !manual.contours->overlaps(c.place,manual.miles)))
            manual.contours.reset();
        ++layer.generation;layer.active=true;layer.camera=next;
        layer.start=now+420;
        if(window)SetTimer(window,6,110,nullptr);
    }
    if(!layer.ready() || now<layer.start)return;
    if(layer.job.valid()){
        try{
            auto overlay=layer.job.get();
            if(!layer.start && overlay)manual.contours=std::move(overlay);
        }catch(...){}
    }
    if(layer.start){
        layer.start=0;
        try{
            layer.job=std::async(std::launch::async,&ContourLoader::draw,&layer,next,layer.generation.load());
        }catch(...){if(window)KillTimer(window,6);}
    }else if(window)KillTimer(window,6);
}
