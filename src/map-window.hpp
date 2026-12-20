#pragma once
#include "screensaver.hpp"
#include "map-search.hpp"

namespace hud {
constexpr UINT mapEvent=WM_APP+31;
enum MapAction { RefreshMap, CloseMap, MapSettings, MapSaver, MapQuit, ChangeReading, ChangeMode, RedrawMap, ChangeDensity, ChangeAge, SaveWindow, ToggleGroup, TogglePriority, ToggleSounds, ToggleAll, ToggleAlerts, ToggleTopography, ToggleWaterways };

// The tray owns the configuration and feeds. This window owns only its
// navigation, transient focus and the renderer for the current view.
struct StreetLoader;
struct ContourLoader;
struct MapWindow {
    std::shared_ptr<StreetLoader> streets;
    std::shared_ptr<ContourLoader> contours;
    void stopContours();
    void updateContours(const Config& c);
    void stopStreets();
    void updateStreets(const Config& c);
    HWND window=nullptr;
    WidgetMap map;
    wstring flightLedger;
    bool readings=false,alertFilter=false;
    static Grid fitReadings(int w,int h,int dpi,int density,const Config& source);
    Grid readingGrid() const;
    Metric focus=Count;
    ManualMap manual;
    static bool supports(Metric id);
    void toggleGroup(Config& config,Mode group);
    Config selection(const Config& prefs) const;
    bool open(HWND host,const Config& prefs,const RECT& work);
    bool rememberSize(Config& config) const;
    void close();
    void rememberReports(const Model& model,const Config& config,Tick utc);
    void submit(const Model& model,const Config& active);
    void refresh();
    using Deadlines=std::array<Tick,ReadingEnd>;
    void indicate(ReadingSet fetching,ReadingSet waiting,Deadlines times);
    static wstring sources(Metric id);
    static wstring estimate(const Config& c,Tick deadline,Tick utc);
private:
    struct Finder {
        HWND edit=nullptr,list=nullptr;
        RECT box{};
        bool active=false,needReports=false,wantOnline=false,failed=false;
        int index=0,first=0,visible=0,hover=-1,down=-1;
        unsigned serial=0,request=0,pendingShip=0;
        Tick typed=0,nextAir=0,nextSea=0;
        wstring query;
        search::Results live,rows,shipCache;
        Tick shipCacheUntil=0;
        Place shipOrigin;
        bool movingOnly=false;
        std::shared_ptr<search::Atlas> atlas;
        std::future<std::shared_ptr<search::Atlas>> building;
        std::future<search::Reply> online,cityWork;
        // Independent workers let a ship lookup and a city lookup finish
        // in either order. Only the current text can populate the list.
        wstring cityText,sentCity,cachedCity;
        Language sentLanguage=Language::English,cachedLanguage=Language::English;
        search::Results cities;
        Tick nextCity=0;
        bool wantCity=false,pendingEnter=false;
        bool busy()const{
            return wantCity || wantOnline || building.valid() || needReports ||
                   (online.valid() && request==serial);
        }
        Metric provider=Count;
        bool parks=false;
        Place origin;
        Language language=Language::English;
    } finder;
    search::History history;
    static LRESULT CALLBACK searchControl(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
    void startSearch();
    void stopSearch();
    void typeSearch();
    void checkSearch();
    void searchLayout();
    void showMatches();
    void chooseMatch(int index);
    void paintMatches(HDC dc,RECT r);
    void searchKey(UINT code);
    std::unique_ptr<Surface> cards;
    struct Row { Mode group; Metric id; int y; int overlay=0; };
    vector<Row> rows;
    std::bitset<ModeCount> expanded;
    ReadingSet fetching,waiting;
    Deadlines deadlines{};
    bool clockHover=false;
    using FactKey=std::pair<Metric,wstring>;
    struct CachedFacts { RegistryFacts facts; Tick until; };
    std::map<FactKey,CachedFacts> facts;
    std::future<RegistryFacts> lookup;
    FactKey looking{};
    Tick lookupAt=0;
    ReadingSet factBusy,baseBusy;
    void updateFacts(ReadingSet& pending,ReadingSet& queued,Deadlines& times);
    bool inInspector(POINT p,const RECT& bounds)const;
    struct Pan {
        int w=0,h=0;
        vector<uint32_t> center,frame,outer;
        int outerW=0,outerH=0;
        double scale=1,milesPerPixel=0;
        RasterView streets,contours,shore;
        int corner=8;
        vector<std::pair<int,uint32_t>> legend;
        Place origin,destination;
        bool dirty=true;
        void project();
        void begin(const SaverImage& image);
        void present(HDC dc,const RECT& plot);
    } pan;
    POINT pointer{-1,-1},dragStart{},dragDelta{};
    Place home,location,newsTown;
    RECT slider{},ageSlider{},homeButton{};
    int minutes=defaultReportMinutes;
    bool mapPressed=false,panning=false,sliding=false;
    int density=defaultDensity;
    void moveSlider(int x);
    void panTo(POINT pt);
    void recenter();
    RECT plotRect() const;
    bool insidePlot(POINT point) const;
    const MapPicks::Mark* pick(POINT point) const;
    void highlight(HDC dc) const;
    void select(POINT point);
    HWND host=nullptr;
    const Config* prefs=nullptr;
    HFONT normal=nullptr,bold=nullptr,icons=nullptr;
    int dpi=96,width=0,height=0,side=0,top=0,first=0,last=0;
    wstring pressedLink;
    int offset=0,limit=0,hover=-1,pressed=-1,cursor=-1,wheel=0;
    int rightPressed=-1;
    struct Entry { int command; wstring title,shortcut; bool checked; };
    vector<Entry> items;
    int openMenu=0,choice=-1;
    RECT dropdown{};
    bool collapsed=false,glass=false,dragging=false;
    int grab=0;
    RECT area{},thumb{},file{},mode{};
    int px(int x) const {return MulDiv(x,dpi,96);}
    const wchar_t* tr(const wchar_t* key) const {return prefs->tr(key);}
    void fonts();
    void layout();
    void scroll(int y);
    void scrollReport(int y);
    void dragReport(int y);
    int hit(POINT pt) const;
    void act(int id);
    void popup(int id);
    void dismiss();
    void choose(int index);
    void drawMenu(HDC dc);
    void paint(HDC dc,RECT damage);
    void paintContent(HDC dc,RECT damage);
    void chrome(HDC dc);
    void key(UINT key);
    LRESULT message(UINT msg,WPARAM wp,LPARAM lp);
    static LRESULT CALLBACK procedure(HWND,UINT,WPARAM,LPARAM);
};
}
