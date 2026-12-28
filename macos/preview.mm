#include "engine.hpp"
#import <Cocoa/Cocoa.h>
#include <cassert>

// Take a copy before handing memory to Core Animation. The next animation
// tick restores and reuses the same working pixels on the render queue.
CGImageRef snapshot(hud::Engine::Image image,bool opaque){
    if(!image.pixels || image.w<=0 || image.h<=0)return nullptr;
    auto data=CFDataCreate(nullptr,(UInt8*)image.pixels,size_t(image.w)*image.h*4);
    auto provider=CGDataProviderCreateWithCFData(data);
    auto rgb=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto alpha=opaque?kCGImageAlphaNoneSkipFirst:kCGImageAlphaPremultipliedFirst;
    auto result=CGImageCreate(image.w,image.h,8,32,image.w*4,rgb,kCGBitmapByteOrder32Little|uint32_t(alpha),
                              provider,nullptr,false,kCGRenderingIntentDefault);
    CGColorSpaceRelease(rgb);CGDataProviderRelease(provider);CFRelease(data);
    return result;
}

namespace hud {
static void save(const char* name,Engine::Image image,bool opaque){
    size_t lit=0,empty=0;
    for(int i=0;i<image.w*image.h;++i){
        if((image.pixels[i]&0xffffff)>0x303030)++lit;
        if(!(image.pixels[i]>>24))++empty;
    }
    assert(lit>500 && (opaque || empty>500));
    auto frame=snapshot(image,opaque);
    NSBitmapImageRep* bitmap=[[NSBitmapImageRep alloc] initWithCGImage:frame];
    CGImageRelease(frame);
    auto path=[NSString stringWithFormat:@"build/previews/%s.png",name];
    auto data=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    assert([data writeToFile:path atomically:YES]);
    fprintf(stderr,"Rendered %s (%d x %d)\n",name,image.w,image.h);
}
int previews(){
    // No provider calls or personal settings in test renders. Reuse a short
    // flight fixture so the map is reproducible even on an offline laptop.
    Config c;
    testSpectrum();
    assert(c.windowed && c.screenSaver.skin==Skin::Quasar && c.skin==Skin::Default);
    for(int id=2;id<=23;++id)assert(!mac::resource(id).empty());
    assert(search::fold(L"São Paulo")==L"SAOPAULO");
    assert(!reportUrl(L"file:///tmp/example") && reportUrl(L"https://example.org/test"));
    {
        auto area=c;area.selectMode(NewsMode);area.browsingMap=area.fullMap=true;
        auto rss=[](const wchar_t* host,const wstring&)->string{
            if(wstring(host)!=L"news.google.com")return {};
            return R"(<rss><channel><item><title><![CDATA[The city opens a new park in Tokyo - Paper]]></title>
                <pubDate>Sun, 20 Dec 2026 10:00:00 GMT</pubDate><source>Paper</source>
                <link>https://news.google.com/rss/articles/72</link></item></channel></rss>)";
        };
        auto news=getViews(GoogleNews,area,parseLaunchTime(L"2026-12-20T12:00:00Z"),rss);
        auto& articles=news.at(GoogleNews).points;
        assert(articles.size()==1 && articles.front().hasPin && articles.front().sources.front().title==L"Paper");
        fprintf(stderr,"Verified offline resources, Unicode search, RSS and source validation.\n");
    }
    assert(skins().size()>Skin::Quasar && skins()[Skin::Quasar].quasar && skins()[Skin::Amp].amp && skins()[Skin::Jet].scope);
    assert(!tile('e').empty() && !continents().empty());
    assert(mac::wide(mac::utf8(L"東京 / São Paulo"))==L"東京 / São Paulo");
    auto utc=utcSeconds(),now=GetTickCount64();
    auto model=std::make_unique<Model>();
    auto& m=*model;
    m.layout.rng.seed(72);
    m.air.select(c.place);
    AircraftFeed traffic;
    traffic.ok=true;
    for(unsigned i=0;i<8;++i){
        Flight plane;
        plane.call=format(L"TEST%03u",100+i);
        plane.address=i+1;plane.miles=4+2.65*i;plane.bearing=i*137%360;plane.track=(i*77+42)%360;
        plane.altitudeFt=3000+i*1700;plane.groundSpeedKt=195+12*i;
        traffic.planes.push_back(plane);
        traffic.mapPlanes.push_back(plane);
    }
    m.air.accept(std::move(traffic),c.place,now);
    // Give the sample history graph a full timeline.
    for(int i=0;i<29;++i)m.history[Ram].push_back(45+5*std::sin(i*.28)+3*std::cos(i*.7));
    clocks(m.instruments,c,utc);
    ephemeris(m.instruments,c.place,utc);
    m.instruments[StarChart]=starChart(c.place,utc);
    assert(m.instruments[WorldTime].points.size()==10);
    Sampler samples;
    auto sample=samples.poll(bit(Ram)|bit(SystemInfo),L"1920 × 1080");
    assert(!sample[Ram].digits.empty());
    // Ensure network parsing, UTC conversion and the per-IP request budget
    // survive the change to 32-bit wide characters and POSIX file locking.
    assert(parseLaunchTime(L"2025-01-01T00:00:00Z")==unixBase+1735689600);
    assert(parseAddress("192.0.2.1",false)==L"192.0.2.1");
    assert(parseAddress("127.0.0.1/query",false).empty());
    auto ledger=mac::wide(NSTemporaryDirectory().fileSystemRepresentation)+mac::wide(NSUUID.UUID.UUIDString.UTF8String);
    for(int i=0;i<16;++i)assert(flightAllowance(ledger,utc)==0);
    assert(flightAllowance(ledger,utc)==19);
    assert(flightAllowance(ledger,utc+19)==0);
    std::filesystem::remove(mac::path(ledger));
    c.setAllReadings(false);
    for(auto id:{Aircraft,Clock,LocalDate,Uptime,Ram,GraphBar})c.setReading(id,true);
    m.layout.grid={800,1,1};
    m.showAircraft(now);
    m.update(c,sample,now);
    Surface screen;
    assert(screen.resize(m.layout.grid));
    for(size_t i=0;i<=Skin::Quasar;i++){
        c.skin=i;c.color=c.skinPrimary();
        m.arrange(c);
        screen.render(m,c);
        auto name="widget-"+std::to_string(i);
        const int w=screen.grid.width(),h=screen.grid.visibleHeight();
        save(name.c_str(),{screen.pixels,w,h},false);
        // Also show what these transparent pixels look like against a desktop.
        vector<uint32_t> desktop(w*h);
        for(int j=0;j<w*h;++j){
            auto p=screen.pixels[j];
            auto shade=[&](unsigned channel){return channel*(255-(p>>24))/255;};
            desktop[j]=(p&0xffffff)+(shade(12)<<16)+(shade(16)<<8)+shade(25);
        }
        save(("desktop-"+std::to_string(i)).c_str(),{desktop.data(),w,h},true);
    }
    c.skin=0;c.color=c.skinPrimary();
    c.fullMap=true;
    auto wall=std::make_unique<SaverFrame>();
    m.layout.grid=SaverFrame::gridFor(1920,1080);
    m.update(c,sample,now);
    wall->widget=true;
    m.layout.grid={800,1,1};
    assert(wall->render(m,c,800,688,utc,now));
    save("widget-map",{wall->pixels.data(),wall->width,wall->height},false);
    wall=std::make_unique<SaverFrame>();
    m.layout.grid=SaverFrame::gridFor(1920,1080);
    m.update(c,sample,now);
    assert(wall->render(m,c,1920,1080,utc,now));
    save("map",{wall->pixels.data(),wall->width,wall->height},true);

    // Exercise the installed bundle, including offline maps, on both Mac CPUs.
    assert(mac::resource(16).substr(0,4)=="NET1");
    assert(mac::resource(17).substr(0,4)=="SEA1");
    {
        Config parks=c;
        parks.setAllReadings(false);
        parks.setReading(Parks,true);
        parks.place={L"Murrieta",33.55391,-117.21392};
        auto scene=std::make_unique<Model>();
        scene->instruments=getViews(Parks,parks,utc,[](const wchar_t*,const wstring&)->string{
            assert(false && "Parks should work offline");
            return {};
        });
        auto& area=scene->instruments.at(Parks);
        assert(!area.points.empty());
        auto& closest=area.points.front();
        assert(closest.miles<50 && closest.park && !closest.park->outlines.empty());
        scene->layout.grid=SaverFrame::gridFor(1920,1080);
        scene->update(parks,sample,now);
        auto parkWall=std::make_unique<SaverFrame>();
        assert(parkWall->render(*scene,parks,1920,1080,utc,now));
        save("parks",{parkWall->pixels.data(),parkWall->width,parkWall->height},true);
    }
    c.fullMap=false;
    for(auto id:{StarChart,Moon,Sun,Daylight,Planets,WorldTime,Julian,GpsWeek,Sidereal,SystemInfo})c.setReading(id,true);
    c.skin=Skin::Evangelion;c.color=c.skinPrimary();
    m.update(c,sample,now);
    assert(wall->render(m,c,1920,1080,utc,now));
    save("wall",{wall->pixels.data(),wall->width,wall->height},true);
    auto file=mac::wide(NSTemporaryDirectory().fileSystemRepresentation)+mac::wide(NSUUID.UUID.UUIDString.UTF8String);
    c.windowMinutes=15;c.windowDensity=318;c.alertsOnly=true;
    c.screenSaver.fullMap=true;c.screenSaver.scale=175;
    assert(saveConfig(file,c));
    Config restored;
    assert(loadConfig(file,restored) && restored.skin==c.skin && restored.mask==c.mask);
    assert(restored.screenSaver.scale==175 && restored.saverView().fullMap && !restored.fullMap);
    assert(restored.windowMinutes==15 && restored.windowDensity==318 && restored.alertsOnly);
    std::filesystem::remove(mac::path(file));
    return 0;
}
}
