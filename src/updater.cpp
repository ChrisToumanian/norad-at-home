#include "updater.hpp"
#include <bcrypt.h>
#include <commctrl.h>
#include <objbase.h>
#include <softpub.h>
#include <wincrypt.h>
#include <winhttp.h>
#include <wintrust.h>
#include <picojson.h>
#include <atomic>
#include <thread>

namespace hud::update {
namespace {
using std::string;
using Version=std::array<unsigned,3>;
using Handle=std::unique_ptr<void,decltype(&CloseHandle)>;
using Internet=std::unique_ptr<void,decltype(&WinHttpCloseHandle)>;
constexpr DWORD maxPackage=128*1024*1024;
constexpr wchar_t executable[]=L"norad-at-home.exe";
constexpr wchar_t saver[]=L"NORAD@home.scr";
constexpr wchar_t repo[]=L"/ChrisToumanian/norad-at-home";
struct Release {
    Version version{};
    wstring notes;
    string digest;
    DWORD size=0;
};
struct Progress {
    std::atomic<DWORD> bytes{0};
    std::atomic<bool> cancel{false},verifying{false},done{false};
    const wchar_t* error=nullptr;
};
void require(bool ok,const wchar_t* error){
    if(!ok)throw error;
}
wstring path(){
    wchar_t file[32768];
    auto n=GetModuleFileNameW(nullptr,file,DWORD(std::size(file)));
    return n && n<std::size(file)?wstring(file,n):L"";
}
wstring parent(const wstring& name){
    return name.substr(0,name.find_last_of(L"\\/")+1);
}
wstring label(const Version& v){return format(L"v%u.%u.%u",v[0],v[1],v[2]);}

Version productVersion(const wstring& file){
    DWORD ignored=0,bytes=GetFileVersionInfoSizeW(file.c_str(),&ignored);
    if(!bytes || bytes>1024*1024)return {};
    vector<BYTE> info(bytes);
    if(!GetFileVersionInfoW(file.c_str(),0,bytes,info.data()))return {};
    auto field=[&](const wchar_t* key){
        UINT length=0;void* value=nullptr;
        return VerQueryValueW(info.data(),key,&value,&length)&&length?value:nullptr;
    };
    auto name=static_cast<const wchar_t*>(field(L"\\StringFileInfo\\040904B0\\OriginalFilename"));
    auto product=static_cast<const wchar_t*>(field(L"\\StringFileInfo\\040904B0\\ProductName"));
    auto v=static_cast<const VS_FIXEDFILEINFO*>(field(L"\\"));
    if(!name || _wcsicmp(name,executable) || !product || wcscmp(product,L"NORAD@home") ||
       !v || v->dwSignature!=VS_FFI_SIGNATURE || LOWORD(v->dwFileVersionLS))return {};
    return {HIWORD(v->dwFileVersionMS),LOWORD(v->dwFileVersionMS),HIWORD(v->dwFileVersionLS)};
}
Version current(){
    static const auto v=productVersion(path());
    return v;
}

Release parseRelease(const string& response){
    const auto bad=L"GitHub did not return a valid stable NORAD@home release.";
    picojson::value data;
    require(picojson::parse(data,response).empty() && data.is<picojson::object>(),bad);
    auto text=[](const picojson::value& v){return v.is<string>()?v.get<string>():string();};
    for(auto key:{"draft","prerelease"})
        require(data.get(key).is<bool>() && !data.get(key).get<bool>(),bad);
    Release release;
    const auto tag=text(data.get("tag_name"));
    require(!tag.empty() && tag[0]=='v',bad);
    size_t pos=1;
    for(auto& number:release.version){
        if(pos>1)require(pos<tag.size() && tag[pos++]=='.',bad);
        auto start=pos;
        while(pos<tag.size() && tag[pos]>='0' && tag[pos]<='9'){
            number=number*10+unsigned(tag[pos++]-'0');
            require(number<=65535,bad);
        }
        require(pos>start && (pos==start+1 || tag[start]!='0'),bad);
    }
    require(pos==tag.size() && release.version!=Version{},bad);
    const auto body=text(data.get("body"));
    if(!body.empty()){
        release.notes.resize(body.size());
        int n=MultiByteToWideChar(CP_UTF8,0,body.data(),int(body.size()),release.notes.data(),int(body.size()));
        release.notes.resize(n);
        if(n>700)release.notes=release.notes.substr(0,697)+L"…";
    }
    const auto missing=L"The release has no verifiable Windows download. Try again later.";
    require(data.get("assets").is<picojson::array>(),missing);
    for(auto& a:data.get("assets").get<picojson::array>()){
        if(!a.is<picojson::object>() || text(a.get("name"))!="norad-at-home.zip")continue;
        require(a.get("size").is<double>() && !release.size,missing);
        auto size=a.get("size").get<double>();
        require(size>0 && size<=maxPackage && size==floor(size),missing);
        release.size=DWORD(size);
        auto hash=text(a.get("digest"));
        require(hash.size()==71 && hash.compare(0,7,"sha256:")==0 &&
                hash.find_first_not_of("0123456789abcdef",7)==string::npos,missing);
        release.digest=hash.substr(7);
    }
    require(release.size>0,missing);
    return release;
}

// Only two fixed GitHub routes. The tag is reconstructed from numeric fields.
// Never forward credentials or open URLs supplied in release notes.
template<class Sink>
void get(Progress& state,const wchar_t* host,const wstring& resource,DWORD limit,Sink sink){
    auto error=L"Couldn’t reach GitHub. Check your connection and try again.";
    Internet session(WinHttpOpen(L"NORAD-at-home updater",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0),WinHttpCloseHandle);
    require(session && WinHttpSetTimeouts(session.get(),5000,5000,8000,15000),error);
    Internet connection(WinHttpConnect(session.get(),host,INTERNET_DEFAULT_HTTPS_PORT,0),WinHttpCloseHandle);
    require(bool(connection),error);
    Internet request(WinHttpOpenRequest(connection.get(),L"GET",resource.c_str(),nullptr,nullptr,nullptr,
                    WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH),WinHttpCloseHandle);
    auto req=request.get();
    DWORD disable=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    require(req && WinHttpSetOption(req,WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof(disable)) &&
            WinHttpSetOption(req,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy)) &&
            WinHttpSendRequest(req,nullptr,0,nullptr,0,0,0) && WinHttpReceiveResponse(req,nullptr),error);
    DWORD status=0,len=sizeof(status);
    require(WinHttpQueryHeaders(req,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&len,nullptr) &&
            status==200,L"GitHub couldn’t provide the update. Please try again later.");
    BYTE block[65536];
    DWORD total=0,n=0;
    while(!state.cancel){
        require(WinHttpReadData(req,block,sizeof(block),&n),error);
        if(!n)return;
        require(n<=limit-total,L"The download is larger than expected.");
        sink(block,n);
        total+=n;
        state.bytes=total;
    }
    throw L"Cancelled";
}
Release latest(Progress& state){
    string response;
    get(state,L"api.github.com",L"/repos"+wstring(repo)+L"/releases/latest",1024*1024,
        [&](BYTE* block,DWORD size){response.append(reinterpret_cast<char*>(block),size);});
    return parseRelease(response);
}

struct Hash {
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    void append(BYTE* block,DWORD size){
        if(!algorithm){
            require(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0 &&
                    BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)==0,L"Cannot start download verification.");
        }
        require(!BCryptHashData(hash,block,size,0),L"Cannot verify the downloaded file.");
    }
    string finish(){
        BYTE bytes[32];
        require(hash && !BCryptFinishHash(hash,bytes,sizeof(bytes),0),L"Cannot finish download verification.");
        string result;
        constexpr char hex[]="0123456789abcdef";
        for(auto b:bytes){result+=hex[b>>4];result+=hex[b&15];}
        return result;
    }
    ~Hash(){
        if(hash)BCryptDestroyHash(hash);
        if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);
    }
};

