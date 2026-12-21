// A separate executable keeps the private update operations out of the HUD API.
// No network, real installation, settings or tray process are used here.
#include "../src/updater.cpp"
#include <iostream>
#include <cassert>

using namespace hud::update;
using std::wstring;

static void releaseMetadata(){
    const std::string digest(64,'a');
    auto response=[&](const std::string& tag){
        return R"({"draft":false,"prerelease":false,"tag_name":")"+tag+
               R"(","assets":[{"name":"norad-at-home.zip","size":123,"digest":"sha256:)"+digest+R"("}]})";
    };
    auto release=parseRelease(response("v1.10.12"));
    assert(release.version>parseRelease(response("v1.9.99")).version);
    assert(release.size==123 && release.digest==digest);
    auto reject=[](const std::string& body){
        try{parseRelease(body);return false;}catch(const wchar_t*){return true;}
    };
    for(auto tag:{"","v1","v1.2.","v1.2.3-beta","v01.2.3","v1.2.65536","v1.2.3/.."})
        assert(reject(response(tag)));
    auto json=response("v2.0.1");
    assert(reject(std::string(json).replace(json.find(digest),1,"X")));
    assert(reject(std::string(json).replace(json.find("false"),5,"true")));
    assert(reject(std::string(json).replace(json.find("123"),3,"999999999")));
    assert(reject(std::string(json).replace(json.find(".zip"),4,".exe")));
    Hash hash;
    BYTE data[]={'a','b','c'};
    hash.append(data,1);hash.append(data+1,2);
    assert(hash.finish()=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

static void recovery(){
    Stage scratch,stage;
    scratch.create(parent(path()));
    stage.create(scratch.folder);
    auto app=scratch.file(executable),scr=scratch.file(saver);
    auto write=[](const wstring& file,char value){
        auto handle=createFile(file);
        DWORD count=0;
        assert(WriteFile(handle.get(),&value,1,&count,nullptr) && count==1);
    };
    auto read=[](const wstring& file){
        auto f=_wfopen(file.c_str(),L"rb");
        assert(f);
        int c=fgetc(f);
        fclose(f);
        return c;
    };
    write(app,'a');write(scr,'b');
    write(stage.file(L"next.exe"),'c');write(stage.file(L"next.scr"),'d');
    assert(!trusted(stage.file(L"next.exe")));
    Handle locked(CreateFileW(scr.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr),CloseHandle);
    assert(locked.get()!=INVALID_HANDLE_VALUE);
    assert(!replaceFiles(stage,app,true,[]{return true;}));
    locked.reset();
    assert(read(app)=='a' && read(scr)=='b');
    assert(!replaceFiles(stage,app,true,[&]{return launch(app);}));
    assert(read(app)=='a' && read(scr)=='b');
    assert(replaceFiles(stage,app,true,[]{return true;}));
    assert(read(app)=='c' && read(scr)=='d');
    assert(read(stage.file(L"previous.exe"))=='a' && read(stage.file(L"previous.scr"))=='b');
    for(auto file:{app,scr,stage.file(L"previous.exe"),stage.file(L"previous.scr")})
        assert(DeleteFileW(file.c_str()));
}

int main(){
    releaseMetadata();
    recovery();
    std::cout<<"Update metadata, checksum, signature rejection, locked saver and restart recovery passed.\n";
}
