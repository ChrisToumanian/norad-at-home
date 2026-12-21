# Package the final PE after any signing. The .scr is an identical copy.
[CmdletBinding()]
param(
    [string]$Executable = (Join-Path $PSScriptRoot '..\dist\norad-at-home.exe'),
    [string]$Output = (Join-Path $PSScriptRoot '..\dist\norad-at-home.zip')
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Split-Path -Parent $PSScriptRoot
$exe = (Resolve-Path -LiteralPath $Executable).Path
if ([IO.Path]::GetExtension($Output) -ne '.zip') { throw 'Choose a .zip output file.' }
$target = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
$temp = "$target.$([guid]::NewGuid()).tmp"
$files = [ordered]@{
    'norad-at-home.exe' = $exe
    'NORAD@home.scr' = $exe
    'Skins/Default.json' = Join-Path $root 'Skins\Default.json'
    'Skins/Evangelion.json' = Join-Path $root 'Skins\Evangelion.json'
    'Skins/Polar.json' = Join-Path $root 'Skins\Polar.json'
    'Skins/Techtronic.json' = Join-Path $root 'Skins\Techtronic.json'
    'Skins/Frutiger Aero.json' = Join-Path $root 'Skins\Frutiger Aero.json'
    "Skins/Amp.json" = Join-Path $root "Skins\Amp.json"
    "Skins/Jet.json" = Join-Path $root "Skins\Jet.json"
    "Skins/Quasar.json" = Join-Path $root "Skins\Quasar.json"
    'START-HERE.txt' = Join-Path $root 'docs\START-HERE.txt'
    'SKINS.md' = Join-Path $root 'SKINS.md'
    'docs/evangelion.png' = Join-Path $root 'docs\evangelion.png'
    'LICENSE' = Join-Path $root 'LICENSE'
}
foreach ($lib in 'astronomy','sgp4','sky') {
    $files["licenses/$lib.txt"] = Join-Path $root "third_party\$lib\LICENSE"
}
$files['licenses/Parks.txt'] = Join-Path $root 'third_party\maps\Parks-LICENSE.txt'
$files['licenses/SeaRoute.txt'] = Join-Path $root 'third_party\maps\SeaRoute-LICENSE.txt'
$files['licenses/picojson.txt'] = Join-Path $root 'third_party\picojson-LICENSE.txt'
try {
    $archive = [IO.Compression.ZipFile]::Open($temp,[IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($item in $files.GetEnumerator()) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,$item.Value,$item.Key)
        }
    } finally { $archive.Dispose() }
    Move-Item -LiteralPath $temp -Destination $target -Force
} finally {
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
}
Get-Item -LiteralPath $target | Select-Object FullName,Length
