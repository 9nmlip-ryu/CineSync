param(
    [string]$DevDir,[string]$BuildRoot,[string]$SdkDir,[string]$Controls,
    [string]$OutputDirectory,[string]$KeyFile,[int]$Jobs=5,[switch]$CheckCache
)
$ErrorActionPreference='Stop'
$source=Split-Path -Parent $PSScriptRoot
if(!$DevDir){$DevDir=[IO.Path]::GetFullPath("$source/../../../Dev")}
if(!$BuildRoot){$BuildRoot="$DevDir/library-build"}
if(!$SdkDir){$SdkDir=[IO.Path]::GetFullPath("$source/../../sdk")}
if(!$Controls){$Controls=[IO.Path]::GetFullPath("$SdkDir/../desktop/ui")}
if(!(Test-Path -LiteralPath "$Controls/qmldir")){throw "Missing public control kit"}
$build="$BuildRoot/lib"
$worker="$BuildRoot/transfer"
$tools="$DevDir/toolchain"
$qt="$DevDir/qt-sdk"
$bin="$qt/Tools/mingw1310_64/bin"
$cmake="$tools/cmake/data/bin/cmake.exe"
$ninja=(Get-ChildItem -LiteralPath $tools -Filter ninja.exe -Recurse|Select-Object -First 1).FullName
$original=$env:Path
$plugins=$env:QT_PLUGIN_PATH
$imports=$env:QML_IMPORT_PATH
try {
    $env:Path="$bin;$qt/bin;$original"
    $env:QT_QPA_PLATFORM='offscreen'
    $env:QT_QUICK_BACKEND='software'
    $env:QML_DISABLE_DISK_CACHE='1'
    $env:QT_PLUGIN_PATH="$qt/plugins"
    $env:QML_IMPORT_PATH="$qt/qml"
    & $cmake -S $source -B $build -G Ninja "-DCMAKE_PREFIX_PATH=$qt" "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_CXX_COMPILER=$bin/g++.exe" "-DCINESYNC_SDK=$SdkDir" "-DCINESYNC_UI=$Controls"
    if($LASTEXITCODE){throw 'Configure failed'}
    & $cmake --build $build --parallel $Jobs
    if($LASTEXITCODE){throw 'Provider build failed'}
    & "$tools/cmake/data/bin/ctest.exe" --test-dir $build --output-on-failure
    if($LASTEXITCODE){throw 'Provider tests failed'}
    & "$PSScriptRoot/build-transfer.ps1" -DevDir $DevDir -BuildDir $worker -Jobs $Jobs
    if($LASTEXITCODE){throw 'Worker build failed'}
    $env:Path="$bin;$qt/bin;$original"
    $checks=@('--worker','--magnet','--queue')
    if($CheckCache){$checks+='--cache'}
    foreach($flag in $checks){
        Write-Output "LibraryTests $flag"
        & "$build/LibraryTests.exe" $flag $worker
        if($LASTEXITCODE){throw "Transfer test failed $flag"}
    }
    if($OutputDirectory){
        if(!$KeyFile){throw 'An encrypted release key is required'}
        & "$PSScriptRoot/sign.ps1" -DevDir $DevDir -BuildDir $build -WorkerDir $worker -KeyFile $KeyFile -OutputDirectory $OutputDirectory
    }
}finally{$env:Path=$original;$env:QT_PLUGIN_PATH=$plugins;$env:QML_IMPORT_PATH=$imports}