// Artifact Signing rotates the leaf certificate. Pin the publisher's durable
// identity EKU on the actual signer Windows trusted, not the generic CA.
bool expectedPublisher(PCCERT_CONTEXT cert){
    constexpr char identity[]="1.3.6.1.4.1.311.97.598955778.453135781.287022570.183850162";
    DWORD bytes=0;
    constexpr DWORD flags=CERT_FIND_EXT_ONLY_ENHKEY_USAGE_FLAG;
    if(!cert || !CertGetEnhancedKeyUsage(cert,flags,nullptr,&bytes) || !bytes || bytes>65536)return false;
    vector<BYTE> buffer(bytes);
    auto usage=reinterpret_cast<PCERT_ENHKEY_USAGE>(buffer.data());
    if(!CertGetEnhancedKeyUsage(cert,flags,usage,&bytes))return false;
    for(DWORD i=0;i<usage->cUsageIdentifier;++i)
        if(!strcmp(usage->rgpszUsageIdentifier[i],identity))return true;
    return false;
}
bool trusted(const wstring& file){
    GUID policy=WINTRUST_ACTION_GENERIC_VERIFY_V2;
    WINTRUST_FILE_INFO target{};
    target.cbStruct=sizeof(target);target.pcwszFilePath=file.c_str();
    WINTRUST_DATA data{};
    data.cbStruct=sizeof(data);data.dwUIChoice=WTD_UI_NONE;
    data.dwUnionChoice=WTD_CHOICE_FILE;data.pFile=&target;
    data.dwStateAction=WTD_STATEACTION_VERIFY;
    data.fdwRevocationChecks=WTD_REVOKE_WHOLECHAIN;
    data.dwProvFlags=WTD_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT;
    bool valid=false;
    if(WinVerifyTrust(nullptr,&policy,&data)==ERROR_SUCCESS){
        auto provider=WTHelperProvDataFromStateData(data.hWVTStateData);
        auto signer=provider?WTHelperGetProvSignerFromChain(provider,0,FALSE,0):nullptr;
        valid=signer && signer->csCertChain && expectedPublisher(signer->pasCertChain[0].pCert);
    }
    data.dwStateAction=WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr,&policy,&data);
    return valid;
}

