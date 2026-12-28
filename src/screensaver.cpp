#include "screensaver.hpp"
#include "map-details.hpp"
#include "instruments.hpp"
#include "phosphor.hpp"
#ifdef __APPLE__
#include "quartz.hpp"
#else
#include <objidl.h>
#include <gdiplus.h>
#endif
#include "aero.hpp"
#include "amp.hpp"
#include <cmath>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace hud {
using namespace Gdiplus;
namespace {
// Keep 3440 × 1440 and 4K at native resolution. Bound the work for larger
// displays and apply the same budget to the source atlas and final image.
constexpr int maxFramePixels=3840*2160;
// The flat Quasar grid fits between the clocks and a narrow strip of floor.
int wallRoom(int height,float cell,const Config& config){
    // Express available height in the same 320-unit coordinates as a panel.
    const float fraction=config.selectedSkin().quasar?.72f:.694f;
    return int(height*fraction*320/cell);
}

// The screen is one gently concave wall. Each reading is a crop of the
// normal HUD render, so it shares telemetry, localization and map caches.
struct Tile {int x,y,w,h;};
struct Row {
    vector<Tile> tiles;
    void add(Tile t){tiles.push_back(t);}
};

struct Wall {
    vector<Row> panels,bars;
    std::array<Row,2> left,right;
    float height=0;
};

Metric plotId(const Panel& p){
    if(p.focus!=Count)return p.focus;
    if(p.auxiliary!=Count)return p.auxiliary;
    return p.graph!=Count?p.graph:p.meter;
}

// Decide which narrow instruments have data before allocating regular
// columns. A register can stay on screen when its full panel rotates out.
void chooseBanks(SaverFrame& f,const Model& model,const Config& config){
    auto& contacts=f.bankContacts;
    auto& meters=f.bankMeters;
    contacts.clear();meters.clear();
    if(f.featured==Count || !config.selectedSkin().quasar)return;
    auto enabled=[&](Metric id){
        const auto& panels=model.layout.panels;
        return config.on(id) && (id==f.featured ||
            std::any_of(panels.begin(),panels.end(),[&](const Panel& p){return p.focus==id;}));
    };
    if(enabled(Aircraft) && !model.cardFlights().empty())contacts.push_back(Aircraft);
    if(enabled(Marine) && !model.cardShips().empty())contacts.push_back(Marine);
    if(enabled(Satellites) && !model.cardSatellites().empty())contacts.push_back(Satellites);
    for(auto& bar:model.layout.strips){
        Metric id=bar.graph!=Count?bar.graph:bar.meter;
        if(id<Count && id!=f.featured && config.on(id) && model.history[id].size()>=8 &&
           std::find(meters.begin(),meters.end(),id)==meters.end())meters.push_back(id);
    }
    if(!contacts.empty() || !meters.empty())f.wingColumns=std::min(1,f.wingColumns);
}

// The atlas is just a source of pixels. Every regular slot has the same
// footprint, even when its instrument has no sidebar or is the only one.
Wall packWall(const Layout& layout,const Grid& grid,const SaverFrame& frame){
    Wall wall;
    auto append=[](vector<Row>& rows,Tile tile,int columns){
        if(rows.empty() || int(rows.back().tiles.size())==columns)rows.emplace_back();
        rows.back().add(tile);
    };
    const int columns=frame.rowColumns();
    size_t placed=0;
    for(auto id:frame.sides){
        auto it=std::find_if(layout.panels.begin(),layout.panels.end(),[&](auto& p){return p.focus==id;});
        if(it==layout.panels.end())continue;
        int index=int(it-layout.panels.begin());
        int top=grid.bodyTop(index/grid.columns);
        Tile tile{index%grid.columns*grid.cell,grid.px(top),grid.cell,grid.px(top+176)-grid.px(top)};
        if(frame.featured!=Count && placed<size_t(4*frame.wingColumns)){
            auto& side=placed%2?wall.right:wall.left;
            side[placed/2%2].add(tile);
        }else append(wall.panels,tile,columns);
        ++placed;
    }
    for(int index:frame.stripSlots){
        int col=index%grid.columns,lane=index/grid.columns;
        int top=grid.px(grid.laneTop(lane,col));
        append(wall.bars,{col*grid.cell,top,grid.cell,grid.px(grid.laneBottom(lane,col))-top},columns);
    }
    const int rows=int(wall.panels.size())+(frame.featured==Count?0:2);
    wall.height=(176*rows+50*int(wall.bars.size()))*frame.panelWidth/320;
    return wall;
}

// Seven-segment LED strokes with beveled ends. No display font dependency.
void digit(Graphics& g,int number,float x,float y,float h,Brush& ink){
    constexpr unsigned masks[]{0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    auto mask=masks[number];
    const float a=h*.49f,b=h*.5f,t=h*.049f;
    auto segment=[&](int bit,float x0,float y0,bool vertical){
        if(!(mask&(1u<<bit)))return;
        float len=vertical?b:a,gap=t*.32f;
        PointF v[]={{gap,0},{gap+t,-t},{len-gap-t,-t},{len-gap,0},{len-gap-t,t},{gap+t,t}};
        for(auto& p:v){
            if(vertical)std::swap(p.X,p.Y);
            p.X+=x+x0;p.Y+=y+y0;
        }
        g.FillPolygon(&ink,v,6);
    };
    segment(0,0,0,false);segment(1,a,0,true);segment(2,a,b,true);
    segment(3,0,h,false);segment(4,0,b,true);segment(5,0,0,true);segment(6,0,b,false);
}
// Measure the whole alphabet once per face, independent of the current time.
// Equal digit advances keep proportional fonts steady across second changes.
struct ClockFace {
    GraphicsPath glyph[11];
    RectF bounds[11];
    float height=0,step=0,colon=0,centerY=0;
    bool load(const wstring& name){
        FontFamily family(name.c_str());
        if(family.GetLastStatus()!=Ok || !family.IsStyleAvailable(FontStyleRegular))return false;
        for(int i=0;i<11;++i){
            wchar_t ch=wchar_t(L'0'+i); // ':' follows '9'.
            auto& box=bounds[i];
            // Overlapping contours are solid in fonts such as Bahnschrift.
            glyph[i].SetFillMode(FillModeWinding);
            if(glyph[i].AddString(&ch,1,&family,FontStyleRegular,100.f,PointF(0,0),
                                  StringFormat::GenericTypographic())!=Ok ||
               glyph[i].GetBounds(&box)!=Ok || box.Width<=0 || box.Height<=0)return false;
            if(i<10){
                height=std::max(height,box.Height);
                step=std::max(step,box.Width);
                centerY+=(box.Y+box.Height*.5f)*.1f;
            }
        }
        step=step/height+.105f;
        colon=std::max(step*.48f,bounds[10].Width/height+.09f);
        return true;
    }
    void draw(Graphics& g,Brush& ink,const wstring& value,float x,float cy,float size){
        for(auto ch:value){
            if(ch<L'0'||ch>L':')continue;
            int i=ch-L'0';
            float advance=(i==10?colon:step)*size;
            const auto& box=bounds[i];
            auto state=g.Save();
            g.TranslateTransform(x+advance*.5f,cy);
            g.ScaleTransform(size/height,size/height);
            // Use a common baseline, even for round glyphs with overshoot.
            g.TranslateTransform(-box.X-box.Width*.5f,i==10?-box.Y-box.Height*.5f:-centerY);
            g.FillPath(&ink,&glyph[i]);
            g.Restore(state);
            x+=advance;
        }
    }
};

void clockRow(Graphics& g,int w,int h,Tick utc,bool empty,const Config& config){
    const auto& style=config.saverStyle();
    const bool amp=config.selectedSkin().amp;
    // Use the same system time-zone rules as the World clocks reader,
    // including DST. This also works with every reading switched off.
    Series cards;Config universal;universal.useUtc=true;
    clocks(cards,universal,utc);
    auto& cities=cards.at(WorldTime).points;
    auto time=universal.displayTime(utc);
    auto zulu=format(L"%02d:%02d:%02d",time.wHour,time.wMinute,time.wSecond);
    int pairs=w>=1350 && w>h?3:w>=820?2:1;
    if(w<510)pairs=0;
    float spacing=w*.91f/(2*pairs+1);
    float size=std::min(h*(empty?.054f:.030f),spacing*.16f);
    float y=h*(empty?.5f:.104f);
    auto load=[](std::optional<ClockFace>& face,const wstring& name)->ClockFace*{
        if(name==L"seven-segment")return nullptr;
        return face.emplace().load(name)?&*face:nullptr;
    };
    std::optional<ClockFace> cityFace,utcFace;
    auto city=load(cityFace,style.clock.font);
    auto center=style.utc.font==style.clock.font?city:load(utcFace,style.utc.font);
    FontFamily family(style.labels.font.c_str());
    const wchar_t* labelFont=family.GetLastStatus()==Ok && family.IsStyleAvailable(FontStyleRegular)?
        style.labels.font.c_str():L"Bahnschrift";
    StringFormat fmt;fmt.SetAlignment(StringAlignmentCenter);fmt.SetLineAlignment(StringAlignmentCenter);
    SolidBrush letters(Color(0xff000000u|style.labels.color));
    auto draw=[&](const wstring& label,const wstring& value,float cx,bool main){
        const auto& text=main?style.utc:style.clock;
        auto face=main?center:city;
        const float normal=size*(main?1.26f:.83f);
        const float labelRatio=main?.32f:.43f;
        const float room=amp?spacing*.84f:spacing*(main && pairs?1.15f:.92f);
        float length=face?0.f:-.23f;
        for(auto ch:value)length+=ch==L':'?(face?face->colon:.30f):(face?face->step:.72f);
        float height=std::min(normal*text.size,room/length);
        float em=std::min(normal*labelRatio*style.labels.size,room/(.79f*label.size()+.3f));
        // Bound the complete stack between the curved top edge and the first
        // lane. Increasing a label alone should not move the time if it fits.
        float gap=normal*(.44f-.5f*labelRatio);
        float fit=std::min(1.f,h*(empty?.86f:main?.121f:.082f)/(1.10f*height+gap+em));
        height*=fit;gap*=fit;em*=fit;
        float cy=empty?y:std::min(y,h*.126f-.55f*height);
        // The auxiliary dial uses the same local time as the digits. Reserve
        // space only when the selected typeface and city name both fit.
        if(config.selectedSkin().quasar && !main && value.size()>=5){
            float r=height*.82f;
            if(r>7 && std::max(length*height,em*label.size()*.79f)+r*3<room){
                cx+=r*1.25f;
                float dx=cx-std::max(length*height,em*label.size()*.79f)*.5f-r*1.53f,dy=cy-height*.32f;
                Pen edge(Color(97,125,143),.65f),minute(Color(88,201,232),1.1f),hour(Color(221,224,225),1.6f);
                Pen index(Color(255,68,0),1.35f);
                g.DrawEllipse(&edge,dx-r,dy-r,r*2,r*2);
                auto hand=[&](Pen& ink,float turn,float a,float b){
                    float x=r*std::sin(turn*6.2831853f),y=-r*std::cos(turn*6.2831853f);
                    g.DrawLine(&ink,dx+x*a,dy+y*a,dx+x*b,dy+y*b);
                };
                for(int i=0;i<12;i++)hand(edge,i/12.f,.82f,1);
                int hours=_wtoi(value.c_str()),minutes=_wtoi(value.c_str()+3);
                hand(hour,(hours+minutes/60.f)/12.f,0,.56f);
                hand(minute,minutes/60.f,0,.84f);
                hand(index,0,.78f,1.15f);
            }
        }
        float x=cx-length*height*.5f;
        SolidBrush ink(Color(0xff000000u|text.color));
        float baseline=cy-.55f*height-gap-em*.5f;
        if(face)face->draw(g,ink,value,x,cy,height);
        else if(amp)deck::lcd(g,value,cx-room/2,cy,room,height,Color(0xff000000u|text.color),1,false);
        else for(auto ch:value){
            if(ch==L':'){
                for(float pos:{.3f,.7f})g.FillEllipse(&ink,x+.012f*height,cy+(pos-.56f)*height,.116f*height,.116f*height);
                x+=.30f*height;
            }else if(ch>=L'0' && ch<=L'9'){
                digit(g,ch-L'0',x,cy-height*.5f,height,ink);x+=.72f*height;
            }
        }
        Font font(labelFont,em,FontStyleRegular,UnitPixel);
        for(size_t i=0;i<label.size();++i)
            g.DrawString(&label[i],1,&font,PointF(cx+(float(i)-(label.size()-1)*.5f)*em*.79f,baseline),&fmt,&letters);
    };
    draw(L"UTC",zulu,w*.5f,true);
    const wchar_t* west[]={L"São Paulo",L"New York",L"Los Angeles"};
    const wchar_t* east[]={L"London",L"Tokyo",L"Sydney"};
    for(int i=0;i<pairs;i++)for(int side:{-1,1}){
        auto name=side<0?west[i+(pairs<3)]:east[i];
        auto found=std::find_if(cities.begin(),cities.end(),[&](auto& item){return item.name==name;});
        if(found==cities.end())continue;
        wstring title=name;CharUpperBuffW(title.data(),DWORD(title.size()));
        float cx=w*.5f+side*spacing*(i+1.11f);
        draw(title,found->subtitle.substr(0,5),cx,false);
    }
}

struct WallEdges {float bottom,floor;};
WallEdges compose(SaverFrame& f,const Model& m,const Config& config,const Panel& feature,Tick utc){
    bool shuffle=config.shuffle;
    int w=f.width,h=f.height;
    auto& source=f.atlas;
    f.motion.clear();f.previous.clear();f.brightness=config.brightness;
    Bitmap texture(source.grid.width(),source.grid.height(),source.grid.width()*4,PixelFormat32bppPARGB,
                   reinterpret_cast<BYTE*>(source.pixels));
    Bitmap wall(w,h,w*4,PixelFormat32bppRGB,reinterpret_cast<BYTE*>(f.flat.data()));
    Graphics g(&wall);
    g.SetPageUnit(UnitPixel);g.Clear(Color(0xff000000u|config.saverStyle().background));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(config.theme()?TextRenderingHintAntiAlias:TextRenderingHintAntiAliasGridFit);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    bool quasar=config.selectedSkin().quasar;
    auto packed=packWall(m.layout,source.grid,f);
    if(config.selectedSkin().aero)aero::sky(g,float(w),float(h),Color(GetRValue(config.color),GetGValue(config.color),GetBValue(config.color)));
    clockRow(g,w,quasar && packed.height?int(.76f*h):h,utc,packed.height==0,config);
    if(!packed.height)return {float(h),float(h)};
    const float centeredTop=h*.513f-packed.height/2;
    const float floor=centeredTop+packed.height+.016f*h;
    // The UTC digits end at 12.5% of the screen. Keep a third of the
    // available clearance and limit the shift on sparse, short walls.
    const float lift=std::round(std::min(.092f*h,(centeredTop-.125f*h)*2/3));
    float top=quasar?centeredTop:centeredTop-lift;
    const float unit=f.panelWidth/320,step=176*unit;
    auto drawRow=[&](const Row& row,float left,float y,float height){
        for(auto& t:row.tiles){
            RectF dest(left,y,f.panelWidth,height);
            g.DrawImage(&texture,dest,REAL(t.x),REAL(t.y),REAL(t.w),REAL(t.h),UnitPixel);
            for(auto& track:source.motion.tracks){
                auto p=track.path.front();
                if(p.x<t.x || p.x>=t.x+t.w || p.y<t.y || p.y>=t.y+t.h)continue;
                float sx=dest.Width/t.w,sy=dest.Height/t.h;
                f.motion.tracks.push_back(track);
                f.motion.tracks.back().map(sx,sy,left-t.x*sx,y-t.y*sy);
            }
            left+=dest.Width;
        }
    };
    auto rowWidth=[&](const Row& row){return row.tiles.size()*f.panelWidth;};
    auto paint=[&](const Row& row,float height){
        drawRow(row,(w-rowWidth(row))*.5f,top,height);
        top+=height;
    };
    if(feature.focus!=Count){
        if(quasar){
            float span=320*unit;
            for(auto& row:packed.left)span=std::max(span,320*unit+rowWidth(row));
            for(auto& row:packed.right)span=std::max(span,320*unit+rowWidth(row));
            for(auto& row:packed.panels)span=std::max(span,rowWidth(row)*.5f);
            for(auto& row:packed.bars)span=std::max(span,rowWidth(row)*.5f);
            drawQuasarBanks(g,f,m,config,feature,w*.5f-span,top,packed.height,unit);
        }
        const float height=step*2;
        size_t rows=(packed.panels.size()+1)/2;
        for(size_t i=0;i<rows;i++)paint(packed.panels[i],step);
        for(const auto& row:packed.bars)paint(row,50*unit);
        float left=w*.5f-320*unit;
        auto flank=[&](const std::array<Row,2>& wing,bool right){
            int count=0;
            for(auto& row:wing)if(!row.tiles.empty())++count;
            float y=top+(height-count*step)*.5f;
            for(auto& row:wing)if(!row.tiles.empty()){
                drawRow(row,right?w-left:left-rowWidth(row),y,step);
                y+=step;
            }
        };
        flank(packed.left,false);flank(packed.right,true);
        auto saved=g.Save();
        g.TranslateTransform(left,top);
        g.ScaleTransform(unit,unit);
        g.SetClip(RectF(0,0,640,352),CombineModeIntersect);
        // The featured plot is already drawn in wall coordinates.
        auto first=source.motion.tracks.size();
        drawFeature(g,source,f.featureMap,m,config,feature);
        auto& tracks=source.motion.tracks;
        for(size_t i=first;i<tracks.size();++i)f.motion.tracks.push_back(std::move(tracks[i]));
        tracks.resize(first);
        g.Restore(saved);
        top+=height;
        for(size_t i=rows;i<packed.panels.size();i++)paint(packed.panels[i],step);
        f.bandSlot=0;f.lastStripAt=m.layout.stripAt;
        return {top,floor};
    }
    // Start a lone band below the clocks. Move it only on a strip shuffle,
    // never on a clock tick, and keep a row of panels at the foot of the wall.
    int bars=int(packed.bars.size()),rows=int(packed.panels.size());
    if(bars!=1 || rows<=1 || !shuffle || f.bandSlot>=rows)f.bandSlot=0;
    else if(!m.layout.held && f.lastStripAt && f.lastStripAt!=m.layout.stripAt){
        // The deadline already includes random jitter. Use it as a seed so
        // rendering never advances the widget's own shuffle sequence.
        std::minstd_rand placement(static_cast<unsigned>(m.layout.stripAt));
        int step=1+int(placement()%(rows-1));
        f.bandSlot=(f.bandSlot+step)%rows;
    }
    f.lastStripAt=m.layout.stripAt;
    // Distribute multiple bands across separate gaps before stacking any.
    int slots=bars<=rows?rows:rows+1;
    int next=0;
    for(int i=0;i<=rows;i++){
        while(next<bars && (bars==1?f.bandSlot:next*slots/bars)==i){
            auto& band=packed.bars[next++];
            paint(band,50*unit);
        }
        if(i<rows)paint(packed.panels[i],step);
    }
    return {top,floor};
}

// Quasar keeps straight axes. Sample the already dimmed frame in pairs so
// thin rules survive vertical compression without a second full-size bitmap.
void reflectQuasar(SaverFrame& frame,WallEdges edges,unsigned background){
    const int w=frame.width,h=frame.height;
    const int bottom=std::min(h,int(std::ceil(edges.bottom)));
    const int floor=std::max(bottom,int(std::round(edges.floor)));
    const int rows=std::min({h-floor,int(.115f*h),bottom/2});
    for(int y=0;y<rows;y++){
        const float fade=1-y/float(rows);
        const unsigned strength=unsigned(165*fade*(.42f+.58f*fade));
        auto* dst=frame.pixels.data()+size_t(floor+y)*w;
        const auto* src=frame.pixels.data()+size_t(bottom-2-2*y)*w;
        for(int x=0;x<w;x++){
            unsigned mirror=mixRgb(src[x],src[x+w],128);
            dst[x]=0xff000000u|mixRgb(background,mirror,strength);
        }
    }
}

// Downsample the light field before blurring. The same small texture
// supplies the diffuse glow and the softer, vertically compressed reflection.
void bloom(SaverFrame& f,unsigned background){
    int w=f.width/4,h=f.height/4;
    auto& a=f.blur;auto& b=f.soft;
    a.resize(size_t(w)*h);b.resize(a.size());
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        unsigned r=0,g=0,blue=0;
        for(int k=0;k<4;k++){
            auto p=f.flat.data()+(y*4+k)*f.width+x*4;
            for(int j=0;j<4;j++){auto c=p[j];r+=(c>>16)&255;g+=(c>>8)&255;blue+=c&255;}
        }
        a[y*w+x]=(r/16<<16)|(g/16<<8)|blue/16;
    }
    auto pass=[background](const uint32_t* input,uint32_t* out,int n,int stride){
        unsigned r=0,g=0,b=0;
        for(int i=-2;i<n;i++){
            if(i+2<n){auto c=input[(i+2)*stride];r+=c>>16;g+=(c>>8)&255;b+=c&255;}
            if(i>=3){auto c=input[(i-3)*stride];r-=c>>16;g-=(c>>8)&255;b-=c&255;}
            if(i<0)continue;
            // A constant backdrop must remain constant at the blur boundary.
            if(background && (i<2 || i+2>=n)){
                unsigned pad=unsigned(i<2?2-i:i+3-n);
                out[i*stride]=((r+pad*(background>>16))/5<<16) |
                    ((g+pad*((background>>8)&255))/5<<8) | (b+pad*(background&255))/5;
            }else out[i*stride]=(r/5<<16)|(g/5<<8)|b/5;
        }
    };
    for(int y=0;y<h;y++)pass(&a[y*w],&b[y*w],w,1);
    for(int x=0;x<w;x++)pass(&b[x],&a[x],h,w);
}
// Recover fine strokes softened by scaling the tiles and then bending the
// wall. Keep the original light field for the glow and floor scattering.
void sharpen(SaverFrame& f,unsigned background){
    int w=f.width,h=f.height;
    // Reuse a row of the bloom scratch buffer. It always holds at least w pixels.
    auto above=f.soft.data();
    std::copy_n(f.flat.data(),w,above);
    for(int y=1;y<h-1;y++){
        auto row=f.flat.data()+y*w;
        auto left=row[0];
        for(int x=1;x<w-1;x++){
            unsigned core=row[x],up=above[x],prev=left;
            above[x]=left=core;
            if((core&0xffffff)==background)continue;
            unsigned out=0;
            for(int shift:{0,8,16}){
                auto channel=[shift](unsigned p){return int((p>>shift)&255);};
                int v=channel(core);
                int edge=4*v-channel(prev)-channel(row[x+1])-channel(up)-channel(row[x+w]);
                out|=unsigned(std::clamp(v+edge/6,0,255))<<shift;
            }
            row[x]=out;
        }
    }
}
inline unsigned sample(const uint32_t* data,int stride,int x,int y){
    const auto p=data+(y>>8)*stride+(x>>8);
    return mixRgb(mixRgb(p[0],p[1],x&255),mixRgb(p[stride],p[stride+1],x&255),y&255);
}
void project(SaverFrame& f,int brightness,WallEdges edges,unsigned background,bool glass){
    int w=f.width,h=f.height;
    // Inverse projection of a shallow arc, tangent to the center display.
    // Precompute the angle, elevation scale and horizon once per column.
    struct Column {int x,dy,y;};
    vector<Column> columns(w);
    for(int x=0;x<w;x++){
        double u=2.*(x+.5)/w-1;
        auto& c=columns[x];
        c.x=std::clamp(int((.5+.5*u*(1+.045*(1-u*u)))*w*256-128),0,(w-1)*256-1);
        c.dy=int(65536/(1+.105*u*u));
        c.y=int((65536-c.dy)*h*.49);
    }
    // The gap is in wall space so it follows the curvature at both edges.
    const int bottom=int(edges.bottom*256);
    const int floorY=int(edges.floor*256);
    const unsigned light=unsigned(std::clamp(brightness,20,100)*2.56+.5);
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        auto& c=columns[x];
        int sy=std::min(c.y>>8,(h-1)*256-1);c.y+=c.dy;
        int sx=c.x;
        unsigned color=background;
        if(sy<floorY){
            unsigned core=sample(f.flat.data(),w,sx,sy);
            unsigned haze=sample(f.blur.data(),w/4,std::clamp((sx-384)/4,0,(w/4-1)*256-1),
                                 std::clamp((sy-384)/4,0,(h/4-1)*256-1));
            if(!background){
                for(int shift:{0,8,16}){
                    auto lit=((core>>shift)&255u)*282+((haze>>shift)&255u)*107;
                    color|=(std::min(255u,lit>>8)*light>>8)<<shift;
                }
            }else if(core!=background || haze!=background){
                // Glow comes from the readings. Do not amplify, dim or reflect
                // the solid backdrop itself. Dark lettering works on light skins.
                unsigned lit=0;
                for(int shift:{0,8,16}){
                    int base=(background>>shift)&255;
                    int halo=int((haze>>shift)&255)-base;
                    int v=int((core>>shift)&255)+halo*(glass?32:107)/256;
                    lit|=unsigned(std::clamp(v,0,255))<<shift;
                }
                color=mixRgb(background,lit,light);
            }
        }else{
            float depth=(sy-floorY)/(h*256*.135f);
            if(depth<1){
                int rx=int((sx-w*128)/(1+.13*depth)+w*128);
                int ry=bottom-int(h*256*.238f*depth);
                unsigned diffuse=sample(f.blur.data(),w/4,std::clamp((rx-384)/4,0,(w/4-1)*256-1),(ry-384)/4);
                unsigned detail=sample(f.flat.data(),w,rx,ry);
                // Keep the near edge bright and legible. Scatter the light
                // progressively and ease it into the backdrop toward the viewer.
                auto mirror=mixRgb(detail,diffuse,unsigned(77+145*depth));
                color=mixRgb(background,mirror,unsigned(light*.76f*(1-depth*depth)*(1-.68f*depth)));
            }
        }
        f.pixels[y*w+x]=color;
    }
}
}

