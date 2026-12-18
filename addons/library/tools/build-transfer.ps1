param([string]$BuildDir,[string]$DevDir,[int]$Jobs=5)
$ErrorActionPreference='Stop'
$source=Split-Path -Parent $PSScriptRoot
if(!$DevDir){$DevDir=[IO.Path]::GetFullPath("$source/../../../Dev")}
if(!$BuildDir){$BuildDir="$DevDir/library-build/transfer"}
$build=$BuildDir
$tools="$DevDir/toolchain"
$sdk="$DevDir/ucrt64"
$env:Path="$sdk\bin;$env:Path"
$cmake="$tools\cmake\data\bin\cmake.exe"
$ninja=(Get-ChildItem -LiteralPath $tools -Filter ninja.exe -Recurse|Select-Object -First 1).FullName
# Build the DLL with the same Asio headers as the worker. Do not silently
# substitute the prebuilt UCRT64 DLL (Boost 1.92 in the 2.1.3-2 archive).
$deps=Join-Path (Split-Path -Parent ([IO.Path]::GetFullPath($build))) 'deps'
$name='libtorrent-rasterbar-2.1.3'
$archive="$deps/$name.tar.gz"
if(!(Test-Path -LiteralPath $archive)){$archive="$DevDir/deps/$name.tar.gz"}
if(!(Test-Path -LiteralPath $archive)){throw "Missing $name.tar.gz. Run python addons/library/tools/prepare-transfer.py --source-only --fetch"}
if((Get-FileHash -LiteralPath $archive).Hash -ne 'de05681acc564651211b4351af7d633a7a225587f0604611d657729dec299ae6'){throw 'Unexpected libtorrent source archive'}
$lt="$deps/$name"
if(!(Test-Path -LiteralPath "$lt/CMakeLists.txt")){
    New-Item -ItemType Directory -Force -Path $deps|Out-Null
    & tar -xf $archive -C $deps
    if($LASTEXITCODE){throw 'Failed to extract libtorrent'}
}
$lbuild="$deps/build"
$runtime="$source/transfer/runtime.cmake".Replace('\','/')
& $cmake -S $lt -B $lbuild -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_PREFIX_PATH=$sdk" "-DOPENSSL_ROOT_DIR=$sdk" "-DCMAKE_CXX_COMPILER=$sdk/bin/g++.exe" "-DCMAKE_C_COMPILER=$sdk/bin/gcc.exe" "-DCMAKE_PROJECT_INCLUDE=$runtime" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG" "-DCMAKE_SHARED_LINKER_FLAGS=-s" "-DBUILD_SHARED_LIBS=ON" "-DNO_EXAMPLES=ON" "-DNO_TESTS=ON"
if($LASTEXITCODE){throw 'Configure libtorrent failed'}
& $cmake --build $lbuild --target torrent-rasterbar --parallel $Jobs
if($LASTEXITCODE){throw 'Build libtorrent failed'}
& $cmake -S "$source\transfer" -B "$build" -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_CXX_COMPILER=$sdk\bin\g++.exe" "-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG" "-DCMAKE_EXE_LINKER_FLAGS=-s" "-DTORRENT_RUNTIME_DIR=$lbuild"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake --build "$build"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
foreach ($lib in 'libtorrent-rasterbar.dll','libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll','libssl-4-x64.dll','libcrypto-4-x64.dll') {
    $from = Join-Path "$sdk\bin" $lib
    if($lib -eq 'libtorrent-rasterbar.dll'){$from=Join-Path $lbuild $lib}
    $to = Join-Path "$build" $lib
    if ((Test-Path -LiteralPath $to) -and (Get-FileHash -LiteralPath $from).Hash -eq (Get-FileHash -LiteralPath $to).Hash) { continue }
    Copy-Item -LiteralPath $from -Destination $to
}
$channel="$lt/deps/libdatachannel"
$credits=foreach($path in 'LICENSE','deps/json/LICENSE.MIT','deps/libjuice/LICENSE','deps/libsrtp/LICENSE','deps/plog/LICENSE','deps/usrsctp/LICENSE.md'){
    "=== libdatachannel/$path ==="
    [IO.File]::ReadAllText("$channel/$path")
}
$credits+='=== GCC libquadmath (LGPL 2.1 or later) ==='
$credits+=[IO.File]::ReadAllText("$sdk/share/licenses/gettext-runtime/intl/COPYING.LIB")
$credits | Set-Content "$build/runtime-notices.txt" -Encoding utf8