struct Stage {
    wstring id,folder;
    wstring file(const wchar_t* name)const{return folder+name;}
    void create(const wstring& root){
        GUID guid{};
        wchar_t text[40]{};
        require(SUCCEEDED(CoCreateGuid(&guid)) && StringFromGUID2(guid,text,40),L"Cannot create an update folder.");
        id=text;
        auto dir=root+L".norad-update-"+id;
        require(CreateDirectoryW(dir.c_str(),nullptr),L"Please move NORAD@home to a writable folder before updating.");
        folder=dir+L"\\";
    }
    ~Stage(){
        if(folder.empty())return;
        for(auto name:{L"package.zip",L"next.exe",L"next.scr"})DeleteFileW(file(name).c_str());
        // Never discard the only remaining backup if recovery was interrupted.
        RemoveDirectoryW(folder.c_str());
    }
};
std::unique_ptr<Stage> pending;
Version pendingVersion{};

Handle createFile(const wstring& file,bool inherit=false){
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,inherit};
    auto handle=CreateFileW(file.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    require(handle!=INVALID_HANDLE_VALUE,L"Cannot write the update. Check free space and folder permissions.");
    return Handle(handle,CloseHandle);
}

// Windows tar streams just the executable to our own newly created file.
// Archive paths, scripts and extra files never get unpacked into the app.
void unpack(Progress& state,const Stage& stage){
    const auto error=L"Cannot unpack the update with Windows tar. Download the portable release manually.";
    wchar_t system[MAX_PATH]{};
    auto n=GetSystemDirectoryW(system,MAX_PATH);
    require(n && n<MAX_PATH,error);
    auto tar=wstring(system)+L"\\tar.exe";
    auto out=createFile(stage.file(L"next.exe"),true);
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    Handle null(CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                           &sa,OPEN_EXISTING,0,nullptr),CloseHandle);
    require(null.get()!=INVALID_HANDLE_VALUE,error);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb=sizeof(si);si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput=si.StartupInfo.hStdError=null.get();
    si.StartupInfo.hStdOutput=out.get();
    SIZE_T size=0;
    InitializeProcThreadAttributeList(nullptr,1,0,&size);
    vector<BYTE> attributes(size);
    si.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
    require(InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&size),error);
    HANDLE pass[]={out.get(),null.get()};
    PROCESS_INFORMATION pi{};
    wchar_t args[]=L"tar.exe -xOf package.zip norad-at-home.exe";
    bool started=UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,pass,sizeof(pass),nullptr,nullptr) &&
        CreateProcessW(tar.c_str(),args,nullptr,nullptr,TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,
                       nullptr,stage.folder.c_str(),&si.StartupInfo,&pi);
    DeleteProcThreadAttributeList(si.lpAttributeList);
    require(started,error);
    CloseHandle(pi.hThread);
    Handle process(pi.hProcess,CloseHandle);
    Tick start=GetTickCount64();
    LARGE_INTEGER length{};
    while(WaitForSingleObject(process.get(),50)==WAIT_TIMEOUT){
        if(state.cancel || GetTickCount64()-start>60000 || !GetFileSizeEx(out.get(),&length) || length.QuadPart>maxPackage){
            TerminateProcess(process.get(),1);
            WaitForSingleObject(process.get(),3000);
            throw error;
        }
    }
    DWORD code=1;
    require(GetExitCodeProcess(process.get(),&code) && !code && GetFileSizeEx(out.get(),&length)
            && length.QuadPart>0 && length.QuadPart<=maxPackage,error);
}

