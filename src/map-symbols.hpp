#pragma once
// Include after GDI+. Both map sizes place these last so a landmark can
// never displace a city, traffic marker, selection or instrument legend.
namespace hud {
namespace geography {
using namespace Gdiplus;
// Local origin is the report position. The caller rotates the nose or bow
// toward the reported course, including on hover and during a pan.
inline bool vehicle(Graphics& g,Glyph glyph,Color color){
    if(glyph==Glyph::Generic)return false;
    Pen pen(color,1.2f);
    SolidBrush ink(color);
    auto shape=[&](std::initializer_list<PointF> points){g.FillPolygon(&ink,points.begin(),int(points.size()));};
    auto line=[&](int x,int y,int xx,int yy){g.DrawLine(&pen,x,y,xx,yy);};
    auto hull=[&](){
        PointF outline[]={{0,-7},{3,-3},{3,6},{-3,6},{-3,-3}};
        g.DrawPolygon(&pen,outline,5);
    };
    switch(glyph){
    case Glyph::Prop:case Glyph::Twin:case Glyph::Glider:
        shape({{0,-6},{1,-4},{1,4},{3,5},{3,6},{-3,6},{-3,5},{-1,4},{-1,-4}});
        if(glyph==Glyph::Glider)line(-8,-1,8,-1);
        else g.FillRectangle(&ink,-7,-2,14,2);
        if(glyph==Glyph::Twin)for(int side:{-3,3})line(side,-4,side,2);
        if(glyph==Glyph::Prop)line(-2,-5,2,-5);
        break;
    case Glyph::Fighter:
        shape({{0,-8},{2,-1},{6,4},{2,3},{3,6},{-3,6},{-2,3},{-6,4},{-2,-1}});
        break;
    case Glyph::Jet:case Glyph::Airliner:
        shape({{0,-8},{1,-6},{1,-2},{7,2},{7,3},{1,1},{1,4},{3,6},{3,7},{0,6},{-3,7},{-3,6},{-1,4},{-1,1},{-7,3},{-7,2},{-1,-2},{-1,-6}});
        if(glyph==Glyph::Airliner)for(int side:{-4,4})g.FillRectangle(&ink,side-1,-2,2,4);
        break;
    case Glyph::Rotor:
        g.FillEllipse(&ink,-2,-6,4,8);
        line(0,1,0,7);line(-2,6,2,6);
        line(-5,-5,5,2);line(-5,2,5,-5);
        break;
    case Glyph::Tanker:case Glyph::Cargo:case Glyph::Cruise:case Glyph::Ferry:
        hull();
        if(glyph==Glyph::Tanker){
            for(int y:{-3,1})g.FillEllipse(&ink,-1,y,2,2);
            line(-2,5,2,5);
        }else if(glyph==Glyph::Cruise){
            g.FillRectangle(&ink,-1,-4,2,9);line(-3,-2,3,-2);line(-3,4,3,4);
        }else if(glyph==Glyph::Cargo){
            for(int y:{-2,1,4})line(-3,y,3,y);
        }else g.FillRectangle(&ink,-2,-2,4,5);
        break;
    case Glyph::Sail:
        shape({{0,-7},{0,4},{-5,4}});shape({{1,-4},{4,3},{1,3}});line(-4,6,4,6);break;
    case Glyph::Fishing:case Glyph::Tug:
        shape({{0,-6},{3,-2},{3,4},{-3,4},{-3,-2}});
        if(glyph==Glyph::Fishing){line(-5,6,0,0);line(5,6,0,0);}
        else line(-4,6,4,6);
        break;
    case Glyph::Yacht:case Glyph::Patrol:
        shape({{0,-7},{3,4},{0,2},{-3,4}});
        if(glyph==Glyph::Patrol)line(-3,6,3,6);
        break;
    case Glyph::Train:
        shape({{0,-7},{3,-4},{3,-2},{-3,-2},{-3,-4}});
        for(int y:{0,4})g.FillRectangle(&ink,-2,y,4,3);
        break;
    default:return false;
    }
    return true;
}

// Labels use the same geographic anchor at every scale. Leave existing
// city and contact labels alone, and never turn a region into a point marker.
template<class Clear>
void regions(Graphics& g,const MapLayer& map,float cx,float cy,float zoom,float unit,
             float pixelsPerRadian,int limit,vector<RectF>& busy,Clear clear,bool globe=false){
    if(map.regions.empty() || limit<=0 || pixelsPerRadian<=0)return;
    float level=std::log2(pixelsPerRadian*(6.2831853f/256)/unit);
    Font face(L"Bahnschrift",9.2f*unit,FontStyleRegular,UnitPixel);
    StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetFormatFlags(StringFormatFlagsNoWrap);
    Color ink=map.scope?Color(147,144,222):map.outlines?Color(126,202,152):Color(143,192,207);
    for(const auto& area:map.regions){
        bool nation=area.rank>=128;
        if(!nation && (globe || pixelsPerRadian/unit<200))continue;
        if(level<(127-int(area.rank&127))*.125f-.4f)continue;
        float x=cx+area.x*zoom,y=cy+area.y*zoom;
        if(!clear({x-unit,y-unit,2*unit,2*unit}))continue;
        RectF bounds;
        g.MeasureString(area.name.c_str(),-1,&face,PointF(),&fmt,&bounds);
        float half=bounds.Width*.5f+4*unit;
        RectF box(x-half,y-7*unit,2*half,14*unit);
        if(!clear(box) || (globe && std::hypot(std::abs(x-cx)+half,std::abs(y-cy)+7*unit)>pixelsPerRadian))continue;
        SolidBrush brush(Color(nation?143:111,ink.GetR(),ink.GetG(),ink.GetB()));
        g.DrawString(area.name.c_str(),-1,&face,box,&fmt,&brush);
        busy.push_back(box);
        if(!--limit)break;
    }
}
enum Kind {Airport,Lookout,Summit};
inline void drawMark(Graphics& g,Kind kind,float x,float y,float u,Color color){
    auto state=g.Save();
    g.TranslateTransform(x,y);
    g.ScaleTransform(u,u);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen pen(color,1.05f);
    SolidBrush ink(color);
    switch(kind){
        case Airport:
            g.DrawEllipse(&pen,-3.6f,-3.6f,7.2f,7.2f);
            g.RotateTransform(35.f);
            g.FillRectangle(&ink,-.8f,-2.45f,1.6f,4.9f);
            break;
        case Lookout:
            g.FillRectangle(&ink,-2.6f,-3.4f,5.2f,2.4f);
            g.DrawLine(&pen,-3.6f,-.8f,3.6f,-.8f);
            g.DrawLine(&pen,-1.2f,-.8f,-2.4f,3.4f);
            g.DrawLine(&pen,1.2f,-.8f,2.4f,3.4f);
            g.DrawLine(&pen,-1.6f,1.5f,1.6f,1.5f);
            break;
        case Summit:{
            PointF mountain[]={{-3.6f,2.8f},{0,-3.5f},{3.6f,2.8f}};
            g.DrawPolygon(&pen,mountain,3);
            break;
        }
    }
    g.Restore(state);
}
inline wstring caption(const MapLayer::Landmark& p,Kind kind,bool large){
    auto name=p.name;
    auto replace=[&](const wchar_t* a,const wchar_t* b){
        auto pos=name.find(a);
        if(pos!=wstring::npos)name.replace(pos,wcslen(a),b);
    };
    if(kind==Lookout){
        replace(L" FIRE LOOKOUT",L"");
        replace(L" FIRE TOWER",L"");
        replace(L" LOOKOUT TOWER",L"");
        replace(L" LOOKOUT STATION",L"");
        replace(L" (HISTORICAL)",L" (HIST)");
    }
    if(kind!=Airport){
        replace(L"MOUNT ",L"MT ");
        replace(L" MOUNTAIN",L" MTN");
    }
    if(kind==Summit && large && name.size()<=19)name+=format(L" %d m",p.priority);
    return name;
}
struct SummitStyle {
    int limit=0; // Use the card's regular landmark limit outside Windowed mode.
    BYTE opacity=193;
};

inline SummitStyle windowSummits(float width,float height,float scale,float density,int reports){
    // Base this on the area available to labels at the current Windows DPI.
    // A few passing targets should leave a quiet map unchanged.
    float area=std::max(1.f,width*height/(scale*scale));
    float crowd=std::clamp((7800.f*reports/area-.12f)/.88f,0.f,1.f);
    int quiet=std::clamp(int(area*(1+.38f*density)/120000+.5f),4,24);
    return {std::max(2,int(quiet*(1-.72f*crowd)+.5f)),BYTE(193-93*crowd)};
}

template<class Clear,class Label>
void landmarks(Graphics& g,const MapLayer& layer,float cx,float cy,float zoom,float scale,
               bool large,int limit,vector<RectF>& busy,Clear clear,Label label,SummitStyle summits={}){
    if(!limit)return;
    auto group=[&](Kind kind,const vector<MapLayer::Landmark>& sites,int maxLabels,Color tone){
        int count=0;
        // Prefer high peaks, but give other ridges a turn before filling
        // the gaps. Use screen space because the cached patch can extend
        // well beyond the current view. Only successful labels claim space.
        // Keep the order independent of report count. When a plane enters,
        // the last label may fade out without reshuffling the other peaks.
        float pitch=kind==Summit && maxLabels>1?.94f*std::min(cx,cy):0;
        vector<PointF> peaks;
        if(pitch)peaks.reserve(maxLabels);
        for(float gap:{pitch,pitch*.65f,pitch*.4f,0.f}){
            for(auto& p:sites){
                float x=cx+p.x*zoom,y=cy+p.y*zoom,r=5*scale;
                RectF icon(x-r,y-r,2*r,2*r);
                if(std::any_of(peaks.begin(),peaks.end(),[&](auto q){
                    return (q.X-x)*(q.X-x)+(q.Y-y)*(q.Y-y)<=gap*gap;
                }) || !clear(icon))continue;
                auto name=caption(p,kind,large);
                if(name.empty() || !label(x,y,name,tone))continue;
                drawMark(g,kind,x,y,scale,tone);
                icon.Inflate((large?13:4)*scale,(large?10:4)*scale);
                busy.push_back(icon);
                if(++count>=maxLabels)return;
                if(pitch)peaks.push_back({x,y});
            }
            if(!pitch)break;
        }
    };
    group(Airport,layer.airports,limit,Color(196,146,177,212));
    group(Lookout,layer.lookouts,std::max(1,limit/2),Color(194,209,168,104));
    group(Summit,layer.summits,summits.limit?summits.limit:limit,Color(summits.opacity,146,191,160));
}
}
}