// Select by metric, not slot. Normal shuffles can move a panel without
// resetting its turn in the center. Include plots waiting in the rotation.
Panel SaverFrame::chooseFeature(const Model& m,const Config& c,Tick utc){
    vector<Metric> pool;
    auto add=[&](Metric id){
        if(id==Count || !c.on(id) || std::find(pool.begin(),pool.end(),id)!=pool.end())return;
        if(extra(id)){
            auto it=m.instruments.find(id);
            if(it==m.instruments.end() || m.card(id).offline)return;
            const auto& v=m.card(id);
            switch(v.kind){
            case Instrument::Map:case Instrument::World:case Instrument::Solar:case Instrument::Lunar:break;
            case Instrument::Planetary:if(v.points.size()!=8)return;break;
            case Instrument::AirMap:if(!v.airField)return;break;
            case Instrument::StationTrack:if(!v.station)return;break;
            case Instrument::Jovian:if(!v.jovian)return;break;
            case Instrument::StarDome:if(!v.sky)return;break;
            case Instrument::Dish:if(v.links.empty())return;break;
            case Instrument::Precipitation:if(v.frames.empty())return;break;
            case Instrument::Mix:if(v.trace.size()!=6)return;break;
            case Instrument::Chart:case Instrument::Equalizer:if(v.trace.empty())return;break;
            default:return;
            }
        }else if(id!=Aircraft && id!=Marine && id!=Satellites && m.history[id].empty())return;
        pool.push_back(id);
    };
    for(auto& p:m.layout.panels)if(extra(p.focus)||p.focus==Aircraft||p.focus==Marine||p.focus==Satellites)add(p.focus);
    for(auto& b:m.layout.strips)add(plotId(b));
    for(auto id:m.sample.extraViews)add(id);
    if(pool.empty()){featured=Count;return {};}
    // Holding the layout pauses rotation. The shuffle switch only moves
    // slots, so a waiting reading can still take a turn in the center.
    auto nextFeature=[&]{
        if(sequence){
            std::minstd_rand order(m.layout.rotationSeed+sequence);
            std::shuffle(pool.begin(),pool.end(),order);
        }
        return *std::min_element(pool.begin(),pool.end(),[&](Metric a,Metric b){
            return lastShown[a]<lastShown[b];
        });
    };
    if(std::find(pool.begin(),pool.end(),featured)==pool.end() ||
       (!m.layout.held && utc>=changeAt)){
        featured=nextFeature();
        lastShown[featured]=++sequence;
        changeAt=utc+std::max(1,c.switchSeconds);
    }
    // Fetch a due reading before it becomes the center feature.
    if(!m.layout.held && utc+5>=changeAt)displayed.set(nextFeature());
    Panel panel;
    for(auto& p:m.layout.panels)if(p.focus==featured){panel=p;break;}
    if(panel.focus==Count){
        panel.focus=featured;
        m.readingDetails(panel,c,GetTickCount64());
        m.details(panel,c);
    }
    panel.flip=panel.compact=panel.innerLeft=panel.innerRight=false;
    panel.shift=0;
    panel.widePlot=m.spanPlot(panel,c);
    return panel;
}

