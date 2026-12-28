#include "instruments.hpp"
#import <Cocoa/Cocoa.h>
#import <NaturalLanguage/NaturalLanguage.h>
#include <curl/curl.h>
#include <fstream>
#include <mutex>

namespace mac {
static NSString* ns(std::wstring_view s){
    return [[NSString alloc] initWithBytes:s.data() length:s.size()*4 encoding:NSUTF32LittleEndianStringEncoding];
}
std::string utf8(std::wstring_view s){
    @autoreleasepool {
        NSData* bytes=[ns(s) dataUsingEncoding:NSUTF8StringEncoding];
        return bytes.length?std::string((const char*)bytes.bytes,bytes.length):std::string{};
    }
}
std::wstring wide(std::string_view s){
    @autoreleasepool {
        NSString* text=[[NSString alloc] initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding];
        NSData* bytes=[text dataUsingEncoding:NSUTF32LittleEndianStringEncoding];
        return bytes.length?std::wstring((const wchar_t*)bytes.bytes,bytes.length/4):std::wstring{};
    }
}
std::wstring decompose(const std::wstring& s){
    @autoreleasepool {return wide(ns(s).decomposedStringWithCanonicalMapping.UTF8String?:"");}
}
std::wstring language(const std::wstring& s){
    @autoreleasepool {return wide([NLLanguageRecognizer dominantLanguageForString:ns(s)].UTF8String?:"");}
}
std::string path(std::wstring_view name){
    auto p=utf8(name);
    std::replace(p.begin(),p.end(),'\\','/');
    return p;
}
// The GUI test exercises a cold start without touching real feeds or preferences.
bool offline(){
    static bool testing=[NSProcessInfo.processInfo.arguments containsObject:@"--smoke"] ||
                        [NSProcessInfo.processInfo.arguments containsObject:@"--test"];
    return testing;
}
static NSString* support(){
    if(offline()){
        static NSString* scratch=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
        [NSFileManager.defaultManager createDirectoryAtPath:scratch withIntermediateDirectories:YES attributes:nil error:nil];
        return scratch;
    }
    NSFileManager* fs=NSFileManager.defaultManager;
    NSURL* home=[fs URLForDirectory:NSApplicationSupportDirectory inDomain:NSUserDomainMask
                  appropriateForURL:nil create:YES error:nil];
    NSString* dir=[home.path stringByAppendingPathComponent:@"NORAD@home"];
    [fs createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
    return dir;
}
bool writeFile(const std::wstring& dest,const std::string& data){
    @autoreleasepool {
        NSData* bytes=[NSData dataWithBytes:data.data() length:data.size()];
        return [bytes writeToFile:ns(dest) options:NSDataWritingAtomic error:nil];
    }
}
std::string_view resource(int id){
    // Same numbers as src/hud.rc. Load maps once, only when first requested.
    static const char* files[]={nullptr,nullptr,"picojson-LICENSE.txt","world.bin","catalog.bin",
        "Astronomy.txt","Sky.txt","plants.bin","Skins/Evangelion.json","context.bin",
        "Skins/Polar.json","Skins/Techtronic.json","Skins/Frutiger Aero.json",
        "Skins/Amp.json","Skins/Jet.json","borders.bin","transport.bin","marnet.bin","SeaRoute-LICENSE.txt","parks.bin",
        "physical.bin","news-places.bin","towns.bin","Skins/Quasar.json"};
    static std::string data[std::size(files)];
    static std::once_flag loaded[std::size(files)];
    if(id<2 || unsigned(id)>=std::size(files))return {};
    std::call_once(loaded[id],[id]{
        @autoreleasepool {
            NSString* file=[NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@(files[id])];
            NSData* bytes=[NSData dataWithContentsOfFile:file];
            if(bytes.length)data[id].assign((const char*)bytes.bytes,bytes.length);
        }
    });
    return data[id];
}
std::vector<std::pair<std::wstring,std::string>> userSkins(){
    std::vector<std::pair<std::wstring,std::string>> list;
    namespace fs=std::filesystem;
    std::error_code ec;
    auto folder=fs::path(support().fileSystemRepresentation)/"Skins";
    fs::create_directories(folder,ec);
    int inspected=0;
    for(fs::directory_iterator it(folder,ec),end;!ec && it!=end && ++inspected<=128;it.increment(ec)){
        auto file=it->path();
        auto name=wide(file.filename().string());
        if(name.size()>110 || file.extension()!=".json" || it->is_symlink(ec) || !it->is_regular_file(ec))continue;
        auto length=it->file_size(ec);
        if(ec || length>65536)continue;
        std::string data(length,'\0');
        if(std::ifstream(file).read(data.data(),length))list.emplace_back(name,std::move(data));
    }
    return list;
}

struct Response {
    size_t limit;
    std::string body;
    static size_t append(char* bytes,size_t size,size_t count,void* ptr){
        auto& response=*static_cast<Response*>(ptr);
        size_t n=size*count;
        if(n>response.limit-response.body.size())return 0;
        response.body.append(bytes,n);
        return n;
    }
};
std::string loopback(int port,const wchar_t* path){
    if(offline())return {};
    auto handle=curl_easy_init();
    if(!handle)return {};
    auto url="http://127.0.0.1:"+std::to_string(port)+utf8(path);
    Response result{131072,{}};
    curl_easy_setopt(handle,CURLOPT_URL,url.c_str());
    curl_easy_setopt(handle,CURLOPT_PROXY,"");
    curl_easy_setopt(handle,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(handle,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(handle,CURLOPT_TIMEOUT_MS,500L);
    curl_easy_setopt(handle,CURLOPT_WRITEFUNCTION,Response::append);
    curl_easy_setopt(handle,CURLOPT_WRITEDATA,&result);
    auto status=curl_easy_perform(handle);
    long code=0;
    curl_easy_getinfo(handle,CURLINFO_RESPONSE_CODE,&code);
    curl_easy_cleanup(handle);
    if(status!=CURLE_OK || code!=200)return {};
    hud::recordReceipt(L"local",path,result.body.size());
    return std::move(result.body);
}
std::string download(const wchar_t* host,const std::wstring& suffix,size_t limit,bool schedule,unsigned* retry,bool quick){
    if(offline())return {};
    // Keep the same provider allowlist, timeout bounds and no-redirect rule.
    auto url="https://"+utf8(host)+utf8(suffix);
    Response response{limit,{}};
    auto curl=curl_easy_init();
    if(!curl)return {};
    curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl,CURLOPT_USERAGENT,"norad-at-home/1.30 (https://github.com/ChrisToumanian/norad-at-home)");
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,quick?2L:5L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT,quick?4L:schedule?45L:limit>4000000?35L:12L);
    curl_easy_setopt(curl,CURLOPT_ACCEPT_ENCODING,"gzip");
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,Response::append);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&response);
    curl_slist* headers=nullptr;
    if(!wcscmp(host,L"rata.digitraffic.fi") && suffix==L"/api/v2/graphql/graphql"){
        headers=curl_slist_append(headers,"Content-Type: application/json");
        headers=curl_slist_append(headers,"Digitraffic-User: ZIPFX/NORAD-at-home");
        curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
        curl_easy_setopt(curl,CURLOPT_POSTFIELDS,hud::railQuery);
    }
    auto result=curl_easy_perform(curl);
    curl_slist_free_all(headers);
    long code=0;
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&code);
    if(retry && (code==429 || code==503)){
        curl_off_t delay=0;
        curl_easy_getinfo(curl,CURLINFO_RETRY_AFTER,&delay);
        if(code==429 || delay>0)*retry=unsigned(std::clamp<curl_off_t>(delay,code==429?300:1,604800));
    }
    curl_easy_cleanup(curl);
    if(result!=CURLE_OK || code!=200)return {};
    return std::move(response.body);
}
std::vector<uint32_t> radarImage(const std::string& body){
    @autoreleasepool {
        std::vector<uint32_t> pixels;
        auto data=[NSData dataWithBytes:body.data() length:body.size()];
        auto source=CGImageSourceCreateWithData((__bridge CFDataRef)data,nullptr);
        if(!source)return {};
        auto image=CGImageSourceCreateImageAtIndex(source,0,nullptr);
        if(image && CGImageGetWidth(image)==256 && CGImageGetHeight(image)==256){
            pixels.resize(256*256);
            auto rgb=CGColorSpaceCreateDeviceRGB();
            auto ctx=CGBitmapContextCreate(pixels.data(),256,256,8,1024,rgb,
                       kCGBitmapByteOrder32Little|uint32_t(kCGImageAlphaPremultipliedFirst));
            CGContextDrawImage(ctx,CGRectMake(0,0,256,256),image);
            CGContextRelease(ctx);CGColorSpaceRelease(rgb);
        }
        if(image)CGImageRelease(image);
        CFRelease(source);
        return pixels;
    }
}
void play(const void* pcm,size_t size){
    dispatch_async(dispatch_get_main_queue(),^{
        static NSSound* tone;
        if(tone.playing)return;
        tone=[[NSSound alloc] initWithData:[NSData dataWithBytes:pcm length:size]];
        [tone play];
    });
}
}

