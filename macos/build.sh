#!/bin/bash
# Everything needed to build the app ships with Apple's command line tools.
set -euo pipefail
cd "$(dirname "$0")/.."
export MACOSX_DEPLOYMENT_TARGET=13.0
# One download for Apple silicon and Intel Macs.
export ARCH_FLAGS="-arch arm64 -arch x86_64"
app="build/NORAD@home.app"
resources="$app/Contents/Resources"
mkdir -p "$resources" "$app/Contents/MacOS" build/obj
plutil -lint macos/Info.plist
cp macos/Info.plist "$app/Contents/"
cp -R Skins "$resources/"
# Reuse the Windows artwork without checking in a second set of icons.
mkdir -p build/NORAD.iconset
for size in 16 32 128 256 512; do
    sips -s format png -z "$size" "$size" src/hud.ico --out "build/NORAD.iconset/icon_${size}x${size}.png" >/dev/null
    sips -s format png -z "$((size*2))" "$((size*2))" src/hud.ico --out "build/NORAD.iconset/icon_${size}x${size}@2x.png" >/dev/null
done
iconutil -c icns build/NORAD.iconset -o "$resources/NORAD.icns"
cp third_party/maps/*.bin third_party/energy/plants.bin third_party/stations/catalog.bin "$resources/"
cp third_party/sgp4/LICENSE "$resources/SGP4.txt"
cp LICENSE "$resources/"
cp third_party/astronomy/LICENSE "$resources/Astronomy.txt"
cp third_party/sky/LICENSE "$resources/Sky.txt"
cp third_party/picojson-LICENSE.txt third_party/maps/SeaRoute-LICENSE.txt third_party/maps/Parks-LICENSE.txt "$resources/"
# Keep objects outside the bundle. Never link stale objects from previous builds.
clang $ARCH_FLAGS -O2 -std=c11 -c third_party/astronomy/astronomy.c -o build/obj/astronomy.o
sources=(macos/*.mm src/{aircraft,cooling,cruises,dsn,restrictions,data,energy,ephemeris,feeds,full-map,instruments,juno,language,launch,layout,map,map-search,marine,receivers,render,satellites,screensaver,stations}.cpp)
objects=(build/obj/astronomy.o)
compile() {
    local source=$1
    local flags=(-O2 -std=c++20 -isystem "$(xcrun --show-sdk-path)/usr/include/libxml2" -Isrc -Imacos -isystem third_party -Wall -Wno-deprecated-declarations)
    if [[ $source = *.mm ]]; then flags+=(-fobjc-arc); fi
    clang++ $ARCH_FLAGS "${flags[@]}" -c "$source" -o "build/obj/$(basename "$source").o"
}
export -f compile
printf '%s\n' "${sources[@]}" | xargs -P 4 -n 1 /bin/bash -c 'compile "$1"' _
for file in "${sources[@]}"; do objects+=("build/obj/$(basename "$file").o"); done
exe="$app/Contents/MacOS/NORAD"
clang++ $ARCH_FLAGS "${objects[@]}" -o "$exe" -framework NaturalLanguage -framework Cocoa -framework QuartzCore -framework ServiceManagement -framework CoreText -framework IOKit -framework ImageIO -framework CoreAudio -lcurl -lxml2
lipo "$exe" -verify_arch arm64 x86_64
codesign --force --sign - "$app"
codesign --verify --strict --all-architectures "$app"
if [[ ${1:-} = --test ]]; then
    mkdir -p build/previews
    "$exe" --test
    if [[ "$OSTYPE" == darwin* && "${CI:-false}" == true ]]; then "$exe" --smoke; fi
fi
ditto -c -k --keepParent "$app" build/NORAD-at-home-mac.zip
(cd build && shasum -a 256 NORAD-at-home-mac.zip > SHA256.txt)
