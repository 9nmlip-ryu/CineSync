param([switch]$Deploy)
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
$transfer = "$root\Dev\transfer"
if ((Split-Path -Leaf $source) -ne "Source") { $transfer = "$root\Dev\transfer-v1" }
& $cmake -S "$source\desktop" -B $build -G Ninja "-DCMAKE_PREFIX_PATH=$sdk" "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_CXX_COMPILER=$compiler\g++.exe"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake --build $build --parallel 4
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& "$tools\cmake\data\bin\ctest.exe" --test-dir $build --output-on-failure
if ($LASTEXITCODE) { exit $LASTEXITCODE }
if ($Deploy) {
    & "$PSScriptRoot\build-transfer.ps1"
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    $target = "$root\dist\CineSync-Native-$(Get-Date -Format yyyyMMdd-HHmmss)"
    New-Item -Path $target -ItemType Directory | Out-Null
    Copy-Item -LiteralPath "$build\CineSyncNative.exe" -Destination $target
    Copy-Item -LiteralPath "$source\extension" -Destination "$target\extension" -Recurse
    Copy-Item -LiteralPath "$build\libcrypto-4-x64.dll","$build\rnnoise.dll","$build\livekit_ffi.dll","$build\vcruntime140.dll" -Destination $target
    Copy-Item -LiteralPath "$source\native\LICENSE-livekit.md" -Destination "$target\LICENSE-livekit.md"
    Copy-Item -LiteralPath "$source\native\LICENSE-pyrnnoise.txt" -Destination "$target\LICENSE-pyrnnoise.txt"
    Copy-Item -LiteralPath "$build\opus.dll","$source\native\LICENSE-Opus.txt","$source\LICENSE-Mumble.txt" -Destination $target
    & "$sdk\bin\windeployqt.exe" --release --qmldir "$source\desktop" --no-translations --no-opengl-sw --no-system-d3d-compiler --dir $target "$target\CineSyncNative.exe"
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
    Copy-Item -LiteralPath "$root\Dev\qt-openssl\ucrt64\share\licenses\openssl\LICENSE" -Destination "$target\LICENSE-Qt-OpenSSL.txt"
    Copy-Item -LiteralPath "$sdk\Tools\mingw1310_64\licenses" -Destination "$target\mingw-licenses" -Recurse
    Copy-Item -LiteralPath "$source\assets\KEMAR.txt","$source\LGPL-3.txt","$source\GPL-3.txt","$source\desktop\README.md","$source\desktop\BETA26-AUDIT.md" -Destination $target
    Copy-Item -LiteralPath "$source\native\ffmpeg.exe","$source\native\LICENSE-FFmpeg.txt","$source\native\FFmpeg-BUILD.txt" -Destination $target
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
        $messages = & "$target\CineSyncNative.exe" --smoke --show-room --preview 2>&1 | Out-String
        if ($LASTEXITCODE -ne 0 -or $messages -match 'QQmlComponent|QQmlApplicationEngine|qrc:/|\.qml:\d+|is not installed') {
            throw "Packaged desktop smoke test failed $LASTEXITCODE $messages"
        }
    } finally {
        $env:Path = $savePath
        $env:QT_QPA_PLATFORM = $savePlatform
        $env:QT_QUICK_BACKEND = $saveBackend
        $env:QT_FORCE_STDERR_LOGGING = $saveLogging
    }
    Write-Output $target
}
