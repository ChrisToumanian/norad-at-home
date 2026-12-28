#pragma once
#ifdef __APPLE__
#include "quartz.hpp"
#else
#include <gdiplus.h>
#endif

// A molded transparent rim, a curved reflection and a soft caustic at the
// bottom edge. All paths are in the caller's coordinate space.
namespace hud::aero {
using namespace Gdiplus;
inline Color tint(Color a,Color b,float t,BYTE alpha=255){
    auto mix=[&](int p,int q){return BYTE(p+(q-p)*t+.5f);};
    return Color(alpha,mix(a.GetR(),b.GetR()),mix(a.GetG(),b.GetG()),mix(a.GetB(),b.GetB()));
}
inline void rounded(GraphicsPath& p,RectF r,float radius){
    float d=std::min({2*radius,r.Width,r.Height});
    p.AddArc(r.X,r.Y,d,d,180,90);
    p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
    p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);
    p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
    p.CloseFigure();
}
inline void body(Graphics& g,RectF r,float radius,Color base,Color glow,bool small=false){
    GraphicsPath shell;
    rounded(shell,r,radius);
    float x=r.X,y=r.Y,w=r.Width,h=r.Height;
    float spread=small?.23f:.11f;
    LinearGradientBrush plastic(PointF(x,y-1),PointF(x,y+h+1),base,glow);
    Color colors[]={tint(base,glow,.58f,245),tint(base,glow,.11f,248),
                    tint(base,glow,.015f,241),tint(base,glow,.155f,238),
                    tint(base,glow,.44f,247),tint(base,glow,.8f)};
    REAL stops[]={0,spread,.51f,1-spread,1-spread*.18f,1};
    plastic.SetInterpolationColors(colors,stops,6);
    g.FillPath(&plastic,&shell);
    Pen border(tint(glow,Color::White,.56f,227),.86f);
    g.DrawPath(&border,&shell);
    GraphicsPath inside;
    r.Inflate(-1.3f,-1.3f);
    rounded(inside,r,radius-1.3f);
    Pen inset(tint(base,Color::Black,.4f,133),.8f);
    g.DrawPath(&inset,&inside);
    float depth=small?std::min(7.f,h*.22f):12.f;
    GraphicsPath shine;
    float a=std::min(radius-2,depth-1);
    shine.AddArc(x+2,y+2,2*a,2*a,180,90);
    shine.AddArc(x+w-2-2*a,y+2,2*a,2*a,270,90);
    shine.AddBezier(x+w-2.f,y+2+a,x+w*.74f,y+depth*.37f,x+.32f*w,y+1.65f*depth,x+2.f,y+2+a);
    shine.CloseFigure();
    LinearGradientBrush white(PointF(x,y+1),PointF(x,y+depth*1.55f),
                              Color(146,255,255,255),Color(0,175,254,255));
    g.FillPath(&white,&shine);
    Pen glint(Color(146,255,255,255),.65f);
    g.DrawLine(&glint,x+radius,y+1.2f,x+w-radius,y+1.2f);
}
inline void bead(Graphics& g,float x,float y,float radius,Color hue,bool bubble=false){
    RectF area(x-radius,y-radius,2*radius,2*radius);
    Color white(255,255,255);
    LinearGradientBrush gel(PointF(x,area.Y-.2f),PointF(x,area.GetBottom()+.2f),hue,white);
    Color colors[]={tint(hue,white,.85f,229),tint(hue,white,.12f,bubble?55:255),
                    tint(hue,Color(0,23,115),.34f,bubble?25:255),tint(hue,white,.1f,bubble?133:255),
                    tint(hue,white,.82f,231)};
    REAL pos[]={0,.28f,.54f,.85f,1};
    gel.SetInterpolationColors(colors,pos,5);
    g.FillEllipse(&gel,area);
    Pen rim(tint(hue,white,.48f,bubble?160:240),radius>6?.85f:.57f);
    g.DrawEllipse(&rim,area);
    SolidBrush reflection(Color(221,255,255,255));
    g.FillEllipse(&reflection,x-.62f*radius,y-.77f*radius,radius*1.02f,radius*.50f);
    if(radius>4){
        Pen light(Color(225,255,255,255),radius*.125f);
        area.Inflate(-.22f*radius,-.22f*radius);
        g.DrawArc(&light,area,22,47);
    }
}
inline void gel(Graphics& g,RectF r,Color hue){
    GraphicsPath p;
    rounded(p,r,r.Height*.5f);
    LinearGradientBrush fill(PointF(r.X,r.Y-.4f),PointF(r.X,r.GetBottom()+.4f),hue,Color::White);
    Color table[]={tint(hue,Color::White,.96f),hue,tint(hue,Color(0,72,124),.32f),hue,tint(hue,Color::White,.57f)};
    REAL stops[]={0,.38f,.49f,.9f,1};
    fill.SetInterpolationColors(table,stops,5);
    g.FillPath(&fill,&p);
    Pen rim(tint(hue,Color::White,.5f),.66f);
    g.DrawPath(&rim,&p);
}
// The light trails stay behind the clock row. They are only drawn on
// refresh of the wall / header and never in the moving map's frame loop.
inline void sky(Graphics& g,float w,float h,Color accent){
    auto state=g.Save();
    g.ScaleTransform(w/1600,h/900);
    for(int i=0;i<4;++i){
        float d=i*18.f;
        GraphicsPath ribbon;
        ribbon.AddBezier(-50.f,209.f+d,415.f,-12.f+d,847.f,337.f-d,1690.f,91.f+d);
        ribbon.AddBezier(1690.f,91.f+d,800.f,418.f-d,424.f,26.f+d,-50.f,303.f+d);
        ribbon.CloseFigure();
        auto color=i==1?Color(136,246,77):i==2?Color(62,135,255):accent;
        SolidBrush wash(tint(color,Color::White,.1f,i==1?22:28));
        g.FillPath(&wash,&ribbon);
        Pen glint(tint(color,Color::White,.4f,i==0?92:36),i==0?1.f:.7f);
        g.DrawPath(&glint,&ribbon);
    }
    g.Restore(state);
    // Leave all clock columns free, even on narrow or portrait displays.
    for(auto p:{PointF(30,93),PointF(56,65),PointF(1543,142),PointF(1570,98)}){
        float r=std::min(w/1600,h/900)*(p.X==30?18.f:p.X==1570?21.f:5.f);
        bead(g,w*p.X/1600,h*p.Y/900,r,accent,true);
    }
}
}
