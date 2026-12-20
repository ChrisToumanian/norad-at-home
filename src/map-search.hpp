#pragma once
#include "full-map.hpp"

namespace hud::search {
// Atlas labels are independent of feeds. Only the park catalog needs a
// reading switch. Keep the index out of the renderer's per-frame work.
enum Kind { City, Region, Airport, Peak, Lookout, Park, Report, Catalog };
struct Label {
    Place place;
    Kind kind;
    wstring folded;
    unsigned rank=0;
    wstring parkId{};
};
using Atlas=vector<Label>;
wstring fold(const wstring& value);
void addPlaces(Atlas& out,const Place& origin);
void addParks(Atlas& out,Language language);
struct Result {
    Place place;
    Kind kind=Report;
    MapKey key{};
    std::shared_ptr<const Contact> report{};
    int rank=0;
    double miles=0;
};
using Results=vector<Result>;
Results localPlaces(const Atlas& atlas,const Place& origin,const wstring& query);
Results reports(const Model& model,const Config& config,const wstring& query,RecentFixes recent={});
// Record only the latest observation per vehicle. The renderer shares an
// immutable snapshot of tracks missing from the current feed.
struct History {
    using Id=std::pair<Metric,unsigned>;
    std::map<Id,std::shared_ptr<const Contact>> saved;
    Tick air=0,sea=0,rail=0,prune=0;
    size_t ships=0;
    bool government=false,moving=false;
    ReadingSet enabled{};
    void refresh(const Model& model,const Config& config,ManualMap& manual,Tick utc);
};
Results catalog(const wstring& query,const Config& config);
void combine(Results& matches,Results more);
void center(ManualMap& manual,Place& location,const Result& hit,const MapPicks& frame);
struct Online {
    Metric type=Count;
    wstring path;
    wstring more{},shipName{};
};
Online lookup(const wstring& text,const Config& config);
struct Reply {
    Results results;
    unsigned retry=0;
    bool failed=false;
};
Reply fetch(Online request,Config config,const wstring& ledger);
Reply decode(Metric type,const string& body,Config config,Tick utc);
string requestData(Metric type,const wstring& path,unsigned& retry);
AircraftFeed flightPositions(const string& body,const Place& center);
MarineFeed vesselPositions(const string& body,const Place& center,Tick utc);
}