void SaverFrame::chooseSides(const Layout& layout,const Config& c,Tick utc){
    vector<Metric> pool;
    Channels pinned;
    for(auto& p:layout.panels){
        if(p.focus==Count || p.focus==featured)continue;
        pool.push_back(p.focus);
        if(c.locks[p.focus] || std::any_of(p.side.begin(),p.side.end(),[&](Metric id){return c.locks[id];}))
            pinned.set(p.focus);
    }
    // Reserve whole slots at the chosen size. A strip never gets squeezed
    // between two rows, and a short last row never changes the scale.
    const int cols=rowColumns();
    const int centerRows=featured==Count?0:2;
    const int flanks=featured==Count?0:4*wingColumns;
    const int room=wallRoom(height,panelWidth,c);
    const int minimum=centerRows?352:pool.empty()?0:176;
    stripSlots.clear();
    for(size_t i=0;i<layout.strips.size();++i)
        if(featured==Count || plotId(layout.strips[i])!=featured)stripSlots.push_back(i);
    const int band=!stripSlots.empty() && room>=minimum+50?50:0;
    int rows=std::max(0,(room-band)/176-centerRows);
    int required=(std::max(0,int(pool.size())-flanks)+cols-1)/cols;
    rows=std::min(rows,required);
    const size_t capacity=flanks+rows*cols;
    // A second band earns its space only when every slot is populated.
    // Keep a single band on plain grids with only one row of instruments.
    const int bands=stripSlots.size()>=size_t(2*cols) && (centerRows || rows!=1)?2:1;
    const size_t strips=cols*std::clamp((room-176*(rows+centerRows))/50,0,bands);
    const Tick deadline=c.shuffle?layout.moveAt:layout.focusAt;
    const bool move=!layout.held && lastMoveAt && lastMoveAt!=deadline;
    lastMoveAt=deadline;
    if(strips && stripSlots.size()>strips){
        // Exchange at most two bars per turn, even with section shuffle off.
        // Counter-rotate the visible row so the other bars stay in their slots.
        if(!layout.held && utc>=nextStripChange){
            if(nextStripChange)stripStart+=std::min({size_t(2),strips,stripSlots.size()-strips});
            nextStripChange=utc+std::max(1,c.switchSeconds);
        }
        std::rotate(stripSlots.begin(),stripSlots.begin()+stripStart%stripSlots.size(),stripSlots.end());
        stripSlots.resize(strips);
        std::rotate(stripSlots.rbegin(),stripSlots.rbegin()+stripStart%strips,stripSlots.rend());
    }else{
        if(!strips)stripSlots.clear();
        stripStart=nextStripChange=0;
    }
    if(!capacity){sides.clear();return;}
    if(pool.size()<=capacity){sides=std::move(pool);return;}
    auto contains=[](const vector<Metric>& v,Metric id){
        return std::find(v.begin(),v.end(),id)!=v.end();
    };
    // Preserve the unaffected slots, even when the center changes to a
    // graph from a strip or to a reading previously outside the grid.
    std::stable_partition(pool.begin(),pool.end(),[&](Metric id){return pinned[id];});
    for(auto& id:sides)if(!contains(pool,id))id=Count;
    sides.resize(capacity,Count);
    auto freeSlot=[&](){
        return std::find(sides.begin(),sides.end(),Count);
    };
    for(auto id:pool)if(!contains(sides,id)){
        auto slot=freeSlot();
        if(slot==sides.end()){
            if(!pinned[id])break;
            slot=std::find_if(sides.begin(),sides.end(),[&](Metric x){return !pinned[x];});
        }
        if(slot!=sides.end())*slot=id;
    }
    if(!move || pinned.count()>=capacity)return;
    vector<Metric> waiting;
    for(auto id:pool)if(!contains(sides,id))waiting.push_back(id);
    size_t index=sideTurn%capacity;
    while(pinned[sides[index]])index=(index+1)%capacity;
    sides[index]=waiting[sideTurn%waiting.size()];
    ++sideTurn;
}

