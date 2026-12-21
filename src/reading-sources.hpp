#pragma once
#include "instruments.hpp"

namespace hud {
// The card's current item takes precedence over the general data page.
// Resolve links while painting so clicks use the same item the user saw.
// Nothing is fetched on hover, and fallback URLs never contain user data.
inline ReportLink readingSource(Metric id,const Model& model,const Contact* item=nullptr){
    if(item){
        if(item->localOnly)return {};
        const ReportLink* overview=nullptr;
        for(const auto& source:item->sources){
            if(!reportUrl(source.url))continue;
            if(source.url.rfind(L"https://fairgazette.com/s/",0)!=0)return source;
            if(!overview)overview=&source;
        }
        if(overview)return *overview;
    }
    switch(id){
    case GenerationMix:case Renewables:
        return {L"California ISO",L"https://www.caiso.com/todays-outlook/supply"};
    case PowerGrid:case GridCapacity:case GridForecast:
        return {L"California ISO",L"https://www.caiso.com/todays-outlook/demand"};
    case Plants:return {L"WRI",L"https://www.wri.org/research/global-database-power-plants"};
    case Water:return {L"California DWR",L"https://cdec.water.ca.gov/"};
    case Economies:return {L"World Bank",L"https://data.worldbank.org/indicator/NY.GDP.MKTP.CD"};
    case Outages:return {L"IODA",L"https://ioda.inetintel.cc.gatech.edu/"};
    case Cables:return {L"TeleGeography",L"https://www.submarinecablemap.com/"};
    case Adapter:return {L"Public IP",L"https://www.ipify.org/"};

    case TotalPlanes:{
        // A user-supplied aircraft.csv can replace this aggregate.
        auto it=model.instruments.find(id);
        if(it==model.instruments.end() || it->second.caption!=L"adsb.lol")return {};
        [[fallthrough]];
    }
    case Aircraft:case AirEmergency:
        return {L"ADS-B",L"https://www.adsb.lol/live"};
    case FlightRestrictions:return {L"FAA",L"https://tfr.faa.gov/"};
    case Marine:{
        const auto& ships=model.cardShips();
        if(ships.empty())return {};
        switch(ships[model.marine.index%ships.size()].source){
        case ShipSource::Volunteer:return {L"Open Waters AIS",L"https://openwaters.io/"};
        case ShipSource::Kystverket:return {L"Kystverket",L"https://www.kystverket.no/en/"};
        case ShipSource::BarentsWatch:return {L"BarentsWatch",L"https://www.barentswatch.no/en/"};
        case ShipSource::Digitraffic:return {L"Fintraffic",L"https://www.digitraffic.fi/en/marine-traffic/"};
        default:return {L"AISHub",L"https://www.aishub.net/"};
        }
    }
    case Chokepoints:return {L"IMF PortWatch",L"https://portwatch.imf.org/"};
    case Rail:
        if(!item)return {};
        if(finnishRail({L"",item->lat,item->lon}))return {L"Fintraffic",L"https://www.digitraffic.fi/en/railway-traffic/"};
        return {L"Amtraker",L"https://amtraker.com/"};
    case Road:
        if(!item)return {};
        if(item->lat>=47)return {L"DriveBC",L"https://www.drivebc.ca/"};
        return {L"California Highway Patrol",L"https://media.chp.ca.gov/"};

    case Weather:case Weekly:case Snow:case Pressure:case SolarPotential:
        return {L"Open-Meteo",L"https://open-meteo.com/"};
    case AirQuality:case PollutionMap:return {L"CAMS",L"https://open-meteo.com/en/docs/air-quality-api"};
    case Radar:return {L"RainViewer",L"https://www.rainviewer.com/"};
    case Stations:case Metar:return {L"NOAA AWC",L"https://aviationweather.gov/"};
    case Alerts:return {L"NWS",L"https://www.weather.gov/"};
    case Quakes:case TotalQuakes:return {L"USGS",L"https://earthquake.usgs.gov/earthquakes/map/"};
    case Volcano:return {L"USGS",L"https://volcanoes.usgs.gov/"};
    case Fires:return {L"NASA FIRMS",L"https://firms.modaps.eosdis.nasa.gov/"};
    case Wildfires:return {L"NIFC",L"https://data-nifc.opendata.arcgis.com/"};
    case Lightning:return {L"WxAlerts",L"https://wxalerts.org/"};
    case Ocean:return {L"NOAA NDBC",L"https://www.ndbc.noaa.gov/"};
    case Tides:return {L"NOAA CO-OPS",L"https://tidesandcurrents.noaa.gov/"};
    case Radiation:return {L"BfS",L"https://www.imis.bfs.de/geoportal/"};
    case NaturalEvents:return {L"NASA EONET",L"https://eonet.gsfc.nasa.gov/"};
    case Disasters:return {L"GDACS",L"https://www.gdacs.org/"};
    case Parks:return {L"OpenStreetMap",L"https://www.openstreetmap.org/"};
    case Declination:return {L"NOAA",L"https://www.ncei.noaa.gov/products/world-magnetic-model"};

    case Repeater:return {L"HearHam",L"https://hearham.com/"};
    case RadioWx:return {L"NOAA Weather Radio",L"https://www.weather.gov/nwr/"};
    case HF:return {L"N0NBH",L"https://www.hamqsl.com/solar.html"};
    case Aprs:
        if(item && item->aprs){
            if(item->aprs->source==AprsReport::Csv)return {};
            if(item->aprs->source==AprsReport::Stream)return {L"APRS-IS",L"https://www.aprs-is.net/"};
        }
        return {L"APRS World",L"https://aprs.world/"};
    case Towers:return {L"HIFLD cell towers",L"https://services1.arcgis.com/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_CellularTowers/FeatureServer/0"};
    case Broadcast:
        if(!item || item->fields.empty())return {};
        if(item->fields.front().unit==L"kHz")return {L"HIFLD AM",L"https://services1.arcgis.com/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_AM_Transmission_Towers/FeatureServer/0"};
        return {L"HIFLD FM",L"https://services1.arcgis.com/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_FM_TransTowers/FeatureServer/0"};

    case LaunchBar:return {L"Launch Library 2",L"https://thespacedevs.com/llapi"};
    case Satellites:case TotalSats:case HamPass:case TrainsSky:
        return {L"CelesTrak",L"https://celestrak.org/NORAD/elements/"};
    case Iss:case CrewStations:case Orbitals:
        return {L"CelesTrak",L"https://celestrak.org/NORAD/elements/table.php?GROUP=stations"};
    case SpaceWx:return {L"NOAA SWPC",L"https://www.swpc.noaa.gov/"};
    case Moon:case Sun:case Planets:case Daylight:case StarChart:
        return {L"Astronomy Engine",L"https://github.com/cosinekitty/astronomy"};
    case Meteors:return {L"International Meteor Organization",L"https://www.imo.net/"};
    case Asteroids:return {L"NASA CNEOS",L"https://cneos.jpl.nasa.gov/ca/"};
    case Voyager:case Juno:return {L"JPL Horizons",L"https://ssd.jpl.nasa.gov/horizons/"};
    case Dsn:return {L"NASA DSN",L"https://eyes.nasa.gov/apps/dsn-now/"};
    default:return {};
    }
}
}