std::wstring hud::settingsPath(bool){
    @autoreleasepool {
        return mac::wide(mac::support().fileSystemRepresentation)+L"/norad-at-home.json";
    }
}
int MultiByteToWideChar(int,int,const char* input,int n,wchar_t* out,int capacity){
    auto text=mac::wide({input,size_t(n)});
    if(out && capacity<int(text.size()))return 0;
    if(out)std::copy(text.begin(),text.end(),out);
    return int(text.size());
}
int WideCharToMultiByte(int,int,const wchar_t* input,int n,char* out,int capacity,void*,void*){
    auto text=mac::utf8({input,size_t(n)});
    if(out && capacity<int(text.size()))return 0;
    if(out)std::copy(text.begin(),text.end(),out);
    return int(text.size());
}

// Cached observations use the same 1601 epoch on both platforms. Use UTC
// arithmetic everywhere except at the boundary where a label is displayed.
static time_t calendar(const SYSTEMTIME& d){
    tm t{};
    t.tm_year=d.wYear-1900;t.tm_mon=d.wMonth-1;t.tm_mday=d.wDay;
    t.tm_hour=d.wHour;t.tm_min=d.wMinute;t.tm_sec=d.wSecond;
    return timegm(&t);
}
static bool split(time_t seconds,SYSTEMTIME* out){
    tm t{};
    if(!gmtime_r(&seconds,&t))return false;
    *out={WORD(t.tm_year+1900),WORD(t.tm_mon+1),WORD(t.tm_wday),WORD(t.tm_mday),
          WORD(t.tm_hour),WORD(t.tm_min),WORD(t.tm_sec),0};
    return true;
}
static FILETIME encoded(time_t seconds){
    auto ticks=(seconds+hud::unixBase)*10000000;
    return {DWORD(ticks),DWORD(ticks>>32)};
}
void GetSystemTimeAsFileTime(FILETIME* ft){*ft=encoded(time(nullptr));}
bool FileTimeToSystemTime(const FILETIME* ft,SYSTEMTIME* d){
    auto ticks=(hud::Tick(ft->dwHighDateTime)<<32)|ft->dwLowDateTime;
    return split(time_t(ticks/10000000)-time_t(hud::unixBase),d);
}
bool SystemTimeToFileTime(const SYSTEMTIME* d,FILETIME* ft){
    auto stamp=calendar(*d);
    SYSTEMTIME check{};
    if(!split(stamp,&check) || d->wYear<1601 || d->wMonth!=check.wMonth || d->wDay!=check.wDay ||
       d->wHour!=check.wHour || d->wMinute!=check.wMinute || d->wSecond!=check.wSecond)return false;
    *ft=encoded(stamp);
    return true;
}
bool SystemTimeToTzSpecificLocalTimeEx(const ZoneId* zone,const SYSTEMTIME* utc,SYSTEMTIME* out){
    @autoreleasepool {
        auto stamp=calendar(*utc);
        NSTimeZone* tz=zone?[NSTimeZone timeZoneWithName:@(zone->name)]:NSTimeZone.localTimeZone;
        if(!tz)return false;
        return split(stamp+[tz secondsFromGMTForDate:[NSDate dateWithTimeIntervalSince1970:stamp]],out);
    }
}
int GetDateFormatEx(const wchar_t* locale,int,const SYSTEMTIME* d,const wchar_t* pattern,wchar_t* out,int n,void*){
    @autoreleasepool {
        NSDateFormatter* f=[NSDateFormatter new];
        f.locale=[[NSLocale alloc] initWithLocaleIdentifier:mac::ns(locale)];
        f.timeZone=[NSTimeZone timeZoneForSecondsFromGMT:0];
        f.dateFormat=wcscmp(pattern,L"ddd")?mac::ns(pattern):@"EEE";
        auto date=[NSDate dateWithTimeIntervalSince1970:calendar(*d)];
        auto label=mac::wide([f stringFromDate:date].UTF8String);
        if(label.size()>=size_t(n))return 0;
        wcscpy(out,label.c_str());
        return int(label.size()+1);
    }
}
