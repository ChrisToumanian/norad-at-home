#pragma once
#include <algorithm>
#ifdef __APPLE__
#include "quartz.hpp"
#else
#include <gdiplus.h>
#endif

namespace hud {
// Lift only lettering. The sampled plot palette, fade opacity and font metrics
// stay unchanged, including the fixed-width counters.
inline Gdiplus::Color quasarText(Gdiplus::Color color){
    auto lift=[](BYTE v){return BYTE(std::min(255,(v*9+4)/8));};
    return Gdiplus::Color(color.GetA(),lift(color.GetR()),lift(color.GetG()),lift(color.GetB()));
}
}