void verify(const wstring& file,const Version& version){
    require(trusted(file),L"Windows could not verify the NORAD@home publisher signature. Installation stopped.");
    require(productVersion(file)==version,L"The downloaded application does not match the release version.");
}

void download(Progress& progress,Stage& stage,const Release& release){
    auto zip=stage.file(L"package.zip");
    Hash hash;
    auto out=createFile(zip);
    get(progress,L"github.com",repo+wstring(L"/releases/download/")+label(release.version)+L"/norad-at-home.zip",
        release.size,[&](BYTE* block,DWORD count){
            DWORD wrote=0;
            require(WriteFile(out.get(),block,count,&wrote,nullptr) && wrote==count,L"Cannot save update. Check free space.");
            hash.append(block,count);
        });
    progress.verifying=true;
    require(progress.bytes==release.size && hash.finish()==release.digest,
            L"The download is incomplete or has changed. Please check for updates again.");
    // Keep the verified ZIP locked against writes during extraction.
    unpack(progress,stage);
    out.reset();
    DeleteFileW(zip.c_str());
    verify(stage.file(L"next.exe"),release.version);
}

// Keep the Win32 message loop alive while WinHTTP and signature checks run.
// The timer belongs to this modal dialog and dies with it.
struct Dialog {
    Progress work;
    DWORD total=0;
    const Config& config;
    Dialog(DWORD total,const Config& config):total(total),config(config){}
    static HRESULT CALLBACK notify(HWND w,UINT msg,WPARAM,LPARAM,LONG_PTR context){
        auto& d=*reinterpret_cast<Dialog*>(context);
        auto& p=d.work;
        if(msg==TDN_CREATED){
            if(d.total)SendMessageW(w,TDM_SET_PROGRESS_BAR_RANGE,0,MAKELPARAM(0,1000));
            else SendMessageW(w,TDM_SET_PROGRESS_BAR_MARQUEE,TRUE,35);
        }else if(msg==TDN_BUTTON_CLICKED && !p.done){
            p.cancel=true;
            SendMessageW(w,TDM_ENABLE_BUTTON,IDCANCEL,FALSE);
            SendMessageW(w,TDM_SET_ELEMENT_TEXT,TDE_CONTENT,LPARAM(d.config.tr(L"Cancelling…")));
            return S_FALSE;
        }else if(msg==TDN_TIMER){
            if(p.done){
                SendMessageW(w,TDM_ENABLE_BUTTON,IDCANCEL,TRUE);
                SendMessageW(w,TDM_CLICK_BUTTON,IDCANCEL,0);
            }else if(d.total && !p.cancel){
                auto bytes=p.bytes.load();
                unsigned value=unsigned(1000ULL*bytes/d.total);
                auto text=p.verifying?wstring(d.config.tr(L"Verifying download…")):
                    format(L"%u%%     %.1f / %.1f MB",value/10,bytes/1e6,d.total/1e6);
                SendMessageW(w,TDM_SET_PROGRESS_BAR_POS,value,0);
                SendMessageW(w,TDM_UPDATE_ELEMENT_TEXT,TDE_CONTENT,LPARAM(text.c_str()));
            }
        }
        return S_OK;
    }
    template<class Work>
    bool run(HWND owner,const wstring& title,Work action){
        TASKDIALOGCONFIG dialog{};
        dialog.cbSize=sizeof(dialog);dialog.hwndParent=owner;
        dialog.dwFlags=TASKDIALOG_FLAGS(TDF_CALLBACK_TIMER|TDF_POSITION_RELATIVE_TO_WINDOW|
                       (total?TDF_SHOW_PROGRESS_BAR:TDF_SHOW_MARQUEE_PROGRESS_BAR));
        dialog.dwCommonButtons=TDCBF_CANCEL_BUTTON;
        dialog.pszWindowTitle=L"NORAD@home";dialog.pszMainInstruction=title.c_str();
        dialog.pszContent=total?L"0%":L"GitHub  ·  ChrisToumanian/norad-at-home";
        dialog.pfCallback=notify;dialog.lpCallbackData=LONG_PTR(this);
        std::thread thread([&]{
            try{action(work);}
            catch(const wchar_t* error){work.error=error;}
            catch(...){work.error=L"Could not finish the update. Please try again.";}
            work.done=true;
        });
        auto hr=TaskDialogIndirect(&dialog,nullptr,nullptr,nullptr);
        if(FAILED(hr))work.cancel=true;
        thread.join();
        require(SUCCEEDED(hr),L"Windows could not show the update dialog.");
        if(work.cancel || !IsWindow(owner))return false;
        if(work.error)throw work.error;
        return true;
    }
};
bool confirm(HWND owner,const wstring& title,const wstring& description,const wchar_t* action,const wstring& notes={}){
    TASKDIALOG_BUTTON button{101,action};
    TASKDIALOGCONFIG dialog{};
    dialog.cbSize=sizeof(dialog);dialog.hwndParent=owner;
    dialog.dwFlags=TDF_POSITION_RELATIVE_TO_WINDOW;
    dialog.dwCommonButtons=TDCBF_CANCEL_BUTTON;
    dialog.pszWindowTitle=L"NORAD@home";
    dialog.pszMainInstruction=title.c_str();
    dialog.pszContent=description.c_str();
    if(!notes.empty())dialog.pszExpandedInformation=notes.c_str();
    dialog.cButtons=1;dialog.pButtons=&button;
    dialog.nDefaultButton=IDCANCEL;
    int selected=0;
    return SUCCEEDED(TaskDialogIndirect(&dialog,&selected,nullptr,nullptr)) && selected==101;
}

