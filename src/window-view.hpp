#pragma once
#include "full-map.hpp"

namespace hud::windowView {
inline bool supports(Metric id){return id==LaunchBar || (mapSource(id) && !FullMapView::isScene(id));}
inline bool belongs(Mode group,Metric id,bool readings){
    if(mapOnly(id) && readings)return false;
    if(id==LaunchBar)return group==SpaceMode;
    if(id>EndMetric)return readings && group==SystemMode;
    return (readings || supports(id)) && inMode(group,id);
}

// Keep widget geometry independent of the resizable dashboard.
inline Grid fitReadings(int w,int h,int dpi,int density,const Config& source){
    double fraction=std::log(std::clamp(density,10,maxDensity)/10.)/std::log(maxDensity/10.);
    // Keep labels legible at high density and avoid enlarging a sparse
    // dashboard to fill the whole window. Sizes are in logical pixels.
    // Widget titles are about 11.7 px on a 320 px canvas. A 380 px cell
    // brings them to the rail's 14 px, with a narrow range for density.
    int target=std::max(1,MulDiv(int(390-60*fraction),dpi,96));
    int ceiling=MulDiv(int(413-48*fraction),dpi,96);
    int panels=0;
    ReadingSet strips;
    for(int i=0;i<ReadingEnd;++i){
        auto id=Metric(i);
        if(id==Count || id==EndMetric || mapOnly(id) || !source.readingOn(id))continue;
        if(source.wideReading(id))strips.set(barGroup(id));
        else ++panels;
    }
    int count=panels+int(strips.count());
    Grid g{320,std::clamp(w/target,1,std::clamp(count,1,maxGrid)),1,0};
    int panelRows=std::clamp((panels+g.columns-1)/g.columns,1,maxGrid);
    int barRows=(int(strips.count())+g.columns-1)/g.columns;
    // Leave room for both shapes in a crowded window. If all the panels
    // fit, spend the remaining height on as many short rows as possible.
    int budget=std::max(8+176+50,320*h/target);
    auto needed=[&](int rows){return 8+176*rows+50*std::min(barRows,std::max(1,rows-1));};
    while(g.rows<panelRows && needed(g.rows+1)<=budget)++g.rows;
    int height=needed(g.rows);
    if(g.rows==panelRows){
        int body=8+(panels?176*g.rows:0);
        height=std::max(height,body+50*std::min(barRows,(budget-body)/50));
    }
    g.cell=std::max(1,std::min({w/g.columns,h*320/height,ceiling}));
    g.dashboardHeight=std::min(8+176*g.rows+50*barRows,320*h/g.cell);
    return g;
}
inline wstring sources(Metric id){
    switch(id){
    case Aircraft:return L"adsb.lol";
    case Marine:return L"Open Waters AIS";
    case Satellites:case CrewStations:return L"CelesTrak / SGP4";
    case LaunchBar:return L"Launch Library 2";
    case Radar:return L"RainViewer / Open-Meteo";
    case LocalNews:return L"FairGazette / regional RSS";
    case GoogleNews:return L"Google News RSS · personal use";
    default:return extra(id)?channel(id).source:L"";
    }
}
inline wstring estimate(const Config& c,Tick deadline,Tick utc){
    if(deadline<=utc)return c.tr(L"Queued");
    Tick left=deadline-utc;
    return wstring(c.tr(L"Next check"))+L"  ~"+(left>=3600?
        format(L"%llu:%02llu:%02llu",left/3600,(left/60)%60,left%60):
        format(L"%llu:%02llu",left/60,left%60));
}
}