Grid SaverFrame::gridFor(int width,int height){
    float aspect=float(width)/std::max(height,1);
    int cols=std::clamp(int(std::round(5*std::sqrt(width/1920.))),2,maxGrid);
    int rows=std::clamp(int(std::round(cols*.99f/std::max(.2f,aspect))),2,maxGrid);
    const float boundedWidth=std::min(float(width),std::sqrt(maxFramePixels*aspect));
    return {std::clamp(int(boundedWidth*1.25f/cols),360,640),cols,rows};
}
bool SaverFrame::render(Model& model,const Config& config,int w,int h,Tick utc,Tick now){
    if(w<64 || h<64)return false;
    double scale=std::min(1.,std::sqrt(maxFramePixels/(double(w)*h)));
    width=widget?w:int(w*scale)&~3;height=widget?h:int(h*scale)&~3;
    survey.widget=widget;
    if(survey.windowed){
        if(scale==1){width=w;height=h;}
        survey.resize(width,height,0);
        survey.collect(model,config,utc,now);
        survey.paint(pixels,now,&picks);
        mapType=survey.featured;
        return true;
    }
    if(width<64 || height<64)return false;
    // On displays above 4K the bounded render buffer is stretched once
    // at presentation. Compensate here to keep the requested physical size.
    panelWidth=MulDiv(320,config.scale,100)*float(width)/w;
    // A double-width center plus at most two columns on either side.
    columns=std::clamp(int(width/panelWidth),1,6);
    wingColumns=std::max(0,(columns-2)/2);
    auto& layout=model.layout;
    // The saver owns its layout. Remove desktop offsets while extracting the tiles.
    layout.grid.stacks={};
    for(auto& p:layout.panels){
        p.shift=0;p.compact=p.innerLeft=p.innerRight=false;
    }
    // Strips are re-ordered into new rows independently of their desktop
    // columns. Give every extracted strip equal gutters at both ends.
    if(!widget && config.theme())for(auto& bar:layout.strips)bar.innerLeft=bar.innerRight=false;
    mapType=Count;displayed.reset();
    auto markBar=[&](const Panel& bar){
        if(bar.network)displayed.set(Adapter);
        if(bar.auxiliary!=Count)displayed.set(bar.auxiliary);
    };
    if(config.fullMap){
        motion.clear();previous.clear();featured=Count;brightness=config.brightness;
        // A snapshot can still have strips from the previous selection.
        // Filter before allocating the row, including each graph's source.
        vector<Panel> allowed;
        for(const auto& bar:layout.strips){
            bool enabled=bar.launch?config.launches:bar.music?config.nowPlaying:
                bar.cooling?(config.on(Temperatures)||config.on(Fans)):
                bar.network?config.on(Adapter):bar.timeBar?config.timeEnabled():
                bar.auxiliary!=Count?config.readingOn(bar.auxiliary):
                bar.graph!=Count?config.graph && config.on(bar.graph):
                bar.meter!=Count && config.meter && config.on(bar.meter);
            if(enabled)allowed.push_back(bar);
        }
        const int cell=widget?std::clamp(layout.grid.cell>0?layout.grid.cell:width,1,width):int(std::round(panelWidth));
        survey.resize(width,height,int(allowed.size()),cell,layout.grid.rows>1);
        survey.collect(model,config,utc,now);
        {
            Bitmap header(width,survey.top,width*4,widget?PixelFormat32bppPARGB:PixelFormat32bppRGB,
                          reinterpret_cast<BYTE*>(survey.header.data()));
            Graphics g(&header);g.Clear(widget?Color(0,0,0,0):Color(0xff000000u|config.saverStyle().background));
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            if(!widget){
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                if(config.selectedSkin().aero)aero::sky(g,float(width),height*.76f,Color(GetRValue(config.color),GetGValue(config.color),GetBValue(config.color)));
                clockRow(g,width,int(height*.78f),utc,false,config);
            }
            if(survey.bars){
                // Render just one lane. Page through any excess strips without
                // moving the map or changing the regular desktop layout.
                auto& bars=allowed;
                const int sourceCell=widget?cell:std::clamp(int(std::ceil(survey.stripHeight*6.4f)),240,640);
                Grid grid{sourceCell,survey.bars,widget && layout.grid.rows==1?1:2};
                grid.usedRows=0;grid.usedBars=survey.bars;
                if(!atlas.resize(grid))return false;
                size_t start=layout.held?mapBarStart%bars.size():0;
                if(bars.size()>size_t(survey.bars))layout.mixWaiting(bars,survey.bars);
                if(bars.size()>size_t(survey.bars) && !layout.held){
                    const int interval=std::max(8,config.switchSeconds);
                    start=(utc/interval*survey.bars)%bars.size();
                    if(utc%interval+5>=Tick(interval))for(int i=0;i<survey.bars;++i)
                        markBar(bars[(start+survey.bars+i)%bars.size()]);
                }
                mapBarStart=start;
                std::rotate(bars.begin(),bars.begin()+start,bars.end());
                bars.resize(survey.bars);
                for(auto& bar:bars)markBar(bar);
                Channels none;
                layout.strips.swap(bars);
                atlas.render(model,config,nullptr,widget,&none,Count,true);
                layout.strips.swap(bars);
                if(widget){
                    // Exact premultiplied pixels, no second scaling or filtering.
                    for(int y=0;y<survey.top;++y)
                        std::copy_n(atlas.pixels+y*grid.width(),grid.width(),survey.header.data()+y*width);
                }else{
                    Bitmap texture(grid.width(),grid.height(),grid.width()*4,PixelFormat32bppPARGB,
                                   reinterpret_cast<BYTE*>(atlas.pixels));
                    float w=survey.bars*6.4f*survey.stripHeight;
                    g.SetInterpolationMode(InterpolationModeHighQualityBilinear);
                    g.DrawImage(&texture,RectF((width-w)/2,height*.114f,w,survey.stripHeight),
                                0.f,float(grid.px(atlas.grid.laneTop(0))),float(grid.width()),float(grid.px(50)),UnitPixel);
                }
            }
        }
        survey.paint(pixels,now);
        mapType=survey.featured;
        return true;
    }
    if(!atlas.resize(layout.grid))return false;
    const int room=wallRoom(height,panelWidth,config);
    // A two-by-two feature is optional. On a narrow display give the
    // other readings their own turn if no regular panel fits beside it.
    const bool needsPage=(!wingColumns && room<3*176 && layout.panels.size()>1) ||
                         (room<2*176+50 && !layout.strips.empty());
    if(!layout.held)regularPage=needsPage && (utc/std::max(1,config.switchSeconds))%2;
    Panel feature;
    if(columns>=2 && room>=352 && !regularPage)feature=chooseFeature(model,config,utc);
    else featured=Count;
    chooseBanks(*this,model,config);
    chooseSides(layout,config,utc);
    if(featured!=Count)displayed.set(featured);
    for(auto id:sides)displayed.set(id);
    for(auto i:stripSlots)markBar(layout.strips[i]);
    // Leave the center out of the small tile atlas. Avoid rendering hidden
    // panels or preparing their map caches until they actually rotate in.
    Channels visible;
    for(auto id:sides)visible.set(id);
    atlas.render(model,config,nullptr,false,&visible,featured);
    flat.resize(size_t(width)*height);pixels.resize(flat.size());
    auto edges=compose(*this,model,config,feature,utc);
    const auto bg=config.saverStyle().background;
    if(config.selectedSkin().terminal && edges.bottom<height){
        // The clocks have their own skin colors. Tint the assembled instruments
        // once, including the large feature drawn directly onto the wall.
        size_t start=size_t(height/8)*width;
        phosphor(flat.data()+start,flat.size()-start,config.color,bg);
    }
    if(config.selectedSkin().quasar){
        // Keep straight plot axes and the sampled charcoal background. The
        // motion layer should draw its sweeps in flat coordinates as well.
        unsigned light=unsigned(std::clamp(config.brightness,20,100)*2.56+.5);
        for(size_t i=0;i<flat.size();++i)pixels[i]=0xff000000u|mixRgb(bg,flat[i],light);
        reflectQuasar(*this,edges,bg);
        brightness=-1;
        return true;
    }
    bloom(*this,bg);
    sharpen(*this,bg);
    project(*this,config.brightness,edges,bg,config.selectedSkin().aero);
    return true;
}