wstring eventName(const wstring& id){return L"Local\\norad-at-home.ready."+id;}
bool launch(const wstring& app,const wstring& id={}){
    Handle ready(id.empty()?nullptr:CreateEventW(nullptr,TRUE,FALSE,eventName(id).c_str()),CloseHandle);
    if(!id.empty() && !ready)return false;
    auto command=L"\""+app+L"\"";
    if(ready)command+=L" --updated "+id;
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    PROCESS_INFORMATION info{};
    if(!CreateProcessW(app.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,
                       parent(app).c_str(),&startup,&info))return false;
    CloseHandle(info.hThread);
    Handle process(info.hProcess,CloseHandle);
    if(!ready)return true;
    HANDLE handles[]={ready.get(),process.get()};
    auto result=WaitForMultipleObjects(2,handles,FALSE,30000);
    // A slow but running app must not be replaced under its feet.
    return result==WAIT_OBJECT_0 || WaitForSingleObject(process.get(),0)!=WAIT_OBJECT_0;
}

bool move(const wstring& from,const wstring& to){
    return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE;
}

// Both files are the same signed image. Rename within this folder's volume,
// including our own (now shut down) executable, without a privileged helper.
template<class Start>
bool replaceFiles(const Stage& stage,const wstring& app,bool hasSaver,Start start){
    const auto scr=parent(app)+saver;
    struct Swap {wstring live,backup,next;bool saved=false,installed=false;};
    Swap files[]={{app,stage.file(L"previous.exe"),stage.file(L"next.exe")},
                  {scr,stage.file(L"previous.scr"),stage.file(L"next.scr")}};
    bool success=true;
    for(int i=0;i<(hasSaver?2:1);++i){
        auto& file=files[i];
        file.saved=move(file.live,file.backup);
        file.installed=file.saved && move(file.next,file.live);
        if(!file.installed){success=false;break;}
    }
    if(success && start())return true;
    bool restored=true;
    for(auto& file:files){
        if(file.installed && !move(file.live,file.next))restored=false;
        if(file.saved && !move(file.backup,file.live))restored=false;
    }
    require(restored,L"Could not fully restore the previous files. Recovery copies are in the update folder.");
    return false;
}
string resource(HMODULE module,int id){
    auto entry=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
    if(!entry)return {};
    auto data=static_cast<const char*>(LockResource(LoadResource(module,entry)));
    return data?string(data,SizeofResource(module,entry)):string();
}

