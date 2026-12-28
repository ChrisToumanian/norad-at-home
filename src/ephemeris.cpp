#include "instruments.hpp"
#include <astronomy/astronomy.h>

namespace hud {
namespace {
constexpr double epoch=11644473600.+946728000.;
SYSTEMTIME calendar(Tick seconds){
    auto n=seconds*10000000;
    FILETIME ft{DWORD(n),DWORD(n>>32)};
    SYSTEMTIME st{};FileTimeToSystemTime(&ft,&st);return st;
}
wstring hhmm(double hours){
    int n=(int(std::round(hours*3600))%86400+86400)%86400;
    return format(L"%02d:%02d:%02d",n/3600,n/60%60,n%60);
}
wstring gridCode(double lat,double lon){
    double x=std::clamp((lon+180)/2,0.,179.999999),y=std::clamp(lat+90,0.,179.999999);
    return format(L"%lc%lc%d%d%lc%lc",L'A'+int(x/10),L'A'+int(y/10),int(x)%10,int(y)%10,
        L'a'+int((x-int(x))*24),L'a'+int((y-int(y))*24));
}
// WMM potential, sea-level WGS84, Schmidt semi-normalized associated Legendre functions.
double magnetic(double lat,double lon,double year){
    static constexpr struct Coef {int n,m;double g,h,dg,dh;} coeff[]{
#include <stations/wmm.inc>
    };
    double phi=std::clamp(lat,-89.999,89.999)*deg,lambda=lon*deg;
    double e2=.00669437999014,n=6378.137/sqrt(1-e2*sin(phi)*sin(phi));
    double x=n*cos(phi),z=n*(1-e2)*sin(phi),rho=hypot(x,z),theta=90*deg-atan2(z,x);
    auto potential=[&](double t,double a,double r){
        double p[13][13]{};p[0][0]=1;
        double total=0,dt=year-2025;
        for(auto k:coeff){
            int i=k.n,j=k.m;
            if(i==j)p[i][j]=(2*j-1)*sin(t)*p[i-1][j-1];
            else p[i][j]=((2*i-1)*cos(t)*p[i-1][j]-(i==1?0:(i+j-1)*p[i-2][j]))/(i-j);
            double norm=j?2:1;
            for(int f=i-j+1;f<=i+j;f++)norm/=f;
            total+=pow(6371.2/r,i+1)*sqrt(norm)*p[i][j]*
                ((k.g+k.dg*dt)*cos(j*a)+(k.h+k.dh*dt)*sin(j*a));
        }
        return total;
    };
    constexpr double d=1e-6;
    double north=potential(theta+d,lambda,rho)-potential(theta-d,lambda,rho);
    double east=(potential(theta,lambda-d,rho)-potential(theta,lambda+d,rho))/sin(theta);
    double down=potential(theta,lambda,rho*(1+d))-potential(theta,lambda,rho*(1-d));
    double delta=phi+theta-90*deg;
    return atan2(east,north*cos(delta)+down*sin(delta))/deg;
}
#ifdef __APPLE__
// Ask the OS for daylight saving rules at the instant being displayed.
struct Zone {wstring city;ZoneId info;};
vector<Zone> zones(){
    return {{L"Tokyo",{"Asia/Tokyo"}},{L"London",{"Europe/London"}},
            {L"New York",{"America/New_York"}},{L"Los Angeles",{"America/Los_Angeles"}},
            {L"Berlin",{"Europe/Berlin"}},{L"Sydney",{"Australia/Sydney"}},
            {L"Singapore",{"Asia/Singapore"}},{L"Mumbai",{"Asia/Kolkata"}},
            {L"São Paulo",{"America/Sao_Paulo"}},{L"Cape Town",{"Africa/Johannesburg"}}};
}
#else
struct Zone {wstring city;DYNAMIC_TIME_ZONE_INFORMATION info;};
vector<Zone> zones(){
    struct City {const wchar_t* zone;const wchar_t* city;};
    static const City choices[]={{L"Tokyo Standard Time",L"Tokyo"},{L"GMT Standard Time",L"London"},
        {L"Eastern Standard Time",L"New York"},{L"Pacific Standard Time",L"Los Angeles"},
        {L"W. Europe Standard Time",L"Berlin"},{L"AUS Eastern Standard Time",L"Sydney"},
        {L"Singapore Standard Time",L"Singapore"},{L"India Standard Time",L"Mumbai"},
        {L"E. South America Standard Time",L"São Paulo"},{L"South Africa Standard Time",L"Cape Town"}};
    vector<Zone> result;
    DYNAMIC_TIME_ZONE_INFORMATION info{};
    for(DWORD i=0;EnumDynamicTimeZoneInformation(i,&info)==ERROR_SUCCESS;i++)
        for(auto& city:choices)if(!wcscmp(city.zone,info.TimeZoneKeyName))result.push_back({city.city,info});
    return result;
}
#endif
}
namespace {
    struct SkyStar {int ra,dec,mag;const wchar_t* name;};
    struct SkyEdge {unsigned short a,b;};
    struct SkyGroup {const wchar_t* name;int begin,end,rank;};
    #include <sky/catalog.inc>
}

// Around the Earth the chart covers the full sphere. West/east wrap at
// the local zenith, north is up, and the nadir is hidden behind Earth.
// All bodies and constellation segments use the same frame and epoch.
WorldSky worldSky(const Place& p,Tick utc){
    WorldSky sky;
    if(!p.valid() || !utc)return sky;
    auto time=Astronomy_TimeFromDays((double(utc)-epoch)/86400.);
    auto rotation=Astronomy_Rotation_EQJ_HOR(&time,Astronomy_MakeObserver(p.lat,p.lon,0));
    if(rotation.status!=ASTRO_SUCCESS)return sky;
    auto chart=[&](astro_vector_t vector,float magnitude){
        auto v=Astronomy_RotateVector(rotation,vector);
        return WorldSky::Dot{float(std::atan2(-v.y,-v.z)/(180*deg)),
                             float(-std::atan2(v.x,std::hypot(v.y,v.z))/(90*deg)),magnitude};
    };
    struct Body {astro_body_t id;const wchar_t* name;};
    for(auto body:{Body{BODY_SUN,L"Sun"},Body{BODY_MOON,L"Moon"},Body{BODY_MERCURY,L"Mercury"},
                   Body{BODY_VENUS,L"Venus"},Body{BODY_MARS,L"Mars"},Body{BODY_JUPITER,L"Jupiter"},
                   Body{BODY_SATURN,L"Saturn"},Body{BODY_URANUS,L"Uranus"},Body{BODY_NEPTUNE,L"Neptune"}}){
        auto v=Astronomy_GeoVector(body.id,time,ABERRATION);
        if(v.status==ASTRO_SUCCESS)sky.bodies.push_back({chart(v,0),body.name});
    }
    for(auto& star:catalog){
        astro_spherical_t pos{ASTRO_SUCCESS,star.dec/1e4,star.ra/1e4,1};
        auto point=chart(Astronomy_VectorFromSphere(pos,time),star.mag/100.f);
        sky.stars.push_back(point);
        if(*star.name && star.mag<=135)sky.bright.push_back({point,star.name});
    }
    for(auto group:groups){
        StarView::Figure figure;
        figure.name=group.name;figure.score=group.rank;
        for(int i=group.begin;i<group.end;++i){
            auto [a,b]=edges[i];
            auto from=sky.stars[a],to=sky.stars[b];
            // Split a line crossing the seam into its two visible ends.
            if(std::abs(from.x-to.x)>1){
                float dx=from.x>to.x?2.f:-2.f;
                to.x+=dx;figure.lines.push_back({from,to});
                to.x-=dx;from.x-=dx;
            }
            figure.lines.push_back({from,to});
        }
        sky.figures.push_back(std::move(figure));
    }
    return sky;
}

// J2000 sky vertices are shared by the stars and constellation lines.
// Transform once per minute, independent of the display clock's time zone.
Instrument starChart(const Place& p,Tick utc){
    if(!p.valid())return {};
    auto time=Astronomy_TimeFromDays((double(utc)-epoch)/86400.);
    auto observer=Astronomy_MakeObserver(p.lat,p.lon,0);
    auto rotation=Astronomy_Rotation_EQJ_HOR(&time,observer);
    if(rotation.status!=ASTRO_SUCCESS)return {};
    Instrument v;v.kind=Instrument::StarDome;v.stamp=utc;
    v.sky=std::make_shared<StarView>();
    auto& sky=*v.sky;
    auto target=[&](const wchar_t* name,double alt,double az,double mag){
        if(alt<=0 || !std::isfinite(mag))return;
        Contact pt;pt.name=name;pt.lat=alt;pt.lon=az;pt.strength=mag;
        pt.fields={{L"OBJECT",name,L""},{L"ELEVATION",format(L"%.1f",alt),L"°"},
                   {L"AZIMUTH",format(L"%03d",int(std::round(az))%360),L"°"},
                   {L"APP. MAG",format(L"%+.1f",mag),L""}};
        v.points.push_back(std::move(pt));
    };
    struct Body {astro_body_t id;const wchar_t* name;};
    for(auto body:{Body{BODY_SUN,L"Sun"},Body{BODY_MOON,L"Moon"},Body{BODY_MERCURY,L"Mercury"},
                   Body{BODY_VENUS,L"Venus"},Body{BODY_MARS,L"Mars"},Body{BODY_JUPITER,L"Jupiter"},
                   Body{BODY_SATURN,L"Saturn"}}){
        auto eq=Astronomy_Equator(body.id,&time,observer,EQUATOR_OF_DATE,ABERRATION);
        if(eq.status!=ASTRO_SUCCESS)continue;
        auto hz=Astronomy_Horizon(&time,observer,eq.ra,eq.dec,REFRACTION_NORMAL);
        if(body.id==BODY_SUN)sky.sunAltitude=hz.altitude;
        if(hz.altitude<=0)continue;
        auto light=Astronomy_Illumination(body.id,time);
        if(light.status!=ASTRO_SUCCESS)continue;
        // Daytime maps still show the geometry, but keep washed-out objects
        // out of the highlighted list. This is a clear-sky approximation.
        if(body.id!=BODY_SUN && body.id!=BODY_MOON &&
            (sky.sunAltitude>=0 || (sky.sunAltitude>-6 && light.mag>0)))continue;
        target(body.name,hz.altitude,hz.azimuth,light.mag);
    }
    std::array<StarView::Dot,std::size(catalog)> dots{};
    std::array<double,std::size(catalog)> altitude{};
    for(size_t i=0;i<std::size(catalog);++i){
        auto s=catalog[i];
        astro_spherical_t pos{ASTRO_SUCCESS,s.dec/1e4,s.ra/1e4,1};
        auto vec=Astronomy_RotateVector(rotation,Astronomy_VectorFromSphere(pos,time));
        auto hz=Astronomy_HorizonFromVector(vec,REFRACTION_NORMAL);
        altitude[i]=hz.status==ASTRO_SUCCESS?hz.lat:-90;
        if(altitude[i]<=0)continue;
        double r=1-hz.lat/90,az=hz.lon*deg;
        dots[i]={float(-r*std::sin(az)),float(-r*std::cos(az)),s.mag/100.f};
        if(s.mag<=350)sky.stars.push_back(dots[i]);
        if(*s.name && hz.lat>=5 && sky.sunAltitude<-4 && (sky.sunAltitude<-9 || s.mag<=60))
            target(s.name,hz.lat,hz.lon,s.mag/100.);
    }
    for(auto group:groups){
        StarView::Figure figure;
        double total=0;
        for(int i=group.begin;i<group.end;++i){
            auto [a,b]=edges[i];
            if(altitude[a]<=0 || altitude[b]<=0)continue;
            figure.lines.push_back({dots[a],dots[b]});
            total+=(altitude[a]+altitude[b])*.5;
        }
        if(figure.lines.empty() || figure.lines.size()*2<size_t(group.end-group.begin))continue;
        figure.name=group.name;
        figure.score=total/figure.lines.size()+12*(3-group.rank)+
                     12.*figure.lines.size()/(group.end-group.begin);
        // Serpens has two separate figures. Show its name only once.
        auto it=std::find_if(sky.figures.begin(),sky.figures.end(),[&](const auto& f){return f.name==figure.name;});
        if(it==sky.figures.end())sky.figures.push_back(std::move(figure));
        else{
            it->score=std::max(it->score,figure.score);
            it->lines.insert(it->lines.end(),figure.lines.begin(),figure.lines.end());
        }
    }
    std::stable_sort(sky.figures.begin(),sky.figures.end(),[](auto& a,auto& b){return a.score>b.score;});
    auto score=[](const Contact& point){return point.strength+std::max(0.,20-point.lat)*.085;};
    std::stable_sort(v.points.begin(),v.points.end(),[&](auto& a,auto& b){return score(a)<score(b);});
    if(v.points.size()>7)v.points.resize(7);
    v.headline=sky.sunAltitude>=0?L"DAY":sky.sunAltitude>-12?L"TWILIGHT":L"NIGHT";
    return v;
}

void clocks(Series& all,const Config& c,Tick utc){
    const auto& p=c.place;
    double days=(double(utc)-epoch)/86400;
    auto d=calendar(utc);
    auto shown=c.displayTime(utc);
    auto time=format(L"%02d:%02d:%02d",shown.wHour,shown.wMinute,shown.wSecond);
    auto& z=all[Zulu];z.headline=time;z.caption=c.zoneLabel();
    z.legend=format(L"%04d-%02d-%02d",shown.wYear,shown.wMonth,shown.wDay);
    // GPS time is continuous. The last UTC leap second was at the end of 2016.
    constexpr Tick leaps[]={46828800,78364800,109900800,173059200,252028800,315187200,346723200,393984000,425520000,
        457056000,504489600,551750400,599184000,820108800,914803200,1025136000,1119744000,1167264000};
    auto gps=utc>unixBase+315964800?utc-unixBase-315964800:0;
    auto offset=std::upper_bound(std::begin(leaps),std::end(leaps),gps)-std::begin(leaps);
    gps+=offset;
    auto& week=all[GpsWeek];week.headline=std::to_wstring(gps/604800);week.unit=L"GPS";week.caption=L"SECONDS";
    week.legend=std::to_wstring(gps%604800);week.add(L"DAY",std::to_wstring((gps/86400)%7));
    week.add(L"GPS − UTC",std::to_wstring(offset),L"s");
    auto& j=all[Julian];j.headline=format(L"%.5f",days+2451545);j.caption=L"MJD";j.legend=format(L"%.4f",days+51544.5);
    double gmst=std::fmod(280.46061837+360.98564736629*days+.000387933*pow(days/36525,2),360.);
    auto& ls=all[Sidereal];ls.headline=hhmm((gmst+p.lon)/15);ls.legend=L"LMST";ls.caption=p.name;
    ls.add(L"GREENWICH",hhmm(gmst/15));
    z.add(L"JULIAN",j.headline);z.add(L"GPS WEEK",week.headline);z.add(L"SIDEREAL",ls.headline);
    auto& pos=all[Position];pos.headline=format(L"%+.4f°",p.lat);pos.unit=format(L"%+.4f°",p.lon);
    pos.caption=p.name;pos.legend=L"WGS84";
    auto& loc=all[Locator];loc.headline=gridCode(p.lat,p.lon);loc.caption=p.name;loc.legend=L"MAIDENHEAD";
    loc.add(L"LAT",pos.headline);loc.add(L"LON",pos.unit);pos.add(L"GRID",loc.headline);
    auto& opposite=all[Antipode];opposite.headline=L"12437";opposite.unit=L"MI";opposite.caption=L"ANTIPODE";opposite.legend=L"20 015 km";
    opposite.add(L"LAT",format(L"%+.4f°",-p.lat));opposite.add(L"LON",format(L"%+.4f°",p.lon<0?p.lon+180:p.lon-180));
    if(d.wYear>=2025 && d.wYear<2030){
        auto& v=all[Declination];v.caption=p.name;v.legend=L"WMM 2025";
        const auto angle=magnetic(p.lat,p.lon,2025+(double(utc-unixBase)-1735689600.)/(365.25*86400));
        v.headline=format(L"%.2f° %lc",std::abs(angle),angle>=0?L'E':L'W');
        v.add(L"GRID",loc.headline);v.add(L"MODEL",L"2025–30");
    }
    auto& world=all[WorldTime];world.kind=Instrument::Table;world.caption=c.zoneLabel();world.legend=time;
    static auto list=zones();
    for(auto& zone:list){
        SYSTEMTIME local{};
        if(!SystemTimeToTzSpecificLocalTimeEx(&zone.info,&d,&local))continue;
        Contact row;row.name=zone.city;row.subtitle=format(L"%02d:%02d:%02d",local.wHour,local.wMinute,local.wSecond);
        row.fields={{L"DATE",format(L"%02d/%02d",local.wMonth,local.wDay),L""},{c.zoneLabel(),time,L""}};
        world.points.push_back(row);
    }
    world.stamp=1;
}
void ephemeris(Series& out,const Place& p,Tick utc){
    auto t=Astronomy_TimeFromDays((double(utc)-epoch)/86400.);
    auto observer=Astronomy_MakeObserver(p.lat,p.lon,0);
    auto hz=[&](astro_body_t body){
        auto eq=Astronomy_Equator(body,&t,observer,EQUATOR_OF_DATE,ABERRATION);
        return Astronomy_Horizon(&t,observer,eq.ra,eq.dec,REFRACTION_NORMAL);
    };
    auto event=[](Instrument& v,const wchar_t* label,astro_search_result_t r){
        if(r.status==ASTRO_SUCCESS)v.fields.push_back({label,L"",L"",Tick(epoch+r.time.ut*86400+.5)});
        else v.add(label,L"—");
    };
    auto& moon=out[Moon];moon.kind=Instrument::Lunar;
    auto phase=Astronomy_MoonPhase(t).angle;
    auto geo=Astronomy_GeoMoon(t);
    auto dist=std::sqrt(geo.x*geo.x+geo.y*geo.y+geo.z*geo.z)*149597870.7;
    const wchar_t* phases[]={L"NEW",L"WAXING CRESCENT",L"FIRST QUARTER",L"WAXING GIBBOUS",L"FULL MOON",L"WANING GIBBOUS",L"LAST QUARTER",L"WANING CRESCENT"};
    moon.phase=phase;moon.caption=phases[int((phase+22.5)/45)%8];moon.legend=format(L"%.1f%%",50*(1-cos(phase*deg)));
    moon.add(L"DISTANCE",format(L"%.0f",dist),L"km");
    event(moon,L"MOONRISE",Astronomy_SearchRiseSet(BODY_MOON,observer,DIRECTION_RISE,t,1.2));
    event(moon,L"MOONSET",Astronomy_SearchRiseSet(BODY_MOON,observer,DIRECTION_SET,t,1.2));
    moon.add(L"ELEVATION",format(L"%+.1f°",hz(BODY_MOON).altitude));
    auto& solar=out[Sun];solar.kind=Instrument::Solar;
    auto sun=hz(BODY_SUN);solar.angle=sun.azimuth;solar.phase=sun.altitude;
    solar.caption=format(L"AZ %.1f°",sun.azimuth);solar.legend=format(L"EL %+.1f°",sun.altitude);
    event(solar,L"DAWN",Astronomy_SearchAltitude(BODY_SUN,observer,DIRECTION_RISE,t,1,-6));
    event(solar,L"SUNRISE",Astronomy_SearchRiseSet(BODY_SUN,observer,DIRECTION_RISE,t,1));
    event(solar,L"SUNSET",Astronomy_SearchRiseSet(BODY_SUN,observer,DIRECTION_SET,t,1));
    event(solar,L"DUSK",Astronomy_SearchAltitude(BODY_SUN,observer,DIRECTION_SET,t,1,-6));
    auto eq=Astronomy_Equator(BODY_SUN,&t,observer,EQUATOR_OF_DATE,ABERRATION);
    auto& earth=out[Daylight];earth.kind=Instrument::World;earth.phase=eq.dec;earth.angle=(eq.ra-Astronomy_SiderealTime(&t))*15;
    earth.caption=p.name;earth.legend=sun.altitude>0?L"DAY":sun.altitude>-6?L"TWILIGHT":L"NIGHT";
    earth.add(L"SUN LAT",format(L"%+.1f°",eq.dec));earth.add(L"SUN LON",format(L"%+.1f°",std::remainder(earth.angle,360.)));
    earth.add(L"ELEVATION",solar.legend.substr(3));
    // Geometric positions at one instant, independent of the observer's horizon.
    // Keep the planets in orbital order so each has a fixed ring in the diagram.
    Instrument orbits;orbits.kind=Instrument::Planetary;orbits.stamp=utc;
    const wchar_t* planets[]={L"Mercury",L"Venus",L"Earth",L"Mars",L"Jupiter",L"Saturn",L"Uranus",L"Neptune"};
    for(int id=BODY_MERCURY;id<=BODY_NEPTUNE;++id){
        auto s=Astronomy_HelioState(astro_body_t(id),t);
        if(s.status!=ASTRO_SUCCESS)break;
        astro_vector_t pos{s.status,s.x,s.y,s.z,s.t};
        auto coord=Astronomy_Ecliptic(pos);
        if(coord.status!=ASTRO_SUCCESS)break;
        double au=Astronomy_VectorLength(pos);
        double speed=std::hypot(s.vx,s.vy,s.vz)*KM_PER_AU/86400.;
        Contact pt;pt.name=planets[id];pt.lon=coord.elon;pt.lat=coord.elat;
        pt.subtitle=format(L"%.3f AU",au);
        pt.fields={{L"ORBIT SPEED",format(L"%.2f",speed),L"km/s"},
                   {L"ECLIPTIC LON",format(L"%.2f°",pt.lon),L""},
                   {L"ECLIPTIC LAT",std::abs(pt.lat)<.005?L"0.00°":format(L"%+.2f°",pt.lat),L""},
                   {L"LIGHT TIME",format(L"%.2f",au*1440/C_AUDAY),L"min"}};
        orbits.points.push_back(std::move(pt));
    }
    if(orbits.points.size()==std::size(planets))out[Planets]=std::move(orbits);
    struct Shower {const wchar_t* name;double longitude,ra,dec;int before,after;};
    static const Shower showers[]={{L"Quadrantids",283.15,230,49,6,9},{L"Lyrids",32.32,271,34,8,8},
        {L"Eta Aquariids",45.5,338,-1,16,22},{L"Delta Aquariids",127,340,-16,18,22},
        {L"Perseids",140,48,58,26,12},{L"Orionids",208,95,16,19,16},{L"Leonids",235.27,152,22,11,13},
        {L"Geminids",262.2,112,33,10,6},{L"Ursids",270.7,217,76,5,5}};
    auto& shower=out[Meteors];shower.kind=Instrument::Table;
    for(const auto& s:showers){
        double delta=std::remainder(s.longitude-Astronomy_SunPosition(t).elon,360.);
        auto r=Astronomy_SearchSunLongitude(s.longitude,t,370);
        if(r.status!=ASTRO_SUCCESS)continue;
        Contact pt;pt.name=s.name;pt.utc=Tick(epoch+r.time.ut*86400);
        pt.subtitleAt=pt.utc;pt.withDate=true;
        auto h=Astronomy_Horizon(&t,observer,s.ra/15,s.dec,REFRACTION_NORMAL);
        pt.fields={{L"AZIMUTH",format(L"%.0f°",h.azimuth),L""},{L"ELEVATION",format(L"%+.0f°",h.altitude),L""}};
        if(delta<=s.before && delta>=-s.after){
            shower.caption=s.name;shower.legend=L"ACTIVE";
            if(delta<0)shower.fields=pt.fields;
        }
        shower.points.push_back(pt);
    }
    std::sort(shower.points.begin(),shower.points.end(),[](auto& a,auto& b){return a.utc<b.utc;});
    if(!shower.points.empty())shower.deadline=shower.points.front().utc;
    if(shower.caption.empty()){shower.caption=L"NEXT PEAK";shower.showZone=true;}
}
} // namespace hud