#ifndef __APPLE__
namespace {
constexpr UINT frameReadyMsg=WM_APP+29;
constexpr UINT_PTR motionTimer=1;
constexpr UINT motionInterval=40;

// Pace completed frames, including ones that also refresh the data. This
// timer belongs to the renderer and never changes the system timer period.
struct FrameTimer {
    using Clock=std::chrono::steady_clock;
    HANDLE handle=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                         TIMER_MODIFY_STATE|SYNCHRONIZE);
    ~FrameTimer(){if(handle)CloseHandle(handle);}
    void waitUntil(Clock::time_point due){
        using namespace std::chrono;
        auto ns=duration_cast<nanoseconds>(due-Clock::now()).count();
        if(ns<=0)return;
        LARGE_INTEGER delay;
        delay.QuadPart=-std::max<long long>(1,ns/100);
        if(handle && SetWaitableTimer(handle,&delay,0,nullptr,nullptr,FALSE)){
            WaitForSingleObject(handle,100);
        }else std::this_thread::sleep_until(due);
    }
};

Tick motionTime(){
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
}

// One renderer per open saver. Keep at most one waiting snapshot and one
// completed image, so delayed frames never accumulate behind a slow map.
class SaverRenderer {
    struct Request {
        Model model;
        Config config;
        int w,h;
        bool live;
        Tick utc;
        ManualMap manual;
    };
    HWND target;
    bool widget,windowed;
    std::mutex mutex;
    std::condition_variable wake;
    std::unique_ptr<Request> pending;
    SaverImage slot;
    // A wall transition only runs when the readings change. Live numbers,
    // moving objects and the animated full map keep their normal cadence.
    bool allowFade=false;
    Metric nextFeature=Count,shownFeature=Count;
    vector<uint32_t> previousWall;
    int fadeSteps=0;
    bool stopping=false,complete=false;
    std::thread worker;

