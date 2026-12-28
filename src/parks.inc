// The offline catalog carries simplified OpenStreetMap park polygons
// and their names. Join clipped pieces by map ID before placing a pin.
namespace parkmap {
struct Piece {
    wstring name,kind;
    double lat=0,lon=0,score=-1;
    std::shared_ptr<MapShape> boundary=std::make_shared<MapShape>();
};
struct Vertex {int x,y;};
// Pick an interior point on the widest horizontal span. This keeps labels
// on the park even when the arithmetic mean falls outside a coastal bend.
void ring(Piece& park,const vector<Vertex>& vertices,int extent,int tx,int ty,int n,const Place& center){
    if(vertices.size()<3)return;
    auto position=[&](double x,double y){
        double lon=360.*(tx+x/extent)/n-180.;
        double lat=std::atan(std::sinh((1.-2.*(ty+y/extent)/n)*3.141592653589793))/deg;
        return std::pair{lat,std::remainder(lon,360.)};
    };
    int lo=extent*2,hi=-extent;
    double area=0;
    vector<MapShape::Point> line;line.reserve(vertices.size()+1);
    for(size_t i=0;i<vertices.size();++i){
        auto a=vertices[i],b=vertices[(i+1)%vertices.size()];
        area+=double(a.x)*b.y-double(a.y)*b.x;
        lo=std::min(lo,a.y);hi=std::max(hi,a.y);
        auto [lat,lon]=position(a.x,a.y);
        auto miles=distanceMiles(center.lat,center.lon,lat,lon),angle=bearingTo(center,lat,lon)*deg;
        line.push_back({float(miles*std::sin(angle)),float(miles*std::cos(angle))});
    }
    // Suppress artificial closing segments along the vector tile's buffer.
    auto& lines=park.boundary->outlines;
    bool connected=false;
    for(size_t i=0;i<vertices.size();++i){
        size_t j=(i+1)%vertices.size();
        auto a=vertices[i],b=vertices[j];
        if((a.x==b.x && (a.x<=0 || a.x>=extent)) || (a.y==b.y && (a.y<=0 || a.y>=extent))){
            connected=false;continue;
        }
        if(!connected)lines.push_back({line[i]});
        lines.back().push_back(line[j]);connected=true;
    }
    if(area<=park.score || area<=0 || hi==lo)return;
    double y=lo+(hi-lo)*.5;
    vector<double> intersections;
    for(size_t i=0;i<vertices.size();++i){
        auto a=vertices[i],b=vertices[(i+1)%vertices.size()];
        if((a.y>y)!=(b.y>y))intersections.push_back(a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y));
    }
    std::sort(intersections.begin(),intersections.end());
    double width=0;
    for(size_t i=1;i<intersections.size();i+=2)if(intersections[i]-intersections[i-1]>width){
        width=intersections[i]-intersections[i-1];
        std::tie(park.lat,park.lon)=position((intersections[i]+intersections[i-1])/2,y);
        park.score=area;
    }
}
using Index=std::map<uint64_t,Piece>;
void decode(string_view data,int x,int y,int n,const Config& c,Index& parks,size_t& budget){
    vector<string_view> keys,values,features;
    uint64_t extent=4096;
    if(!mvt::fields(data,[&](unsigned tag,uint64_t number,string_view part){
        if(tag==18 && features.size()<6000)features.push_back(part);
        if(tag==26 && keys.size()<256)keys.push_back(part);
        if(tag==34 && values.size()<64000){
            string_view value;
            mvt::fields(part,[&](unsigned k,uint64_t,string_view text){if(k==10)value=text;});
            values.push_back(value);
        }
        if(tag==40)extent=number;
    }) || !extent || extent>65536)return;
    const char* names[]={"name:en","name:ja","name:ko","name:zh","name:es","name:de","name:fr"};
    for(auto raw:features){
        if(!budget)return;
        uint64_t id=0,type=0;
        string_view tags,geom,kind,local,translated;
        if(!mvt::fields(raw,[&](unsigned tag,uint64_t v,string_view p){
            if(tag==8)id=v;
            if(tag==18)tags=p;
            if(tag==24)type=v;
            if(tag==34)geom=p;
        }) || !id || type!=3)continue;
        while(!tags.empty()){
            uint64_t key,idx;
            if(!mvt::varint(tags,key)||!mvt::varint(tags,idx)||key>=keys.size()||idx>=values.size())break;
            if(keys[key]=="class")kind=values[idx];
            if(keys[key]=="name")local=values[idx];
            if(keys[key]==names[size_t(c.language)])translated=values[idx];
        }
        auto label=translated.empty()?local:translated;
        if(label.empty() || label.size()>300)continue;
        auto name=fromBytes(label),category=fromBytes(kind.substr(0,64));
        auto match=fromBytes(local)+L" "+name+L" "+category;
        for(auto& ch:match)if(ch>=L'A' && ch<=L'Z')ch+=32;
        if(match.find(L"state park")!=wstring::npos)category=L"State park";
        else if(match.find(L"state historic park")!=wstring::npos)category=L"State historic park";
        else if(match.find(L"state recreation area")!=wstring::npos)category=L"State recreation area";
        else if(match.find(L"county park")!=wstring::npos)category=L"County park";
        else if(match.find(L"regional park")!=wstring::npos)category=L"Regional park";
        else if(match.find(L"provincial park")!=wstring::npos)category=L"Provincial park";
        else if(match.find(L"national park")!=wstring::npos || kind=="national_park")category=L"National park";
        else category=L"Park";
        if(parks.size()>=2048 && !parks.count(id))continue;
        auto& park=parks[id];park.name=name;park.kind=category;
        int px=0,py=0;vector<Vertex> line;
        while(!geom.empty() && budget){
            uint64_t code;
            if(!mvt::varint(geom,code))break;
            auto count=code>>3,op=code&7;
            if(op==7 && count==1){
                ring(park,line,int(extent),x,y,n,c.place);line.clear();continue;
            }
            if((op!=1 && op!=2) || !count || count>budget || count>geom.size()/2)break;
            if(op==1)line.clear();
            budget-=size_t(count);
            auto delta=[](uint64_t q){return q&1?-int(q/2)-1:int(q/2);};
            for(size_t i=0;i<count;++i){
                uint64_t dx,dy;
                if(!mvt::varint(geom,dx)||!mvt::varint(geom,dy)||dx>extent*6||dy>extent*6)return;
                px+=delta(dx);py+=delta(dy);
                if(std::abs(px)>int(extent)*2||std::abs(py)>int(extent)*2)return;
                line.push_back({px,py});
            }
        }
    }
}
// PRK1 stores small, independent park layers. Check geographic bounds
// before decoding any polygon vertices. No web task or API key is involved.
Instrument nearby(const Config& c,search::Atlas* catalog=nullptr){
    Instrument result;result.kind=Instrument::Map;
    if(!c.place.valid())return result;
#ifdef __APPLE__
    auto data=mac::resource(19);
#else
    auto module=GetModuleHandleW(nullptr);
    auto res=FindResourceW(module,MAKEINTRESOURCEW(19),RT_RCDATA);
    if(!res)return result;
    auto bytes=static_cast<const char*>(LockResource(LoadResource(module,res)));
    if(!bytes)return result;
    string_view data(bytes,SizeofResource(module,res));
#endif
    if(data.substr(0,4)!="PRK1")return result;
    data.remove_prefix(4);
    const double reach=c.browsingMap?std::max(175.,double(localNewsMiles(c))):175.;
    const double angle=reach/3958.76;
    const double lonSpan=std::asin(std::clamp(std::sin(angle)/std::max(.00001,std::cos(c.place.lat*deg)),0.,1.))/deg;
    const bool pole=std::abs(c.place.lat)+angle/deg>=90;
    struct Tile {string_view layer;int x,y,n;double distance;};
    vector<Tile> tiles;
    while(data.size()>=7){
        auto p=reinterpret_cast<const unsigned char*>(data.data());
        unsigned z=p[0],x=p[1],y=p[2];
        uint32_t length=0;std::memcpy(&length,p+3,4);
        if(z<5 || z>8 || x>=(1u<<z) || y>=(1u<<z) || length>data.size()-7)break;
        auto tile=data.substr(7,length);
        data.remove_prefix(7+length);
        int n=1<<z;
        if(catalog){
            // Decode at most one tile at a time. Keep the same ID as the
            // local renderer so clipped park pieces select the right pin.
            Index batch;size_t budget=100000;
            decode(tile,x,y,n,c,batch,budget);
            for(auto& [id,park]:batch)if(park.score>0){
                catalog->push_back({{park.name,park.lat,park.lon,park.kind},search::Park,
                                    search::fold(park.name),0,std::to_wstring(id)});
            }
            continue;
        }
        double lon=360.*(x+.5)/n-180.;
        if(!pole && std::abs(std::remainder(lon-c.place.lon,360.))>lonSpan+182./n)continue;
        auto latitude=[&](double a){return std::atan(std::sinh((1.-2.*a/n)*3.141592653589793))/deg;};
        if(latitude(y)+angle/deg<c.place.lat || latitude(y+1)-angle/deg>c.place.lat)continue;
        tiles.push_back({tile,int(x),int(y),n,distanceMiles(c.place.lat,c.place.lon,latitude(y+.5),lon)});
    }
    std::sort(tiles.begin(),tiles.end(),[](auto a,auto b){return a.distance<b.distance;});
    if(c.browsingMap && reach>300){
        const auto area=c.extraCapacity();
        MapArea::spread(tiles,[&](const Tile& t){
            double lat=std::atan(std::sinh((1.-2.*(t.y+.5)/t.n)*3.141592653589793))/deg;
            return area.polar(t.distance,bearingTo(c.place,lat,360.*(t.x+.5)/t.n-180.));
        });
    }
    Index parks;size_t budget=100000;
    for(auto& tile:tiles)decode(tile.layer,tile.x,tile.y,tile.n,c,parks,budget);
    for(auto& [id,park]:parks)if(park.score>0 && !park.boundary->outlines.empty()){
        Contact pt;pt.name=park.name;pt.subtitle=park.kind;pt.lat=park.lat;pt.lon=park.lon;
        pt.park=std::move(park.boundary);pt.incidentId=std::to_wstring(id);
        pt.fields.push_back({L"TYPE",park.kind,L""});
        pt.more(L"Map ID",std::to_wstring(id));
        result.nearby(c.place,std::move(pt),10,reach,c.extraCapacity());
    }
    return result;
}
} // namespace parkmap
