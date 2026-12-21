// Included inside map.cpp's anonymous namespace. Decode only the context
// tiles intersecting this projection, once per cached patch.
struct ReliefTile {
    int side=0;
    vector<BYTE> cells;
    void load(Reader r){
        if(!r.left())return;
        side=*r.p++;
        if(side!=30 && side!=60){side=0;return;}
        cells.resize(side*side/4);
        size_t pos=0;
        while(r.left() && pos<cells.size()){
            BYTE b=*r.p++;
            if(b)cells[pos++]=b;
            else if(r.left())pos+=*r.p++;
        }
    }
    float shade(double east,double south) const{
        if(!side)return 0;
        auto at=[&](int x,int y){
            static constexpr float light[]={0,11,5,24};
            int i=std::min(y,side-1)*side+std::min(x,side-1);
            return light[(cells[i/4]>>(2*(i%4)))&3];
        };
        float x=std::clamp(float(east*side-.5),0.f,float(side-1));
        float y=std::clamp(float(south*side-.5),0.f,float(side-1));
        int i=int(x),j=int(y);
        float dx=x-i,dy=y-j;
        return (1-dy)*((1-dx)*at(i,j)+dx*at(i+1,j))+
            dy*((1-dx)*at(i,j+1)+dx*at(i+1,j+1));
    }
};

// Reuse the station catalog already shipped for the US and international
// data. Only parse the neighborhood once as the camera changes scale.
struct LocalFeatures {
    struct Record {double lat,lon;int priority;std::string name;char type;};
    Place center;
    vector<Record> entries;
    void load(const Place& p){
        center=p;
        for(char type:{'a','p','l'}){
            if(type!='a' && (p.lat<10 || p.lat>77 || (p.lon>-58 && p.lon<165)))continue;
            std::istringstream records(tile(type,p));
            std::string line;
            while(std::getline(records,line)){
                auto fields=columns(line,'\t');
                if(fields.size()<5 || fields[2].empty())continue;
                double lat=std::strtod(fields[0].c_str(),nullptr),lon=std::strtod(fields[1].c_str(),nullptr);
                if(std::abs(lat-p.lat)>4 || distanceMiles(p.lat,p.lon,lat,lon)>265)continue;
                // Rank summits by elevation (m) and airports by longest runway (ft).
                int priority=std::atoi(fields[4].c_str());
                if(type=='a')priority=fields.size()>6?std::atoi(fields[6].c_str()):0;
                if(type=='p' && priority<=0)continue;
                entries.push_back({lat,lon,priority,std::move(fields[2]),type});
            }
        }
    }
};