    void run(){
        // Create and release the atlas DC on this same long-lived thread.
        SaverFrame frame;frame.widget=widget&&!windowed;frame.survey.windowed=windowed;
        MapDetails details;
        bool mapAnimating=false;
        ReadingSet displayed;
        FrameTimer timer;
        auto due=FrameTimer::Clock::now();
        for(;;){
            std::unique_lock<std::mutex> lock(mutex);
            wake.wait(lock,[&]{return stopping || (!complete && (mapAnimating || pending));});
            if(stopping)return;
            auto request=std::move(pending);
            auto& output=static_cast<SaverImage&>(frame);
            output=std::move(slot);
            lock.unlock();
            auto start=FrameTimer::Clock::now();
            if(!mapAnimating || start>due+std::chrono::milliseconds(8))due=start;
            Tick now=motionTime();
            bool ok=true;
            const bool wallFade=!widget && request && request->live && request->config.animate && !request->config.fullMap;
            if(request){
                frame.atlas.motion.live=request->live;
                if(windowed)frame.survey.manual=std::move(request->manual);
                ok=frame.render(request->model,request->config,request->w,request->h,request->utc,now);
                displayed=output.displayed;
                mapAnimating=request->config.fullMap && frame.survey.animating();
            }else{
                // Camera movement and layer fades use the most recent snapshot.
                output.width=frame.survey.width;output.height=frame.survey.height;
                output.motion.clear();output.previous.clear();
                frame.survey.paint(output.pixels,now,windowed?&output.picks:nullptr);
                output.mapType=frame.survey.featured;output.displayed=displayed;
                mapAnimating=frame.survey.animating();
            }
            // A zoom can cross several tile levels. Only request the stopped
            // camera, and let the existing frame loop present the result.
            auto& view=frame.survey;
            if(ok && frame.widget && view.config.fullMap && !view.moving &&
               !FullMapView::isScene(view.featured) && view.radius>0){
                view.manual.miles=view.radius;
                details.update(nullptr,view.manual,view.config,{0,0,view.mapWidth,view.mapHeight});
            }
            request.reset();
            if(ok && mapAnimating){
                // Enter a zoom at its own cadence, even from a slow orbit.
                due+=std::chrono::microseconds(frame.survey.frameInterval());
                timer.waitUntil(due);
            }
            lock.lock();
            if(stopping)return;
            if(ok){
                allowFade=wallFade;
                nextFeature=frame.featured;
                slot=std::move(output);complete=true;
            }
            if(!PostMessageW(target,widget?widgetMapReady:frameReadyMsg,ok,0) || !ok)return;
        }
    }
public:
    explicit SaverRenderer(HWND window,bool desktop=false,bool standalone=false):target(window),widget(desktop),windowed(standalone),worker([this]{
        try{run();}
        catch(const std::exception&){
            std::lock_guard<std::mutex> lock(mutex);
            if(!stopping)PostMessageW(target,widget?widgetMapReady:frameReadyMsg,FALSE,0);
        }
    }){}
    void cancel(){
        std::lock_guard<std::mutex> lock(mutex);
        stopping=true;
        wake.notify_one();
    }
    ~SaverRenderer(){
        cancel();
        worker.join();
    }
    void submit(const Model& m,const Config& c,const RECT& r,bool live,const ManualMap& manual={}){
        auto next=std::make_unique<Request>(Request{m,c,r.right-r.left,r.bottom-r.top,live,utcSeconds(),manual});
        // These otherwise shared objects can be updated in place by a feed.
        for(auto& item:next->model.instruments){
            auto& data=item.second;
            if(data.jovian)data.jovian=std::make_shared<JovianView>(*data.jovian);
            if(data.station)data.station=std::make_shared<StationView>(*data.station);
            if(data.sky)data.sky=std::make_shared<StarView>(*data.sky);
        }
        std::lock_guard<std::mutex> lock(mutex);
        pending.swap(next);
        wake.notify_one();
    }
    // Only the window thread touches the transition buffer.
    bool fading() const {return fadeSteps>0;}
    void advanceFade(const SaverImage& image){
        if(--fadeSteps==0){previousWall.clear();return;}
        const unsigned weight=256/(1+fadeSteps);
        for(size_t i=0;i<previousWall.size();++i)
            previousWall[i]=mixRgb(previousWall[i],image.pixels[i],weight);
    }
    void presentWall(SaverImage& image,HDC dc,const RECT& display){
        if(fading())previousWall.swap(image.pixels);
        image.present(dc,display,motionTime());
        if(fading())previousWall.swap(image.pixels);
    }
    bool take(SaverImage& image){
        std::lock_guard<std::mutex> lock(mutex);
        if(!complete)return false;
        if(allowFade && image.width==slot.width && image.height==slot.height &&
           image.pixels.size()==slot.pixels.size() && !image.pixels.empty() &&
           (image.displayed!=slot.displayed || shownFeature!=nextFeature)){
            previousWall.swap(image.pixels);
            fadeSteps=5;
        }
        shownFeature=nextFeature;
        // Return the old front buffer for reuse on the next request.
        std::swap(slot,image);
        complete=false;
        wake.notify_one();
        return true;
    }
};

