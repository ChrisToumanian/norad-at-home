#include "instruments.hpp"
#ifndef __APPLE__
#include <shellscalingapi.h>
#endif
#include <numeric>

namespace hud {
wstring playbackTime(double seconds){
    if(!std::isfinite(seconds)||seconds<0||seconds>7*86400)return L"";
    int s=int(seconds);
    return s>=3600?format(L"%d:%02d:%02d",s/3600,s/60%60,s%60):format(L"%02d:%02d",s/60,s%60);
}

static bool contains(const vector<Metric>& v,Metric id) {
    return std::find(v.begin(),v.end(),id)!=v.end();
}
bool Layout::shows(Metric id) const {
    auto has=[&](const Panel& p){
        if(id==LaunchBar)return p.launch;
        if(id==MusicBar)return p.music;
        if(id==GraphBar)return p.graph!=Count;
        if(id==MeterBar)return p.meter!=Count;
        if(p.timeBar && barGroup(id)==Clock)return true;
        if(p.cooling && barGroup(id)==Temperatures)return true;
        if(p.network && id==Adapter)return true;
        return p.focus==id || p.graph==id || p.meter==id || p.auxiliary==id || contains(p.side,id);
    };
    if(std::any_of(strips.begin(),strips.end(),has))return true;
    if(panels.empty())return strips.empty()?has(*this):focus==id || contains(side,id);
    return std::any_of(panels.begin(),panels.end(),has);
}

// Only use the current sample, cached feeds and existing 30-sample history.
// The detail column moves with the primary reading and takes no slots if empty.
void Model::details(Panel& p,const Config& c) const {
    if(p.sideCount()>=2 || p.focus==Count || extra(p.focus))return;
    auto add=[&](const wstring& title,wstring value,wstring unit=L""){
        if(!value.empty() && p.sideCount()<4)p.details.push_back({c.tr(title),std::move(value),std::move(unit)});
    };
    const auto id=p.focus;
    const auto& r=sample[id];
    if(id==Weekly || id==Weather){
        if(sample.week.empty())return;
        auto day=sample.week.front();
        if(id==Weekly)for(const auto& d:sample.week){
            day.high=std::max(day.high,d.high);
            day.low=std::min(day.low,d.low);
            day.rain=std::max(day.rain,d.rain);
        }
        auto unit=c.temperatureUnit();
        add(id==Weekly?L"7d HIGH":L"HIGH",std::to_wstring(c.degrees(day.high)),unit);
        add(id==Weekly?L"7d LOW":L"LOW",std::to_wstring(c.degrees(day.low)),unit);
        if(day.rain>=0)add(id==Weekly?L"7d RAIN":L"RAIN",std::to_wstring(day.rain),L"%");
    }else if(id==Satellites){
        if(satellites.status(utcSeconds()))return;
        const auto& objects=cardSatellites();
        for(size_t i=0;i<objects.size() && p.details.size()<3;++i){
            if(i!=satellites.index%objects.size())add(objects[i].name,format(L"%.0f",objects[i].miles),c.tr(L"MI"));
        }
    }else if(id==SystemInfo){
        for(const auto& row:sample.info.rows)
            if(row.key==L"BLD" || row.key==L"THR" || row.key==L"RATE")add(row.key,row.value);
    }else if((id==Disk || id==Ram) && r.capacityGiB>0){
        auto size=[&](const wchar_t* key,double gib){
            if(gib>=1024)add(key,format(L"%.2f",gib/1024),L"TiB");
            else add(key,format(gib>=100?L"%.0f":L"%.1f",gib),L"GiB");
        };
        size(L"TOTAL",r.capacityGiB);
        size(L"USED",r.capacityGiB*r.value/100);
        size(L"FREE",r.capacityGiB*(1-r.value/100));
    }else if(history[id].size()>=2 && (id==Cpu||id==Gpu||id==Rx||id==Tx||id==Processes||id==Audio)){
        const auto& values=history[id];
        auto stat=[&](const wchar_t* title,double value){
            if(id==Rx || id==Tx){
                Reading rate;
                traffic(rate,value,id==Rx);
                add(title,rate.digits,rate.unit);
            }else add(title,format(L"%.0f",value),r.unit);
        };
        auto limits=std::minmax_element(values.begin(),values.end());
        if(id!=Cpu)stat(L"30s PEAK",*limits.second);
        stat(L"30s AVG",std::accumulate(values.begin(),values.end(),0.)/values.size());
        stat(L"30s MIN",*limits.first);
    }
}

bool Layout::swapCompanions(){
    // Companion slots contain independent metrics only. A contact's fields
    // are in Panel::details and must follow their parent across the grid.
    vector<int> occupied;
    for(int i=0;i<int(companions.size());++i)if(!companions[i].empty())occupied.push_back(i);
    int n=int(occupied.size());
    if(!n)return false;
    int first=random(n);
    auto& a=companions[occupied[first]];
    auto& b=companions[occupied[n==1?first:(first+1+random(n-1))%n]];
    if(n==1 && a.size()<2)return false;
    int i=random(int(a.size()));
    int j=n>1?random(int(b.size())):(i+1+random(int(a.size())-1))%int(a.size());
    std::swap(a[i],b[j]);
    return true;
}

void Model::shuffleOnce(const Config& c){
    if(layout.grid.dashboard())return;
    // Move the sections already on screen, without advancing the reading
    // queue, releasing Hold, or restarting any automatic timers.
    auto rearrange=[&](auto& slots){
        if(slots.size()<2)return;
        auto before=slots;
        std::shuffle(slots.begin(),slots.end(),layout.rng);
        if(slots==before)std::rotate(slots.begin(),slots.begin()+1,slots.end());
    };
    layout.manuallyPlaced=!c.shuffle;
    if(layout.grid.capacity()==1){
        rearrange(layout.side);
        if(layout.sideCount())layout.flip=!layout.flip;
        layout.bands=!layout.bands;
    }else{
        rearrange(layout.order);
        rearrange(layout.stripOrder);
        if(c.theme())layout.swapCompanions();
        if(layout.panels.size()==1 && layout.panels.front().sideCount())
            layout.reversed[0]=!layout.reversed[0];
    }
    arrange(c);
    if(layout.grid.capacity()>1)layout.moveStrip();
}

// A 1x1 uses the same two independent wide slots as a larger grid when
// compact readings are present. Keep the launch tracker's native rotation
// when there are no extra bars and no explicit bar selection.
bool Model::customBars(const Config& c) const{
    if(c.fullMap || layout.grid.dashboard() || layout.grid.capacity()>1 || (layout.focus==Count && (layout.graph!=Count || layout.meter!=Count)))return true;
    if(layout.preview!=Count && c.wideReading(layout.preview))return true;
    if(c.locks.any())for(int i=0;i<ReadingEnd;i++)
        if(c.locks[i] && c.wideReading(Metric(i)))return true;
    return std::any_of(sample.extraViews.begin(),sample.extraViews.end(),compactInstrument);
}
void Layout::mixWaiting(vector<Panel>& bars,size_t visible)const{
    if(bars.size()<=visible+1)return;
    std::minstd_rand order(rotationSeed);
    std::shuffle(bars.begin()+visible,bars.end(),order);
}
void Model::chooseBars(const Config& c,Channels& used){
    auto& bars=layout.strips;
    const auto& grid=layout.grid;
    const size_t capacity=grid.columns*grid.lanes();
    vector<Panel> rotating;
    ReadingSet claimed;
    auto offer=[&](Metric id,bool fixed=false){
        if(id==Count || claimed[barGroup(id)] || !c.readingOn(id))return;
        Panel bar;
        switch(barGroup(id)){
            case LaunchBar:bar.launch=strip.visible();break;
            case MusicBar:bar.music=sample.song.available();break;
            case Clock:bar.timeBar=true;break;
            case Temperatures:bar.cooling=sample.cooling.available();break;
            case Adapter:bar.network=sample.adapter.available();break;
            case GraphBar:case MeterBar:{
                auto selected=id==GraphBar?layout.graph:layout.meter;
                if(selected==Count || used[selected] || claimed[selected]){
                    selected=Count;
                    for(auto candidate:{Cpu,Ram,Gpu,Rx,Tx,Processes,Idle,Audio,Battery,Disk}){
                        if(used[candidate] || claimed[candidate] || sample[candidate].digits.empty())continue;
                        if(id==GraphBar?candidate!=Disk:sample[candidate].percent){selected=candidate;break;}
                    }
                }
                if(selected!=Count){
                    if(id==GraphBar)bar.graph=selected;else bar.meter=selected;
                    claimed.set(selected);
                }
                break;
            }
            default:
                if(used[id])return;
                if(extra(id)){
                    if(!instruments.count(id))return;
                    bar.auxiliary=id;
                }else if(id<=Idle && !sample[id].digits.empty()){
                    if(c.meter && sample[id].percent)bar.meter=id;
                    else if(c.graph && id!=Disk)bar.graph=id;
                }
        }
        // Only requested or pinned readings reserve space while unavailable.
        if(bar.empty()){
            if(!fixed)return;
            bar.auxiliary=id;
        }
        claimed.set(barGroup(id));
        if(fixed){if(bars.size()<capacity)bars.push_back(bar);}
        else rotating.push_back(bar);
    };
    // A direct user request may preview a different reading temporarily.
    // Shuffle and automatic rotation can only replace unreserved slots.
    if(c.wideReading(layout.preview))offer(layout.preview,true);
    if(c.locks.any())for(int i=0;i<ReadingEnd;i++)
        if(c.locks[i] && c.wideReading(Metric(i)))offer(Metric(i),true);
    if(strip.urgent && strip.visible())offer(LaunchBar,true);
    offer(LaunchBar);offer(MusicBar);
    offer(c.on(Temperatures)?Temperatures:Fans);
    offer(c.on(LocalDate)?LocalDate:c.on(Clock)?Clock:Uptime);
    offer(Adapter);
    if(grid.capacity()==1 || bars.size()+rotating.size()<capacity ||
        std::any_of(sample.extraViews.begin(),sample.extraViews.end(),compactInstrument)){
        if(layout.preferGraph){offer(GraphBar);offer(MeterBar);}
        else{offer(MeterBar);offer(GraphBar);}
    }
    for(auto id:sample.extraViews)if(compactInstrument(id))offer(id);
    if(!grid.dashboard() && extra(auxiliary) && bars.size()+rotating.size()<capacity)offer(auxiliary);
    // Spare lanes in a wide grid can show other active signals.
    for(auto id:{Cpu,Ram,Gpu,Rx,Tx,Processes,Idle,Audio,Battery})
        if(c.wideReading(id) && (grid.dashboard() || bars.size()+rotating.size()<capacity))offer(id);
    const size_t free=capacity-bars.size();
    layout.overflow=free && rotating.size()>free;
    if(layout.overflow){
        // Mix only the waiting list. Each tick still replaces a single
        // unlocked bar and never changes the order of the visible slots.
        if(!grid.dashboard())layout.mixWaiting(rotating,free);
        const auto& next=rotating[(layout.overflowStep+free)%rotating.size()];
        layout.nextBar=next.network?Adapter:next.auxiliary;
    }
    for(size_t i=0;i<std::min(free,rotating.size());++i){
        // Round-robin replacement changes just one unlocked slot per tick.
        auto step=layout.overflow?layout.overflowStep:0;
        auto start=(step+free-1-i)/free;
        bars.push_back(rotating[(i+start*free)%rotating.size()]);
    }
    for(auto& bar:bars)for(auto id:{bar.auxiliary,bar.meter,bar.graph})if(id!=Count)used.set(id);
}

static bool fullPanel(Metric id){return id==PollutionMap || id==EventLog || newsReading(id);}

// Keep the column, highlighted marker and name on a single report.
void Model::readingDetails(Panel& p,const Config& c,Tick now) const {
    if(fullPanel(p.focus)){p.side.clear();p.details.clear();return;}
    auto row=[&](const wchar_t* title,wstring value,const wchar_t* unit){
        p.details.push_back({c.tr(title),std::move(value),unit});
    };
    if(extra(p.focus)){
        auto it=instruments.find(p.focus);
        if(it==instruments.end())return;
        const auto& v=card(p.focus);
        if(!v.links.empty()){
            p.side.clear();
            const auto& a=v.links[v.pick(viewUtc)];
            if(a.rate>0){
                auto unit=a.rate>=1e6?L"Mb/s":a.rate>=1000?L"kb/s":L"b/s";
                double rate=a.rate/(a.rate>=1e6?1e6:a.rate>=1000?1000:1);
                auto value=format(L"%.*f",rate==std::floor(rate)?0:rate>=100?1:2,rate);
                row(a.receiving?L"DOWNLINK":L"UPLINK",value,unit);
            }
            if(a.power<0)row(L"RX POWER",format(L"%.0f",a.power),L"dBm");
            if(a.power>0)row(L"TX POWER",format(L"%.1f",a.power),L"kW");
            row(L"AZIMUTH",format(L"%03d",int(std::round(a.azimuth))%360),L"°");
            row(L"ELEVATION",format(L"%02d",int(std::round(a.elevation))),L"°");
            return;
        }
        auto fields=v.fields;
        if(!v.points.empty()){
            const auto& pt=v.points[v.pick(viewUtc)];
            if(pt.restriction){
                const auto& area=*pt.restriction;
                auto window=area.next(viewUtc);
                if(!window)return;
                p.side.clear();
                row(L"NOTAM",area.id,L"");
                row(L"START",c.timeLabel(window->start,true),L"");
                row(L"EXPIRES",c.timeLabel(window->end,true),L"");
                if(!area.altitude.empty())row(L"ALTITUDE",c.tr(area.altitude),L"");
                return;
            }
            if(!pt.fields.empty())fields=pt.fields;
            if(p.focus==Parks){
                fields.push_back({L"DISTANCE",format(pt.miles<100?L"%.1f":L"%.0f",pt.miles),L"MI"});
                fields.push_back({L"BEARING",format(L"%03u",unsigned(pt.bearing+.5)%360),L"°"});
            }
            if(v.kind==Instrument::Map && pt.utc && (pt.utc<=viewUtc || pt.aprs) && fields.size()<4){
                // An APRS sender's clock can be slightly ahead. Keep its
                // sidebar reserved even if the comment is the only data.
                Tick age=viewUtc>pt.utc?viewUtc-pt.utc:0;
                fields.push_back({L"AGE",std::to_wstring(age/60),L"min"});
            }
            if(pt.utc && pt.utc>viewUtc && v.kind!=Instrument::Map && !v.deadline && fields.size()<4)
                fields.insert(fields.begin(),{L"T−",remaining(pt.utc,viewUtc),L""});
        }
        if(!fields.empty()){
            p.side.clear();
            for(auto& f:fields){
                if(p.details.size()==4)break;
                row(f.instant && f.title.empty()?c.zoneLabel():f.title.c_str(),f.text(c),f.unit.c_str());
            }
        }
        return;
    }
    if(p.focus==Marine){
        if(marine.status(now) || cardShips().empty())return;
        const auto& ship=cardShips()[marine.index%cardShips().size()];
        if(ship.speed>=0)row(L"SPEED",format(L"%.1f",ship.speed),L"KT");
        if(ship.track>=0)row(L"COURSE",format(L"%03d",int(std::round(ship.track))%360),L"°");
        else if(ship.heading>=0)row(L"HEADING",format(L"%03d",int(std::round(ship.heading))%360),L"°");
        if(ship.length>0)row(L"LENGTH",std::to_wstring(ship.length),L"m");
        if(auto category=ship.category())row(L"VESSEL TYPE",c.tr(category),L"");
        else if(ship.type)row(L"AIS TYPE",std::to_wstring(ship.type),L"");
        if(!p.details.empty())p.side.clear();
        return;
    }
    if(p.focus!=Aircraft || air.status(now) || cardFlights().empty())return;
    const auto& plane=cardFlights()[air.index%cardFlights().size()];
    if(plane.altitudeFt)row(L"ALTITUDE",std::to_wstring(*plane.altitudeFt),L"FT");
    if(plane.groundSpeedKt)row(L"GND SPEED",std::to_wstring(*plane.groundSpeedKt),L"KT");
    if(plane.verticalFpm){
        int rate=*plane.verticalFpm;
        row(L"VERT SPEED",format(rate>0?L"+%d":L"%d",rate),L"FPM");
    }
    if(plane.track>=0)row(L"TRACK",format(L"%03d",int(std::round(plane.track))%360),L"°");
    if(!p.details.empty())p.side.clear();
}

bool Model::spanPlot(const Panel& p,const Config& c) const {
    if(fullPanel(p.focus))return true;
    auto skin=c.theme();
    if(!skin || p.focus==Count)return false;
    // Reserve the margins of the projection for short telemetry only. Keep
    // long names, scrolling comments and detailed NOTAMs in their own bank.
    if(p.sideCount()){
        auto arrangement=skin->layouts[p.focus][p.flip];
        if(!p.side.empty() || (arrangement!=Skin::Track && arrangement!=Skin::Vector) ||
           p.focus==Aprs || p.focus==FlightRestrictions)return false;
        for(auto& d:p.details)if(d.title.size()>16 || d.value.size()>10 || d.unit.size()>6)return false;
    }
    if(p.focus==Aircraft||p.focus==Marine||p.focus==Satellites)return true;
    auto it=instruments.find(p.focus);
    if(it==instruments.end())return false;
    switch(it->second.kind){
    case Instrument::Map:case Instrument::Precipitation:case Instrument::StationTrack:return true;
    case Instrument::World:case Instrument::Lunar:case Instrument::Jovian:
    case Instrument::Planetary:case Instrument::Chart:case Instrument::Equalizer:
    case Instrument::Solar:case Instrument::Mix:return !p.sideCount();
    default:return false;
    }
}

void Model::arrange(const Config& c,Tick now){
    auto& cells=layout.panels;
    auto& bars=layout.strips;
    const auto& grid=layout.grid;
    cells.clear();bars.clear();layout.nextBar=Count;
    layout.details.clear();
    if(grid.capacity()<=1 && !grid.dashboard()){
        if(layout.preview==Count || c.wideReading(layout.preview))
            for(int i=0;i<EndMetric;i++)if(c.locks[i] && !c.wideReading(Metric(i)) && c.on(Metric(i)) && (extra(Metric(i)) || layout.focus==Metric(i))){
                layout.focus=Metric(i);break;
            }
        Channels claimed;
        if(customBars(c)){
            if(layout.focus!=Count)claimed.set(layout.focus);
            chooseBars(c,claimed);
            layout.side.erase(std::remove_if(layout.side.begin(),layout.side.end(),
                [&](Metric id){return claimed[id];}),layout.side.end());
            if(layout.bands && bars.size()==2)std::swap(bars[0],bars[1]);
        }else layout.overflow=false;
        readingDetails(layout,c,now);
        layout.widePlot=spanPlot(layout,c);
        layout.grid.stacks.strips=0;
        layout.order.clear();layout.stripOrder.clear();layout.sources.clear();
        layout.companions.clear();layout.cycleSlot=0;
        return;
    }
    Channels used;
    auto available=[&](Metric id){
        if(id==Count || !c.on(id) || used[id])return false;
        if(extra(id))return instruments.count(id)!=0;
        if(id==SystemInfo)return !sample.info.rows.empty();
        if(id==Weekly)return !sample.week.empty();
        return id==Aircraft || id==Satellites || id==Marine || !sample[id].digits.empty();
    };
    auto promote=[&](Metric id){
        if(int(cells.size())==grid.capacity() || c.wideReading(id) || !available(id))return;
        cells.emplace_back().focus=id;
        used.set(id);
    };
    // Retain logical slots across samples. Promoting the new focus to the
    // front of a freshly built list would shift every instrument after it.
    auto& sources=layout.sources;
    if(sources.size()>size_t(grid.capacity()))sources.resize(grid.capacity());
    auto reserve=[&](Metric target){
        if(!available(target) || c.wideReading(target) || contains(sources,target))return;
        if(int(sources.size())<grid.capacity()){sources.push_back(target);return;}
        auto slot=std::find_if(sources.begin(),sources.end(),[&](Metric id){return !available(id) || c.wideReading(id);});
        if(slot==sources.end()){
            // Prefer a number that can move to a side column. Keep large-only
            // instruments on screen when the grid can accommodate them.
            auto rank=[&](Metric id){
                if(c.locks[id])return 3;
                if(id==Aircraft || id==Satellites || id==Marine || extra(id))return 2;
                return id==SystemInfo || id==Weather || id==Weekly?1:0;
            };
            size_t best=layout.cycleSlot%sources.size();
            for(size_t i=1;i<sources.size();++i){
                size_t candidate=(layout.cycleSlot+i)%sources.size();
                if(rank(sources[candidate])<rank(sources[best]))best=candidate;
            }
            if(c.locks[sources[best]] && layout.preview!=target)return;
            slot=sources.begin()+best;
            layout.cycleSlot=best+1;
        }
        *slot=target;
    };
    for(int i=0;i<EndMetric;i++)if(c.locks[i])reserve(Metric(i));
    reserve(layout.focus);
    for(auto id:sources)promote(id);
    promote(layout.focus);
    for(auto id:{Aircraft,Satellites,Marine,SystemInfo,Weekly,Weather})promote(id);
    for(auto id:sample.extraViews)promote(id);
    constexpr Metric compact[]{Ram,Disk,Rx,Tx,Cpu,Gpu,Battery,Audio,Processes,Idle};
    for(auto id:compact)promote(id);
    sources.clear();
    for(const auto& p:cells)sources.push_back(p.focus);
    if(cells.empty())cells.emplace_back();
    if(grid.dashboard()){
        // Measure live panels, including the one-column window. Missing
        // sensors should never leave empty rows above a rotating strip.
        layout.grid.usedRows=(int(sources.size())+grid.columns-1)/grid.columns;
    }
    const bool keepPlacement=!grid.dashboard() && (c.shuffle || layout.manuallyPlaced);
    if(layout.order.size()!=cells.size() || !keepPlacement){
        layout.order.resize(cells.size());
        std::iota(layout.order.begin(),layout.order.end(),0);
    }
    chooseBars(c,used);
    if(layout.stripOrder.size()!=bars.size() || !keepPlacement){
        layout.stripOrder.resize(bars.size());
        std::iota(layout.stripOrder.begin(),layout.stripOrder.end(),0);
    }
    vector<Panel> placedBars(bars.size());
    for(size_t i=0;i<bars.size();++i){
        int col=int(i)%grid.columns;
        auto& bar=placedBars[i];
        bar=std::move(bars[layout.stripOrder[i]]);
        bar.innerLeft=col>0;
        bar.innerRight=col<grid.columns-1;
    }
    bars.swap(placedBars);
    // Reserve traffic columns before distributing unrelated system readings.
    for(auto& p:cells)readingDetails(p,c,now);
    // Refill only vacated side slots when a reading changes roles.
    auto& companions=layout.companions;
    companions.resize(cells.size());
    for(size_t i=0;i<cells.size();++i)for(auto id:companions[i]){
        if(fullPanel(cells[i].focus) || !cells[i].details.empty() || !available(id))continue;
        cells[i].side.push_back(id);
        used.set(id);
    }
    auto add=[&](Metric id){
        if(!available(id))return;
        auto slot=std::min_element(cells.begin(),cells.end(),[](const Panel& a,const Panel& b){
            if(fullPanel(a.focus)!=fullPanel(b.focus))return fullPanel(b.focus);
            if(a.details.empty()!=b.details.empty())return a.details.empty();
            return a.side.size()<b.side.size();
        });
        if(fullPanel(slot->focus) || !slot->details.empty() || slot->side.size()>=4)return;
        slot->side.push_back(id);
        used.set(id);
    };
    for(auto id:layout.side)add(id);
    for(auto id:compact)add(id);
    for(size_t i=0;i<cells.size();++i)companions[i]=cells[i].side;
    vector<Panel> ordered(cells.size());
    for(size_t i=0;i<cells.size();++i){
        auto& p=cells[layout.order[i]];
        p.compact=true;
        if(grid.capacity()>2 && p.focus!=Aircraft && p.focus!=Marine)details(p,c);
        p.flip=layout.flip!=bool(i%2);
        if(keepPlacement && layout.reversed[i])p.flip=!p.flip;
        p.widePlot=spanPlot(p,c);
        int x=int(i)%grid.columns;
        if(grid.corner&1)x=grid.columns-1-x;
        p.innerLeft=x>0;
        p.innerRight=x<grid.columns-1;
        ordered[i]=std::move(p);
    }
    cells.swap(ordered);
    // Pack a frame with no side readings at its natural width. Keep the
    // same 13-unit gutter and anchor any unused area at the far edge.
    // A strip can move over a column independently. Keep each instrument
    // inside its own column in that case so its neighbor cannot overlap it.
    if(grid.dashboard() || grid.rows>1 || bars.empty())for(int first=0;first<int(cells.size());first+=grid.columns){
        float offset=0;
        for(int i=first;i<std::min(first+grid.columns,int(cells.size()));++i){
            auto& p=cells[i];
            bool reverse=grid.corner&1;
            float saved=(p.sideCount()||p.widePlot)?0:p.right()-p.left()-Panel::instrument;
            p.shift=reverse?offset+saved:-offset;
            offset+=saved;
        }
    }
    layout.arrangeStacks(keepPlacement);
}
void Layout::arrangeStacks(bool shuffle){
    auto& stacks=grid.stacks;
    if(grid.dashboard()){stacks.strips=0;return;}
    if(grid.rows==1){
        // One strip can sit on either side of its own instrument. Two
        // straddle it. Keep the choice stable between shuffle ticks.
        int count=int(strips.size());
        if(count==stacks.strips && shuffle)return;
        stacks.strips=count;
        for(int col=0;col<grid.columns;col++){
            auto& positions=stacks.before[col];
            positions[0]=shuffle && col<count && col+grid.columns>=count?random(2):0;
            positions[1]=1;
        }
        return;
    }
    // Packed multi-row instruments can cross a column boundary.
    if(!shuffle || int(panels.size())<grid.capacity() ||
       std::any_of(panels.begin(),panels.end(),[](const Panel& p){return p.shift!=0;})){
        stacks.strips=0;
        return;
    }
    if(stacks.strips==int(strips.size()))return;
    stacks.strips=int(strips.size());
    for(int col=0;col<grid.columns;++col){
        const int n=(stacks.strips+grid.columns-1-col)/grid.columns;
        auto& positions=stacks.before[col];
        positions.fill(grid.rows);
        for(int i=0;i<n;++i){
            if(n>grid.rows)positions[i]=(2*i+1)*(grid.rows+1)/(2*n);
            else positions[i]=(i+(col%2))*grid.rows/n;
        }
    }
}
bool Layout::moveStrip(){
    auto& stacks=grid.stacks;
    if(!stacks.strips)return false;
    struct Move {int col,lane,row;};
    vector<Move> choices;
    for(int i=0;i<stacks.strips;++i){
        int col=i%grid.columns,lane=i/grid.columns;
        const auto& positions=stacks.before[col];
        // Leave an instrument between strips whenever there is room.
        int gap=grid.lanes()<=grid.rows+1?1:0;
        int lo=lane?positions[lane-1]+gap:0;
        int hi=i+grid.columns<stacks.strips?positions[lane+1]-gap:grid.rows;
        if(positions[lane]>lo)choices.push_back({col,lane,positions[lane]-1});
        if(positions[lane]<hi)choices.push_back({col,lane,positions[lane]+1});
    }
    if(choices.empty())return false;
    auto move=choices[random(int(choices.size()))];
    stacks.before[move.col][move.lane]=move.row;
    return true;
}
Metric Layout::choose(const vector<Metric>& pool,Metric old){
    if(pool.empty()) return Count;
    if(pool.size()==1) return pool.front();
    auto n=pool[random(int(pool.size()))];
    if(n==old) {
        auto i=std::find(pool.begin(),pool.end(),old)-pool.begin();
        n=pool[(i+1+random(int(pool.size())-1))%pool.size()];
    }
    return n;
}
void Layout::settle(Tick now) {
    moveAt=now+delay(grid.capacity()>1?2:3);focusAt=now+delay(5);
    graphAt=now+delay(10);meterAt=now+delay(8);
    stripAt=now+delay(4);stackAt=now+delay(3);sideAt=now+delay(1);quietUntil=0;
}
bool Layout::update(const Config& c,const Sample& sample,Tick now,bool next) {
    vector<Metric> pool,percent,live,small;
    // The text summary belongs only in the full instrument, never a graph or side cell.
    if(c.on(SystemInfo)&&!sample.info.rows.empty())pool.push_back(SystemInfo);
    if(c.on(Weekly)&&!sample.week.empty())pool.push_back(Weekly);
    for(Metric id:{Cpu,Ram,Disk,Rx,Tx,Gpu,Battery,Processes,Audio,Idle,Weather}){
        if(!c.on(id)||sample[id].digits.empty()) continue;
        if(!c.wideReading(id))pool.push_back(id);
        if(sample[id].percent) percent.push_back(id);
        if(id!=Weather) {
            small.push_back(id);
            if(id!=Disk) live.push_back(id);
        }
    }
    if(c.on(Aircraft))pool.push_back(Aircraft);
    if(c.on(Satellites))pool.push_back(Satellites);
    if(c.on(Marine))pool.push_back(Marine);
    for(auto id:sample.extraViews)if(c.on(id) && !compactInstrument(id))pool.push_back(id);
    if(now>=previewUntil || !c.readingOn(preview))preview=Count;
    if(contains(pool,preview)){focus=preview;focusAt=previewUntil;}
    else if(grid.capacity()==1)for(auto id:pool)if(c.locks[id]){focus=id;break;}
    if(!c.graph) live.clear();
    if(!c.meter) percent.clear();
    if(!contains(pool,focus)) {
        focus=pool.empty()?Count:pool.front();
        queue.clear();
    }
    if(!contains(percent,meter))meter=percent.empty()?Count:percent.front();
    if(!contains(live,graph))graph=live.empty()?Count:live.front();
    if(c.shuffle || grid.dashboard())manuallyPlaced=false;
    if(!c.shuffle && !manuallyPlaced){flip=bands=false;side.clear();reversed.fill(false);}
    side.erase(std::remove_if(side.begin(),side.end(),[&](Metric id){return !contains(small,id);}),side.end());
    for(Metric id:{Ram,Disk,Rx,Tx,Cpu,Gpu,Battery,Audio,Processes,Idle})
        if(side.size()<4 && contains(small,id) && !contains(side,id))side.push_back(id);
    if(intervalSeconds!=c.switchSeconds){
        intervalSeconds=c.switchSeconds;
        settle(now);
    }
    if(held && !next) return false;
    const bool expanded=grid.dashboard() || grid.capacity()>1;
    if(expanded && !next && now<quietUntil)return false;
    auto changed=[&](){
        if(expanded)quietUntil=now+std::min<Tick>(3000,delay(1));
        return true;
    };
    auto swapPair=[&](vector<int>& slots,bool instruments=false){
        int count=int(slots.size()),a=random(count);
        int b=(a+1+random(count-1))%count;
        if(instruments && grid.columns>1 && grid.rows>1){
            int first=a/grid.columns*grid.columns;
            int width=std::min(grid.columns,count-first);
            int col=a%grid.columns,height=1+(count-1-col)/grid.columns;
            if(width>1 && (height==1 || random(3)!=0))
                b=first+(a-first+1+random(width-1))%width;
            else if(height>1)
                b=col+grid.columns*((a/grid.columns+1+random(height-1))%height);
        }
        std::swap(slots[a],slots[b]);
    };
    if((next || now>=focusAt) && (expanded || focus==Count || !c.locks[focus])) {
        focusAt=now+delay(5+random(3));
        if(expanded && !sources.empty()){
            pool.erase(std::remove_if(pool.begin(),pool.end(),[&](Metric id){return contains(sources,id);}),pool.end());
            if(pool.empty()){
                if(next && !grid.dashboard() && order.size()>1){swapPair(order,true);return changed();}
                return false;
            }
        }else if(pool.size()<2)return false;
        while(!queue.empty() && (!contains(pool,queue.back())||queue.back()==focus))queue.pop_back();
        if(queue.empty()){
            queue=pool;
            std::shuffle(queue.begin(),queue.end(),rng);
            if(queue.back()==focus)std::swap(queue.front(),queue.back());
        }
        focus=queue.back();queue.pop_back();
        return changed();
    }
    if(overflow && !strips.empty() && now>=stripAt){
        ++overflowStep;
        stripAt=now+Tick(c.switchSeconds)*1000;
        return changed();
    }
    // Only waiting readings displace a dashboard slot. This also keeps
    // the graph and meter from trading signals on their independent timers.
    if(grid.dashboard())return false;
    if((expanded || !strips.empty()) && c.shuffle && now>=stripAt){
        stripAt=now+delay(4+random(3));
        if(stripOrder.size()>1){swapPair(stripOrder);return changed();}
    }
    if(c.shuffle && now>=moveAt){
        if(expanded){
            moveAt=now+delay(2+random(2));
            if(order.size()<2)return false;
            swapPair(order,true);
            return changed();
        }
        moveAt=now+delay(3+random(3));
        vector<int> choices;
        if(side.size()>1)choices.push_back(0);
        if(!side.empty())choices.push_back(1);
        if(graph!=Count || meter!=Count || sample.song.available() || sample.cooling.available() ||
           sample.adapter.available() || c.launches || c.timeEnabled())choices.push_back(2);
        if(small.size()>side.size())choices.push_back(3);
        if(choices.size()>1)choices.erase(std::remove(choices.begin(),choices.end(),lastMove),choices.end());
        if(choices.empty())return false;
        lastMove=choices[random(int(choices.size()))];
        if(lastMove==0) {
            int i=random(int(side.size())),j=(i+1+random(int(side.size())-1))%side.size();
            std::swap(side[i],side[j]);
        }else if(lastMove==1)flip=!flip;
        else if(lastMove==2)bands=!bands;
        else{
            vector<Metric> waiting;
            for(auto id:small)if(!contains(side,id))waiting.push_back(id);
            side[random(int(side.size()))]=choose(waiting,Count);
        }
        return true;
    }
    if(c.shuffle && grid.stacks.strips && now>=stackAt){
        stackAt=now+delay(5+random(3));
        if(moveStrip())return changed();
    }
    if(expanded && c.shuffle && now>=sideAt){
        sideAt=now+delay(3+random(2));
        if(c.theme() && random(2) && swapCompanions())return changed();
        vector<int> pairs;
        for(int i=0;i<int(panels.size());++i)
            if(panels[i].sideCount())pairs.push_back(i);
        if(pairs.size()>1)pairs.erase(std::remove(pairs.begin(),pairs.end(),lastMove),pairs.end());
        if(!pairs.empty()){
            lastMove=pairs[random(int(pairs.size()))];
            reversed[lastMove]=!reversed[lastMove];
            return changed();
        }
    }
    if(now>=meterAt) {
        meterAt=now+delay(8+random(5));
        if(expanded)preferGraph=!preferGraph;
        auto old=meter;meter=choose(percent,meter);
        return old!=meter && changed();
    }
    if(now>=graphAt) {
        graphAt=now+delay(9+random(5));
        auto old=graph;graph=choose(live,graph);
        return old!=graph && changed();
    }
    return false;
}
void Model::showSystemInfo(Tick now){
    if(sample.info.rows.empty())return;
    layout.focus=SystemInfo;
    layout.focusAt=now+layout.delay(6);
    firstRow=0;
    nextRowAt=now+4000;
}

void Model::showWeekly(Tick now){
    if(sample.week.empty())return;
    layout.focus=Weekly;
    layout.focusAt=now+layout.delay(6);
}

void Model::showAircraft(Tick now){
    layout.focus=Aircraft;
    layout.focusAt=now+layout.delay(6);
    air.advance(now,true);
}

void Model::showMarine(Tick now){
    layout.focus=Marine;
    layout.focusAt=now+layout.delay(6);
    marine.advance(now,true);
}

void Model::showSatellites(Tick now){
    layout.focus=Satellites;
    layout.focusAt=now+layout.delay(6);
    satellites.index=0;
    satellites.rotateAt=now+3000;
}

bool Model::update(const Config& c,Sample input,Tick now,bool record,bool next) {
    viewUtc=utcSeconds();
    input.extraViews.clear();
    const bool wasAircraft=layout.shows(Aircraft);
    const bool wasMarine=layout.shows(Marine);
    marine.select(c.place,c.hideStationary);
    air.select(c.place,c.governmentAircraftOnly);
    satellites.select(c.place,c.hideStarlink,c.hideNorad);
    prepareCards(c);
    for(const auto& entry:instruments)if(c.on(entry.first)){
        auto id=entry.first;
        if(filtered && filtered->instruments.count(id) && card(id).offline && !c.locks[id] && layout.preview!=id)continue;
        input.extraViews.push_back(id);
    }
    if(layout.shows(Satellites))satellites.advance(now);
    bool driveChanged=false;
    if(c.on(Disk) && !input.drives.empty()){
        auto& drives=input.drives;
        auto selected=std::find_if(drives.begin(),drives.end(),[&](auto& d){return d.shortName==driveId;});
        bool visible=layout.shows(Disk);
        if(selected==drives.end()){
            selected=drives.begin();
            driveAt=now+driveInterval;
        }else if(visible && !layout.held && now>=driveAt){
            if(++selected==drives.end())selected=drives.begin();
            driveAt=now+driveInterval;
        }
        driveChanged=visible && !driveId.empty() && driveId!=selected->shortName;
        if(driveId!=selected->shortName)history[Disk].clear();
        driveId=selected->shortName;
        input[Disk]=*selected;
    }else driveId.clear();
    for(int i=0;i<Count;i++){
        auto id=Metric(i);
        if(!c.on(id))input[i]={};
        if(input[i].digits.empty()){history[i].clear();continue;}
        if(record){
            history[i].push_back(input[i].value);
            if(history[i].size()>30)history[i].pop_front();
        }
    }
    if(!history[Cpu].empty())input[Cpu].note=format(L"%.0f%%",*std::max_element(history[Cpu].begin(),history[Cpu].end()));
    // Translate the display copy only. Cached samples, hardware identifiers
    // and user-assigned drive labels stay intact across language changes.
    for(int i=0;i<Count;i++){
        auto& r=input[i];
        if(r.digits.empty())continue;
        if(c.language==Language::English)continue;
        r.title=c.tr(r.title);
        if(i==Disk){
            if(r.unnamedDrive)r.volumeName=c.tr(L"Local disk");
            r.sideTitle=r.shortName+L" "+r.volumeName;
            r.detail=r.shortName+L" "+c.tr(L"FREE");
        }else{
            r.shortName=c.tr(r.shortName);
            r.sideTitle=c.tr(r.sideTitle);
            r.detail=c.tr(r.detail);
            r.note=c.tr(r.note);
            if(i==Idle)r.unit=r.sideUnit=c.tr(r.unit);
        }
    }
    if(!c.on(Adapter))input.adapter={};
    if(!c.publicIp)input.adapter.publicIp.clear();
    input.cooling.filter(c.mask);
    if(!input.cooling.available() || !sample.cooling.available()){
        coolingStep=0;
        coolingAt=now+5000;
    }else if(now>=coolingAt){
        ++coolingStep;
        coolingAt=now+5000;
    }
    if(!c.nowPlaying)input.song={};
    if(!input.song.available() || sample.song.title!=input.song.title || sample.song.artist!=input.song.artist){
        levels.clear();songSince=now;
    }
    if(record && input.song.available()){
        levels.push_back(input.song.peak);
        if(levels.size()>12)levels.pop_front();
    }
    if(!c.on(SystemInfo))input.info={};
    if(!c.on(Weekly))input.week.clear();
    const bool entering=!layout.shows(SystemInfo)||input.info.rows.size()!=sample.info.rows.size();
    const bool enabled=sample.info.rows.empty()&&!input.info.rows.empty();
    sample=std::move(input);
    bool moved=layout.update(c,sample,now,next);
    if(enabled && layout.preview==Count && !c.locks.any() && !layout.held && !next && layout.focus!=SystemInfo && layout.focus!=Aircraft && layout.focus!=Satellites && layout.focus!=Marine && !extra(layout.focus)){
        showSystemInfo(now);
        moved=true;
    }
    if(wasAircraft)air.advance(now,false);
    if(wasMarine)marine.advance(now,false);
    auxiliary=Count;
    vector<Metric> compactViews;
    for(auto id:sample.extraViews)if(!compactInstrument(id) && (channel(id).group==HardwareGroup || (channel(id).group==InfrastructureGroup && id!=Plants && id!=Water && id!=GenerationMix)) && id!=layout.focus &&
        !instruments.at(id).offline)compactViews.push_back(id);
    if(!compactViews.empty() && (layout.grid.capacity()>1 || layout.graph==Count || (now/8000)%2))
        auxiliary=compactViews[(now/16000)%compactViews.size()];
    arrange(c,now);
    if(!wasAircraft && layout.shows(Aircraft))air.advance(now,true);
    if(!wasMarine && layout.shows(Marine))marine.advance(now,true);
    if(!layout.shows(SystemInfo) || entering || sample.info.rows.size()<=SystemSummary::visible){
        firstRow=0;
        nextRowAt=now+4000;
    }else if(record && !moved && !driveChanged && now>=nextRowAt){
        firstRow=(firstRow+1)%sample.info.rows.size();
        nextRowAt=now+3000;
    }
    return moved||driveChanged;
}

void Grid::pack(const Model& m,const Config& c){
    const auto& layout=m.layout;
    const auto& arranged=layout.grid;
    const bool single=layout.panels.empty();
    const auto& first=single?static_cast<const Panel&>(layout):layout.panels.front();
    // Keep a row while an enabled gauge is waiting for its first sample.
    unsigned gauges=0;
    for(int i=0;i<Count;i++)if(!c.wideReading(Metric(i)))gauges|=c.mask&bit(Metric(i));
    bool waiting=gauges || (layout.strips.empty() &&
        (((c.on(Temperatures)||c.on(Fans)) && !m.sample.cooling.available()) ||
         (c.on(Adapter) && !m.sample.adapter.available())));
    usedRows=first.focus==Count && !waiting?0:single?1:std::min(rows,(int(layout.panels.size())+columns-1)/columns);
    lowerOnly=false;
    stacks.strips=0;
    if(dashboard()){
        usedBars=int(layout.strips.size());
        if(first.focus==Count && usedBars)usedRows=0;
        return;
    }
    if(single && layout.strips.empty()){
        bool meter=layout.meter!=Count;
        bool strip=m.strip.visible() || (m.showSong && m.sample.song.available()) ||
                   (m.showCooling && m.sample.cooling.available()) || (m.showNetwork && m.sample.adapter.available()) ||
                   (m.showTime && c.timeEnabled()) || extra(m.auxiliary) || layout.graph!=Count;
        usedBars=int(meter)+int(strip);
        lowerOnly=usedBars==1 && (layout.bands?meter:strip);
    }else{
        usedBars=std::min(columns*lanes(),int(layout.strips.size()));
        if(arranged.columns==columns && arranged.rows==rows && usedRows==rows &&
           arranged.stacks.strips==usedBars)stacks=arranged.stacks;
    }
}

Grid fitGrid(const Screen& screen,const Config& c){
    const auto& a=screen.work;
    int w=a.right-a.left,h=a.bottom-a.top;
    int cell=std::min({MulDiv(320*c.scale,screen.dpi,9600),w,h});
    if(cell<=0)return {};
    Grid grid{cell,std::clamp(c.columns,1,std::min(maxGrid,w/cell)),
                   std::clamp(c.rows,1,maxGrid),c.corner};
    while(grid.rows>1 && grid.height()>h)--grid.rows;
    return grid;
}
RECT anchor(RECT work,int width,int height,int corner,int margin){
    int mx=std::clamp(margin,0,std::max(0,int(work.right-work.left-width)/2));
    int my=std::clamp(margin,0,std::max(0,int(work.bottom-work.top-height)/2));
    int x=(corner&1)?work.right-mx-width:work.left+mx;
    int y=(corner&2)?work.bottom-my-height:work.top+my;
    return {x,y,x+width,y+height};
}
#ifndef __APPLE__
static BOOL CALLBACK monitorCallback(HMONITOR m,HDC,LPRECT,LPARAM ptr){
    MONITORINFOEXW info{};
    info.cbSize=sizeof(info);
    UINT x=96,y=96;
    if(GetMonitorInfoW(m,&info)){
        GetDpiForMonitor(m,MDT_EFFECTIVE_DPI,&x,&y);
        reinterpret_cast<vector<Screen>*>(ptr)->push_back({info.szDevice,info.rcWork,x,(info.dwFlags&MONITORINFOF_PRIMARY)!=0});
    }
    return TRUE;
}
vector<Screen> screens(){
    vector<Screen> list;
    EnumDisplayMonitors(nullptr,nullptr,monitorCallback,reinterpret_cast<LPARAM>(&list));
    std::stable_partition(list.begin(),list.end(),[](auto& m){return m.primary;});
    return list;
}
#endif
}
