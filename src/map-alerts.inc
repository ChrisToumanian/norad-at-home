// Shared by the live map, search and the individual geographic cards.
// Roles are useful even on a quiet day. They are not evidence of an active call.
namespace {
class SignalText {
    wstring text;
public:
    explicit SignalText(wstring s):text(std::move(s)){
        CharUpperBuffW(text.data(),DWORD(text.size()));
        for(auto& ch:text)if(!iswalnum(ch))ch=L' ';
        auto end=std::unique(text.begin(),text.end(),[](wchar_t a,wchar_t b){return a==L' ' && b==L' ';});
        text.erase(end,text.end());
        text=L" "+text+L" ";
    }
    bool any(std::initializer_list<const wchar_t*> words)const{
        for(auto word:words)if(text.find(wstring(L" ")+word+L" ")!=wstring::npos)return true;
        return false;
    }
    bool responseRole()const{
        return any({L"RESCUE",L"SEARCH AND RESCUE",L"EMS",L"EMT",L"MEDEVAC",L"PARAMEDIC",
                    L"AMBULANCE",L"MEDICAL RESPONSE",L"POLICE",L"SHERIFF",L"COAST GUARD",
                    L"FIRE DEPT",L"FIRE DEPARTMENT",L"FIRE SERVICE",L"FIREFIGHTER",L"FIRE BRIGADE",
                    L"FIRE TRUCK",L"FIRE ENGINE",L"FIRE DISPATCH",L"EMERGENCY SERVICES",
                    L"EMERGENCY MANAGEMENT",L"EMERGENCY OPERATIONS",L"CIVIL DEFENSE",L"RED CROSS"});
    }
    bool incident()const{
        if(any({L"TEST",L"DRILL",L"EXERCISE",L"TRAINING",L"ALL CLEAR",L"NO EMERGENCY",
                L"NO DISTRESS",L"NOT AN EMERGENCY",L"NON EMERGENCY",L"FALSE ALARM"}))return false;
        return any({L"MAYDAY",L"SOS",L"EMERGENCY",L"DISTRESS",L"MAN OVERBOARD",L"NEED HELP",
                    L"SEND HELP",L"EVACUATION",L"WILDFIRE",L"TORNADO",L"FLASH FLOOD",
                    L"FLOOD WARNING",L"HURRICANE WARNING",L"TSUNAMI WARNING",L"SEVERE THUNDERSTORM WARNING"});
    }
};

wstring field(const Contact& p,const wchar_t* title){
    for(auto list:{&p.fields,&p.extraFields})
        for(auto& f:*list)if(f.title==title)return f.value;
    return {};
}
}

// APRS symbol codes are case sensitive. For example /P is police and \P
// is parking. A bare ambiguous code from an incomplete feed is insufficient.
bool responseSymbol(wchar_t table,wchar_t code){
    if(!code)return false;
    if(table==L'/')return wcschr(L"!+:Pacdfho",code)!=nullptr;
    if(table==L'\\')return wcschr(L"!'CQcftwxyz",code)!=nullptr;
    if((table>=L'A' && table<=L'Z') || (table>=L'0' && table<=L'9'))
        return code==L'!' || code==L'c' || code==L'z' || (table==L'A' && code==L'a');
    return false;
}