WidgetMap::WidgetMap()=default;
WidgetMap::~WidgetMap()=default;
void WidgetMap::configure(const Config& c){
    // Full size map owns the desktop until toggled off. A shuffle, a
    // reading preview or a temporarily empty feed must not reset its tour.
    if(c.fullMap)showing=true;
    else if(showing)reset();
}
void WidgetMap::reset(){
    showing=false;
    renderer.reset();
    image={};
}
bool WidgetMap::submit(HWND host,const Model& model,const Config& config,const Grid& grid){
    try{
        if(!renderer)renderer=std::make_unique<SaverRenderer>(host,true);
        renderer->submit(model,config,RECT{0,0,grid.width(),grid.height()},false);
        return true;
    }catch(const std::exception&){reset();return false;}
}
bool WidgetMap::submitWindow(HWND target,const Model& model,const Config& config,const RECT& area,const ManualMap& manual){
    try{
        if(!renderer)renderer=std::make_unique<SaverRenderer>(target,true,true);
        renderer->submit(model,config,area,false,manual);
        return true;
    }catch(const std::exception&){reset();return false;}
}
bool WidgetMap::take(){return renderer && renderer->take(image);}

ScreenSaver::ScreenSaver()=default;
ScreenSaver::~ScreenSaver()=default;

