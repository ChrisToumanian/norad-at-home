#pragma once
#include "hud.hpp"

namespace hud::update {
bool available();
wstring currentVersion();
void show(HWND window,HWND host,const Config& config);
void restarted(const wchar_t* args);
int finish(int exitCode);
}
