$ErrorActionPreference='Stop'
$root=Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$source=Split-Path -Parent $PSScriptRoot
$build="$root\Dev\transfer"
if ((Split-Path -Leaf $source) -ne "Source") { $build="$root\Dev\transfer-v1" }
$tools="$root\Dev\toolchain"
$sdk="$root\Dev\ucrt64"
$env:Path="$sdk\bin;$env:Path"
$cmake="$tools\cmake\data\bin\cmake.exe"
$ninja=(Get-ChildItem -LiteralPath $tools -Filter ninja.exe -Recurse|Select-Object -First 1).FullName
& $cmake -S "$source\transfer" -B "$build" -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_CXX_COMPILER=$sdk\bin\g++.exe" "-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG" "-DCMAKE_EXE_LINKER_FLAGS=-s"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake --build "$build"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
foreach ($lib in 'libtorrent-rasterbar.dll','libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll','libssl-4-x64.dll','libcrypto-4-x64.dll') {
    $from = Join-Path "$sdk\bin" $lib
    $to = Join-Path "$build" $lib
    if ((Test-Path -LiteralPath $to) -and (Get-FileHash -LiteralPath $from).Hash -eq (Get-FileHash -LiteralPath $to).Hash) { continue }
    Copy-Item -LiteralPath $from -Destination $to
}
