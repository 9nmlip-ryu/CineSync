# Offline by default. -Fetch restores Qt's Windows x64 SDK from official archives.
param([switch]$Fetch)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$dev = Join-Path $root 'Dev'
$cache = Join-Path $dev 'deps'
$sdk = Join-Path $dev 'qt-sdk'
New-Item -ItemType Directory -Path $cache,$sdk -Force | Out-Null
# Windows Server's tar.exe can read .7z headers even when it cannot decode LZMA.
$sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
if (!(Test-Path -LiteralPath $sevenZip -PathType Leaf)) {
    $sevenZip = (Get-Command 7z.exe -CommandType Application -ErrorAction SilentlyContinue).Source
}
$hashes = [ordered]@{
    qtimageformats = '8CA361259B8C9A72AD9117E064AC6FBEF58342002B4EED1EA27678DBE560F0C8'
    qtwebsockets = 'C77F049FDADBCBBFC5C8146D27177D34A1BC08496A5B834B9E11D86EF72C4D9E'
    mingw1310 = 'A7B502294A903B64FCCD4A41BA39F48D3F6C9A5ECE167F0CFAEAC920D15B344F'
    qtbase = 'A2CD09053E907B161D84696EC5F1C316CFC089482C5B04DE9141B949FA19ACD1'
    qtdeclarative = 'D69F20DDE15FADE6A6A535CD181D64DA33347E5E853EBF3D6FF7DD4A149DC029'
    qtsvg = '0DD973A4E6441F93C943103676555F8E8F96114949D22E3B3D2F3571BF5B0115'
    qttools = 'FE14B579D8AE4ED91CBCC4FD8F9476CF12D2690FDAB07B56F2924743066026C2'
}
$base = 'https://download.qt.io/online/qtsdkrepository/windows_x86/desktop'
foreach ($name in $hashes.Keys) {
    $archive = Join-Path $cache "$name.7z"
    if (!(Test-Path -LiteralPath $archive) -and $Fetch) {
        $uri = "$base/qt6_683/qt6_683/qt.qt6.683.win64_mingw/6.8.3-0-202503201308$name-Windows-Windows_10_22H2-Mingw-Windows-Windows_10_22H2-X86_64.7z"
        if ($name -eq 'qtwebsockets') { $uri=$uri.Replace('qt.qt6.683.win64_mingw','qt.qt6.683.addons.qtwebsockets.win64_mingw') }
        if ($name -eq 'qtimageformats') { $uri=$uri.Replace('qt.qt6.683.win64_mingw','qt.qt6.683.addons.qtimageformats.win64_mingw') }
        if ($name -eq 'mingw1310') {
            $uri = "$base/tools_mingw1310/qt.tools.win64_mingw1310/13.1.0-202407240918mingw1310.7z"
        }
        Invoke-WebRequest -Uri $uri -OutFile $archive -TimeoutSec 240
    }
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $hashes[$name]) {
        throw "Unexpected archive hash for $name"
    }
    $files = @()
    if ($name -eq 'qtimageformats') { $files = @('plugins/imageformats/qwebp.dll') }
    if ($sevenZip) {
        & $sevenZip x -aos -bd "-o$sdk" $archive @files
    } else {
        tar -xkf $archive -C $sdk @files
    }
    if ($LASTEXITCODE) { throw "Unable to extract $name" }
    if ($files.Count -and !(Test-Path -LiteralPath (Join-Path $sdk $files[0]) -PathType Leaf)) {
        throw "Missing $($files[0]) in $name"
    }
}
