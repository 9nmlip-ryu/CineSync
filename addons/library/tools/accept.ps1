# Run in PowerShell 7 on Windows. Never use a live user profile.
param([Parameter(Mandatory)][string]$Install,[Parameter(Mandatory)][string]$HostBuild,
      [Parameter(Mandatory)][string]$Scratch,[Parameter(Mandatory)][string]$PackageDir,
      [Parameter(Mandatory)][string]$DevDir,
      [Parameter(Mandatory)][string]$ExpectedManifest)
$ErrorActionPreference='Stop'
$source=Split-Path -Parent $PSScriptRoot
$repo=[IO.Path]::GetFullPath("$source/../..")
$Install=(Resolve-Path -LiteralPath $Install).Path
$Scratch=[IO.Path]::GetFullPath($Scratch)
if(Test-Path -LiteralPath $Scratch){throw 'Choose a new test directory'}
if($Scratch.StartsWith($Install,[StringComparison]::OrdinalIgnoreCase) -or $Scratch.StartsWith($source,[StringComparison]::OrdinalIgnoreCase)){throw 'Use a separate test directory'}
$runner="$HostBuild/WorkspaceUpgrade.exe"
if(!(Test-Path -LiteralPath $runner)){throw 'Build WorkspaceUpgrade first'}
New-Item -ItemType Directory $Scratch|Out-Null
$env:QT_QPA_PLATFORM='offscreen'
$env:QT_QUICK_BACKEND='software'
$env:QT_FORCE_STDERR_LOGGING='1'
$env:QML_DISABLE_DISK_CACHE='1'
$env:QT_PLUGIN_PATH="$Install/app"
$env:QML_IMPORT_PATH="$Install/app/qml"
$env:PATH="$Install/app;$DevDir/qt-sdk/Tools/mingw1310_64/bin;$DevDir/qt-sdk/bin;$env:PATH"
function Write-InstallHashes([string]$name){
    Get-ChildItem -LiteralPath $Install -File -Recurse -Force | Sort-Object FullName | ForEach-Object {
        (Get-FileHash -LiteralPath $_.FullName).Hash+'  '+[IO.Path]::GetRelativePath($Install,$_.FullName)
    } | Set-Content "$Scratch/$name.sha256" -Encoding utf8
}
function Invoke-ModuleCase([string]$Profile,[string]$Action,[string]$Version,[string]$Path=''){
    $root="$Scratch/$Profile"
    if(!(Test-Path -LiteralPath $root)){
        New-Item -ItemType Directory $root|Out-Null
        Set-Content "$root/.test" 'CineSync-isolated-v2' -NoNewline -Encoding ascii
    }
    & $runner $root $Install $Action $Version $Path
    if($LASTEXITCODE){throw "Acceptance failed $Profile/$Action $LASTEXITCODE"}
    "$Profile $Action $Version OK" |Add-Content "$Scratch/cases.txt"
}
$inputDir=(Resolve-Path -LiteralPath $PackageDir).Path
$update="$Scratch/update"
New-Item -ItemType Directory $update|Out-Null
foreach($file in 'library.csaddon','library.json','SHA256SUMS.txt'){
    Copy-Item -LiteralPath "$inputDir/$file" -Destination "$update/$file"
}
$seed="$Install/app/addons/library.csaddon"
& node "$repo/tools/check-bundle.mjs" $seed
if($LASTEXITCODE){throw 'Seed signature or payload verification failed'}
$oldBytes=[IO.File]::ReadAllBytes($seed)
$oldLength=[Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($oldBytes,4))
$oldHeader=[Text.Encoding]::UTF8.GetString($oldBytes,8,$oldLength)|ConvertFrom-Json
$oldDoc=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($oldHeader.body))|ConvertFrom-Json
$oldVersion=[string]$oldDoc.version
if($oldVersion -notmatch '^\d+\.\d+\.\d+$' -or $oldDoc.platform -ne 'win-x64'){throw 'Expected a Windows seed'}
& node "$repo/tools/check-bundle.mjs" "$update/library.csaddon"
if($LASTEXITCODE){throw 'Bundle signature or payload verification failed'}
$sums=Get-Content -LiteralPath "$update/SHA256SUMS.txt"
foreach($file in 'library.csaddon','library.json'){
    if($sums -notcontains ((Get-FileHash -LiteralPath "$update/$file").Hash+"  $file")){throw "Wrong checksum for $file"}
}
$package=[IO.File]::ReadAllBytes("$update/library.csaddon")
$length=[Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($package,4))
$json=[Text.Encoding]::UTF8.GetString($package,8,$length)
if($json -cne [IO.File]::ReadAllText("$update/library.json")){throw 'Detached manifest mismatch'}
$doc=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String(($json|ConvertFrom-Json).body))|ConvertFrom-Json
$version=[string]$doc.version
if($version -notmatch '^\d+\.\d+\.\d+$' -or $doc.serial -le $oldDoc.serial -or [version]$version -le [version]$oldVersion -or $doc.platform -ne 'win-x64'){throw 'Expected a new Windows release'}
$worker=@($doc.files|Where-Object {$_.name -ceq 'addon/worker/CineSyncTransfer.exe'})
if($worker.Count -ne 1){throw 'Missing or duplicate signed worker'}
Write-InstallHashes before
$expected=@(Get-Content -LiteralPath $ExpectedManifest)
if(!$expected.Count -or (Compare-Object $expected @(Get-Content "$Scratch/before.sha256"))){throw 'Installation differs from the reference manifest'}
& "$Install/CineSync.exe" --smoke --require-workspace --show-settings 12 | Out-Host
if($LASTEXITCODE){throw 'Installed host smoke failed'}
Invoke-ModuleCase main init $oldVersion
& "$PSScriptRoot/lifecycle.ps1" -Scratch $Scratch -Install $Install -BaselineVersion $oldVersion -Version $version -WorkerHash $worker[0].sha256
if((Get-Content "$Scratch/cases.txt").Count -ne 19){throw 'Incomplete lifecycle coverage'}
