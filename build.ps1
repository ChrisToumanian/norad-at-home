[CmdletBinding()]
param([switch]$Test, [switch]$TestWeather, [switch]$Screenshots, [switch]$Package)

$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    foreach ($tool in 'g++','gcc','windres','objdump') {
        if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
            throw "Missing $tool. Add the bin directory of a 64-bit MinGW-w64 POSIX toolchain to PATH."
        }
    }
    if ((& g++ -dumpmachine) -notmatch '^x86_64-w64-mingw32') { throw 'An x64 MinGW-w64 compiler is required.' }
    foreach ($dir in 'build','dist') { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    $flags = @('-std=c++17','-Os','-Wall','-Wextra','-DUNICODE','-D_UNICODE',
               '-Isrc','-isystem','third_party','-finput-charset=UTF-8','-fexec-charset=UTF-8')
    $libs = @('-static','-lgdiplus','-liphlpapi','-lwinhttp','-lpdh','-lcomctl32','-lcomdlg32',
              '-lshcore','-ldwmapi','-lgdi32','-lshell32','-lole32','-luuid','-lws2_32','-lruntimeobject','-loleaut32','-lwbemuuid','-lcabinet','-lwinmm','-lsetupapi','-lpowrprof','-lshlwapi','-lxmllite','-ldxgi','-lversion','-lwintrust','-lcrypt32','-lbcrypt')
    $common = @('build/updater.o','build/map-window.o','build/map-search.o','build/windows-saver.o','build/full-map.o','build/screensaver.o','build/instruments.o','build/energy.o','build/restrictions.o','build/cruises.o','build/ephemeris.o','build/feeds.o','build/dsn.o','build/juno.o','build/receivers.o','build/stations.o','build/telemetry.o','build/astronomy.o','build/layout.o','build/metrics.o','build/cooling.o','build/media.o','build/render.o','build/map.o','build/data.o','build/launch.o','build/aircraft.o','build/marine.o','build/satellites.o','build/language.o','build/startup.o','build/system.o')
    & windres -I . src/hud.rc -O coff -o build/resources.o
    if ($LASTEXITCODE) { throw 'Windows resources failed to compile.' }
    & gcc -std=c11 -Os -c third_party/astronomy/astronomy.c -o build/astronomy.o
    if ($LASTEXITCODE) { throw 'Astronomy Engine compilation failed.' }
    foreach ($file in 'windows-saver','full-map','screensaver','instruments','energy','ephemeris','feeds','restrictions','cruises','dsn','juno','receivers','stations','telemetry','layout','metrics','cooling','media','render','map','data','launch','aircraft','marine','satellites','language','startup','system','settings','updater','desktop','main','map-window','map-search') {
        Write-Host "Compiling $file.cpp"
        $options = $flags
        # Optimize the full-screen projection and bloom loops for throughput.
        if ($file -in 'screensaver','full-map','map-window') { $options += '-O2' }
        # GCC 12 warns on the inactive union in picojson's null value.
        if ($file -in 'data','feeds','telemetry','energy','restrictions','updater') { $options += '-Wno-maybe-uninitialized' }
        & g++ @options -c "src/$file.cpp" -o "build/$file.o"
        if ($LASTEXITCODE) { throw "Compilation failed for $file." }
    }
    & g++ -s -mwindows -municode -o build/norad-at-home.exe @common build/settings.o build/desktop.o build/main.o build/resources.o @libs
    if ($LASTEXITCODE) { throw 'Link failed.' }
    $imports = & objdump -p build/norad-at-home.exe
    if ($LASTEXITCODE -or ($imports -match 'DLL Name: lib(gcc|stdc|winpthread)')) { throw 'Static runtime check failed.' }
    if ($Test -or $TestWeather) {
        & g++ @flags tests/test.cpp -o build/tests.exe build/settings.o build/resources.o @common @libs
        if ($LASTEXITCODE) { throw 'Test compilation failed.' }
        if ($TestWeather) { & .\build\tests.exe --weather } else { & .\build\tests.exe }
        if ($LASTEXITCODE) { throw 'HUD tests failed.' }
        & g++ @flags -Wno-maybe-uninitialized tests/updater.cpp build/language.o build/resources.o -o build/test-updater.exe @libs
        if ($LASTEXITCODE) { throw 'Updater test compilation failed.' }
        & .\build\test-updater.exe
        if ($LASTEXITCODE) { throw 'Updater tests failed.' }
        & g++ @flags tests/desktop.cpp build/desktop.o -static -o build/desktop-test.exe
        if ($LASTEXITCODE) { throw 'Desktop test compilation failed.' }
    }
    if ($Screenshots) {
        New-Item -ItemType Directory -Force -Path docs | Out-Null
        & g++ @flags tests/screenshots.cpp -o build/screenshots.exe build/settings.o build/resources.o @common @libs
        if ($LASTEXITCODE) { throw 'Screenshot build failed.' }
        & .\build\screenshots.exe
        if ($LASTEXITCODE) { throw 'Could not render the HUD or retrieve the Tokyo forecast.' }
    }
    Copy-Item -LiteralPath build/norad-at-home.exe -Destination dist/norad-at-home.exe -Force
    Copy-Item -LiteralPath build/norad-at-home.exe -Destination build/NORAD@home.scr -Force
    Get-Item -LiteralPath dist/norad-at-home.exe | Select-Object FullName,Length
    if ($Package) { & .\tools\package.ps1 }
} finally {
    Pop-Location
}
