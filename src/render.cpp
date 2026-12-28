#include "instruments.hpp"
#include "reading-sources.hpp"
#include "screensaver.hpp"
#include "phosphor.hpp"
#ifdef __APPLE__
#include "quartz.hpp"
#else
#include <objidl.h>
#include <type_traits>
#include <gdiplus.h>
#endif
#include "map-symbols.hpp"
#include "counter.hpp"
#include "aero.hpp"
#include "amp.hpp"
#include "scope.hpp"
#include "quasar.hpp"

namespace hud {
using namespace Gdiplus;
RECT ReadingLink::footer() const{
    RECT r=bounds;
    // About one line of text plus padding, including on compact strips.
    r.top=std::max(r.top,r.bottom-std::clamp<LONG>((r.bottom-r.top)/7,20,36));
    return r;
}
#ifndef __APPLE__
void ReadingLink::drawFooter(HDC dc,RECT area,bool hot) const{
    int saved=SaveDC(dc);
    int h=area.bottom-area.top,pad=std::max(4,h/3);
    auto fg=hot?RGB(22,22,22):RGB(249,249,249);
    SetDCBrushColor(dc,hot?RGB(248,248,248):RGB(34,34,34));
    FillRect(dc,&area,HBRUSH(GetStockObject(DC_BRUSH)));
    FrameRect(dc,&area,HBRUSH(GetStockObject(WHITE_BRUSH)));
    auto face=CreateFontW(-int(h*.52f),0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    SelectObject(dc,face);
    SetTextColor(dc,fg);SetBkMode(dc,TRANSPARENT);
    RECT name{area.left+pad,area.top,area.right-h,area.bottom};
    // Keep the destination readable on narrow cards.
    auto text=source.title.c_str();
    SIZE extent{};
    auto separator=source.title.rfind(L" · ");
    if(separator!=wstring::npos && GetTextExtentPoint32W(dc,text,int(source.title.size()),&extent)
       && extent.cx>name.right-name.left)text+=separator+3;
    DrawTextW(dc,text,-1,&name,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    // Use a drawn external-link arrow so it works with every skin and locale.
    int x=area.right-pad-2,y=area.top+pad,span=h-2*pad;
    SelectObject(dc,GetStockObject(DC_PEN));SetDCPenColor(dc,fg);
    MoveToEx(dc,x-span,y+span,nullptr);LineTo(dc,x,y);
    MoveToEx(dc,x-span+1,y,nullptr);LineTo(dc,x,y);LineTo(dc,x,y+span);
    RestoreDC(dc,saved);
    DeleteObject(face);
}
#endif
const ReadingLink* Surface::linkAt(POINT p) const{
    for(const auto& link:readingLinks)if(PtInRect(&link.bounds,p))return &link;
    return nullptr;
}

void MotionLayer::Track::map(float sx,float sy,float dx,float dy){
    auto move=[&](Point& p){p.x=p.x*sx+dx;p.y=p.y*sy+dy;};
    for(auto& p:path)move(p);
    move(pivot);travel.x*=sx;travel.y*=sy;stroke*=sy;
}

namespace {
// Invert the wall sampler for the handful of animated vertices. Static
// maps, labels, bloom and floor reflections remain in the cached frame.
PointF onWall(float x,float y,int width,int height){
    float target=(2*x+1)/width-1,u=target;
    for(int i=0;i<3;++i)u=target/(1+.045f*(1-u*u));
    return {(.5f+.5f*u)*width-.5f,y+(y-height*.49f)*.105f*u*u};
}
// GDI+ can serialize even unrelated draws while the background thread
// scales a tile. Rasterize the small projected accents directly against the
// opaque wall. Edge distance gives fractional-pixel coverage at any angle.
void wallAccent(uint32_t* pixels,int stride,const RECT& bounds,const PointF* path,
                int count,float stroke,Color color){
    struct Edge {float x,y,dx,dy,inverse;};
    Edge edges[48];
    int n=0;
    for(int i=stroke?1:0;i<count;++i){
        auto a=path[i?i-1:count-1],b=path[i];
        float dx=b.X-a.X,dy=b.Y-a.Y,len2=dx*dx+dy*dy;
        if(len2>0)edges[n++]={a.X,a.Y,dx,dy,1.f/len2};
    }
    if(!n)return;
    const float radius=stroke*.5f;
    const unsigned rgb=color.GetValue();
    for(int y=bounds.top;y<bounds.bottom;++y)for(int x=bounds.left;x<bounds.right;++x){
        float distance2=1e20f;
        bool inside=false;
        for(int i=0;i<n;++i){
            const auto& e=edges[i];
            float u=x-e.x,v=y-e.y;
            if(!stroke && (v<0)!=(v<e.dy) && u<e.dx*v/e.dy)inside=!inside;
            float t=std::clamp((u*e.dx+v*e.dy)*e.inverse,0.f,1.f);
            u-=e.dx*t;v-=e.dy*t;
            distance2=std::min(distance2,u*u+v*v);
        }
        float d=std::sqrt(distance2);
        float coverage=stroke?std::min(stroke,.5f+radius-d):.5f+(inside?d:-d);
        if(coverage<=0)continue;
        unsigned a=unsigned(std::min(1.f,coverage)*color.GetA()+.5f);
        auto& pixel=pixels[y*stride+x];
        unsigned result=0;
        for(int shift:{0,8,16}){
            auto channel=[shift](unsigned p){return (p>>shift)&255;};
            result|=((channel(pixel)*(255-a)+channel(rgb)*a+127)/255)<<shift;
        }
        pixel=result;
    }
}
}

void MotionLayer::paint(uint32_t* pixels,int width,int height,Tick now,int wallBrightness){
    regions.clear();saved.clear();
    bool curved=wallBrightness>=0;
    for(auto& track:tracks){
        const float t=track.phase(now);
        float opacity=1,angle=0,at=0;
        switch(track.kind){
        case Sweep:at=t;opacity=std::min({1.f,50*t,50*(1-t)});break;
        case Pulse:opacity=.62f+.38f*cosf(6.2831853f*t);break;
        case Blink:opacity=std::clamp((t*track.periodMs-940)/120,0.f,1.f);
            opacity*=std::min(1.f,(1-t)*track.periodMs/120);break;
        case Rotate:angle=t*6.2831853f;break;
        case Chase:at=t*track.steps;break;
        }
        const float c=cosf(angle),s=sinf(angle);
        // Cross-fade neighbouring indicator lamps without changing the data
        // bars beneath them. A wrap never draws a line through the whole row.
        for(int pass=0;pass<=(track.kind==Chase);++pass){
            float offset=at,alpha=opacity;
            if(track.kind==Chase){
                float frac=at-int(at);
                alpha=pass?frac:1-frac;
                offset=float((int(at)+pass)%track.steps);
            }
            if(alpha<=0)continue;
            PointF path[48];
            int count=0;
            float x0=float(width),y0=float(height),x1=0,y1=0;
            for(auto p:track.path){
                float x=p.x-track.pivot.x,y=p.y-track.pivot.y;
                PointF v(track.pivot.x+x*c-y*s+offset*track.travel.x,
                         track.pivot.y+x*s+y*c+offset*track.travel.y);
                if(curved)v=onWall(v.X,v.Y,width,height);
                x0=std::min(x0,v.X);y0=std::min(y0,v.Y);x1=std::max(x1,v.X);y1=std::max(y1,v.Y);
                path[count++]=v;
            }
            int pad=2+int(track.stroke);
            RECT r{std::max(0,int(x0)-pad),std::max(0,int(y0)-pad),
                   std::min(width,int(x1)+pad+1),std::min(height,int(y1)+pad+1)};
            if(IsRectEmpty(&r))continue;
            regions.push_back(r);
            auto start=pixels+r.top*width+r.left;
            int w=r.right-r.left,h=r.bottom-r.top;
            for(int i=0;i<h;++i)saved.insert(saved.end(),start+i*width,start+i*width+w);
            Color ink(track.color);
            float scale=curved?std::clamp(wallBrightness,20,100)*.011f:1.f;
            auto channel=[&](BYTE v){return BYTE(std::min(255.f,scale*v));};
            Color color(BYTE(ink.GetA()*alpha),channel(ink.GetR()),channel(ink.GetG()),channel(ink.GetB()));
            // Bound the per-pixel work for unusually large paths in custom skins.
            if(curved && size_t(w)*h*count<=250000){
                wallAccent(pixels,width,r,path,count,track.stroke,color);
                continue;
            }
            Bitmap patch(w,h,width*4,curved?PixelFormat32bppRGB:PixelFormat32bppPARGB,
                         reinterpret_cast<BYTE*>(start));
            Graphics g(&patch);
            g.SetPageUnit(UnitPixel);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.TranslateTransform(-float(r.left),-float(r.top));
            if(track.stroke){
                Pen pen(color,track.stroke);
                g.DrawLines(&pen,path,count);
            }else{
                SolidBrush brush(color);
                g.FillPolygon(&brush,path,count);
            }
        }
    }
}
void MotionLayer::restore(uint32_t* pixels,int width){
    size_t end=saved.size();
    for(auto it=regions.rbegin();it!=regions.rend();++it){
        int w=it->right-it->left;
        for(int y=it->bottom;y>it->top;){
            end-=w;
            std::copy_n(saved.data()+end,w,pixels+(--y)*width+it->left);
        }
    }
    saved.clear();
}

#ifdef __APPLE__
Surface::~Surface()=default;
bool Surface::resize(Grid next){
    if(next.cell<=0 || next.columns<1 || next.columns>maxGrid || next.rows<1 || next.rows>maxGrid)return false;
    if(size!=next.cell || grid.columns!=next.columns || grid.height()!=next.height()){
        motion.clear();
        titles.clear();
        backing.resize(size_t(next.width())*next.height());
        pixels=backing.data();
    }
    grid=next;
    size=next.cell;
    return true;
}
#else
Surface::~Surface(){
    if(dc){SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);}
}
bool Surface::resize(Grid next){
    if(next.cell<=0 || next.columns<1 || next.columns>maxGrid || next.rows<1 || next.rows>maxGrid)return false;
    if(size==next.cell && grid.columns==next.columns && grid.height()==next.height() && dc){
        grid=next;
        return true;
    }
    motion.clear();titles.clear();readingLinks.clear();
    BITMAPINFO bi{};
    auto& b=bi.bmiHeader;
    b.biSize=sizeof(b);b.biWidth=next.width();b.biHeight=-next.height();b.biPlanes=1;b.biBitCount=32;
    void* bits=nullptr;
    HBITMAP dib=CreateDIBSection(nullptr,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!dib)return false;
    if(!dc)dc=CreateCompatibleDC(nullptr);
    if(!dc){DeleteObject(dib);return false;}
    auto prev=SelectObject(dc,dib);
    if(bitmap)DeleteObject(bitmap);else old=prev;
    grid=next;
    bitmap=dib;pixels=static_cast<uint32_t*>(bits);size=next.cell;
    return true;
}
#endif

namespace {
const Color red(255,65,39);
constexpr int instrumentY=57,rowsY=42,rowHeight=20,airPlotTop=31;
Color faded(Color c,BYTE opacity){return Color(opacity,c.GetR(),c.GetG(),c.GetB());}

struct Painter {
    Graphics& g;
    Surface& surface;
    Color hot,line,ice{143,220,250},mint{159,237,188};
    const Skin* skin=nullptr;
    const Model& model;
    const Config& config;
    const Panel& l;
    POINT origin;
    // Normal instruments are 188 × 165. Full-width maps and featured plots provide
    // extra plot area. All labels, legends and strokes remain in HUD units.
    float moreX=0,moreY=0;
    MapLayer* featureMap=nullptr;
    Painter(Graphics& graphics,Surface& target,const Model& m,const Config& c,const Panel& panel,POINT offset={}):g(graphics),surface(target),
        hot(GetRValue(c.color),GetGValue(c.color),GetBValue(c.color)),
        line(c.color==orange?Color(255,116,26):hot),model(m),config(c),l(panel),origin(offset){
        skin=c.theme();
        if(skin){
            line=hot;ice=ink(Skin::Signal);mint=ink(Skin::Guide);
        }
    }
    bool terminal() const {return skin && skin->terminal;}
    bool aero() const {return skin && skin->aero;}
    bool isScope() const {return skin && skin->scope;}
    bool quasar() const {return skin && skin->quasar;}
    bool amp() const {return skin && skin->amp;}
    void recordLink(Metric id,const Contact* item,float x,float y,float width,float height){
        if(!surface.collectLinks)return;
        auto citation=readingSource(id,model,item);
        if(!reportUrl(citation.url))return;
        // Use the exact transform of this panel, including corner flips, DPI
        // and the independent strip offsets of an expanded widget.
        PointF pts[]={{x,y},{x+width,y+height}};
        if(g.TransformPoints(CoordinateSpaceDevice,CoordinateSpaceWorld,pts,2)!=Ok)return;
        RECT box{LONG(std::round(pts[0].X)),LONG(std::round(pts[0].Y)),
                 LONG(std::round(pts[1].X)),LONG(std::round(pts[1].Y))};
        RECT content{0,0,surface.grid.width(),surface.grid.visibleHeight()},clipped{};
        if(!IntersectRect(&clipped,&content,&box) || clipped.bottom-clipped.top<20 ||
           clipped.right-clipped.left<40)return;
        auto domain=citation.url.substr(8,citation.url.find_first_of(L"/?#",8)-8);
        if(domain.rfind(L"www.",0)==0)domain.erase(0,4);
        if(citation.title.empty())citation.title=domain;
        else if(citation.title.find(domain)==wstring::npos) citation.title+=L" · "+domain;
        surface.readingLinks.push_back({clipped,std::move(citation)});
    }
    Painter forReading(const Reading& r) const {
        Painter p=*this;
        if(r.lowSpace())p.hot=p.line=red;
        return p;
    }
    void stroke(float x,float y,float x2,float y2,Color color,float width=1){
        Pen pen(color,width);g.DrawLine(&pen,x,y,x2,y2);
    }
    void box(float x,float y,float w,float h,Color color){
        SolidBrush brush(color);g.FillRectangle(&brush,x,y,w,h);
    }
    const wchar_t* resolveFace(const wstring& text,const wchar_t* family,int& style) const {
        if(skin && (skin->terminal || skin->scope || skin->quasar) && !wcscmp(family,L"Segoe UI"))family=skin->fonts[Skin::Body].c_str();
        if(skin && !wcscmp(family,L"Bahnschrift"))family=skin->fonts[Skin::Body].c_str();
        if(skin && !wcscmp(family,L"Consolas"))family=skin->fonts[Skin::Digits].c_str();
        if(wcscmp(family,L"Yu Gothic") &&
           std::any_of(text.begin(),text.end(),[](wchar_t ch){return ch>=0x3000 && ch<=0xD7FF;})){
            style=FontStyleRegular;
            return config.language==Language::Korean||config.language==Language::Chinese?config.locale().font:L"Yu Gothic UI";
        }
        return family;
    }
    float textWidth(const wstring& text,float size,const wchar_t* family,int style=FontStyleRegular){
        if(text.empty())return 0;
        family=resolveFace(text,family,style);
        Font face(family,size,style,UnitPixel);
        Font fallback(L"Segoe UI",size,FontStyleRegular,UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsNoClip);
        RectF bounds;
        g.MeasureString(text.c_str(),int(text.size()),face.GetLastStatus()==Ok?&face:&fallback,
                        PointF(0,0),&fmt,&bounds);
        return std::ceil(bounds.Width)+2;
    }
    void label(const wstring& text,float x,float y,float width,float size,Color color,
               bool right=false,const wchar_t* family=L"Bahnschrift",bool fitText=false,bool center=false,int style=FontStyleRegular){
        if(text.empty()||width<=0)return;
        if(quasar())color=quasarText(color);
        family=resolveFace(text,family,style);
        Font face(family,size,style,UnitPixel);
        Font fallback(L"Segoe UI",size,FontStyleRegular,UnitPixel);
        auto* font=face.GetLastStatus()==Ok?&face:&fallback;
        if(drawCounter(g,text,font==&face?family:L"Segoe UI",font==&face?style:FontStyleRegular,
                       size,x,y,width,center?1:right?2:0,color))return;
        SolidBrush brush(color);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsNoClip);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        fmt.SetAlignment(center?StringAlignmentCenter:right?StringAlignmentFar:StringAlignmentNear);
        fmt.SetLineAlignment(StringAlignmentCenter);
        RectF rect(x,y-size,width,2*size);
        if(fitText || (skin && (skin->terminal || skin->scope || skin->quasar)) || (config.language!=Language::English && text.size()>=4)){
            RectF bounds;
            g.MeasureString(text.c_str(),int(text.size()),font,PointF(0,0),&fmt,&bounds);
            // Reserve ink overhang and pixel rounding at fractional display scales.
            const float available=skin?std::max(1.f,width-1.35f):width;
            if(bounds.Width>available){
                const float minimum=skin?std::min(1.f,8.5f/size):.78f;
                const float fit=std::max(minimum,available/bounds.Width);
                Font smaller(font==&face?family:L"Segoe UI",size*fit,font==&face?style:FontStyleRegular,UnitPixel);
                if(smaller.GetLastStatus()==Ok){
                    g.DrawString(text.c_str(),int(text.size()),&smaller,rect,&fmt,&brush);
                    return;
                }
            }
        }
        g.DrawString(text.c_str(),int(text.size()),font,rect,&fmt,&brush);
    }
    void polygon(std::initializer_list<PointF> pts,Color c){
        SolidBrush fill(c);g.FillPolygon(&fill,pts.begin(),int(pts.size()));
    }
#include "evangelion-paint.inc"
    void digit(wchar_t ch,float x,float y,float scale){
        static constexpr unsigned masks[]{63,6,91,79,102,109,125,7,127,111};
        unsigned on=(ch>=L'0'&&ch<=L'9')?masks[ch-L'0']:ch==L'-'?64:0;
        auto saved=g.Save();
        g.TranslateTransform(x,y);g.ScaleTransform(scale,scale);
        auto color=[&](int index){return (on&(1u<<index))?hot:faded(hot,27);};
        polygon({{5,2},{7,0},{51,0},{53,2},{47,8},{11,8}},color(0));
        polygon({{56,5},{58,7},{58,47},{54,51},{50,47},{50,11}},color(1));
        polygon({{54,55},{58,59},{58,99},{56,101},{50,95},{50,59}},color(2));
        polygon({{5,104},{11,98},{47,98},{53,104},{51,106},{7,106}},color(3));
        polygon({{2,101},{0,99},{0,59},{4,55},{8,59},{8,95}},color(4));
        polygon({{0,7},{2,5},{8,11},{8,47},{4,51},{0,47}},color(5));
        polygon({{6,53},{10,49},{48,49},{52,53},{48,57},{10,57}},color(6));
        g.Restore(saved);
    }
    void systemInfo(){
        const auto& info=model.sample.info;
        const auto* mono=L"Consolas";
        // A small terminal-style window, drawn in the HUD's own primary color.
        for(int i=0;i<8;++i){
            float y=9+i*3.35f+(i>=4?1.5f:0);
            box(10,y,12,2.65f,hot);
            box(24,y,12,2.65f,hot);
        }
#ifdef __APPLE__
        constexpr auto systemTag=L"hud@macOS";
#else
        constexpr auto systemTag=L"hud@windows";
#endif
        if(skin)type(systemTag,43,14,101,16,ink(Skin::Paper),Skin::Title);
        else label(systemTag,44,15,100,14,hot,false,mono);
        label(info.architecture,137,15,41,11.5f,ice,true,mono);
        if(!skin)label(L"------------",44,30,91,11,line,false,mono);
        else stroke(44,30,178.f,30,faded(ice,109),.8f);
        stroke(9,39,179,39,faded(line,175));
        const auto count=info.rows.size();
        for(size_t i=0;i<std::min<size_t>(SystemSummary::visible,count);++i){
            auto& item=info.rows[(model.firstRow+i)%count];
            float y=rowsY+(i+.5f)*rowHeight;
            label(config.tr(item.key),10,y,28,11.4f,ice,false,mono,true);
            label(L":",36,y,8,11.5f,line,false,mono);
            label(item.value.empty()?L"—":item.value,46,y,133,12.4f,hot,false,mono,true);
        }
        // Two fixed rows of terminal swatches. Keep warning red exclusive to alerts.
        const Color ramp[]{line,hot,Color(255,188,93),Color(255,221,159),mint,
                           Color(101,211,197),ice,Color(104,170,225),Color(217,232,242)};
        for(int i=0;i<9;++i){
            box(10+i*18.8f,146,17.4f,5,faded(ramp[i],130));
            box(10+i*18.8f,152,17.4f,5,ramp[i]);
        }
    }
    void weatherIcon(int code,float x,float y){
        auto saved=g.Save();
        g.TranslateTransform(x,y);
        Pen pen(hot,1.28f);
        pen.SetLineJoin(LineJoinRound);
        pen.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        if(code<0){
            stroke(-3,0,3,0,hot,1.2f);
        }else if(code<=1){
            g.DrawEllipse(&pen,-3.4f,-3.4f,6.8f,6.8f);
            for(int i=0;i<8;i++){
                float angle=i*.78539816f,dx=std::cos(angle),dy=std::sin(angle);
                g.DrawLine(&pen,5.2f*dx,5.2f*dy,7.f*dx,7.f*dy);
            }
        }else if(code==45||code==48){
            for(int i=-1;i<=1;i++)g.DrawLine(&pen,i?-6.f:-4.f,i*3.2f,i?4.f:6.f,i*3.2f);
        }else{
            const bool wet=code>=50;
            if(!wet)g.TranslateTransform(0,2.f);
            if(code==2){
                g.DrawArc(&pen,.8f,-8.1f,6.f,6.f,204.f,185.f);
                stroke(4,-10,4,-9,hot);
                stroke(7,-8,8,-9,hot);
            }
            GraphicsPath cloud;
            cloud.AddBezier(-4.f,1.f,-9.f,1.f,-9.f,-5.f,-4.f,-5.f);
            cloud.AddBezier(-4.f,-5.f,-3.f,-9.6f,3.4f,-9.f,4.f,-5.f);
            cloud.AddBezier(4.f,-5.f,9.f,-5.f,9.f,1.f,4.f,1.f);
            cloud.CloseFigure();
            g.DrawPath(&pen,&cloud);
            if(code>=95){
                polygon({{0,2},{3,2},{1,4},{3,4},{-2,8},{0,5},{-2,5}},hot);
            }else if((code>=71&&code<=77)||code==85||code==86){
                for(float u:{-4.f,0.f,4.f}){
                    stroke(u-1.2f,4.5f,u+1.2f,4.5f,ice);
                    stroke(u,3.2f,u,5.8f,ice);
                }
            }else if(wet){
                for(float u:{-3.f,1.f,5.f})stroke(u,3.f,u-1.5f,code<=57?5.f:6.6f,ice,1.3f);
            }
        }
        g.Restore(saved);
    }
    void weeklyForecast(){
        const auto& sample=model.sample;
        const auto* mono=L"Consolas";
        auto title=wstring(config.tr(sample.cachedWeek?L"CACHED":L"7-DAY"))+L" "+config.temperatureUnit();
        if(skin)masthead(title,config.place.name,ice,L"Segoe UI",12.6f);
        else{
            polygon({{7,7},{83,7},{76,25},{7,25}},line);
            bool dark=GetRValue(config.color)*3+GetGValue(config.color)*6+GetBValue(config.color)<850;
            label(title,11,16,64,11.4f,dark?Color(245,245,245):Color(23,9,2),false,L"Bahnschrift",true);
        }
        if(!skin)label(config.place.name,84,16,95,12.6f,ice,true,L"Segoe UI",true);
        for(size_t i=0;i<sample.week.size()&&i<7;++i){
            auto& day=sample.week[i];
            wchar_t weekday[32]{};
            if(!GetDateFormatEx(config.locale().code,0,&day.date,L"ddd",weekday,32,nullptr))
                GetDateFormatEx(L"en-US",0,&day.date,L"ddd",weekday,32,nullptr);
            CharUpperBuffW(weekday,DWORD(wcslen(weekday)));
            float y=39+18.f*i;
            if(isScope()){
                if(i==0)scopeRule(8,30,172,18*float(std::min<size_t>(7,sample.week.size())),hot);
                if(i)stroke(8,y-9,180,y-9,faded(hot,100),.7f);
                type(weekday,11,y,26,12,i?hot:mint,Skin::Title);
                weatherIcon(day.code,46,y);
                type(format(L"%d°",config.degrees(day.high)),54,y,28,13,hot,Skin::Digits,2);
                type(format(L"%d°",config.degrees(day.low)),84,y,27,13,hot,Skin::Digits,2);
                if(day.rain>=0){
                    scopeRule(117,y-3,24,6,hot);
                    box(117,y-3,24*std::clamp(day.rain/100.f,0.f,1.f),6,mint);
                }
                type(day.rain<0?L"—":format(L"%d%%",day.rain),144,y,32,12,hot,Skin::Digits,2);
                continue;
            }
            if(quasar()){qForecast(day,weekday,y);continue;}
            if(amp()){ampDay(int(i),y,weekday,day);continue;}
            if(skin){
                type(weekday,9,y,28,12,mint,Skin::Title);
                weatherIcon(day.code,45,y);
                type(format(L"%d°",config.degrees(day.high)),55,y,30,13,ink(Skin::Paper),Skin::Body,2);
                type(format(L"%d°",config.degrees(day.low)),85,y,30,12,ice,Skin::Digits,2);
                if(day.rain>=0)for(int j=0;j<6;j++){
                    float x=120+4*j;
                    box(x,y-4,2.6f,8,day.rain>j*100/6?mint:faded(mint,55));
                }
                type(day.rain<0?L"—":format(L"%d%%",day.rain),145,y,34,11,hot,Skin::Digits,2);
                continue;
            }
            if(i)stroke(10,y-9,178,y-9,faded(line,60),.65f);
            label(weekday,10,y,32,11.8f,hot,false,mono,true);
            weatherIcon(day.code,52,y);
            label(format(L"%d°",config.degrees(day.high)),62,y,32,12.8f,hot,true,mono,true);
            label(L"/",98,y,9,11.2f,faded(hot,190),false,mono);
            label(format(L"%d°",config.degrees(day.low)),106,y,31,12.8f,hot,true,mono,true);
            auto rain=day.rain<0?L"—":format(L"%d%%",day.rain);
            label(rain,144,y,35,12.3f,ice,true,mono);
        }
    }
    bool backdrop(MapLayer& map,int miles,bool satellite,const Place* center=nullptr){
        if(!map.prepare(center?*center:config.place,miles,surface.size,satellite,int(moreX),{},0,0,false,terminal(),isScope(),MapLayer::panelLayers(l.focus==Road && !config.on(Roads)?Count:l.focus),config.skin))return false;
        Bitmap patch(map.width,map.height,map.width*4,PixelFormat32bppPARGB,
                     reinterpret_cast<BYTE*>(map.pixels.data()));
        g.DrawImage(&patch,RectF(8,satellite?31.f:30.f,172+moreX,moreY+(satellite?94.f:108.f)));
        if(amp())box(8,satellite?31.f:30.f,172+moreX,moreY+(satellite?94.f:108.f),faded(ink(Skin::Dark),42));
        return true;
    }
    void cityLabels(const MapLayer& map,bool satellite,const PointF* points=nullptr,size_t count=0){
        // Reserve all marker halos, even when unselected, so labels stay
        // put as the highlight rotates. Keep the compass and legends clear.
        const float cx=94+moreX/2,cy=(satellite?78.f:84.f)+moreY/2,half=(satellite?47.f:54.f)+moreY/2;
        vector<RectF> busy={{7,29,13,30},{130+moreX,29,51,18},{133+moreX,cy+half-15,48,16},{cx-8,cy-8,16,16}};
        if(skin && l.widePlot && l.sideCount())mapLabels([&](int,RectF bounds,bool){busy.push_back(bounds);});
        if(l.focus==Aircraft){
            busy.emplace_back(9,123+moreY,123+moreX,14);
            busy.emplace_back(23,29,105+moreX,14);
        }
        if(l.focus==FlightRestrictions)busy.emplace_back(19,29,112,15);
        if(satellite && (l.focus==Marine || model.satellites.sky.cached))busy.emplace_back(7,109+moreY,45,16);
        for(size_t i=0;i<count;++i)busy.emplace_back(points[i].X-10,points[i].Y-10,20,20);
        auto clear=[&](const RectF& r){
            if(r.X<9 || r.Y<cy-half+1 || r.GetRight()>179+moreX || r.GetBottom()>cy+half-1)return false;
            return std::none_of(busy.begin(),busy.end(),[&](const RectF& b){return b.IntersectsWith(r);});
        };
        Font font(skin && skin->terminal?skin->fonts[Skin::Body].c_str():L"Bahnschrift",8.6f,FontStyleRegular,UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetLineAlignment(StringAlignmentCenter);
        SolidBrush ink(aero()?Color(249,244,253,255):Color(205,151,208,224)),shadow(Color(214,4,14,22));
        unsigned placed=0;
        for(const auto& city:map.cities){
            float x=cx+city.x,y=cy+city.y;
            if((l.focus==Marine || l.focus==FlightRestrictions) && map.range>=1000 && count &&
               std::none_of(points,points+count,[&](const auto& p){return std::hypot(p.X-x,p.Y-y)<14;}))continue;
            if(!clear(RectF(x-2,y-2,4,4)))continue;
            RectF bounds;
            auto str=city.name.c_str();
            if(!isScope())g.MeasureString(str,-1,&font,PointF(0,0),&fmt,&bounds);
            float w=isScope()?float(city.name.size())*5.6f+2:std::ceil(bounds.Width)+2;
            if(w>68)continue;
            float outer=x<cx?x-w-3:x+3,inner=x<cx?x+3:x-w-3;
            for(auto pos:{PointF(outer,y),PointF(inner,y),PointF(x-w/2,y-9),PointF(x-w/2,y+9)}){
                RectF labelArea(pos.X,pos.Y-5.5f,w,11);
                if(!clear(labelArea))continue;
                if(isScope()){
                    label(city.name,pos.X,pos.Y,w,9.5f,Color(146,143,232));
                    box(x-1,y-1,2,2,ice);
                }else{
                    RectF text(pos.X+1,pos.Y-5,w,12);
                    g.DrawString(str,-1,&font,text,&fmt,&shadow);
                    text.Y-=1;
                    g.DrawString(str,-1,&font,text,&fmt,&ink);
                    box(x-1.2f,y-1.2f,2.4f,2.4f,Color(207,120,204,231));
                }
                labelArea.Inflate(3,3);
                busy.push_back(labelArea);
                busy.emplace_back(x-9,y-8,18,16);
                ++placed;
                break;
            }
            if(placed==(featureMap?14u:4u))break;
        }
        if(map.regions.empty() && map.airports.empty() && map.lookouts.empty() && map.summits.empty())return;
        geography::regions(g,map,cx,cy,1,.93f,(satellite?half-4:half-6)*3958.76f/map.range,
                           featureMap?4:1,busy,clear);
        Font small(L"Bahnschrift",8.f,FontStyleRegular,UnitPixel);
        auto siteLabel=[&](float x,float y,const wstring& name,Color color){
            RectF bounds;
            g.MeasureString(name.c_str(),-1,&small,PointF(0,0),&fmt,&bounds);
            float w=std::ceil(bounds.Width)+2;
            if(w>(featureMap?100:68))return false;
            for(float left:{x+5,x-5-w}){
                RectF area(left,y-5,w,10);
                if(!clear(area))continue;
                SolidBrush tone(color);
                RectF text(left+1,y-4,w,10);
                g.DrawString(name.c_str(),-1,&small,text,&fmt,&shadow);
                text.Y-=1;
                g.DrawString(name.c_str(),-1,&small,text,&fmt,&tone);
                area.Inflate(2,2);busy.push_back(area);
                return true;
            }
            return false;
        };
        geography::landmarks(g,map,cx,cy,1,.85f,featureMap,featureMap?4:1,busy,clear,siteLabel);
    }
    template<class GridType,class Target>
    void trafficGrid(const GridType& grid,const vector<Target>& contacts){
        constexpr bool marine=std::is_same_v<Target,Vessel>;
        constexpr float chip=marine?109.f:91.f;
        const auto* mono=L"Consolas";
        if(skin)masthead(config.tr(marine?L"MARINE TRAFFIC":L"AIR TRAFFIC"),config.place.name,ice,L"Segoe UI",12.6f);
        else{
            polygon({{7,7},{chip,7},{chip-8,25},{7,25}},line);
            bool dark=GetRValue(config.color)*3+GetGValue(config.color)*6+GetBValue(config.color)<850;
            label(config.tr(marine?L"MARINE TRAFFIC":L"AIR TRAFFIC"),11,16,chip-20,11.5f,dark?Color(245,245,245):Color(23,9,2),false,L"Bahnschrift",true);
        }
        if(!skin)label(config.place.name,chip,16,180+moreX-chip,12.6f,ice,true,L"Segoe UI",true);
        const float cx=94+moreX/2,cy=moreY/2+(marine?78.f:84.f),extent=moreY/2+(marine?43.f:48.f);
        auto status=grid.status(GetTickCount64());
        int range=GridType::radius;
        // Fit busy areas to the smallest range that still includes every marker.
        if(!status && !contacts.empty()){
            double farthest=0;
            for(auto& flight:contacts)farthest=std::max(farthest,flight.miles);
            if constexpr(marine)if(farthest>range)range=std::min(12438,int(std::ceil(farthest/25.))*25);
            for(int r:{2,5,10,15,20,25,35})if(r<range && farthest<=r){range=r;break;}
        }
        auto& map=featureMap?*featureMap:marine?surface.seaMap:surface.airMap;
        bool mapped=(marine?config.marineMap:config.aircraftMap) && backdrop(map,range,marine);
        if(skin)scope(cx,cy,extent);
        else{
            for(int i=-4;i<=4;i++){
                Color guide=faded(ice,mapped?(i?38:89):(i?55:129));
                float offset=i*extent*.4f;
                stroke(cx+offset,30,cx+offset,moreY+(marine?125.f:137.f),guide,.7f);
                if(std::abs(i)<=2)stroke(8,cy+offset,180+moreX,cy+offset,guide,.7f);
            }
            Pen ring(faded(ice,100),.7f);
            for(float r:{extent*.4f,extent*.8f}){
                g.DrawEllipse(&ring,cx-r,cy-r,2*r,2*r);
                ring.SetDashStyle(DashStyleDash);
            }
        }
        label(config.tr(L"N"),9,36,15,10,ice,false,mono);
        stroke(12,43,12,55,ice);stroke(9,46,12,42,ice);stroke(12,42,15,46,ice);
        polygon({{cx,cy-4},{cx+4,cy},{cx,cy+4},{cx-4,cy}},mint);
        polygon({{cx,cy-2},{cx+2,cy},{cx,cy+2},{cx-2,cy}},Color(20,43,38));
        const float divider=moreY+(marine?128.f:140.f);
        if(!isScope())stroke(8,divider,180+moreX,divider,faded(line,185));
        if constexpr(marine){
            label(L"Data: AISHub contributors",9,154+moreY,119+moreX,9.7f,ice,false,L"Bahnschrift",true);
            label(L"aishub.net",130+moreX,154+moreY,49,9.5f,ice,true,L"Bahnschrift",true);
        }
        label(format(L"%d %ls",range,config.tr(L"MI")),132+moreX,36,47,10,ice,true,mono,true);
        if(status||contacts.empty()){
            if(mapped)cityLabels(map,marine);
            label(config.tr(status?status:(config.alertsOnly?L"No matching alerts":marine?L"No recent vessels":L"No aircraft reported")),10,moreY+(marine?138.f:152.f),168+moreX,11.7f,ice,false,L"Segoe UI",true);
            return;
        }
        label(config.timeLabel(grid.stamp),137+moreX,moreY+(marine?119.f:130.f),42,10.4f,mint,true,mono);
        const size_t selected=grid.index%contacts.size();
        vector<PointF> points(contacts.size());
        for(size_t i=0;i<contacts.size();++i){
            constexpr double radians=3.14159265358979323846/180;
            const float radius=float(contacts[i].miles/range*extent);
            points[i]={cx+radius*float(std::sin(contacts[i].bearing*radians)),
                       cy-radius*float(std::cos(contacts[i].bearing*radians))};
        }
        if(mapped)cityLabels(map,marine,points.data(),contacts.size());
        if(quasar())qVectors(contacts,points,selected);
        if constexpr(!marine)if(isScope())scopeFlights(contacts,points,selected);
        if constexpr(!marine){
            const auto& plane=contacts[selected];
            auto text=plane.description(config,true);
            if(!text.empty()){
                // Keep the caption away from the selected marker and time.
                bool high=points[selected].Y>116+moreY;
                float x=high?23.f:9.f,y=high?36.f:130+moreY,span=(high?105.f:123.f)+moreX;
                if(!terminal())box(x,y-6.5f,span,13,Color(217,2,13,20));
                label(text,x+2,y,span-4,10,plane.emergencyService()?red:ice,
                      false,L"Bahnschrift",true);
            }
        }
        auto marker=[&](size_t i,bool active){
            const auto& contact=contacts[i];
            float nearest=1000;
            for(size_t j=0;j<contacts.size();++j)if(i!=j){
                float dx=points[i].X-points[j].X,dy=points[i].Y-points[j].Y;
                nearest=std::min(nearest,dx*dx+dy*dy);
            }
            auto saved=g.Save();
            g.TranslateTransform(points[i].X,points[i].Y);
            Color tint=contact.emergencyService()?red:active?(isScope()||quasar()?mint:terminal()?red:ice):hot;
            if(isScope())g.SetSmoothingMode(SmoothingModeNone);
            if(active){
                SolidBrush shade(Color(192,12,22,30));
                if(!terminal())g.FillEllipse(&shade,-8.f,-8.f,16.f,16.f);
                Pen outline(tint,1.1f);
                g.DrawEllipse(&outline,-8.f,-8.f,16.f,16.f);
            }
            // Keep reported positions fixed even in a tight cluster.
            if(!active && nearest<13*13)g.ScaleTransform(.7f,.7f);
            double direction=contact.track;
            if constexpr(marine){
                if(contact.heading>=0 && (contact.stationary || direction<0))direction=contact.heading;
            }
            auto glyph=[&](){if constexpr(marine)return contact.glyph();else return contact.glyph;}();
            if(direction>=0 && (active || nearest>=6*6) && glyph!=Glyph::Generic){
                g.RotateTransform(float(direction));
                g.ScaleTransform(.9f,.9f);
                geography::vehicle(g,glyph,tint);
            }else if(direction<0 || (!active && nearest<6*6)){
                SolidBrush dot(tint);
                g.FillEllipse(&dot,-2.7f,-2.7f,5.4f,5.4f);
            }else if constexpr(marine){
                g.RotateTransform(float(direction));
                polygon({{0,-6.5f},{3,-2.f},{2.7f,5.f},{-2.7f,5.f},{-3,-2}},tint);
                box(-1.8f,.4f,3.6f,1.8f,Color(18,39,53));
                if(!contact.stationary && contact.speed>=1 && nearest>14*14){
                    for(float side:{-1.f,1.f})stroke(side*2,6,side*4,9,faded(tint,145));
                }
            }else{
                g.RotateTransform(float(direction));
                if(nearest>14*14){
                    stroke(0,6.3f,0,9,faded(tint,167),1.1f);
                    stroke(0,10,0,12,faded(tint,115));
                }
                polygon({{0,-6.3f},{1,-5},{1,-2.1f},{5.6f,.8f},{5.6f,2},{1,1},{.7f,4},
                         {2.4f,5.1f},{2.4f,6},{0,5.5f},{-2.4f,6},{-2.4f,5.1f},{-.7f,4},
                         {-1,1},{-5.6f,2},{-5.6f,.8f},{-1,-2.1f},{-1,-5}},tint);
            }
            g.Restore(saved);
        };
        auto clip=g.Save();
        g.SetClip(RectF(8,skin?30.f:27.f,172+moreX,divider-(skin?31.f:28.f)),CombineModeIntersect);
        for(size_t i=0;i<contacts.size();i++)if(i!=selected)marker(i,false);
        const auto& current=contacts[selected];
        marker(selected,true);
        g.Restore(clip);
        if constexpr(marine){
            label(format(L"%02u/%02u",unsigned(selected+1),unsigned(contacts.size())),9,119+moreY,40,10.4f,mint,false,mono);
            label(current.call,9,138+moreY,108+moreX,12.6f,ice,false,L"Bahnschrift",true);
            label(format(L"%.1f %ls",current.miles,config.tr(L"MI")),121+moreX,138+moreY,58,12,ice,true,mono,true);
            return;
        }
        polygon({{9,148+moreY},{14,152+moreY},{9,156+moreY}},ice);
        label(format(L"%02u/%02u",unsigned(selected+1),unsigned(contacts.size())),17,152+moreY,39,11.4f,ice,false,mono);
        label(current.call,60,152+moreY,61+moreX,13.2f,ice,false,mono,true);
        label(format(L"%.1f %ls",current.miles,config.tr(L"MI")),122+moreX,152+moreY,57,12.6f,ice,true,mono,true);
    }
    void satelliteGrid(){
        const auto& grid=model.satellites;
        const auto& objects=model.cardSatellites();
        const auto* mono=L"Consolas";
        if(skin)masthead(config.tr(L"SATELLITES"),config.place.name,ice,L"Segoe UI",12.6f);
        else{
            polygon({{7,7},{91,7},{83,25},{7,25}},line);
            bool dark=GetRValue(config.color)*3+GetGValue(config.color)*6+GetBValue(config.color)<850;
            label(config.tr(L"SATELLITES"),11,16,71,11.5f,dark?Color(245,245,245):Color(23,9,2),false,L"Bahnschrift",true);
        }
        if(!skin)label(config.place.name,91,16,89+moreX,12.6f,ice,true,L"Segoe UI",true);

        // The map shows ground positions. The optional sky view uses
        // angular distance from the point directly overhead instead.
        const float cx=94+moreX/2,cy=78+moreY/2,extent=43+moreY/2;
        auto status=grid.status(utcSeconds());
        if(!status && objects.empty())status=L"No matching alerts";
        int range=500;
        if(config.satelliteMap && !status){
            double farthest=0;
            for(const auto& sat:objects)farthest=std::max(farthest,sat.groundMiles());
            for(int radius:{25,50,100,150,200,300,400,500,750,1000,1500,2000,3000,4000,5000,6250}){
                if(farthest<=radius){range=radius;break;}
            }
        }
        auto& map=featureMap?*featureMap:surface.satMap;
        bool mapped=config.satelliteMap && backdrop(map,range,true);
        int span=90;
        if(!mapped && !status){
            double farthest=0;
            for(const auto& sat:objects)farthest=std::max(farthest,90-sat.elevation);
            for(int angle:{15,30,45,60,90})if(farthest<=angle){span=angle;break;}
        }
        if(skin)scope(cx,cy,extent);
        else{
            for(int i=-4;i<=4;++i){
                Color guide=faded(ice,mapped?(i?34:80):(i?46:110));
                float d=extent*i/2;
                stroke(cx+d,31,cx+d,125+moreY,guide,.7f);
                if(std::abs(i)<=2)stroke(8,cy+d,180+moreX,cy+d,guide,.7f);
            }
            Pen ring(faded(ice,139),.8f);
            for(float r:{extent,extent/2}){
                g.DrawEllipse(&ring,cx-r,cy-r,2*r,2*r);
                ring.SetDashStyle(DashStyleDash);
            }
        }
        label(config.tr(L"N"),10,39,18,10,ice,false,mono);
        stroke(13,45,13,56,ice);stroke(10,48,13,44,ice);stroke(13,44,16,48,ice);
        polygon({{cx,cy-3},{cx+3,cy},{cx,cy+3},{cx-3,cy}},mint);
        stroke(8,129+moreY,180+moreX,129+moreY,faded(line,185));
        if(status){
            if(mapped)cityLabels(map,true);
            label(config.tr(status),10,146+moreY,168+moreX,11.7f,ice,false,L"Segoe UI",true);
            return;
        }
        const size_t active=grid.index%objects.size();
        if(mapped)label(format(L"%d %ls",range,config.tr(L"MI")),130+moreX,39,49,10,ice,true,mono,true);
        else label(format(L"≥%d°",90-span),145+moreX,39,34,10.6f,ice,true,mono);
        label(format(L"%02u/%02u",unsigned(active+1),unsigned(objects.size())),143+moreX,119+moreY,36,10.9f,mint,true,mono);
        if(grid.sky.cached)label(config.tr(L"CACHED"),9,119+moreY,40,9.5f,mint,false,mono,true);
        vector<PointF> points;
        for(const auto& sat:objects){
            double angle=sat.bearing*3.14159265358979323846/180;
            float radius=float((mapped?sat.groundMiles()/range:(90-sat.elevation)/span)*extent);
            points.emplace_back(cx+radius*float(std::sin(angle)),cy-radius*float(std::cos(angle)));
        }
        if(mapped)cityLabels(map,true,points.data(),points.size());
        auto marker=[&](size_t i){
            auto saved=g.Save();
            g.TranslateTransform(points[i].X,points[i].Y);
            bool selected=i==active;
            auto tint=selected?(quasar()?mint:terminal()?red:ice):hot;
            bool dense=false;
            for(size_t j=0;j<points.size();++j)if(i!=j){
                float dx=points[i].X-points[j].X,dy=points[i].Y-points[j].Y;
                if(dx*dx+dy*dy<100)dense=true;
            }
            if(selected){
                SolidBrush shade(Color(220,12,22,30));
                if(!terminal())g.FillEllipse(&shade,-8.f,-8.f,16.f,16.f);
                Pen outline(tint,1.1f);
                g.DrawEllipse(&outline,-8.f,-8.f,16.f,16.f);
            }
            if(dense && !selected){
                SolidBrush dot(tint);
                g.FillEllipse(&dot,-1.7f,-1.7f,3.4f,3.4f);
            }else{
                g.RotateTransform(-32);
                if(!selected)g.ScaleTransform(.85f,.85f);
                stroke(-4,0,4,0,tint);
                box(-6,-1.7f,3.4f,3.4f,tint);
                box(2.6f,-1.7f,3.4f,3.4f,tint);
                box(-1.4f,-2.3f,2.8f,4.6f,tint);
                stroke(0,2,0,4,tint);
            }
            g.Restore(saved);
        };
        auto clip=g.Save();
        g.SetClip(RectF(8,30,172+moreX,98+moreY),CombineModeIntersect);
        for(size_t i=0;i<objects.size();++i)if(i!=active)marker(i);
        marker(active);
        g.Restore(clip);
        const auto& current=objects[active];
        polygon({{9,134+moreY},{14,138+moreY},{9,142+moreY}},ice);
        label(current.name.substr(0,current.name.find(L" [DTC]")),17,138+moreY,105+moreX,12.4f,ice,false,mono,true);
        label(format(L"%.0f %ls",current.miles,config.tr(L"MI")),123+moreX,138+moreY,56,12.1f,ice,true,mono,true);
        auto type=current.purpose();
        label(type?config.tr(type):format(L"NORAD %u",current.id),17,153+moreY,114+moreX,10.7f,hot,false,L"Bahnschrift",true);
        label(format(L"↑ %.0f°",current.elevation),132+moreX,153+moreY,47,11.4f,hot,true,mono,true);
    }
#include "instruments-paint.inc"
    void frame(){
        if(!skin && l.focus==PollutionMap){
            auto it=model.instruments.find(l.focus);
            if(it!=model.instruments.end() && it->second.airField)return;
        }
        float width=188+moreX,height=165+moreY;
        auto edge=faded(line,210);
        if(l.focus==Wildfires){
            auto it=model.instruments.find(Wildfires);
            if(it!=model.instruments.end() && it->second.caution(model.viewUtc))edge=red;
        }
        if(skin){
            if(quasar())qFrame(width,height);
            if(skin->terminal)terminalFrame(width,height);
            if(aero())aeroFrame(width,height);
            if(amp())ampFrame(width,height);
            auto rail=g.Save();
            // The terminal uses its own two-row header, including its logo,
            // translation and separator. Keep the skin corner marks only.
            if(l.focus==SystemInfo)g.ExcludeClip(RectF(0,21,width,17));
            art(Skin::PanelArt,0,0,width,height);
            g.Restore(rail);
            if(edge.GetValue()==red.GetValue()){
                stroke(1,1,width-1,1,red,2);
                for(float x=width-35;x<width-6;x+=6)stroke(x,5,x+3,1,red,2);
            }
            return;
        }
        Pen outline(edge,1);
        g.DrawRectangle(&outline,.5f,.5f,width-1,height-1);
        // A single mitered path covers the outer pixel at every corner.
        Pen bracket(hot,3);
        bracket.SetLineJoin(LineJoinMiter);
        for(float x:{0.f,width})for(float y:{0.f,height}){
            PointF points[]={{x+(x?-14:14),y},{x,y},{x,y+(y?-14:14)}};
            g.DrawLines(&bracket,points,3);
        }
        for(float x:{0.f,width})stroke(x-5,82+moreY/2,x+5,82+moreY/2,line,1.4);
        for(float y:{0.f,height})stroke(width/2,y-3,width/2,y+3,line,1.4);
    }
    void mainReading(const Reading& r,bool weather){
        auto saved=g.Save();
        if(l.widePlot)moreX=l.right()-l.left()-Panel::instrument;
        g.TranslateTransform(float(l.mainLeft()),float(instrumentY));
        if(skin || l.widePlot)g.SetClip(RectF(0,0,188+moreX,165+moreY),CombineModeIntersect);
        frame();
        if(extra(l.focus)){instrument();g.Restore(saved);return;}
        recordLink(l.focus,nullptr,0,0,188+moreX,165+moreY);
        if(l.focus==SystemInfo){
            systemInfo();g.Restore(saved);return;
        }
        if(l.focus==Weekly){
            weeklyForecast();g.Restore(saved);return;
        }
        if(l.focus==Satellites){
            satelliteGrid();g.Restore(saved);return;
        }
        if(l.focus==Aircraft || l.focus==Marine){
            if(l.focus==Marine)trafficGrid(model.marine,model.cardShips());
            else trafficGrid(model.air,model.cardFlights());
            g.Restore(saved);return;
        }
        if(skin){readout(r,weather);g.Restore(saved);return;}
        polygon({{7,7},{98,7},{90,25},{7,25}},line);
        bool dark=GetRValue(config.color)*3+GetGValue(config.color)*6+GetBValue(config.color)<850;
        label(r.title,12,16,79,11.7f,dark?Color(245,245,245):Color(23,9,2));
        if(weather){
            label(config.place.name,8,35,172,12.5f,ice,true,L"Segoe UI");
            label(config.tr(L"WX"),104,16,74,12,line,true,L"Consolas");
        }else if(!r.volumeName.empty())label(r.volumeName,100,16,79,11,r.lowSpace()?red:ice,true,L"Segoe UI");
        wstring data=r.digits;
        int digits=int(data.size())-int(data.find(L'.')!=wstring::npos);
        if(digits==1){data.insert(data.begin(),L' ');digits++;}
        float scale=std::min(weather?.69f:.76f,111.f/(digits*70-12));
        float center=r.unit.empty()?94.f:69.f;
        float left=center-scale*(digits*70-12)*.5f,top=(weather?88.f:82.f)-53*scale;
        for(auto ch:data){
            if(ch==L'.')box(left-10*scale,top+97*scale,8*scale,8*scale,hot);
            else {digit(ch,left,top,scale);left+=70*scale;}
        }
        if(r.percent){
            Pen sign(hot,3.3f);
            g.DrawEllipse(&sign,134,83,12,12);g.DrawEllipse(&sign,152,108,12,12);
            stroke(135,120,164,81,hot,3.3f);
        }else label(r.unit,128,111,50,weather?24:15,hot,true);
        stroke(8,137,180,137,faded(line,190));
        label(r.detail,9,150,67,10.5f,line);
        label(r.note,76,150,103,r.note.size()>15?10.5f:12.5f,hot,true);
        g.Restore(saved);
    }
    void meter(){
        auto& r=model.sample[l.meter];
        auto saved=g.Save();
        if(l.bands)g.TranslateTransform(0,221);
        float left=l.left(),right=l.right();
        float span=right-left;
        const bool secondary=!model.layout.strips.empty() && l.meter!=model.layout.meter;
        if(skin){capacity(r,secondary);g.Restore(saved);return;}
        label(secondary?r.title:config.tr(L"SYSTEM STATUS"),left,19,110,13,line,false,L"Bahnschrift",true);
        if(!r.volumeName.empty())label(r.volumeName,left+112,18,span-214,11,r.lowSpace()?red:ice,false,L"Segoe UI");
        for(float x:{right-98,right-91,right-84})polygon({{x,24},{x+6,13},{x+10,13},{x+4,24}},line);
        label(r.shortName+L" "+r.digits+L"%",right-73,19,73,13,hot,true,L"Bahnschrift",true);
        int segments=int(std::round(span/8.11f));
        float step=span/segments;
        for(int k=0;k<segments;k++)box(left+step*k,32,step-1.46f,14,k<int(std::round(r.value*segments/100))?hot:faded(line,50));
        for(int k=0;k<=4;k++)stroke(left+k*span/4,48,left+k*span/4,51,line);
        g.Restore(saved);
    }
    void trace(Metric source){
        auto saved=g.Save();
        if(l.bands)g.TranslateTransform(0,-221);
        auto& r=model.sample[source];
        if(skin){telemetry(source);g.Restore(saved);return;}
        auto& series=model.history[source];
        float left=l.left(),right=l.right();
        for(float y:{234.f,252.f,270.f})stroke(left,y,right,y,faded(ice,60),.7f);
        constexpr int divisions=4;
        for(int k=0;k<=divisions;++k){
            float x=left+3+(right-left-6)*k/divisions;
            stroke(x,232,x,272,faded(ice,60),.7f);stroke(x-4,252,x+4,252,ice);stroke(x,248,x,256,ice);
        }
        label(r.shortName+config.tr(L" / 30s"),20,242,68,11,ice,false,L"Consolas");
        label(r.digits+L" "+r.unit,20,262,67,11,hot,false,L"Consolas");
        if(!series.empty()){
            double max=r.percent?100:std::max(1.,*std::max_element(series.begin(),series.end())*1.15);
            float px=0,py=0;
            for(size_t k=0;k<series.size();k++){
                float x=right-3-(right-91)*(series.size()-1-k)/29.f;
                float y=269.f-float(34.*std::clamp(series[k]/max,0.,1.));
                if(k)stroke(px,py,x,y,hot,1.55f);
                px=x;py=y;
            }
            SolidBrush dot(hot);g.FillEllipse(&dot,px-2.5f,py-2.5f,5.f,5.f);
        }
        g.Restore(saved);
    }
    void historyPlot(Metric id){
        const auto& r=model.sample[id];
        float right=179+moreX;
        if(skin)masthead(r.title.empty()?r.shortName:r.title,r.shortName+config.tr(L" / 30s"),ice,L"Consolas",11);
        else{
            polygon({{7,7},{124,7},{116,25},{7,25}},line);
            label(r.title.empty()?r.shortName:r.title,11,16,103,11.5f,Color(23,9,2),false,L"Bahnschrift",true);
        }
        if(!skin)label(r.shortName+config.tr(L" / 30s"),right-126,16,126,11,ice,true,L"Consolas");
        Instrument series;
        const auto& values=model.history[id];
        series.trace.assign(values.begin(),values.end());
        graph(series,10,35,right-11,265,r.percent?100:0);
        stroke(9,306,right,306,faded(line,165));
        label(r.digits+L" "+r.unit,10,323,150,12.5f,hot,false,L"Consolas",true);
        label(r.note,170,323,right-170,11.7f,ice,true,L"Bahnschrift",true);
    }
    void trackText(const wstring& text,int top,int right,float size,Color color){
        constexpr int left=77,height=16;
        const bool cjk=std::any_of(text.begin(),text.end(),[](wchar_t ch){return ch>=0x3000 && ch<=0xD7FF;});
        const auto* family=cjk?(config.language==Language::English?L"Yu Gothic UI":config.locale().font):
            amp()?skin->fonts[Skin::Digits].c_str():L"Bahnschrift";
        Font font(family,size,FontStyleRegular,UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        RectF bounds;
        g.MeasureString(text.c_str(),int(text.size()),&font,PointF(0,0),&fmt,&bounds);
        if(!config.animate||bounds.Width<=right-left||font.GetLastStatus()!=Ok){
            auto clip=g.Save();
            g.SetClip(RectF(left,float(top),float(right-left),height));
            label(text,left,top+height/2,right-left,size,color,false,family);
            g.Restore(clip);
            return;
        }
        // Rasterize the long line once per sample. The marquee timer only
        // moves an existing strip of pixels, without redrawing the HUD.
        auto px=[&](int n){return MulDiv(n,surface.size,320);};
        int y=top-(l.bands?221:0);
        RECT rect{origin.x+px(left),origin.y+px(y),origin.x+px(right),origin.y+px(y+height)};
        int stride=px(int(std::ceil(bounds.Width))+26),h=rect.bottom-rect.top;
        Surface::Marquee row{rect,stride,vector<uint32_t>(stride*h)};
        {
            Bitmap bitmap(stride,h,stride*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(row.ink.data()));
            Graphics lineGraphics(&bitmap);
            lineGraphics.SetPageUnit(UnitPixel);
            lineGraphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            lineGraphics.ScaleTransform(surface.size/320.f,surface.size/320.f);
            fmt.SetLineAlignment(StringAlignmentCenter);
            RectF area(0,0,bounds.Width+12,height);
            SolidBrush shadow(Color(190,0,0,0)),brush(color);
            for(auto p:{PointF(-1,0),PointF(1,0),PointF(0,-1),PointF(0,1)}){
                auto offset=area;offset.Offset(p.X,p.Y);
                lineGraphics.DrawString(text.c_str(),int(text.size()),&font,offset,&fmt,&shadow);
            }
            lineGraphics.DrawString(text.c_str(),int(text.size()),&font,area,&fmt,&brush);
        }
        surface.titles.push_back(std::move(row));
    }
    void player(){
        const auto& song=model.sample.song;
        auto saved=g.Save();
        if(l.bands)g.TranslateTransform(0,-221);
        if(amp()){ampPlayer();g.Restore(saved);return;}
        if(skin)bandArt();
        else for(float y:{231.f,273.f})stroke(l.left(),y,l.right(),y,faded(ice,100),.7f);
        stroke(69,235,69,269,faded(ice,105),.8f);
        // Twelve recent output peaks, oldest at left. No synthesized spectrum.
        if(song.peak>=0){
            for(unsigned k=0;k<12;++k){
                const int i=int(model.levels.size())-12+int(k);
                int high=i<0?0:int(std::round(std::sqrt(std::max(0.f,model.levels[i]))*8));
                for(int j=0;j<8;++j){
                    Color tint=j>=high?faded(line,44):j==high-1?mint:hot;
                    box(15+k*4.1f,255-j*2.8f,3,1.8f,tint);
                }
            }
        }else{
            polygon({{35,237},{35,255},{49,246}},hot);
        }
        polygon({{15,261},{15,268},{20,264.5f}},mint);
        label(config.tr(L"PLAYING"),23,264,42,9.7f,mint,false,L"Bahnschrift",true);
        bool timed=song.position>=0 && song.duration>0;
        int right=timed?238:305;
        trackText(song.title,song.artist.empty()?242:233,right,13.2f,hot);
        if(!song.artist.empty())trackText(song.artist,249,right,11.3f,ice);
        if(timed){
            auto elapsed=playbackTime(song.position);
            if(skin)type(elapsed,239,246,65,18,ink(Skin::Paper),Skin::Display,2);
            else if(elapsed.size()==5){
                float x=248;
                for(auto ch:elapsed){
                    if(ch==L':'){box(x,241,2.2f,2.2f,hot);box(x,248,2.2f,2.2f,hot);x+=6;}
                    else{digit(ch,x,236,.167f);x+=13;}
                }
            }else label(elapsed,240,246,65,14.3f,hot,true,L"Consolas",true);
            label(playbackTime(song.duration),242,262,62,11.2f,ice,true,L"Consolas");
            auto x=77+159*float(std::clamp(song.position/song.duration,0.,1.));
            stroke(77,268,236,268,faded(ice,100),1.4f);
            stroke(77,268,x,268,hot,1.5f);
            box(x-1,266,3,4,mint);
        }
        g.Restore(saved);
    }
    void networkStrip(){
        const auto& adapter=model.sample.adapter;
        auto saved=g.Save();
        if(l.bands)g.TranslateTransform(0,-221);
        if(config.publicIp && !adapter.publicIp.empty())
            recordLink(Adapter,nullptr,l.left(),232,l.right()-l.left(),40);
        if(skin){networkBank();g.Restore(saved);return;}
        float left=l.left(),right=l.right(),mid=(left+right)/2;
        for(float y:{231.f,273.f})stroke(left,y,right,y,faded(ice,105),.7f);
        polygon({{left,233},{left+74,233},{left+69,245},{left,245}},line);
        label(config.tr(L"ADAPTER"),left+4,239,62,10.4f,Color(24,10,4),false,L"Bahnschrift",true);
        label(adapter.name,left+79,239,right-left-161,12,hot);
        label(adapter.speed,right-81,239,78,11.8f,mint,true,L"Consolas",true);
        const auto& local=adapter.localIp;
        wstring remote=config.publicIp && !adapter.publicIp.empty()?adapter.publicIp:L"—";
        bool stacked=local.size()>15 || remote.size()>15;
        if(!stacked){
            stroke(mid,248,mid,270,faded(ice,120),.8f);
            stroke(mid-2,259,mid+2,259,ice);
        }
        for(int i=0;i<2;++i){
            const auto& value=i?remote:local;
            auto title=config.tr(i?L"PUBLIC IP":L"LOCAL IP");
            if(stacked){
                float y=252+13.f*i;
                label(title,left+3,y,62,10.2f,ice,false,L"Bahnschrift",true);
                label(value,left+70,y,right-left-73,11.4f,hot,false,L"Consolas",true);
            }else{
                float x=i?mid+12:left+3;
                label(title,x,251,mid-left-15,10.1f,ice,false,L"Bahnschrift",true);
                label(value,x,264,mid-left-15,14.1f,hot,false,L"Consolas",true);
            }
        }
        g.Restore(saved);
    }
    void coolingStrip(){
        const auto visible=model.sample.cooling.visible(model.coolingStep);
        if(visible.empty())return;
        auto saved=g.Save();
        if(l.bands)g.TranslateTransform(0,-221);
        if(skin){coolingBank(visible);g.Restore(saved);return;}
        float left=l.left(),right=l.right(),width=(right-left)/visible.size();
        for(float y:{231.f,273.f})stroke(left,y,right,y,faded(ice,105),.7f);
        for(size_t i=0;i<visible.size();++i){
            const auto& s=visible[i];
            bool temperature=s.unit==Sensor::Celsius;
            const bool alert=s.highTemp();
            const auto ink=alert?red:hot;
            float start=left+width*i;
            if(i){
                stroke(start,237,start,267,faded(ice,90),.7f);
                stroke(start-2,252,start+2,252,ice);
            }
            float x=start+(width-92)/2;
            auto icon=g.Save();
            g.TranslateTransform(x+14,252);
            if(temperature){
                const PointF outline[]={{-4,2},{-4,-9},{-2,-11},{0,-11},{2,-9},{2,2},
                                        {4,4},{4,8},{1,11},{-3,11},{-6,8},{-6,4}};
                Pen rim(ice,1.1f);
                g.DrawPolygon(&rim,outline,int(std::size(outline)));
                stroke(-1,-5,-1,6,ink,2.4f);
                polygon({{-4,5},{-2,3},{0,3},{2,5},{2,7},{0,9},{-2,9},{-4,7}},ink);
                stroke(4,-8,9,-8,ice);stroke(4,-4,7,-4,ice);stroke(4,0,9,0,ice);
            }else{
                SolidBrush rotor(hot);
                g.FillEllipse(&rotor,-1.9f,-1.9f,3.8f,3.8f);
                GraphicsPath blade;
                blade.AddBezier(-1.5f,-2.7f,-3.f,-6.f,-1.2f,-10.8f,4.8f,-8.4f);
                blade.AddBezier(4.8f,-8.4f,7.f,-7.5f,7.7f,-4.5f,5.2f,-4.5f);
                blade.AddBezier(5.2f,-4.5f,3.5f,-4.5f,2.1f,-3.8f,1.3f,-2.7f);
                blade.CloseFigure();
                for(int j=0;j<4;++j){
                    g.FillPath(&rotor,&blade);
                    g.RotateTransform(90);
                }
            }
            g.Restore(icon);
            auto digits=std::to_wstring(s.displayValue(config));
            float numberWidth=temperature?40.f:37.f;
            label(config.tr(s.label),x+29,242,alert?48:60,11.1f,alert?red:line,false,L"Bahnschrift",true);
            if(alert)label(L"!",x+79,242,10,13,red,false,L"Consolas");
            label(digits,x+28,259,numberWidth,18.5f,ink,false,L"Bahnschrift",true);
            float offset=std::min(numberWidth,11.f*digits.size()+1.f);
            label(s.displayUnit(config),x+31+offset,261,23,temperature?12.f:10.6f,alert?red:ice,false,L"Consolas",true);
        }
        g.Restore(saved);
    }
    void launches(){
        const auto& launch=model.strip;
        auto saved=g.Save();
        if(l.bands)g.TranslateTransform(0,-221);
        recordLink(LaunchBar,nullptr,l.left(),232,l.right()-l.left(),40);
        if(skin){launchPanel();g.Restore(saved);return;}
        const auto accent=launch.urgent?red:hot;
        const auto secondary=launch.urgent?red:ice;
        if(launch.urgent){
            // Striped rails and a word label keep the alert legible without flashing.
            for(float x:{l.left(),l.right()-7}){
                for(int i=0;i<5;++i){
                    float y=231+8*i;
                    polygon({{x,y+5},{x+7,y},{x+7,y+4},{x,y+9}},red);
                }
            }
            for(float y:{231.f,273.f}){
                stroke(l.left(),y,104,y,red,1.4f);
                stroke(216,y,l.right(),y,red,1.4f);
            }
        }else{
            for(float y:{231.f,273.f})stroke(l.left(),y,l.right(),y,faded(ice,100),.7f);
            for(float y:{236.f,252.f,268.f})stroke(l.left(),y,l.left()+5,y,ice,1.2f);
        }
        polygon({{24,233},{83,233},{79,245},{24,245}},accent);
        label(config.tr(launch.urgent?L"CAUTION":L"LAUNCH"),28,239,52,10.3f,Color(24,10,4));
        label(launch.provider,88,239,103,12.2f,accent);
        label(launch.countdown,192,239,104,13.4f,accent,true,L"Consolas");
        label(launch.description,24,253,launch.when.empty()?270:172,11.6f,accent);
        label(launch.when,198,253,98,11.5f,secondary,true,L"Consolas");
        label(launch.site,24,266,183,10.8f,secondary);
        label(launch.status,207,266,89,10.6f,launch.urgent?red:mint,true,L"Consolas");
        g.Restore(saved);
    }
    bool aprsNote(float x,float width){
        auto it=model.instruments.find(Aprs);
        if(it==model.instruments.end())return false;
        auto& v=model.card(Aprs);
        if(v.points.empty())return false;
        int first=-1;
        auto index=v.pick(model.viewUtc,&first);
        if(first<0)return false; // Reports without text keep the standard telemetry column.
        const auto& pt=v.points[index];
        const auto& report=*pt.aprs;
        const auto count=std::min(AprsReport::visibleLines,report.lines.size());
        const auto steps=report.scrollSteps();
        const bool timed=std::any_of(pt.fields.begin(),pt.fields.end(),[](const auto& f){return f.instant!=0;});
        const auto time=pt.utc && !timed?config.timeLabel(pt.utc):wstring{};
        if(amp()){
            deck::casework(g,x-1,55,width+2,165);
            deck::well(g,x+2,57,width-4,161,ink(Skin::Dark));
            x+=5;width-=10;
        }
        label(config.tr(report.title),x,65,width-(time.empty()?0:37),11,hot,false,L"Bahnschrift",true);
        label(time,x+width-36,65,36,10,mint,true,L"Consolas",true);
        stroke(x,74,x+width,74,faded(line,165));
        // Move only the text window. Its height and the telemetry baseline
        // stay constant for the entire time the station is highlighted.
        for(size_t i=0;i<count;++i)
            label(report.lines[first+i],x,85+i*13.5f,width-(steps?5:0),11.1f,ice,false,L"Consolas",true);
        if(steps){
            constexpr float track=65,thumb=12;
            box(x+width-2,79,2,track,faded(ice,55));
            box(x+width-2,79+(track-thumb)*first/steps,2,thumb,hot);
        }
        float rule=95+(count-1)*13.5f;
        stroke(x,rule,x+width,rule,faded(line,150));
        float row=(224-rule)/std::max<size_t>(1,l.details.size());
        for(const auto& detail:l.details){
            float y=rule+row/2;
            auto value=detail.value;
            if(!detail.unit.empty())value+=L" "+detail.unit;
            if(row>=32){
                label(detail.title,x,y-8,width,10.5f,ice,false,L"Bahnschrift",true);
                label(value,x,y+7,width,14,hot,false,L"Consolas",true);
            }else{
                label(detail.title,x,y,width*.48f,10.1f,ice,false,L"Bahnschrift",true);
                label(value,x+width*.49f,y,width*.51f,11.5f,hot,true,L"Consolas",true);
            }
            rule+=row;
        }
        return true;
    }
    void draw(bool lead){
        if(model.layout.panels.empty() && model.layout.strips.empty()){
            if(l.meter!=Count)forReading(model.sample[l.meter]).meter();
            if(model.strip.visible())launches();
            else if(model.showSong&&model.sample.song.available())player();
            else if(model.showCooling && model.sample.cooling.available())coolingStrip();
            else if(model.showNetwork && model.sample.adapter.available())networkStrip();
            else if(model.showTime && config.timeEnabled())timeStrip();
            else if(extra(model.auxiliary))dataStrip(model.auxiliary);
            else if(l.graph!=Count)trace(l.graph);
        }
        if(!surface.grid.bodyRows())return;
        if(extra(l.focus)){
            if(auto it=model.instruments.find(l.focus);it!=model.instruments.end() &&
               it->second.warning && l.focus!=AirQuality)line=hot=red;
            mainReading({},false);
        }else if(l.focus!=Count)forReading(model.sample[l.focus]).mainReading(model.sample[l.focus],l.focus==Weather);
        else if(lead && (config.mask&~(bit(Clock)|bit(Uptime)|bit(LocalDate)|bit(Temperatures)|bit(Fans)|bit(Adapter)))) {
            auto message=config.tr(model.sample.weatherUnavailable?L"Forecast unavailable":L"WEATHER PENDING");
            label(config.wantsWeather()?config.place.name+L"  /  "+message:config.tr(L"AWAITING DATA"),14,152,292,13,line);
        }
        else if(lead && (config.on(Temperatures)||config.on(Fans)) && !model.sample.cooling.available()){
            label(config.tr(L"No compatible sensors"),14,152,292,13,line);
        }
        else if(lead && config.on(Adapter) && !model.sample.adapter.available())
            label(config.tr(L"AWAITING DATA"),14,152,292,13,line);
        sidebar();
    }
    void sidebar(){
        float x=l.sideLeft(),width=l.sideWidth();
        if(l.focus==Aprs && l.sideCount() && aprsNote(x,width))return;
        if(skin){
            if(l.widePlot){
                auto saved=g.Save();
                if(!moreY){
                    moreX=l.right()-l.left()-Panel::instrument;
                    g.TranslateTransform(l.mainLeft(),float(instrumentY));
                }
                mapTelemetry();
                g.Restore(saved);
            }else bank(x,width);
            return;
        }
        float y=60+21*(4-l.sideCount());
        for(auto id:l.side){
            auto& r=model.sample[id];
            auto p=forReading(r);
            label(r.sideTitle,x,y+2,width+1,11,p.line,false,r.volumeName.empty()?L"Bahnschrift":L"Segoe UI");
            label(r.sideValue,x,y+22,width-29,21,p.hot);
            label(r.sideUnit,x+width-31,y+26,31,11,p.hot,true,L"Consolas");
            stroke(x,y+35,x+width,y+35,faded(p.line,110));
            y+=42;
        }
        for(const auto& detail:l.details){
            auto ink=l.focus<Count && model.sample[l.focus].lowSpace()?red:hot;
            label(detail.title,x,y+2,width,11,ink,false,L"Bahnschrift",true);
            float numberWidth=detail.unit.empty()?width:width-30;
            float size=(l.focus==Marine || extra(l.focus)) && detail.value.size()>7?detail.value.size()>11?12.f:15.5f:20.f;
            label(detail.value,x,y+22,numberWidth,size,ink,false,L"Bahnschrift",true);
            label(detail.unit,x+width-30,y+26,30,11,ice,true,L"Consolas",true);
            stroke(x,y+35,x+width,y+35,faded(ink,110));
            y+=42;
        }
    }
    void timeStrip(){
        auto state=g.Save();
        if(l.bands)g.TranslateTransform(0,-221);
        const bool date=config.on(LocalDate),clock=config.on(Clock),up=config.on(Uptime);
        const int n=int(date)+int(clock)+int(up);
        const float left=l.left(),right=l.right(),width=(right-left)/std::max(1,n);
        const auto local=config.displayTime(model.viewUtc?model.viewUtc:utcSeconds());
        if(!skin)for(float y:{232.f,272.f})stroke(left,y,right,y,faded(ice,105),.8f);
        int slot=0;
        auto field=[&](wstring title,const wstring& value,Color color,float size){
            float x=left+width*slot;
            if(slot&&!skin)stroke(x,238,x,266,faded(ice,110),.75f);
            if(!slot && model.layout.held)title=L"Ⅱ "+title;
            for(auto& ch:title)ch=towupper(ch);
            if(skin){clockCell(title,value,x,width,slot++,size>=18);return;}
            label(title,x+3,241,width-6,10.2f,ice,false,L"Bahnschrift",true,true);
            label(value,x+3,259,width-6,size,color,false,L"Consolas",true,true);
            ++slot;
        };
        if(date)field(config.tr(L"Date"),format(L"%04d-%02d-%02d",local.wYear,local.wMonth,local.wDay),mint,n==3?14:17);
        if(up){
            auto mins=GetTickCount64()/60000;
            auto text=mins>=1440?format(config.tr(L"UP %llud %lluh"),mins/1440,mins/60%24):
                                 format(config.tr(L"UP %lluh %02llum"),mins/60,mins%60);
            field(config.tr(L"Uptime"),text,ice,n==3?14:17);
        }
        if(clock)field(config.zoneLabel(),format(L"%02d:%02d:%02d",local.wHour,local.wMinute,local.wSecond)+
                       (config.useUtc?L"Z":L""),hot,n==3?18:21);
        g.Restore(state);
    }
};
}

void drawQuasarBanks(Gdiplus::Graphics& g,SaverFrame& f,const Model& model,const Config& config,
                     const Panel& panel,float margin,float top,float height,float unit){
    const float scale=unit;
    if(margin<186*scale || height/scale<245)return;
    Painter p(g,f.atlas,model,config,panel);
    for(auto list:{&f.bankContacts,&f.bankMeters}){
        bool left=list==&f.bankContacts;
        int n=std::min(int(list->size()),int(height/scale/(left?225:156)));
        if(n==0)continue;
        float step=std::min(left?269.f:221.f,height/scale/n);
        auto saved=g.Save();
        // Keep the narrow bank in the adjacent column on very wide displays.
        const float gap=(std::min(margin,320*scale)-166*scale)/2;
        g.TranslateTransform(left?margin-gap-166*scale:f.width-margin+gap,top+(height-step*scale*n)/2);
        g.ScaleTransform(scale,scale);
        for(int i=0;i<n;i++){
            Metric id=(*list)[i];
            f.displayed.set(id);
            float y=i*step,h=step-8;
            switch(id){
            case Aircraft:p.qRegister(id,model.cardFlights(),model.air.index,y,h);break;
            case Marine:p.qRegister(id,model.cardShips(),model.marine.index,y,h);break;
            case Satellites:p.qRegister(id,model.cardSatellites(),model.satellites.index,y,h);break;
            default:p.qHistory(id,y,h);break;
            }
        }
        g.Restore(saved);
    }
}

void drawFeature(Graphics& g,Surface& atlas,MapLayer& map,const Model& model,const Config& config,const Panel& panel){
    Painter p(g,atlas,model,config,panel);
    bool separate=panel.sideCount()&&!panel.widePlot;
    p.moreX=separate?320:424;
    p.moreY=176;
    p.featureMap=&map;
    if(extra(panel.focus) && model.instruments.at(panel.focus).warning)p.hot=p.line=red;
    auto saved=g.Save();
    g.TranslateTransform(separate?118.f:14.f,4);
    p.frame();
    // The air map paints all the way to its edges, including its corner marks.
    float inset=panel.focus==PollutionMap?0.f:2.f;
    g.SetClip(RectF(inset,inset,188+p.moreX-2*inset,165+p.moreY-2*inset),CombineModeIntersect);
    switch(panel.focus){
    case Aircraft:p.trafficGrid(model.air,model.cardFlights());break;
    case Marine:p.trafficGrid(model.marine,model.cardShips());break;
    case Satellites:p.satelliteGrid();break;
    default:
        if(extra(panel.focus))p.instrument();
        else p.historyPlot(panel.focus);
    }
    g.Restore(saved);
    if(panel.sideCount()){
        saved=g.Save();
        if(separate)g.TranslateTransform(0,35);
        else g.TranslateTransform(14,4);
        p.sidebar();
        g.Restore(saved);
    }
}

void Surface::render(const Model& m,const Config& c,uint32_t* output,bool desktopShadow,
                     const Channels* visiblePanels,Metric omitStrip,bool stripRow){
    motion.clear();
    readingLinks.clear();
    collectLinks=!stripRow && !visiblePanels && (desktopShadow || grid.dashboard());
    if(!output)output=pixels;
    if(!output)return;
    // A full map replaces only the instruments. Draw its header on the
    // original column grid, with the first lane anchored at the top.
    if(stripRow){
        grid.usedRows=0;grid.usedBars=int(m.layout.strips.size());
        grid.lowerOnly=false;grid.stacks={};
    }else grid.pack(m,c);
    RECT unshaded{};
    {
        Bitmap buffer(grid.width(),grid.height(),grid.width()*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(output));
        Graphics g(&buffer);
        g.SetPageUnit(UnitPixel);
        g.Clear(Color(0,0,0,0));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(c.theme() && !c.theme()->scope?TextRenderingHintAntiAlias:TextRenderingHintAntiAliasGridFit);
        g.ScaleTransform(size/320.f,size/320.f);
        titles.clear();scrollStart=m.songSince;
        const auto& panels=m.layout.panels;
        instruments.resize(panels.size());
        bands.resize(m.layout.strips.size());
        for(int i=0;i<grid.capacity() && i<(panels.empty()?1:int(panels.size()));++i){
            if(!grid.bodyRows() && !panels.empty())break;
            auto origin=grid.origin(i);
            const Panel& panel=panels.empty()?static_cast<const Panel&>(m.layout):panels[i];
            if(visiblePanels && !(*visiblePanels)[panel.focus])continue;
            if(!panels.empty())instruments[i].record(panel.focus,panel.mainLeft(),origin.y);
            auto saved=g.Save();
            g.TranslateTransform(float(origin.x/size*320),float(origin.y)*320/size);
            if(desktopShadow && panel.focus==PollutionMap && !c.selectedSkin().quasar){
                auto view=m.instruments.find(PollutionMap);
                if(view!=m.instruments.end() && view->second.airField){
                    // A solid raster needs no contrast shadow at its outside
                    // edges. Record the packed location, including row shifts.
                    float scale=size/320.f;
                    float x=origin.x+panel.mainLeft()*scale,y=origin.y+instrumentY*scale;
                    unshaded={LONG(std::floor(x)),LONG(std::floor(y+airPlotTop*scale)),
                              LONG(std::ceil(x+(panel.right()-panel.left())*scale)),LONG(std::ceil(y+165*scale))};
                }
            }
            Painter(g,*this,m,c,panel,origin).draw(i==0);
            g.Restore(saved);
        }
        for(int i=0;i<int(m.layout.strips.size()) && i<grid.columns*grid.lanes();++i){
            const auto& bar=m.layout.strips[i];
            if(omitStrip!=Count && (bar.auxiliary==omitStrip || bar.graph==omitStrip || bar.meter==omitStrip))continue;
            int lane=i/grid.columns,col=i%grid.columns;
            int x=col*320;
            int center=(grid.laneTop(lane,col)+grid.laneBottom(lane,col))/2;
            bands[i].record(bar.launch?2*Count:bar.music?2*Count+1:bar.cooling?2*Count+2:
                            bar.network?2*Count+3:bar.timeBar?2*Count+4:bar.auxiliary!=Count?2*Count+bar.auxiliary:bar.graph!=Count?Count+bar.graph:int(bar.meter),0,center);
            int y=center-(bar.meter==Count?252:31);
            auto saved=g.Save();
            g.TranslateTransform(float(x),float(y));
            Painter row(g,*this,m,c,bar,{grid.px(x),grid.px(y)});
            if(bar.launch)row.launches();
            else if(bar.music)row.player();
            else if(bar.cooling)row.coolingStrip();
            else if(bar.network)row.networkStrip();
            else if(bar.timeBar)row.timeStrip();
            else if(bar.auxiliary!=Count)row.dataStrip(bar.auxiliary);
            else if(bar.graph!=Count)row.trace(bar.graph);
            else if(bar.meter!=Count)row.forReading(m.sample[bar.meter]).meter();
            g.Restore(saved);
        }
    }
    if((desktopShadow || stripRow) && c.selectedSkin().terminal)
        phosphor(output,size_t(grid.width())*grid.height(),c.color);
    if(!desktopShadow){scrollTitles(GetTickCount64(),output);return;}
    // A small separable alpha blur creates contrast only underneath lit strokes.
    const int rad=std::max(1,size/160), span=2*rad+1;
    // Reuse the scratch space across cells. Unoccupied cells stay transparent
    // and cost no GDI drawing or blur pass, even on a large desktop.
    const int pitch=grid.width();
    auto shade=[&](int left,int top,int width,int height){
        auto region=output+top*pitch+left;
        blur.resize(size_t(width)*height);
        for(int y=0;y<height;y++){
            int sum=0;
            for(int x=-rad;x<width;x++){
                if(x+rad<width)sum+=region[y*pitch+x+rad]>>24;
                if(x>rad)sum-=region[y*pitch+x-rad-1]>>24;
                if(x>=0)blur[y*width+x]=sum;
            }
        }
        // Discard the map's horizontal blur before the vertical pass.
        // Adjacent labels and bands keep their ordinary desktop shadows.
        RECT area{left,top,left+width,top+height},skip{};
        if(IntersectRect(&skip,&unshaded,&area)){
            int start=std::max(0,int(skip.left-left)-rad-1);
            int end=std::min(width,int(skip.right-left)+rad+1);
            for(int y=skip.top;y<skip.bottom;++y)
                std::fill_n(blur.data()+(y-top)*width+start,end-start,0u);
        }
        for(int x=0;x<width;x++){
            int sum=0;
            for(int y=-rad;y<height;y++){
                if(y+rad<height)sum+=blur[(y+rad)*width+x];
                if(y>rad)sum-=blur[(y-rad-1)*width+x];
                if(y<0)continue;
                auto& pixel=region[y*pitch+x];
                unsigned alpha=pixel>>24;
                unsigned shadow=std::min(211,2*sum/(span*span));
                pixel+=((255-alpha)*shadow/255)<<24;
            }
        }
    };
    if(grid.capacity()==1)shade(0,0,size,grid.visibleHeight());
    else{
        // Process adjacent rows together without a screen-sized blur buffer.
        int columns=grid.stacks.strips?grid.columns:1;
        int width=pitch/columns;
        for(int col=0;col<columns;++col){
            for(int i=0;i<grid.bodyRows();++i){
                int logical=grid.bodyTop(i,col);
                if((grid.corner&2?grid.bodyRows()-1-i:i)*grid.columns>=int(m.layout.panels.size()))continue;
                shade(col*width,grid.px(logical),width,grid.px(logical+176)-grid.px(logical));
            }
            for(int i=0;i<grid.lanes() && i*grid.columns+col<int(m.layout.strips.size());++i){
                int top=grid.px(grid.laneTop(i,col)),end=grid.px(grid.laneBottom(i,col));
                shade(col*width,top,width,end-top);
            }
        }
    }
    scrollTitles(GetTickCount64(),output);
}

bool Surface::scrollTitles(Tick now,uint32_t* output){
    if(titles.empty()||!pixels)return false;
    const Tick advance=now>scrollStart+1400?(now-scrollStart-1400)*18*size/320000:0;
    if(!output && advance==scrollOffset)return false;
    if(!output)output=pixels;
    scrollOffset=advance;
    for(auto& row:titles){
        const auto& r=row.area;
        const int dx=int(advance%row.stride);
        const int width=r.right-r.left;
        const int line=std::min(width,row.stride-dx);
        for(int y=r.top;y<r.bottom;++y){
            auto src=row.ink.data()+(y-r.top)*row.stride;
            auto dst=output+y*grid.width()+r.left;
            std::copy_n(src+dx,line,dst);
            if(line<width)std::copy_n(src,width-line,dst+line);
        }
    }
    return true;
}

// Render once per sample. Split on the gaps between instruments so each
// number, label and unit reaches the screen together, even after a swap.
vector<Surface::Part> Surface::changes(const Layout& layout,const vector<uint32_t>& frame) const {
    vector<Part> parts;
    if(!pixels || frame.size()!=pixelCount())return parts;
    auto px=[&](float value){return int(std::round(value*size/320));};
    auto add=[&](unsigned delay,RECT r,bool moving=false){
        for(int y=r.top;y<r.bottom;++y){
            auto start=y*grid.width()+r.left;
            if(!std::equal(pixels+start,pixels+y*grid.width()+r.right,frame.data()+start)){
                parts.push_back({moving?0:delay,r,moving});
                break;
            }
        }
    };
    // Include the space vacated by a disappearing row so a later growth or
    // staggered update cannot bring back pixels from an older layout.
    int end=grid.visibleHeight();
    if(end<grid.height())add(0,{0,end,grid.width(),grid.height()});
    if(!grid.bodyRows() && !grid.stripRows())add(0,{0,0,grid.width(),end});
    for(int col=0;col<grid.columns;++col){
        // Clear the exact space left by a moving or disappearing strip.
        // Neighboring columns may end at different heights.
        int bottomOfColumn=grid.px(grid.columnEnd(col));
        if(bottomOfColumn<end)add(0,{col*size,bottomOfColumn,(col+1)*size,end});
        for(int lane=0;lane<grid.stripRows(col);++lane){
            int top=grid.laneTop(lane,col),bottom=grid.laneBottom(lane,col);
            unsigned delay=grid.capacity()==1?((layout.bands!=(lane!=0||grid.lowerOnly))?535:305):
                           90+(lane*197+col*113+200)%690;
            int i=lane*grid.columns+col;
            add(delay,{col*size,top<=8?0:grid.px(top),(col+1)*size,grid.px(bottom)},
                i<int(bands.size()) && bands[i].moving);
        }
    }
    for(int row=0;row<grid.bodyRows();++row){
        int first=(grid.corner&2?grid.bodyRows()-1-row:row)*grid.columns;
        int count=std::clamp(std::max(1,int(layout.panels.size()))-first,0,grid.columns);
        int top=grid.bodyTop(row);
        auto y=[&](int logical){return logical==53 && top<=8?0:grid.px(top+logical-53);};
        if(!count){add(0,{0,y(53),grid.width(),y(229)});continue;}
        int left=0;
        const int startCol=grid.stacks.strips && (grid.corner&1)?grid.columns-count:0;
        for(int col=0;col<(grid.stacks.strips?grid.columns:count);++col){
            top=grid.bodyTop(row,col);
            int slot=col-startCol;
            if(slot<0 || slot>=count){
                add(0,{left,y(53),(col+1)*size,y(229)});
                left=(col+1)*size;
                continue;
            }
            int index=first+(grid.corner&1?count-1-slot:slot);
            auto origin=grid.origin(index);
            const Panel& p=layout.panels.empty()?static_cast<const Panel&>(layout):layout.panels[index];
            int right=col+1==count?grid.width():origin.x+px(p.shift+
                (p.sideCount()||p.widePlot?p.right():p.left()+Panel::instrument)+Panel::gap/2);
            if(grid.stacks.strips)right=(col+1)*size;
            if(index<int(instruments.size()) && instruments[index].moving){
                add(0,{left,y(53),right,y(229)},true);
                left=right;
                continue;
            }
            auto part=[&](unsigned delay,int a,int start,int b,int end){
                if(index)delay=80+(delay+index*137)%720;
                add(delay,{a,y(start),b,y(end)});
            };
            // Reveal the contact and its readings together.
            if(p.widePlot || extra(p.focus) || p.focus==Aircraft || p.focus==Marine){
                part(115,left,53,right,229);
                left=right;
                continue;
            }
            int split=origin.x+px(p.split());
            int sides=p.sideCount();
            part(115,!sides||p.flip?left:split,53,!sides||!p.flip?right:split,229);
            constexpr unsigned sideTimes[]{205,425,655,785};
            int start=53;
            for(int i=0;i<sides;i++){
                int end=i+1==sides?229:97+21*(4-sides)+42*i;
                part(sideTimes[i],p.flip?split:left,start,p.flip?right:split,end);
                start=end;
            }
            left=right;
        }
    }
    std::sort(parts.begin(),parts.end(),[](const Part& a,const Part& b){return a.delayMs<b.delayMs;});
    return parts;
}
void Surface::reveal(const Part& part,const vector<uint32_t>& frame){
    auto& r=part.area;
    for(int y=r.top;y<r.bottom;++y){
        auto start=y*grid.width()+r.left;
        std::copy_n(frame.data()+start,r.right-r.left,pixels+start);
    }
}

void Surface::scrollRows(const Layout& layout,const vector<uint32_t>& before,
                         const vector<uint32_t>& after,double progress){
    if(!pixels || before.size()!=pixelCount() || after.size()!=before.size())return;
    const auto px=[&](float x){return int(std::round(x*size/320));};
    int index=0;
    float mainLeft=layout.mainLeft();
    if(!layout.panels.empty()){
        auto it=std::find_if(layout.panels.begin(),layout.panels.end(),[](const Panel& p){return p.focus==SystemInfo;});
        if(it==layout.panels.end())return;
        index=int(it-layout.panels.begin());
        mainLeft=it->mainLeft();
    }
    if(index>=grid.capacity())return;
    auto origin=grid.origin(index);
    const int left=origin.x+px(mainLeft+7),width=px(mainLeft+181)-px(mainLeft+7);
    const int top=origin.y+px(instrumentY+rowsY);
    const int bottom=origin.y+px(instrumentY+rowsY+SystemSummary::visible*rowHeight);
    const int step=px(rowHeight);
    double t=std::clamp(progress,0.,1.);
    const int shift=int(std::round(step*t*t*(3-2*t)));
    for(int y=top;y<bottom;++y){
        const bool entering=y+shift>=bottom;
        const bool settled=shift==step;
        const int source=settled?y:y+shift-(entering?step:0);
        const auto& frame=settled||entering?after:before;
        std::copy_n(frame.data()+source*grid.width()+left,width,pixels+y*grid.width()+left);
    }
}
}