// Refresh shipped editable JSON only if it still matches the old built-in
// copy. The signed application already contains every new bundled skin.
void refreshSkins(const Stage& stage,const wstring& app){
    auto dir=parent(app)+L"Skins\\";
    auto attr=GetFileAttributesW(dir.c_str());
    if(!(attr&FILE_ATTRIBUTE_DIRECTORY) || (attr&FILE_ATTRIBUTE_REPARSE_POINT))return;
    auto next=LoadLibraryExW(app.c_str(),nullptr,LOAD_LIBRARY_AS_IMAGE_RESOURCE|LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE);
    if(!next)return;
    const struct {int id;const wchar_t* name;} skins[]={
        {8,L"Evangelion.json"},{10,L"Polar.json"},{11,L"Techtronic.json"},
        {12,L"Frutiger Aero.json"},{13,L"Amp.json"},{14,L"Jet.json"},{23,L"Quasar.json"}};
    for(auto& skin:skins){
        auto old=resource(GetModuleHandleW(nullptr),skin.id),fresh=resource(next,skin.id);
        if(fresh.empty() || old==fresh)continue;
        auto live=dir+skin.name,temp=stage.file(skin.name);
        DWORD flags=GetFileAttributesW(live.c_str());
        bool newFile=flags==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND;
        if(!newFile){
            if(old.empty() || (flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))continue;
            Handle input(CreateFileW(live.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr),CloseHandle);
            string contents(old.size()+1,0);
            DWORD read=0;
            if(input.get()==INVALID_HANDLE_VALUE || !ReadFile(input.get(),contents.data(),DWORD(contents.size()),&read,nullptr)
               || read!=old.size() || contents.compare(0,read,old)!=0)continue;
        }
        Handle output(CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr),CloseHandle);
        if(output.get()==INVALID_HANDLE_VALUE)continue;
        DWORD wrote=0;
        bool ok=WriteFile(output.get(),fresh.data(),DWORD(fresh.size()),&wrote,nullptr) && wrote==fresh.size();
        output.reset();
        if(!ok || !MoveFileExW(temp.c_str(),live.c_str(),newFile?0:MOVEFILE_REPLACE_EXISTING))DeleteFileW(temp.c_str());
    }
    FreeLibrary(next);
}
} // namespace

bool available(){
    auto file=path();
    return file.size()>4 && !_wcsicmp(file.c_str()+file.size()-4,L".exe") && current()!=Version{};
}
wstring currentVersion(){return label(current());}

