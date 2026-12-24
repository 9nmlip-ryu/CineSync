param([switch]$Deploy,[switch]$Beta,[string]$LocalAddon='',[string]$BuildDir,[string]$Bundle,[string]$DevDir)
$ErrorActionPreference='Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$source = Split-Path -Parent $PSScriptRoot
if (!$DevDir) { $DevDir = "$root\Dev" }
$DevDir = [IO.Path]::GetFullPath($DevDir)
$tools = "$DevDir\toolchain"
$sdk = "$DevDir\qt-sdk"
$compiler = "$sdk\Tools\mingw1310_64\bin"
$env:Path = "$compiler;$sdk\bin;$env:Path"
$ninja = (Get-ChildItem -LiteralPath $tools -Recurse -Filter ninja.exe | Select-Object -First 1).FullName
$cmake = "$tools\cmake\data\bin\cmake.exe"
$build = "$DevDir\desktop"
if ((Split-Path -Leaf $source) -ne "Source") { $build = "$DevDir\desktop-v1" }
if ($LocalAddon) {
    $LocalAddon = (Resolve-Path -LiteralPath $LocalAddon).Path.Replace('\','/')
    $build = "$DevDir\desktop-personal"
}
if($BuildDir){$build=[IO.Path]::GetFullPath($BuildDir)}
& $cmake -S "$source\desktop" -B $build -G Ninja "-DCINESYNC_LOCAL_ADDON=$LocalAddon" "-DCINESYNC_TEST_WORKSPACE=" "-DCINESYNC_BETA=$($Beta.IsPresent)" "-DCINESYNC_DEV_ROOT=$($DevDir.Replace('\','/'))" "-DCMAKE_PREFIX_PATH=$sdk" "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_C_COMPILER=$compiler\gcc.exe" "-DCMAKE_CXX_COMPILER=$compiler\g++.exe"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake --build $build --parallel 4
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& "$tools\cmake\data\bin\ctest.exe" --test-dir $build --output-on-failure
if ($LASTEXITCODE) { exit $LASTEXITCODE }
if ($Deploy) {
    $channel = if ($Beta) { 'Beta' } else { 'Stable' }
    $package = "$root\dist\CineSync-$channel-$(Get-Date -Format yyyyMMdd-HHmmss)"
    if ($LocalAddon) { $package = "$root\Private\dist\CineSync-Personal-$(Get-Date -Format yyyyMMdd-HHmmss)" }
    $target = "$package\app"
    $docs = "$package\docs"
    New-Item -Path $package,$target,$docs -ItemType Directory | Out-Null
    Copy-Item -LiteralPath "$build\launcher\CineSync.exe" -Destination $package
    Copy-Item -LiteralPath "$build\CineSync.exe" -Destination $target
    & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /codepage:65001 /target:winexe /platform:x64 /optimize+ /reference:System.Windows.Forms.dll "/resource:$PSScriptRoot\legacy-132.txt,legacy-132" "/out:$target\CineSync.Update.exe" "$PSScriptRoot\Update.cs" "$PSScriptRoot\Registration.cs" "$PSScriptRoot\InstallTree.cs"
    if ($LASTEXITCODE) { throw 'Update helper build failed' }
    # Part of the signed files like the updater. In a portable folder it only explains how to remove it.
    & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /codepage:65001 /target:winexe /platform:x64 /optimize+ "/win32icon:$source\assets\icon.ico" "/resource:$source\assets\brand\setup-logo.png,logo.png" "/win32manifest:$PSScriptRoot\installer.manifest" /reference:System.Drawing.dll /reference:System.Windows.Forms.dll "/out:$target\CineSync.Uninstall.exe" "$PSScriptRoot\Uninstall.cs" "$PSScriptRoot\InstallWindow.cs" "$PSScriptRoot\Removal.cs" "$PSScriptRoot\Occupied.cs" "$PSScriptRoot\Registration.cs" "$PSScriptRoot\InstallTree.cs"
    if ($LASTEXITCODE) { throw 'Uninstaller build failed' }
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
    Copy-Item -LiteralPath "$DevDir\qt-openssl\ucrt64\share\licenses\openssl\LICENSE" -Destination "$docs\LICENSE-Qt-OpenSSL.txt"
    Copy-Item -LiteralPath "$sdk\Tools\mingw1310_64\licenses" -Destination "$docs\mingw-licenses" -Recurse
    Copy-Item -LiteralPath "$source\assets\KEMAR.txt","$source\LGPL-3.txt","$source\GPL-3.txt","$source\desktop\README.md" -Destination $docs
    Copy-Item -LiteralPath "$source\native\LICENSE-FFmpeg.txt","$source\native\FFmpeg-BUILD.txt" -Destination $docs
    Copy-Item -LiteralPath "$source\native\ffmpeg.exe" -Destination $target
    # Shared Qt API used by native providers even when the shell has no direct SQL imports.
    Copy-Item -LiteralPath "$sdk\bin\Qt6Sql.dll" -Destination $target -Force
    if($Bundle){
        & node "$PSScriptRoot/check-bundle.mjs" $Bundle
        if($LASTEXITCODE){throw 'Invalid standard module'}
        New-Item -ItemType Directory "$target\addons"|Out-Null
        Copy-Item -LiteralPath $Bundle -Destination "$target\addons\library.csaddon"
    }
    foreach ($name in "libwinpthread-1.dll","libgcc_s_seh-1.dll","libstdc++-6.dll") {
        Copy-Item -LiteralPath "$compiler\$name" -Destination $target
    }
    # The previous client verifies every file but does not forward its manifest.
    # Carry a deterministic inventory inside that signed component set.
    $inventory = @("CineSync/1")
    foreach ($f in (Get-ChildItem -LiteralPath $package -Recurse -File | Sort-Object FullName)) {
        $rel=[IO.Path]::GetRelativePath($package,$f.FullName).Replace('\','/')
        $inventory+=((Get-FileHash -LiteralPath $f.FullName).Hash.ToLowerInvariant()+[char]9+$rel)
    }
    [IO.File]::WriteAllLines("$docs\install-tree.txt",$inventory,[Text.UTF8Encoding]::new($false))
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
        if($Bundle){
            $messages = & "$package\CineSync.exe" --smoke --require-workspace --show-settings 12 2>&1 | Out-String
            if ($LASTEXITCODE -ne 0 -or $messages -match 'QQmlComponent|QQmlApplicationEngine|qrc:/|is not installed') {
                throw "Bundled module smoke failed $LASTEXITCODE $messages"
            }
        }
        if ($LocalAddon) {
            $messages = & "$package\CineSync.exe" --smoke --smoke-addon 2>&1 | Out-String
            if ($LASTEXITCODE -ne 0 -or $messages -match 'QQmlComponent|QQmlApplicationEngine|qrc:/|\.qml:\d+|is not installed') {
                throw "Packaged addon smoke test failed $LASTEXITCODE $messages"
            }
            Write-Output $messages
        }
        $env:Path = $savePath
    } finally {
        $env:Path = $savePath
        $env:QT_QPA_PLATFORM = $savePlatform
        $env:QT_QUICK_BACKEND = $saveBackend
        $env:QT_FORCE_STDERR_LOGGING = $saveLogging
    }
    Write-Output $package
}