bool alertObject(Metric id,const Contact& p,Tick now){
    if(id==Aprs && p.utc+900<=now)return false;
    if(id==Alerts)return p.utc>now;
    if(id==FlightRestrictions){
        const auto slot=p.restriction?p.restriction->next(now):nullptr;
        return slot && slot->start<=now;
    }
    if(id==LaunchBar)return p.cautionUntil>now;
    if(p.responder || p.alertSignal || p.cautionUntil>now)return true;
    switch(id){
    case Parks: // Reference geography, like the built-in place labels.
    case Wildfires:case Fires:case Lightning:case Outages:
    case RadioWx: // Dedicated hazard broadcast service.
        return true;
    case Quakes:return p.strength>=4.5;
    case Volcano:{
        SignalText level(p.subtitle+L" "+field(p,L"AVIATION"));
        return level.any({L"ADVISORY",L"WATCH",L"WARNING",L"YELLOW",L"ORANGE",L"RED"});
    }
    case Road:{
        SignalText event(p.name); // Never match an incident by a street name.
        return event.incident() || event.any({L"COLLISION",L"ACCIDENT",L"CRASH",L"WRONG WAY",
            L"OVERTURNED",L"FIRE",L"HAZARD",L"HAZMAT",L"FLOODING",L"RESCUE",L"AMBULANCE",
            L"TRAFFIC BREAK",L"SIGALERT",L"SIG ALERT",L"ROAD CLOSURE",L"LANE CLOSURE",
            L"HIT AND RUN",L"TRAFFIC HAZARD",L"TC",L"TRFC COLLISION"});
    }
    case Rail:{
        SignalText role(p.name+L" "+field(p,L"TYPE"));
        SignalText status(field(p,L"Status")+(p.localOnly?L" "+p.subtitle:L""));
        return role.responseRole() || role.any({L"FIRE TRAIN",L"RELIEF TRAIN",L"RESCUE TRAIN"}) ||
               status.incident() || status.any({L"DERAILMENT",L"COLLISION",L"EVACUATED"});
    }
    case Aprs:case Repeater:{
        wstring text=p.name+L" "+p.subtitle;
        if(p.aprs)text+=L" "+p.aprs->text;
        SignalText radio(std::move(text));
        return radio.responseRole() || radio.incident() ||
               radio.any({L"ARES",L"RACES",L"SKYWARN",L"SKY WARN",L"EMCOMM",L"EMCOM",
                          L"EOC",L"SAR",L"SATERN",L"DISASTER RESPONSE",L"STORM SPOTTER"});
    }
    case Metar:{
        // Only the report before the remarks, where an old storm may also be named.
        SignalText wx(p.subtitle.substr(0,p.subtitle.find(L" RMK ")));
        return wx.any({L"TS",L"TSRA",L"TSGR",L"TSRAGR",L"VCTS",L"FC",L"TORNADO",L"SQ",L"VA",L"FZRA"});
    }
    case Satellites:{
        // SAR on a satellite normally means synthetic aperture radar.
        SignalText mission(p.name+L" "+p.subtitle);
        return mission.any({L"COSPAS",L"SARSAT",L"SEARCH AND RESCUE",L"DISASTER MONITORING"});
    }
    // No incident signal in routine station, cable, plant or reservoir records.
    // Do not infer an emergency from an object's proximity or its owner.
    default:return false;
    }
}

// Keep the source snapshots intact so disabling the filter restores them
// immediately. Small cards can pull matching reports from the reserve list.
void Model::prepareCards(const Config& c){
    filtered.reset();
    if(!c.alertsOnly || c.browsingMap)return;
    auto cards=std::make_shared<AlertCards>();
    if(c.on(Aircraft)){
        const auto& planes=air.feed.mapPlanes.empty()?air.feed.planes:air.feed.mapPlanes;
        for(auto& plane:planes)if(plane.emergencyService() && (!c.governmentAircraftOnly || plane.government) &&
                plane.miles<=FlightGrid::radius && cards->planes.size()<FlightGrid::limit)
            cards->planes.push_back(plane);
    }
    if(c.on(Marine)){
        const auto& all=c.hideStationary?marine.feed.mapMoving:marine.feed.mapShips;
        for(auto& ship:all.empty()?marine.ships():all)
            if(ship.emergencyService() && cards->ships.size()<MarineGrid::limit)cards->ships.push_back(ship);
    }
    if(c.on(Satellites)){
        auto& sky=satellites.sky;
        for(auto& sat:sky.mapObjects.empty()?sky.objects:sky.mapObjects){
            Contact p;p.name=sat.name;if(auto purpose=sat.purpose())p.subtitle=purpose;
            if(alertObject(Satellites,p,viewUtc))cards->sky.push_back(sat);
            if(cards->sky.size()>=mapHighlightLimit)break;
        }
    }
    for(auto& [id,v]:instruments){
        if(!c.on(id) || !mapSource(id) || v.offline || id==Alerts || id==Parks ||
           id==Planets || id==Juno || id==Orbitals)continue;
        if(id==PollutionMap && v.airField && v.airField->values[v.airField->peak]>=151)continue;
        auto& compact=cards->instruments[id];
        compact.stamp=v.stamp;compact.kind=v.kind;compact.range=v.range;
        if(v.kind==Instrument::Map || v.kind==Instrument::World || newsReading(id)){
            for(auto* list:{&v.points,&v.mapExtras})for(auto& p:*list){
                if(compact.points.size()>=mapHighlightLimit)break;
                if(alertObject(id,p,viewUtc))compact.points.push_back(p);
            }
        }
        if(compact.points.empty()){
            compact.offline=true;
            compact.headline=L"No matching alerts";
        }else{
            compact.caption=v.caption;compact.legend=v.legend;
            compact.warning=v.warning;compact.alertUntil=v.alertUntil;
        }
    }
    filtered=std::move(cards);
}
