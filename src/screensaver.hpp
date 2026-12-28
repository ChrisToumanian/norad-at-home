#pragma once
#include "hud.hpp"
#include "full-map.hpp"

namespace Gdiplus { class Graphics; }

namespace hud {
#ifndef __APPLE__
constexpr UINT exitSaverMsg=WM_APP+28;
#endif

// Only the final pixels and their animated accents cross threads.
struct SaverImage {
    int width=0,height=0,brightness=100;
    Metric mapType=Count;
    ReadingSet displayed;
    MapPicks picks;
    vector<uint32_t> pixels,patch;
    MotionLayer motion;
    vector<RECT> previous;
#ifndef __APPLE__
    void animate(HDC dc,const RECT& display,Tick now);
    void present(HDC dc,const RECT& display,Tick now);
#endif
};

// Keep layout history, cached maps and GDI handles with the renderer.
struct SaverFrame : SaverImage {
    bool widget=false;
    Tick lastStripAt=0,nextStripChange=0;
    int bandSlot=0;
    size_t mapBarStart=0,stripStart=0;
    // Atlas resolution and the number of live feeds never set the display size.
    float panelWidth=0;
    int columns=0,wingColumns=0;
    bool regularPage=false;
    vector<size_t> stripSlots;
    Metric featured=Count;
    vector<Metric> sides,bankContacts,bankMeters;
    Tick lastMoveAt=0;
    unsigned sideTurn=0;
    int rowColumns()const{return featured==Count?columns:2+2*wingColumns;}
    void chooseSides(const Layout& layout,const Config& settings,Tick utc);
    Tick changeAt=0;
    std::array<unsigned,EndMetric> lastShown{};
    unsigned sequence=0;
    MapLayer featureMap;
    FullMapView survey;
    Surface atlas;
    Panel chooseFeature(const Model& model,const Config& settings,Tick utc);
    vector<uint32_t> flat,blur,soft;
    static Grid gridFor(int width,int height);
    bool render(Model& model,const Config& settings,int w,int h,Tick utc,Tick now=GetTickCount64());
};

// Draw directly in wall coordinates. The chrome stays in the same logical
// units as a normal panel, while the plot has a larger viewport.
void drawQuasarBanks(Gdiplus::Graphics& g,SaverFrame& frame,const Model& model,const Config& config,
                     const Panel& panel,float margin,float top,float height,float unit);
void drawFeature(Gdiplus::Graphics& g,Surface& atlas,MapLayer& map,const Model& model,
                 const Config& settings,const Panel& panel);

void drawOrbitals(Gdiplus::Graphics& g,Surface& surface,const Model& model,const Config& c,
                  unsigned station,float width,float height);

#ifndef __APPLE__
class SaverRenderer;
constexpr UINT widgetMapReady=WM_APP+30;
struct WidgetMap {
    WidgetMap();
    ~WidgetMap();
    std::unique_ptr<SaverRenderer> renderer;
    SaverImage image;
    bool showing=false;
    void configure(const Config& config);
    bool submit(HWND host,const Model& model,const Config& config,const Grid& grid);
    bool submitWindow(HWND target,const Model& model,const Config& config,const RECT& area,const ManualMap& manual);
    bool take();
    void reset();
};
struct ScreenSaver {
    ScreenSaver();
    ~ScreenSaver();
    HWND window=nullptr,owner=nullptr;
    RECT display{};
    POINT mouse{};
    bool wasHidden=false,leaving=false;
    Layout desktop;
    bool liveMotion=false,ticking=false,ready=false;
    SaverImage image;
    std::unique_ptr<SaverRenderer> renderer;
    COLORREF background=0;
    bool open(HWND host,const RECT& work,Model& model,bool hidden,const SaverStyle& style);
    void close(Model& model);
    void update(const Model& model,const Config& settings);
    void presentNext();
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp);
};
#endif
}
