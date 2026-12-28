// Check the text that will be shown, not the language of the UI or the
// country being viewed. Microsoft Language Detection runs on the feed
// worker with its offline service only. No article text leaves the app.
namespace newsLanguage {
enum class Match { Unknown, English, Other };

Match tag(wstring code){
    code.resize(std::min(code.size(),code.find_first_of(L"-_")));
    CharLowerBuffW(code.data(),DWORD(code.size()));
    if(code.empty() || code==L"und" || code==L"mul")return Match::Unknown;
    return code==L"en" || code==L"eng" || code==L"english"?Match::English:Match::Other;
}

#ifdef __APPLE__
struct Detector {
    Match classify(const wstring& text)const{return tag(mac::language(text));}
};
#else
// MinGW ships the ELS headers without an import library. Resolve the
// system DLL once per worker and release its service when the worker exits.
class Detector {
    HMODULE dll=LoadLibraryExW(L"elscore.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    template<class T> T proc(const char* name){
        auto address=dll?GetProcAddress(dll,name):nullptr;
        T fn{};
        static_assert(sizeof(fn)==sizeof(address));
        std::memcpy(&fn,&address,sizeof(fn));
        return fn;
    }
    decltype(&MappingRecognizeText) recognize=proc<decltype(recognize)>("MappingRecognizeText");
    decltype(&MappingFreePropertyBag) clear=proc<decltype(clear)>("MappingFreePropertyBag");
    decltype(&MappingFreeServices) release=proc<decltype(release)>("MappingFreeServices");
    MAPPING_SERVICE_INFO* service=nullptr;
public:
    Detector(){
        auto get=proc<decltype(&MappingGetServices)>("MappingGetServices");
        if(!get || !recognize || !clear || !release)return;
        GUID id=ELS_GUID_LANGUAGE_DETECTION;
        MAPPING_ENUM_OPTIONS opts{};
        opts.Size=sizeof(opts);opts.pGuid=&id;opts.OnlineService=OFFLINE_SERVICES;
        DWORD count=0;
        if(FAILED(get(&opts,&service,&count)))service=nullptr;
        else if(!count && service){release(service);service=nullptr;}
    }
    Detector(const Detector&)=delete;
    Detector& operator=(const Detector&)=delete;
    ~Detector(){
        if(service)release(service);
        if(dll)FreeLibrary(dll);
    }
    Match classify(const wstring& text)const{
        MAPPING_PROPERTY_BAG bag{};
        bag.Size=sizeof(bag);
        if(!service || FAILED(recognize(service,text.data(),DWORD(text.size()),0,nullptr,&bag)))
            return Match::Unknown;
        Match result=Match::Unknown;
        for(DWORD i=0;i<bag.dwRangesCount;++i){
            // Each range lists candidate languages in descending relevance.
            const auto& range=bag.prgResultRanges[i];
            auto first=static_cast<const wchar_t*>(range.pData);
            if(!first || range.dwDataSize<sizeof(wchar_t) || !*first)continue;
            auto end=first+range.dwDataSize/sizeof(wchar_t);
            auto language=tag(wstring(first,std::find(first,end,L'\0')));
            if(language!=Match::Unknown)result=language;
            if(result==Match::Other)break;
        }
        clear(&bag);
        return result;
    }
};
#endif

bool english(const wstring& text){
    if(text.empty())return false;
    thread_local Detector detector;
    auto match=detector.classify(text);
    if(match!=Match::Unknown)return match==Match::English;
    // Very short headlines sometimes have no language result. Require
    // recognizable English wording rather than assuming Latin = English.
    for(auto ch:text)if(ch>=0x250 && IsCharAlphaW(ch))return false;
    return contains(words(text),{L"THE",L"WITH",L"FROM",L"AFTER",L"BEFORE",L"NEAR",L"OVER",
        L"UNDER",L"BETWEEN",L"DURING",L"INTO",L"AGAINST",L"THROUGH",L"WITHOUT",L"SAYS",
        L"REPORT",L"REPORTS",L"WARNING",L"FORECAST",L"EVACUATION",L"WINS",L"ANNOUNCES",
        L"BEGINS",L"OPENS",L"CLOSES",L"RESIDENTS",L"OFFICIALS",L"REPAIRS",L"COUNCIL"});
}

// A cluster can link to coverage in several languages. Require an English
// majority or tie among tagged sources, and retain the original links.
bool eligible(const J& story){
    if(tag(str(story,"language"))==Match::Other)return false;
    unsigned english=0,other=0;
    for(auto& article:arr(at(story,"articles"))){
        auto kind=tag(str(article,"language"));
        if(kind==Match::English)++english;
        if(kind==Match::Other)++other;
    }
    // A single mislabeled outlet in a foreign-language cluster isn't
    // enough evidence. Untagged stories still have to pass the text test.
    return english>=other;
}
}
