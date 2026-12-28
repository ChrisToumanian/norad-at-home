#include "street-tiles.inc"
#include "contours.inc"

void MapDetails::stop(MapHost window,ManualMap& map){
    stopStreets(window,map);
    stopContours(window,map);
}
void MapDetails::update(MapHost window,ManualMap& map,const Config& c,RECT plot){
    if(window && !c.browsingMap){stop(window,map);return;}
    int w=plot.right-plot.left,h=plot.bottom-plot.top;
    // Keep the last close-up cached while the widget tours more distant
    // readings. The plot only binds masks at their supported scales.
    if(window || c.browsingMap || map.miles<=detailMapMiles || (!c.on(Roads) && !c.waterways))
        updateStreets(window,map,c,w,h);
    if(window || c.browsingMap || map.miles<=500 || !c.topography)
        updateContours(window,map,c,w,h);
}