struct Context {
    const Projection& project;
    int halfWidth,halfHeight,miles;
    bool wall;
    MapLayer& map;
    const MapInk ink=inks(map);
    const uint32_t landColor=map.palette==Skin::Quasar?0xff111111:map.scope?0xff030308:0xff050c12;
    std::map<int,ReliefTile> relief;
    // Keep a local high point in each part of the patch. Otherwise a
    // single high range can evict every lower ridge before labeling.
    static constexpr size_t wallLimit=96;
    std::array<MapLayer::Landmark,24> ridges{};
    GraphicsPath trunk,roads,localRail,mainRail,lanes,corridors;
    Context(const Projection& p,int x,int y,int range,bool full,MapLayer& layer):
        project(p),halfWidth(x),halfHeight(y),miles(range),wall(full),map(layer){}
    void landmark(char type,double lat,double lon,int priority,std::string_view name){
        if(map.transport&MapLayer::PanelMap){
            auto layer=type=='a'?MapLayer::AirportSites:type=='l'?MapLayer::FireSites:MapLayer::Terrain;
            if(!(map.transport&layer))return;
        }
        auto& list=type=='a'?map.airports:type=='l'?map.lookouts:map.summits;
        const size_t limit=wall?wallLimit:24;
        bool keepRidges=wall && type=='p';
        if(!keepRidges && list.size()>=limit && priority<=list.back().priority)return;
        auto pt=project(lat,lon);
        if(std::abs(pt.X)>halfWidth-3 || std::abs(pt.Y)>halfHeight-3)return;
        MapLayer::Landmark site{pt.X,pt.Y,priority,{}};
        auto readName=[&](){
            site.name=fromBytes(name);
            CharUpperBuffW(site.name.data(),DWORD(site.name.size()));
        };
        if(keepRidges){
            int col=int(3*(1+pt.X/halfWidth)),row=int(2*(1+pt.Y/halfHeight));
            auto& top=ridges[row*6+col];
            if(top.name.empty() || priority>top.priority){
                readName();
                std::swap(site,top);
                if(site.name.empty())return;
            }
        }
        if(list.size()>=limit && site.priority<=list.back().priority)return;
        if(site.name.empty())readName();
        auto where=std::upper_bound(list.begin(),list.end(),site.priority,
            [](int rank,const auto& s){return rank>s.priority;});
        list.insert(where,std::move(site));
        if(list.size()>limit)list.pop_back();
    }
    void finishSummits(){
        if(!wall)return;
        auto& sites=map.summits;
        size_t n=std::count_if(ridges.begin(),ridges.end(),[](auto& p){return !p.name.empty();});
        if(!n)return;
        if(sites.size()>wallLimit-n)sites.resize(wallLimit-n);
        for(auto& p:ridges)if(!p.name.empty())sites.push_back(std::move(p));
        std::stable_sort(sites.begin(),sites.end(),[](auto& a,auto& b){return a.priority>b.priority;});
    }
    void local(const Place& p){
        if(miles>450)return;
        // A zoom prepares each scale on a short-lived worker. Share one
        // immutable neighborhood across those workers and the main atlas.
        static std::mutex guard;
        static std::shared_ptr<const LocalFeatures> cached;
        std::shared_ptr<const LocalFeatures> records;
        {
            std::lock_guard<std::mutex> lock(guard);
            if(!cached || distanceMiles(cached->center.lat,cached->center.lon,p.lat,p.lon)>=60){
                auto next=std::make_shared<LocalFeatures>();
                next->load(p);
                cached=std::move(next);
            }
            records=cached;
        }
        for(const auto& pt:records->entries){
            if(pt.type=='l' && miles>(wall?175:75))continue;
            if(pt.type=='a' && miles>(wall?120:55) && pt.priority<6200)continue;
            if(pt.type=='p' && miles>(wall?210:130))continue;
            landmark(pt.type,pt.lat,pt.lon,pt.priority,pt.name);
        }
    }
    // The optional atlas has an independent path per tile. Decode only
    // intersecting tiles and never paint a chord between unrelated tracks.
    void addTransport(Reader r,int row,int col,bool global=false){
        const int levels[]={wall?230:100,wall?650:250,wall?250:110,global?(wall?3600:1150):(wall?950:350)};
        const unsigned switches[]={MapLayer::RailLines,MapLayer::RailLines,MapLayer::Highways,MapLayer::Shipping};
        GraphicsPath* paths[]={&localRail,&mainRail,&roads,global?&corridors:&lanes};
        while(r.left()>=2){
            unsigned record=r.word(),n=record&16383,kind=record>>14;
            if(n<2 || 2*n>r.left())return;
            bool show=(map.transport&switches[kind]) && miles<levels[kind];
            int x=0,y=0;
            PointF last{};bool connected=false;
            for(unsigned i=0;i<n;i++){
                if(!r.delta(x) || !r.delta(y) || x>2048 || y>2048)return;
                if(!show)continue;
                auto pt=project(row*step-90+3.*y/2048,col*step-180+3.*x/2048);
                bool visible=i && std::max(last.X,pt.X)>=-halfWidth && std::min(last.X,pt.X)<=halfWidth &&
                                  std::max(last.Y,pt.Y)>=-halfHeight && std::min(last.Y,pt.Y)<=halfHeight;
                if(visible){
                    if(!connected)paths[kind]->StartFigure();
                    paths[kind]->AddLine(last,pt);
                }
                connected=visible;last=pt;
            }
        }
    }
    void add(Reader r,int row,int col){
        if(r.left()<4 || miles>1500)return;
        double south=row*step-90,west=col*step-180;
        unsigned bytes=r.word();
        if(bytes+2>r.left())return;
        if(bytes && (!(map.transport&MapLayer::PanelMap) || (map.transport&MapLayer::Terrain)))
            relief[row*cols+col].load({r.p,r.p+bytes});
        r.p+=bytes;
        unsigned count=r.word();
        for(unsigned i=0;i<count;i++){
            if(r.left()<7)return;
            unsigned x=r.word(),y=r.word(),height=r.word(),len=*r.p++;
            if(len>r.left())return;
            landmark('p',south+3.*y/2048,west+3.*x/2048,height,{reinterpret_cast<const char*>(r.p),len});
            r.p+=len;
        }
        if(miles>(wall?650:250) || (map.transport&MapLayer::HideRoads))return;
        while(r.left()>=2){
            unsigned header=r.word(),n=header&32767;
            bool main=header&32768;
            if(n<2 || 2*n>r.left())return;
            auto& path=main?trunk:roads;
            int x=0,y=0;
            PointF last;bool connected=false;
            for(unsigned i=0;i<n;i++){
                if(!r.delta(x) || !r.delta(y))return;
                if(!main && miles>(wall?250:110))continue;
                auto pt=project(south+3.*y/2048,west+3.*x/2048);
                bool visible=i && std::max(last.X,pt.X)>=-halfWidth && std::min(last.X,pt.X)<=halfWidth &&
                                  std::max(last.Y,pt.Y)>=-halfHeight && std::min(last.Y,pt.Y)<=halfHeight;
                if(visible){
                    if(!connected)path.StartFigure();
                    path.AddLine(last,pt);
                }
                connected=visible;last=pt;
            }
        }
    }