bool ScreenSaver::open(HWND host,const RECT& work,Model& model,bool hidden,const SaverStyle& style){
    if(window)return false;
    MONITORINFO monitor{sizeof(MONITORINFO),{},{},0};
    if(!GetMonitorInfoW(MonitorFromRect(&work,MONITOR_DEFAULTTOPRIMARY),&monitor))return false;
    WNDCLASSW wc{};
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"NORAD@home.Screensaver";wc.lpfnWndProc=proc;
    if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    owner=host;wasHidden=hidden;leaving=false;background=style.backdrop();
    GetCursorPos(&mouse);
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    display=monitor.rcMonitor;
    OffsetRect(&display,-x,-y);
    window=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,wc.lpszClassName,L"NORAD@home",
        WS_POPUP,x,y,GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN),
        nullptr,nullptr,wc.hInstance,this);
    if(!window)return false;
    ready=ticking=false;
    desktop=std::move(model.layout);
    model.layout=Layout{};
    model.layout.grid=SaverFrame::gridFor(display.right-display.left,display.bottom-display.top);
    model.layout.held=desktop.held;
    model.layout.focus=desktop.focus;
    ShowWindow(window,SW_SHOW);
    SetForegroundWindow(window);SetCursor(nullptr);
    InvalidateRect(window,nullptr,FALSE);
    return true;
}
void ScreenSaver::close(Model& model){
    if(!window)return;
    leaving=true;
    KillTimer(window,motionTimer);
    if(renderer)renderer->cancel();
    DestroyWindow(window);window=nullptr;
    renderer.reset();
    image={};ready=ticking=false;
    model.layout=std::move(desktop);
    SetCursor(LoadCursorW(nullptr,IDC_ARROW));
}
void SaverImage::animate(HDC dc,const RECT& display,Tick now){
    if(motion.tracks.empty())return;
    motion.paint(pixels.data(),width,height,now,brightness);
    // Update just the tiny previous and current footprints, including the
    // erased end of a wrapping sweep. Never upload another full wall here.
    BITMAPINFO bi{};
    auto& header=bi.bmiHeader;
    header.biSize=sizeof(header);header.biPlanes=1;header.biBitCount=32;
    auto blit=[&](RECT r){
        int w=r.right-r.left,h=r.bottom-r.top;
        patch.resize(size_t(w)*h);
        for(int i=0;i<h;++i)std::copy_n(pixels.data()+(i+r.top)*width+r.left,w,patch.data()+i*w);
        header.biWidth=w;header.biHeight=-h;
        int dw=display.right-display.left,dh=display.bottom-display.top;
        int x=MulDiv(r.left,dw,width),y=MulDiv(r.top,dh,height);
        StretchDIBits(dc,display.left+x,display.top+y,MulDiv(r.right,dw,width)-x,MulDiv(r.bottom,dh,height)-y,
                      0,0,w,h,patch.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
    };
    auto& current=motion.regions;
    for(size_t i=0;i<std::max(previous.size(),current.size());++i){
        if(i>=current.size()){blit(previous[i]);continue;}
        RECT r=current[i],overlap{};
        if(i<previous.size()){
            if(IntersectRect(&overlap,&previous[i],&r))UnionRect(&r,&previous[i],&current[i]);
            else blit(previous[i]);
        }
        blit(r);
    }
    motion.restore(pixels.data(),width);
    previous.swap(current);
}
void SaverImage::present(HDC dc,const RECT& r,Tick now){
    // Composite before the single full blit. Even on a swap there is no
    // intermediate frame with the animated marks missing.
    bool moving=!motion.tracks.empty();
    if(moving)motion.paint(pixels.data(),width,height,now,brightness);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=width;
    bi.bmiHeader.biHeight=-height;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
    if(width==r.right-r.left && height==r.bottom-r.top){
        SetDIBitsToDevice(dc,r.left,r.top,width,height,0,0,0,height,pixels.data(),&bi,DIB_RGB_COLORS);
    }else{
        SetStretchBltMode(dc,HALFTONE);
        SetBrushOrgEx(dc,0,0,nullptr);
        StretchDIBits(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,0,0,width,height,
                      pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
    }
    if(moving){
        motion.restore(pixels.data(),width);
        previous.swap(motion.regions);
    }
}

void ScreenSaver::update(const Model& model,const Config& settings){
    if(!window || leaving)return;
    auto fill=settings.saverStyle().backdrop();
    if(fill!=background){background=fill;InvalidateRect(window,nullptr,FALSE);}
    try{
        if(!renderer)renderer=std::make_unique<SaverRenderer>(window);
        renderer->submit(model,settings,display,liveMotion);
    }catch(const std::exception&){
        leaving=true;
        PostMessageW(owner,exitSaverMsg,0,0);
    }
}

void ScreenSaver::presentNext(){
    ready=false;
    if(!renderer || !renderer->take(image))return;
    if(!renderer->fading() && image.motion.tracks.empty()){
        if(ticking)KillTimer(window,motionTimer);
        ticking=false;
    }else if(!ticking){
        ticking=SetTimer(window,motionTimer,motionInterval,nullptr)!=0;
        if(!ticking)while(renderer->fading())renderer->advanceFade(image);
    }
    InvalidateRect(window,&display,FALSE);
    UpdateWindow(window);
}
LRESULT CALLBACK ScreenSaver::proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCCREATE)SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* s=reinterpret_cast<ScreenSaver*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(!s)return DefWindowProcW(w,msg,wp,lp);
    switch(msg){
    case WM_SETCURSOR:SetCursor(nullptr);return TRUE;
    case WM_ERASEBKGND:return 1;
    case frameReadyMsg:
        if(s->leaving || !s->renderer)return 0;
        if(!wp)break;
        // Already moving? Adopt the finished background on the next tick
        // without resetting the timer or inserting an extra short frame.
        if(s->ticking)s->ready=true;
        else s->presentNext();
        return 0;
    case WM_TIMER:
        if(wp==motionTimer && s->ticking && !s->leaving){
            if(s->renderer && s->renderer->fading()){
                s->renderer->advanceFade(s->image);
                InvalidateRect(w,&s->display,FALSE);
                if(!s->renderer->fading() && !s->ready && s->image.motion.tracks.empty()){
                    KillTimer(w,motionTimer);s->ticking=false;
                }
            }else if(s->ready)s->presentNext();
            else if(HDC dc=GetDC(w)){
                s->image.animate(dc,s->display,motionTime());
                ReleaseDC(w,dc);
            }
        }
        return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);
        if(!s->image.pixels.empty()){
            auto& r=s->display;
            if(s->renderer)s->renderer->presentWall(s->image,dc,r);
            else s->image.present(dc,r,motionTime());
            ExcludeClipRect(dc,r.left,r.top,r.right,r.bottom);
        }
        SetDCBrushColor(dc,s->background);
        FillRect(dc,&ps.rcPaint,HBRUSH(GetStockObject(DC_BRUSH)));
        EndPaint(w,&ps);return 0;
    }
    case WM_MOUSEMOVE:{
        // Opening a popup produces a synthetic mouse move at the menu position.
        POINT p{SHORT(LOWORD(lp)),SHORT(HIWORD(lp))};ClientToScreen(w,&p);
        if(p.x==s->mouse.x && p.y==s->mouse.y)return 0;
        break;
    }
    case WM_ACTIVATE:
        // Let Windows assign keyboard focus so Esc works immediately.
        if(LOWORD(wp)!=WA_INACTIVE)return DefWindowProcW(w,msg,wp,lp);
        break;
    case WM_KEYDOWN:case WM_SYSKEYDOWN:case WM_CLOSE:case WM_MOUSEWHEEL:case WM_MOUSEHWHEEL:
    case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:case WM_MBUTTONDOWN:case WM_XBUTTONDOWN:
    case WM_DISPLAYCHANGE:break;
    default:return DefWindowProcW(w,msg,wp,lp);
    }
    if(!s->leaving){s->leaving=true;PostMessageW(s->owner,exitSaverMsg,0,0);}
    return 0;
}
#endif
} // namespace hud
