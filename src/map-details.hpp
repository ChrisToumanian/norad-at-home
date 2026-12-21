#pragma once
#include "full-map.hpp"

namespace hud {
struct StreetLoader;
struct ContourLoader;

// One pair of tile caches per live map. The window uses timers to ask for
// redraws. The desktop widget picks up finished layers on its regular frames.
struct MapDetails {
    std::shared_ptr<StreetLoader> streets;
    std::shared_ptr<ContourLoader> contours;
    void update(HWND window,ManualMap& map,const Config& config,RECT plot);
    void stop(HWND window,ManualMap& map);
private:
    void stopStreets(HWND window,ManualMap& map);
    void stopContours(HWND window,ManualMap& map);
    void updateStreets(HWND window,ManualMap& map,const Config& config,int width,int height);
    void updateContours(HWND window,ManualMap& map,const Config& config,int width,int height);
};
}
