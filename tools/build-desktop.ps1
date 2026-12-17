param([switch]$Deploy,[switch]$Beta,[string]$LocalAddon='')
$ErrorActionPreference='Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$source = Split-Path -Parent $PSScriptRoot
$tools = "$root\Dev\toolchain"
$sdk = "$root\Dev\qt-sdk"
$compiler = "$sdk\Tools\mingw1310_64\bin"
$env:Path = "$compiler;$sdk\bin;$env:Path"
$ninja = (Get-ChildItem -LiteralPath $tools -Recurse -Filter ninja.exe | Select-Object -First 1).FullName
$cmake = "$tools\cmake\data\bin\cmake.exe"
$build = "$root\Dev\desktop"
if ((Split-Path -Leaf $source) -ne "Source") { $build = "$root\Dev\desktop-v1" }
if ($LocalAddon) {
    $LocalAddon = (Resolve-Path -LiteralPath $LocalAddon).Path.Replace('\','/')
    $build = "$root\Dev\desktop-personal"
}
$transfer = "$root\Dev\transfer"
if ((Split-Path -Leaf $source) -ne "Source") { $transfer = "$root\Dev\transfer-v1" }
& $cmake -S "$source\desktop" -B $build -G Ninja "-DCINESYNC_LOCAL_ADDON=$LocalAddon" "-DCINESYNC_LIBRARY_BASE=" "-DCINESYNC_LIBRARY_FIXTURE=" "-DCINESYNC_BETA=$($Beta.IsPresent)" "-DCMAKE_PREFIX_PATH=$sdk" "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_C_COMPILER=$compiler\gcc.exe" "-DCMAKE_CXX_COMPILER=$compiler\g++.exe"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake --build $build --parallel 4
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& "$tools\cmake\data\bin\ctest.exe" --test-dir $build --output-on-failure
if ($LASTEXITCODE) { exit $LASTEXITCODE }
if ($Deploy) {
    # Keep the UCRT64 toolchain for the worker out of Qt's DLL search path.
    $qtPath = $env:Path
    try { & "$PSScriptRoot\build-transfer.ps1" } finally { $env:Path = $qtPath }
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    $channel = if ($Beta) { 'Beta' } else { 'Stable' }
    $package = "$root\dist\CineSync-$channel-$(Get-Date -Format yyyyMMdd-HHmmss)"
    if ($LocalAddon) { $package = "$root\Private\dist\CineSync-Personal-$(Get-Date -Format yyyyMMdd-HHmmss)" }
    $target = "$package\app"
    $docs = "$package\docs"
    New-Item -Path $package,$target,$docs -ItemType Directory | Out-Null
    Copy-Item -LiteralPath "$build\launcher\CineSync.exe" -Destination $package
    Copy-Item -LiteralPath "$build\CineSync.exe" -Destination $target
    if ($LocalAddon) {
        Copy-Item -LiteralPath "$build\addon" -Destination "$target\addon" -Recurse
    }
    Copy-Item -LiteralPath "$source\extension" -Destination "$package\extension" -Recurse
    Copy-Item -LiteralPath "$build\libcrypto-4-x64.dll","$build\rnnoise.dll","$build\livekit_ffi.dll","$build\vcruntime140.dll" -Destination $target
    Copy-Item -LiteralPath "$source\native\LICENSE-livekit.md","$source\native\LICENSE-pyrnnoise.txt","$source\native\LICENSE-Opus.txt","$source\LICENSE-Mumble.txt" -Destination $docs
    Copy-Item -LiteralPath "$source\native\LICENSE-SpeexDSP.txt" -Destination $docs
    & "$sdk\bin\windeployqt.exe" --release --qmldir "$source\desktop" --no-translations --no-opengl-sw --no-system-d3d-compiler --dir $target "$target\CineSync.exe"
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    # ToolTip resolves QtQuick.Controls at runtime. The scanner only sees Basic.
    Copy-Item -LiteralPath "$sdk\plugins\imageformats\qwebp.dll" -Destination "$target\imageformats" -Force
    $controls = Join-Path $target "qml\QtQuick\Controls"
    New-Item -ItemType Directory -Force -Path $controls | Out-Null
    foreach ($file in "qmldir","plugins.qmltypes","qtquickcontrols2plugin.dll") {
        Copy-Item -LiteralPath "$sdk\qml\QtQuick\Controls\$file" -Destination $controls
    }
    New-Item -ItemType Directory -Force -Path "$target\sqldrivers" | Out-Null
    Copy-Item -LiteralPath "$sdk\plugins\sqldrivers\qsqlite.dll" -Destination "$target\sqldrivers"
    Copy-Item -LiteralPath "$sdk\plugins\platforms\qoffscreen.dll" -Destination "$target\platforms"
    New-Item -ItemType Directory -Force -Path "$target\tls" | Out-Null
    Copy-Item -LiteralPath "$build\tls\qopensslbackend.dll" -Destination "$target\tls"
    Copy-Item -LiteralPath "$build\libssl-3-x64.dll","$build\libcrypto-3-x64.dll" -Destination $target
    Copy-Item -LiteralPath "$root\Dev\qt-openssl\ucrt64\share\licenses\openssl\LICENSE" -Destination "$docs\LICENSE-Qt-OpenSSL.txt"
    Copy-Item -LiteralPath "$sdk\Tools\mingw1310_64\licenses" -Destination "$docs\mingw-licenses" -Recurse
    Copy-Item -LiteralPath "$source\assets\KEMAR.txt","$source\LGPL-3.txt","$source\GPL-3.txt","$source\desktop\README.md","$source\desktop\SUBTITLES.md" -Destination $docs
    Copy-Item -LiteralPath "$source\native\LICENSE-FFmpeg.txt","$source\native\FFmpeg-BUILD.txt" -Destination $docs
    Copy-Item -LiteralPath "$source\native\ffmpeg.exe" -Destination $target
    $worker = "$target\worker"
    New-Item -ItemType Directory -Force -Path "$worker\licenses" | Out-Null
    Copy-Item -LiteralPath "$transfer\CineSyncTransfer.exe" -Destination $worker
    Get-ChildItem -LiteralPath $transfer -Filter '*.dll' -File | Where-Object { $_.Name -in @('libtorrent-rasterbar.dll','libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll','libssl-4-x64.dll','libcrypto-4-x64.dll') } | Copy-Item -Destination $worker
    foreach ($name in 'libtorrent-rasterbar','openssl','boost','json','libgcc','libwinpthread','libstdc++','crt') {
        Copy-Item -LiteralPath "$root\Dev\ucrt64\share\licenses\$name" -Destination "$worker\licenses" -Recurse
    }
    foreach ($name in "libwinpthread-1.dll","libgcc_s_seh-1.dll","libstdc++-6.dll") {
        Copy-Item -LiteralPath "$compiler\$name" -Destination $target
    }
    # Verify deployment without the development SDK in PATH.
    $savePath = $env:Path
    $savePlatform = $env:QT_QPA_PLATFORM
    $saveBackend = $env:QT_QUICK_BACKEND
    $saveLogging = $env:QT_FORCE_STDERR_LOGGING
    try {
        $env:Path = "$env:windir\system32;$env:windir"
        $env:QT_QPA_PLATFORM = "offscreen"
        $env:QT_QUICK_BACKEND = "software"
        $env:QT_FORCE_STDERR_LOGGING = "1"
        $messages = & "$package\CineSync.exe" --smoke --show-room --preview 2>&1 | Out-String
        if ($LASTEXITCODE -ne 0 -or $messages -match 'QQmlComponent|QQmlApplicationEngine|qrc:/|\.qml:\d+|is not installed') {
            throw "Packaged desktop smoke test failed $LASTEXITCODE $messages"
        }
        if ($LocalAddon) {
            $messages = & "$package\CineSync.exe" --smoke --smoke-addon 2>&1 | Out-String
            if ($LASTEXITCODE -ne 0 -or $messages -match 'QQmlComponent|QQmlApplicationEngine|qrc:/|\.qml:\d+|is not installed') {
                throw "Packaged addon smoke test failed $LASTEXITCODE $messages"
            }
            Write-Output $messages
        }
        $env:Path = $savePath
        & "$build\CineSyncDownloadTests.exe" --worker $worker
        if ($LASTEXITCODE) { throw "Offline download and filing test failed $LASTEXITCODE" }
        & "$build\CineSyncDownloadTests.exe" --magnet $worker
        if ($LASTEXITCODE) { throw "Loopback metadata transfer failed $LASTEXITCODE" }
    } finally {
        $env:Path = $savePath
        $env:QT_QPA_PLATFORM = $savePlatform
        $env:QT_QUICK_BACKEND = $saveBackend
        $env:QT_FORCE_STDERR_LOGGING = $saveLogging
    }
    Write-Output $package
}
