#pragma once
#include "hud.hpp"

namespace hud {
// The glass desktop stays click-through. Only the citation itself gets a
// mouse target, owned by the HUD and kept immediately above it in Z order.
struct DesktopCitation {
    HWND button=nullptr;
    ReadingLink link;
    bool watching=false,hot=false;
    wstring pressed;
    vector<uint32_t> edge;

    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
        auto self=reinterpret_cast<DesktopCitation*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            self=static_cast<DesktopCitation*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(self));
        }
        if(!self)return DefWindowProcW(w,msg,wp,lp);
        switch(msg){
        case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps{};auto dc=BeginPaint(w,&ps);
            RECT area{};GetClientRect(w,&area);
            self->link.drawFooter(dc,area,self->hot);
            EndPaint(w,&ps);return 0;
        }
        case WM_MOUSEMOVE:
            if(!self->hot){
                TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,w,0};
                TrackMouseEvent(&track);
                self->hot=true;InvalidateRect(w,nullptr,FALSE);
            }
            return 0;
        case WM_MOUSELEAVE:
            self->hot=false;InvalidateRect(w,nullptr,FALSE);return 0;
        case WM_LBUTTONDOWN:
            self->pressed=self->link.source.url;SetCapture(w);return 0;
        case WM_LBUTTONUP:{
            RECT r{};GetClientRect(w,&r);
            POINT p{short(LOWORD(lp)),short(HIWORD(lp))};
            auto url=std::move(self->pressed);
            if(GetCapture()!=w)return 0;
            ReleaseCapture();
            if(PtInRect(&r,p) && url==self->link.source.url)openReport(w,url);
            return 0;
        }
        case WM_CAPTURECHANGED:self->pressed.clear();return 0;
        case WM_NCDESTROY:self->button=nullptr;break;
        }
        return DefWindowProcW(w,msg,wp,lp);
    }
    void clear(){
        if(button && !link.source.url.empty()){
            if(GetCapture()==button)ReleaseCapture();
            ShowWindow(button,SW_HIDE);
        }
        hot=false;link={};
    }
    bool matches(const ReadingLink* next) const{
        return next && EqualRect(&next->bounds,&link.bounds) &&
            next->source.url==link.source.url && next->source.title==link.source.title;
    }
    void watch(HWND hud,bool enabled){
        if(enabled==watching || !hud)return;
        if(enabled)watching=SetTimer(hud,1,80,nullptr)!=0;
        else{KillTimer(hud,1);watching=false;clear();}
    }
    bool move(HWND hud,const ReadingLink* next){
        if(matches(next))return false;
        bool hadLink=!link.source.url.empty();
        clear();
        if(!next)return hadLink;
        if(!button){
            WNDCLASSW wc{};
            wc.hInstance=GetModuleHandleW(nullptr);
            wc.lpfnWndProc=proc;wc.hCursor=LoadCursorW(nullptr,IDC_HAND);
            wc.lpszClassName=L"NORAD@home.Source";
            if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return hadLink;
            button=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"",
                                   WS_POPUP,0,0,0,0,hud,nullptr,wc.hInstance,this);
            if(!button)return hadLink;
        }
        link=*next;
        RECT r=link.footer();
        MapWindowPoints(hud,nullptr,reinterpret_cast<POINT*>(&r),2);
        auto above=GetWindow(hud,GW_HWNDPREV);
        UINT flags=SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOOWNERZORDER;
        if(above==button)flags|=SWP_NOZORDER;
        if(!SetWindowPos(button,above,r.left,r.top,r.right-r.left,r.bottom-r.top,flags)){
            clear();return hadLink;
        }
        InvalidateRect(button,nullptr,FALSE);
        return true;
    }
    // A click-through window gets no mouse messages. Sample the cursor only
    // while a linked card is visible. Never put a link over another app.
    bool poll(HWND hud,const Surface& screen,bool settled){
        POINT p{};
        const ReadingLink* next=nullptr;
        if(watching && IsWindowVisible(hud) && GetCursorPos(&p)){
            auto local=p;
            ScreenToClient(hud,&local);
            next=screen.linkAt(local);
            if(next){
                HWND under=WindowFromPoint(p);
                if(under && under!=button && under!=hud){
                    wchar_t name[32]{};
                    GetClassNameW(GetAncestor(under,GA_ROOT),name,32);
                    if(wcscmp(name,L"Progman") && wcscmp(name,L"WorkerW"))next=nullptr;
                }
            }
        }
        if(!settled && !matches(next))next=nullptr;
        return move(hud,next);
    }

    // Swap only the perimeter pixels, then swap them back after presenting.
    // The next animation frame and the desktop below remain untouched.
    void swapOutline(Surface& screen){
        if(link.source.url.empty())return;
        auto r=link.bounds;
        size_t i=0;
        edge.resize(2*((r.right-r.left)+(r.bottom-r.top)),0xffffffffu);
        auto swap=[&](int x,int y){std::swap(screen.pixels[y*screen.grid.width()+x],edge[i++]);};
        for(int x=r.left;x<r.right;++x){swap(x,r.top);swap(x,r.bottom-1);}
        for(int y=r.top+1;y<r.bottom-1;++y){swap(r.left,y);swap(r.right-1,y);}
    }
};
}
