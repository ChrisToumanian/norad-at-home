#pragma once
#include "full-map.hpp"

namespace hud {
#ifdef __APPLE__
// AppKit schedules frames on the render queue, including tile completions.
using MapHost=std::nullptr_t;
#else
using MapHost=HWND;
#endif
struct StreetLoader;
struct ContourLoader;

// One pair of tile caches per live map. The window uses timers to ask for
// redraws. The desktop widget picks up finished layers on its regular frames.
struct MapDetails {
    std::shared_ptr<StreetLoader> streets;
    std::shared_ptr<ContourLoader> contours;
    void update(MapHost window,ManualMap& map,const Config& config,RECT plot);
    void stop(MapHost window,ManualMap& map);
private:
    static void timer(MapHost window,int id,int ms=0){
#ifndef __APPLE__
        if(window){
            if(ms)SetTimer(window,id,ms,nullptr);
            else KillTimer(window,id);
        }
#endif
    }
    void stopStreets(MapHost window,ManualMap& map);
    void stopContours(MapHost window,ManualMap& map);
    void updateStreets(MapHost window,ManualMap& map,const Config& config,int width,int height);
    void updateContours(MapHost window,ManualMap& map,const Config& config,int width,int height);
};
}