    // Invert the same azimuthal projection used for cities and contacts.
    // A small sampling grid suffices at the resolution of the source tiles.
    float sample(double x,double y) const{
        double d=std::hypot(x,y);
        double a=d/project.scale;
        double k=d>1e-9?std::sin(a)/d:0,c=std::cos(a);
        double lat=std::asin(std::clamp(project.sl*c-project.cl*y*k,-1.,1.))/rad;
        double lon=project.lon+std::atan2(x*k,project.cl*c+project.sl*y*k)/rad;
        double u=std::fmod(lon+540.,360.)/step,v=(lat+90)/step;
        int i=std::clamp(int(u),0,cols-1),j=std::clamp(int(v),0,rows-1);
        auto tile=relief.find(j*cols+i);
        return tile==relief.end()?0:tile->second.shade(u-i,1-(v-j));
    }
    static constexpr unsigned wallRelief=7,desktopRelief=9;
    void shadeLand(vector<uint32_t>& pixels,const vector<uint32_t>& samples,int w,int h) const{
        // Bilinear, pixel-center aligned, using the same tint as the desktop.
        const int width=2*halfWidth,height=2*halfHeight;
        auto coord=[](int x,int source,int size){
            return std::clamp(int(((x+.5)*source/size-.5)*256),0,(source-1)*256-1);
        };
        vector<int> xs(width);
        for(int x=0;x<width;++x)xs[x]=coord(x,w,width);
        uint32_t tint[wallRelief+1];
        for(unsigned a=0;a<=wallRelief;++a){
            auto mix=[&](unsigned ch,unsigned light){return (ch*(255-a)+127)/255+a*light/100;};
            tint[a]=0xff000000|(mix((landColor>>16)&255,40)<<16)|(mix((landColor>>8)&255,75)<<8)|mix(landColor&255,100);
        }
        for(int y=0;y<height;++y){
            int sy=coord(y,h,height),fy=sy&255;
            auto* row=samples.data()+(sy>>8)*w;
            auto* out=pixels.data()+y*width;
            for(int x=0;x<width;++x){
                if(out[x]!=landColor)continue;
                int sx=xs[x],fx=sx&255;
                auto* p=row+(sx>>8);
                auto lerp=[&](int i){return (p[i]&255)*(256-fx)+(p[i+1]&255)*fx;};
                out[x]=tint[(lerp(0)*(256-fy)+lerp(w)*fy+32768)>>16];
            }
        }
    }
    // Draw the generalized routes before the land fill. Small differences
    // between the network and the shoreline cannot create inland shortcuts.
    void drawSea(Graphics& g){
        if(!corridors.GetPointCount())return;
        const float zoom=float(miles)/(wall?3600:1150);
        const float fade=std::min(1.f,4.f*(1-zoom));
        const float alpha=(wall?87.f:104.f)*fade/(1+zoom*2);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        Pen pen(MapInk::tint(ink.sea,BYTE(alpha)),wall?1.25f:1.0f);
        pen.SetDashStyle(DashStyleDash);
        g.DrawPath(&pen,&corridors);
    }
    void draw(Graphics& g,const GraphicsPath& land,vector<uint32_t>& pixels){
        if(!map.outlines && !relief.empty() && land.GetPointCount()){
            int h=std::clamp(miles,10,wall?220:100);
            int w=std::clamp(int(h*double(halfWidth)/halfHeight),10,wall?490:192);
            vector<uint32_t> reliefPixels(w*h);
            for(int y=0;y<h;++y)for(int x=0;x<w;++x){
                auto value=sample(((x+.5)*2/w-1)*halfWidth,((y+.5)*2/h-1)*halfHeight);
                // Keep the brightest relief below 4% on both backgrounds.
                auto peak=wall?wallRelief:desktopRelief;
                auto alpha=unsigned(std::round(std::clamp(value,0.f,24.f)*peak/24));
                reliefPixels[y*w+x]=(alpha<<24)|((alpha*40/100)<<16)|((alpha*75/100)<<8)|alpha;
            }
            if(wall){
                // The opaque land fill already provides an exact mask. A large
                // GDI+ DrawImage with a path clip can stall *other* graphics
                // contexts on the live render thread while a scale is built.
                g.Flush(FlushIntentionSync);
                shadeLand(pixels,reliefPixels,w,h);
            }else{
                Bitmap image(w,h,w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(reliefPixels.data()));
                auto state=g.Save();
                // Shading samples can span both sides of a shoreline. Clip only
                // relief so real road bridges can still cross the water.
                g.SetClip(&land,CombineModeIntersect);
                g.SetInterpolationMode(InterpolationModeBilinear);
                g.SetPixelOffsetMode(PixelOffsetModeHalf);
                g.DrawImage(&image,Gdiplus::Rect(-halfWidth,-halfHeight,2*halfWidth,2*halfHeight),0,0,w,h,UnitPixel);
                g.Restore(state);
            }
        }
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        auto route=[&](GraphicsPath& path,bool major,int cutoff){
            if(!path.GetPointCount())return;
            float fade=std::clamp(1.5f-1.5f*miles/cutoff,0.f,1.f);
            BYTE alpha=BYTE(((map.transport&MapLayer::Highways)?(major?189:128):(major?147:99))*fade);
            // Small plots are resampled onto the widget. Keep a continuous
            // one-pixel route after filtering, especially against Jet's dark water.
            float width=wall?(major?1.55f:1.05f):(major?1.10f:.85f);
            Pen pen(MapInk::tint(ink.road,alpha),width);
            pen.SetLineJoin(LineJoinRound);
            g.DrawPath(&pen,&path);
        };
        route(roads,false,wall?250:110);
        route(trunk,true,wall?650:250);
        auto rail=[&](GraphicsPath& path,int cutoff,int opacity){
            if(!path.GetPointCount())return;
            float fade=std::clamp(1.6f-1.6f*miles/cutoff,0.f,1.f);
            Pen p(MapInk::tint(ink.rail,BYTE(opacity*fade)),wall?1.52f:1.04f);
            p.SetDashStyle(DashStyleDash);
            g.DrawPath(&p,&path);
        };
        rail(localRail,wall?230:100,141);
        rail(mainRail,wall?650:250,183);
        if(lanes.GetPointCount()){
            float fade=std::clamp(1.6f-1.6f*miles/(wall?950:350),0.f,1.f);
            Pen edge(MapInk::tint(ink.sea,BYTE((wall?96:116)*fade)),wall?1.3f:1.f);
            g.DrawPath(&edge,&lanes);
        }
    }
};
