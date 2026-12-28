#pragma once
// The original drawing and calendar code uses fixed Win32 data layouts.
// These small value types keep that code independent of AppKit and Objective-C.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>

constexpr bool IS_HIGH_SURROGATE(wchar_t c){return c>=0xd800 && c<=0xdbff;}
constexpr bool IS_LOW_SURROGATE(wchar_t c){return c>=0xdc00 && c<=0xdfff;}
constexpr int LF_FACESIZE=32;
using BYTE = uint8_t;
using WORD = uint16_t;
using DWORD = uint32_t;
using LONG = int32_t;
using UINT = unsigned;
using ULONGLONG = unsigned long long;
using COLORREF = uint32_t;
struct POINT { LONG x,y; };
struct RECT { LONG left,top,right,bottom; };
constexpr COLORREF RGB(unsigned r,unsigned g,unsigned b){
    return (r&255) | ((g&255)<<8) | ((b&255)<<16);
}
constexpr BYTE GetRValue(COLORREF c){return c;}
constexpr BYTE GetGValue(COLORREF c){return c>>8;}
constexpr BYTE GetBValue(COLORREF c){return c>>16;}
inline int MulDiv(int n,int a,int b){return int(std::round(double(n)*a/b));}
inline bool IsRectEmpty(const RECT* r){return r->right<=r->left || r->bottom<=r->top;}
inline bool IntersectRect(RECT* r,const RECT* a,const RECT* b){
    *r={std::max(a->left,b->left),std::max(a->top,b->top),
        std::min(a->right,b->right),std::min(a->bottom,b->bottom)};
    if(!IsRectEmpty(r))return true;
    *r={};
    return false;
}
inline bool PtInRect(const RECT* r,POINT p){
    return p.x>=r->left && p.x<r->right && p.y>=r->top && p.y<r->bottom;
}
inline bool IsCharAlphaW(wchar_t c){return std::iswalpha(c);}
inline bool IsCharUpperW(wchar_t c){return std::iswupper(c);}
inline void CharLowerBuffW(wchar_t* p,unsigned n){
    for(unsigned i=0;i<n;i++)p[i]=std::towlower(p[i]);
}
inline void CharUpperBuffW(wchar_t* p,unsigned n){
    for(unsigned i=0;i<n;i++)p[i]=std::towupper(p[i]);
}
inline int _wtoi(const wchar_t* s){return int(wcstol(s,nullptr,10));}
inline int _wcsicmp(const wchar_t* a,const wchar_t* b){
    while(*a && towlower(*a)==towlower(*b)){++a;++b;}
    return int(towlower(*a))-int(towlower(*b));
}

struct SYSTEMTIME {WORD wYear,wMonth,wDayOfWeek,wDay,wHour,wMinute,wSecond,wMilliseconds;};
struct FILETIME {DWORD dwLowDateTime,dwHighDateTime;};
struct ZoneId {const char* name;};
bool FileTimeToSystemTime(const FILETIME*,SYSTEMTIME*);
bool SystemTimeToFileTime(const SYSTEMTIME*,FILETIME*);
bool SystemTimeToTzSpecificLocalTimeEx(const ZoneId*,const SYSTEMTIME*,SYSTEMTIME*);
void GetSystemTimeAsFileTime(FILETIME*);
int GetDateFormatEx(const wchar_t*,int,const SYSTEMTIME*,const wchar_t*,wchar_t*,int,void*);
inline DWORD GetCurrentProcessId(){return DWORD(getpid());}
inline ULONGLONG GetTickCount64(){
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

constexpr int CP_UTF8=65001,MB_ERR_INVALID_CHARS=8;
int MultiByteToWideChar(int,int,const char*,int,wchar_t*,int);
int WideCharToMultiByte(int,int,const wchar_t*,int,char*,int,void*,void*);
namespace mac {
std::string utf8(std::wstring_view);
std::wstring wide(std::string_view);
std::string path(std::wstring_view);
bool writeFile(const std::wstring&,const std::string&);
std::string download(const wchar_t*,const std::wstring&,size_t,bool,unsigned*,bool quick=false);
std::wstring language(const std::wstring&);
std::wstring decompose(const std::wstring&);
std::vector<uint32_t> radarImage(const std::string&);
void play(const void*,size_t);
bool offline();
std::string loopback(int port,const wchar_t* path);
}
inline FILE* _wfopen(const wchar_t* file,const wchar_t* mode){
    return fopen(mac::path(file).c_str(),mac::utf8(mode).c_str());
}
namespace mac {
// Bundled bytes live for the entire process. Map tiles retain views into them.
std::string_view resource(int id);
std::vector<std::pair<std::wstring,std::string>> userSkins();
bool unpack(const BYTE*,size_t,char*,size_t);
}
