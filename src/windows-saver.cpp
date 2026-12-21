#include "windows-saver.hpp"
#include "screensaver.hpp"
#include "instruments.hpp"
#include <objbase.h>
#include <cwctype>
#include <cerrno>

namespace hud {
SaverSetup SaverSetup::beside(const wstring& executable){
    auto end=executable.find_last_of(L"\\/");
    if(end==wstring::npos)return {};
    return {executable,executable.substr(0,end+1)+L"NORAD@home.scr"};
}

bool SaverSetup::available() const {
    DWORD attrs=GetFileAttributesW(saver.c_str());
    return attrs!=INVALID_FILE_ATTRIBUTES && !(attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}

bool SaverSetup::install(HWND owner,decltype(&ShellExecuteExW) open) const {
    // The ZIP contains two copies of one executable. Never install an unrelated
    // script or a stale version. Hold the files read-only through shell dispatch.
    if(!available())return false;
    auto read=[](const wstring& name){
        HANDLE file=CreateFileW(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
                                OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        return std::unique_ptr<void,decltype(&CloseHandle)>(file==INVALID_HANDLE_VALUE?nullptr:file,CloseHandle);
    };
    auto exe=read(widget),scr=read(saver);
    if(!exe || !scr)return false;
    LARGE_INTEGER expected{},actual{};
    if(!GetFileSizeEx(exe.get(),&expected) || !GetFileSizeEx(scr.get(),&actual) ||
       !expected.QuadPart || expected.QuadPart!=actual.QuadPart)return false;
    vector<BYTE> a(65536),b(a.size());
    for(auto left=expected.QuadPart;left>0;){
        DWORD count=DWORD(std::min<LONGLONG>(left,a.size())),n=0;
        if(!ReadFile(exe.get(),a.data(),count,&n,nullptr) || n!=count ||
           !ReadFile(scr.get(),b.data(),count,&n,nullptr) || n!=count ||
           memcmp(a.data(),b.data(),count)!=0)return false;
        left-=count;
    }

    // Explicit class works even when AutoCAD owns .scr. Windows handles
    // installation, its own security prompts, preview and idle settings.
    HRESULT apartment=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(apartment) && apartment!=RPC_E_CHANGED_MODE)return false;
    SHELLEXECUTEINFOW request{};
    request.cbSize=sizeof(request);
    request.fMask=SEE_MASK_CLASSNAME|SEE_MASK_NOASYNC;
    request.hwnd=owner;
    request.lpClass=L"scrfile";
    request.lpVerb=L"install";
    request.lpFile=saver.c_str();
    request.nShow=SW_SHOWNORMAL;
    bool opened=open(&request)!=FALSE;
    if(SUCCEEDED(apartment))CoUninitialize();
    return opened;
}

SaverCommand SaverCommand::parse(const wchar_t* args){
    auto spaces=[&]{while(iswspace(*args))++args;};
    spaces();
    if(!*args)return {Configure};
    if(*args!=L'/' && *args!=L'-')return {Invalid};
    auto flag=towlower(*++args);
    if(flag!=L's' && flag!=L'c' && flag!=L'p')return {Invalid};
    ++args;
    if(*args && *args!=L':' && !iswspace(*args))return {Invalid};
    spaces();
    if(!*args)return {flag==L's'?Run:flag==L'c'?Configure:Invalid};
    if(flag==L's')return {Invalid};
    if(*args==L':'){++args;spaces();}
    if(!iswdigit(*args))return {Invalid};
    wchar_t* end=nullptr;
    errno=0;
    auto number=wcstoull(args,&end,10);
    if(errno==ERANGE || number>UINTPTR_MAX || (!number && flag==L'p'))return {Invalid};
    args=end;spaces();
    if(*args)return {Invalid};
    return {flag==L'p'?Preview:Configure,reinterpret_cast<HWND>(UINT_PTR(number))};
}

namespace {
struct Preview {
    HWND parent=nullptr;
    Config config;
    Model model;
    SaverFrame frame;
    Tick refreshed=0;
    void refresh(HWND window){
        RECT bounds{};
        if(!IsWindow(parent) || GetParent(window)!=parent || !GetClientRect(parent,&bounds)){
            DestroyWindow(window);
            return;
        }
        RECT current{};
        GetClientRect(window,&current);
        if(!EqualRect(&current,&bounds))
            SetWindowPos(window,nullptr,0,0,bounds.right,bounds.bottom,SWP_NOZORDER|SWP_NOACTIVATE);
        if(IsRectEmpty(&bounds))return;
        // A representative wall, with no network requests or personal telemetry.
        // Render above the tiny monitor's resolution so labels and arcs downsample cleanly.
        auto utc=utcSeconds();
        if(utc>=refreshed+60 || utc<refreshed){
            model.instruments.clear();
            ephemeris(model.instruments,config.place,utc);
            model.instruments[StarChart]=starChart(config.place,utc);
            refreshed=utc;
        }
        // Lay out the preview like a real monitor, then shrink the entire
        // scene once for the small Windows control-panel preview.
        int h=std::clamp(int(1920.*bounds.bottom/bounds.right),720,2160);
        model.layout.grid=SaverFrame::gridFor(1920,h);
        model.update(config,Sample{},GetTickCount64(),false,false);
        if(frame.render(model,config,1920,h,utc))InvalidateRect(window,nullptr,FALSE);
    }
    static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM wp,LPARAM lp){
        if(m==WM_NCCREATE)
            SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
        auto* p=reinterpret_cast<Preview*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(!p)return DefWindowProcW(w,m,wp,lp);
        switch(m){
        case WM_TIMER:p->refresh(w);return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps{};
            auto dc=BeginPaint(w,&ps);
            RECT r{};GetClientRect(w,&r);
            if(!p->frame.pixels.empty())p->frame.present(dc,r,GetTickCount64());
            else{
                SetDCBrushColor(dc,p->config.saverStyle().backdrop());
                FillRect(dc,&r,HBRUSH(GetStockObject(DC_BRUSH)));
            }
            EndPaint(w,&ps);return 0;
        }
        case WM_DESTROY:KillTimer(w,1);PostQuitMessage(0);return 0;
        }
        return DefWindowProcW(w,m,wp,lp);
    }
};
}
int runPreview(HINSTANCE module,HWND parent){
    RECT r{};
    if(!parent || !IsWindow(parent) || !GetClientRect(parent,&r))return 1;
    WNDCLASSW wc{};
    wc.hInstance=module;wc.lpfnWndProc=Preview::proc;wc.lpszClassName=L"NORAD@home.Preview";
    if(!RegisterClassW(&wc))return 1;
    Preview preview;
    preview.parent=parent;
    auto& c=preview.config;
    if(!loadConfig(settingsPath(false),c))loadConfig(settingsPath(true),c);
    c=c.saverView();
    c.fullMap=false; // The tiny Control Panel sample uses sky readings only.
    c.setAllReadings(false);
    for(auto id:{StarChart,Planets,Moon,Sun})c.setReading(id,true);
    auto child=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_NOPARENTNOTIFY,wc.lpszClassName,L"",
        WS_CHILD|WS_VISIBLE|WS_DISABLED,0,0,r.right,r.bottom,parent,nullptr,module,&preview);
    if(!child)return 1;
    if(!SetTimer(child,1,1000,nullptr)){DestroyWindow(child);return 1;}
    preview.refresh(child);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    return 0;
}
}
