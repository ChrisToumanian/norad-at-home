#pragma once
#ifdef __APPLE__
#include "quartz.hpp"
#else
#include <gdiplus.h>
#endif
#include <algorithm>
#include <map>
#include <optional>
#include <string>

namespace hud {
// A digit's advance and the line height are properties of the font, never
// the current sample. Keep the skin's display face, including on narrow 1s.
inline bool drawCounter(Gdiplus::Graphics& g,const std::wstring& text,const wchar_t* family,
                        int style,float size,float x,float cy,float width,int align,
                        Gdiplus::Color color){
    using namespace Gdiplus;
    if(text.empty() || text.size()>36 || width<1)return false;
    auto digit=[](wchar_t ch){return ch>=L'0' && ch<=L'9';};
    auto first=text.find_first_of(L"0123456789");
    if(first==std::wstring::npos)return false;
    // Don't split arbitrary prose, callsigns or translated labels into glyphs.
    if(first && text.find_first_of(L":%/−")==std::wstring::npos &&
       text.find_first_not_of(L" +-−↑↓")!=first)return false;
    if(text.find_first_of(L"\r\n")!=std::wstring::npos)return false;
    // Consolas and Lucida Console already have fixed cells. Keep their
    // native fast path for IPs, dense maps and the terminal skin.
    if(!wcscmp(family,L"Consolas") || !wcscmp(family,L"Lucida Console"))return false;
    StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsNoClip|StringFormatFlagsMeasureTrailingSpaces);
    fmt.SetTrimming(StringTrimmingNone);
    fmt.SetLineAlignment(StringAlignmentCenter);
    struct Metrics {float digit=0;float ascii[128]{};};
    // Only scalar measurements are cached. No GDI+ objects outlive the
    // renderer or cross from the map worker into the desktop thread.
    static thread_local std::map<std::pair<std::wstring,int>,Metrics> cache;
    if(cache.size()>64)cache.clear();
    auto& metrics=cache[{family,style}];
    std::optional<Font> probe;
    auto measure=[&](const wchar_t* s,int count){
        if(!probe)probe.emplace(family,100.f,style,UnitPixel);
        RectF bounds{};
        if(probe->GetLastStatus()!=Ok ||
           g.MeasureString(s,count,&*probe,PointF(0,0),&fmt,&bounds)!=Ok)return 0.f;
        return bounds.Width/100;
    };
    if(!metrics.digit){
        for(wchar_t ch=L'0';ch<=L'9';++ch)
            metrics.digit=std::max(metrics.digit,measure(&ch,1));
        if(!metrics.digit)return false;
        metrics.digit+=.025f;
    }
    struct Run {int start,count;float advance;};
    Run runs[36];int n=0;
    float total=0;
    for(int i=0;i<int(text.size());){
        int start=i;
        wchar_t ch=text[i++];
        float advance=metrics.digit;
        if(!digit(ch)){
            while(i<int(text.size()) && !digit(text[i]))++i;
            if(i==start+1 && unsigned(ch)<128){
                auto& cached=metrics.ascii[ch];
                if(!cached)cached=measure(&ch,1);
                advance=cached;
            }else advance=measure(text.data()+start,i-start);
        }
        if(advance<=0)return false;
        runs[n++]={start,i-start,advance};
        total+=advance;
    }
    float em=std::min(size,(width-1.f)/total);
    if(em<std::min(size,7.5f))return false;
    Font face(family,em,style,UnitPixel);
    if(face.GetLastStatus()!=Ok)return false;
    fmt.SetAlignment(StringAlignmentCenter);
    SolidBrush ink(color);
    x+=.5f+(width-1-em*total)*(.5f*align);
    for(int i=0;i<n;++i){
        auto run=runs[i];
        float slot=em*run.advance;
        g.DrawString(text.data()+run.start,run.count,&face,PointF(x+slot*.5f,cy),&fmt,&ink);
        x+=slot;
    }
    return true;
}
}