void show(HWND owner,HWND host,const Config& c){
    if(!available() || pending)return;
    try{
        Release release;
        if(!Dialog(0,c).run(owner,c.tr(L"Checking for updates…"),[&](Progress& p){release=latest(p);}))return;
        if(release.version<=current()){
            auto message=L"NORAD@home "+currentVersion()+L"\n\n"+c.tr(L"You’re up to date.");
            MessageBoxW(owner,message.c_str(),L"NORAD@home",MB_OK|MB_ICONINFORMATION);
            return;
        }
        auto version=L"NORAD@home "+label(release.version);
        if(!confirm(owner,version,currentVersion()+L"  →  "+label(release.version)+format(L"   ·   %.1f MB",release.size/1e6),
                    c.tr(L"Download update"),release.notes))return;
        auto stage=std::make_unique<Stage>();
        stage->create(parent(path()));
        if(!Dialog(release.size,c).run(owner,version,[&](Progress& p){download(p,*stage,release);}))return;
        if(!confirm(owner,version,c.tr(L"Download verified. Restart NORAD@home to install the update?"),
                    c.tr(L"Install and restart")))return;
        require(IsWindow(host) && PostMessageW(host,WM_CLOSE,0,0),L"Cannot restart. Please open Settings in the desktop app.");
        pendingVersion=release.version;
        pending=std::move(stage);
    }catch(const wchar_t* message){
        MessageBoxW(owner,message,L"NORAD@home",MB_OK|MB_ICONWARNING);
    }catch(...){
        MessageBoxW(owner,L"Unable to check for updates.",L"NORAD@home",MB_OK|MB_ICONWARNING);
    }
}

void restarted(const wchar_t* args){
    constexpr wchar_t prefix[]=L"--updated ";
    if(wcsncmp(args,prefix,std::size(prefix)-1))return;
    wstring id=args+std::size(prefix)-1;
    GUID parsed{};
    if(id.size()!=38 || id.front()!='{' || FAILED(CLSIDFromString(id.c_str(),&parsed)))return;
    Handle ready(OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName(id).c_str()),CloseHandle);
    if(!ready || !SetEvent(ready.get()))return;
    auto dir=parent(path())+L".norad-update-"+id;
    if(GetFileAttributesW(dir.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)return;
    // The old image stays locked until the previous process returns from main.
    std::thread([dir]{
        auto old=dir+L"\\previous.exe";
        for(int i=0;i<100 && !DeleteFileW(old.c_str());++i)Sleep(100);
        DeleteFileW((dir+L"\\previous.scr").c_str());
        RemoveDirectoryW(dir.c_str());
    }).detach();
}

int finish(int code){
    if(!pending || code)return code;
    auto app=path(),scr=parent(app)+saver;
    auto next=pending->file(L"next.exe");
    try{
        // Recheck under a write lock after the confirmation dialog.
        Handle lock(CreateFileW(next.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr),CloseHandle);
        require(lock.get()!=INVALID_HANDLE_VALUE && pendingVersion>current(),L"Unable to reopen the verified update.");
        verify(next,pendingVersion);
        auto attr=GetFileAttributesW(scr.c_str());
        bool hasSaver=attr!=INVALID_FILE_ATTRIBUTES;
        if(hasSaver){
            require(!(attr&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) && productVersion(scr)!=Version{},
                    L"The existing screen saver is not a NORAD@home program. It has been left alone.");
            require(CopyFileW(next.c_str(),pending->file(L"next.scr").c_str(),TRUE),L"Unable to stage the screen saver.");
        }
        require(replaceFiles(*pending,app,hasSaver,[&]{
            refreshSkins(*pending,app);
            return launch(app,pending->id);
        }),L"Update failed. Your previous version was restored.");
        return 0;
    }catch(const wchar_t* message){
        auto text=wstring(message)+L"\n\n"+pending->folder;
        MessageBoxW(nullptr,text.c_str(),L"NORAD@home",MB_OK|MB_ICONWARNING);
        if(productVersion(app)==current())launch(app);
        return 1;
    }
}
} // namespace hud::update
