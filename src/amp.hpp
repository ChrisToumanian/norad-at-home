#pragma once
#ifdef __APPLE__
#include "quartz.hpp"
#else
#include <gdiplus.h>
#endif

// Common hardware details in panel-local units. The full map and the clock
// row can draw the same trim without making a temporary widget bitmap.
namespace hud::deck {
using namespace Gdiplus;
inline void rect(Graphics& g,float x,float y,float w,float h,Color color){
    if(w<=0 || h<=0)return;
    SolidBrush fill(color);
    g.FillRectangle(&fill,x,y,w,h);
}
inline void bevel(Graphics& g,float x,float y,float w,float h,Color lit,Color shade,float t=1){
    rect(g,x,y,w,t,lit);rect(g,x,y,t,h,lit);
    rect(g,x+t,y+h-t,w-t,t,shade);rect(g,x+w-t,y+t,t,h-t,shade);
}
inline void casework(Graphics& g,float x,float y,float w,float h){
    LinearGradientBrush metal(PointF(x,y-1),PointF(x+w,y+h+1),Color(32,33,53),Color(53,53,82));
    Color colors[]={Color(39,39,61),Color(73,73,106),Color(53,54,83),Color(27,28,47)};
    REAL pos[]={0,.36f,.76f,1};
    metal.SetInterpolationColors(colors,pos,4);
    g.FillRectangle(&metal,x,y,w,h);
    bevel(g,x,y,w,h,Color(116,118,150),Color(6,6,14),1.15f);
    bevel(g,x+1,y+1,w-2,h-2,Color(43,44,68),Color(87,88,115),.8f);
}
inline void well(Graphics& g,float x,float y,float w,float h,Color face){
    rect(g,x,y,w,h,face);
    bevel(g,x,y,w,h,Color(7,7,19),Color(145,150,178),1.1f);
    bevel(g,x+1,y+1,w-2,h-2,Color(22,23,40),Color(52,54,77),.72f);
}
inline void key(Graphics& g,float x,float y,float w,float h){
    LinearGradientBrush brush(PointF(x,y-.5f),PointF(x,y+h+.5f),Color(222,234,244),Color(137,157,176));
    g.FillRectangle(&brush,x,y,w,h);
    bevel(g,x,y,w,h,Color(253,255,255),Color(22,25,39));
    bevel(g,x+1,y+1,w-2,h-2,Color(196,210,220),Color(88,100,120),.65f);
}
inline void rail(Graphics& g,float x,float cy,float w){
    if(w<3)return;
    rect(g,x,cy-3,w,6,Color(10,10,16));
    for(float dy:{-2.f,1.f}){
        rect(g,x+.8f,cy+dy,w-1.6f,1.5f,Color(194,161,79));
        rect(g,x+1,cy+dy,w-2,.84f,Color(255,248,173));
    }
}
inline void fader(Graphics& g,float x,float y,float w,float level,Color color){
    well(g,x,y-3.3f,w,6.6f,Color(17,17,29));
    rect(g,x+2,y-1.7f,(w-4)*level,3.4f,color);
    float pos=x+1+(w-15)*level;
    key(g,pos,y-4.5f,13,9);
    for(int j=0;j<3;++j)rect(g,pos+3.7f+2.3f*j,y-2.1f,1,3.8f,Color(53,61,78));
}
// A square-corner LCD, with the same advance for all ten digits.
inline bool lcd(Graphics& g,const std::wstring& text,float x,float cy,float w,float h,Color on,
                int align=1,bool showInactive=true){
    if(text.empty() || w<=0 || text.find_first_not_of(L"0123456789:-−.")!=std::wstring::npos)return false;
    float span=0;
    for(auto c:text)span+=c==L':' || c==L'.'?.26f:.73f;
    span-=.13f;
    h=std::min(h,w/span);
    x+=(w-span*h)*.5f*align;
    float y=cy-h*.5f,t=std::max(1.f,h*.074f);
    static constexpr unsigned masks[]={63,6,91,79,102,109,125,7,127,111};
    for(auto ch:text){
        if(ch==L':' || ch==L'.'){
            if(ch==L':')rect(g,x,cy-h*.22f,t*1.4f,t*1.4f,on);
            rect(g,x,ch==L':'?cy+h*.13f:y+h-t*1.4f,t*1.4f,t*1.4f,on);
            x+=.26f*h;continue;
        }
        unsigned mask=ch>=L'0' && ch<=L'9'?masks[ch-L'0']:64;
        float r=x+h*.6f-t;
        auto bar=[&](int j,float a,float b,float width,float height){
            if(mask&(1u<<j))rect(g,a,b,width,height,on);
            else if(showInactive)rect(g,a,b,width,height,Color(18,on.GetR(),on.GetG(),on.GetB()));
        };
        bar(0,x,y,.6f*h,t);bar(6,x,cy-t*.5f,.6f*h,t);bar(3,x,y+h-t,.6f*h,t);
        for(int side:{0,1}){
            float edge=side?r:x;
            bar(side?1:5,edge,y+t,t,h*.5f-t*1.5f);
            bar(side?2:4,edge,cy+t*.5f,t,h*.5f-t*1.5f);
        }
        x+=.73f*h;
    }
    return true;
}
}
