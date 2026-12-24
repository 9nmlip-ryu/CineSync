param([Parameter(Mandatory=$true)][string]$Deployment,[string]$OutputDirectory,[switch]$Beta)
$ErrorActionPreference='Stop'
$source=Split-Path -Parent $PSScriptRoot
$dist=Join-Path (Split-Path -Parent $source) dist
if($OutputDirectory){
    $dist=[IO.Path]::GetFullPath($OutputDirectory)
    [void][IO.Directory]::CreateDirectory($dist)
}
$folder=(Resolve-Path -LiteralPath $Deployment).Path
if(Test-Path -LiteralPath "$folder\app\addon"){throw "Only a clean standard desktop can be packaged"}
foreach ($entry in 'CineSync.exe','app\CineSync.exe','app\CineSync.Uninstall.exe','app\Qt6Core.dll','extension\local-update.js','extension\manifest.json','docs\README.md') {
    if (!(Test-Path -LiteralPath "$folder\$entry" -PathType Leaf)) {throw "Missing deployed file $entry"}
}
$version=(Get-Item -LiteralPath "$folder\app\CineSync.exe").VersionInfo.ProductVersion
if($version -notmatch '^\d+\.\d+\.\d+$' -or (Get-Item -LiteralPath "$folder\CineSync.exe").VersionInfo.ProductVersion -ne $version){throw "Invalid or mismatched deployment version"}
$label=if($Beta){"$version-beta.1"}else{$version}
$packageName="CineSync-v$label"
$zip="$dist\$packageName-win64.zip"
$exe="$dist\$packageName-Setup.exe"
$hashes="$dist\$packageName-SHA256SUMS.txt"
foreach($name in $zip,$exe,$hashes){if(Test-Path -LiteralPath $name){throw "Output already exists: $name"}}
$files=Get-ChildItem -LiteralPath $folder -File -Recurse
foreach ($file in $files) {
    if($file.FullName -eq "$folder\app\addons\library.csaddon"){
        & node "$PSScriptRoot/check-bundle.mjs" $file.FullName
        if($LASTEXITCODE){throw 'Bundle validation failed'}
        continue
    }
    if($file.FullName.StartsWith("$folder\app\addons\",[StringComparison]::OrdinalIgnoreCase) -or
       $file.Name -in 'CineSyncTransfer.exe','libtorrent-rasterbar.dll' -or $file.Extension -in '.csaddon' ,'.csmodule','.pem','.pfx','.p12','.pkcs12','.key','.ini','.dpapi','.sys' -or
       $file.Name -in 'provider.dll','Bridge.exe','PersonalRuntime.exe','private-build.json','runtime-approval.json'){
        throw "Unexpected private or profile data in standard distribution"
    }
}
$archive=[IO.Compression.ZipFile]::Open($zip,'Create')
try {
    foreach($file in $files){
        $rel=[IO.Path]::GetRelativePath($folder,$file.FullName).Replace('\','/')
        if($file.Extension -in '.ini','.pem','.key','.sqlite','.db','.log','.py','.pyd','.torrent','.dmp','.pdb'){throw "Unexpected file $rel"}
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,$file.FullName,"$packageName/$rel",'Optimal')
    }
} finally { $archive.Dispose() }
$digest=(Get-FileHash -LiteralPath $zip).Hash
$work=Join-Path (Split-Path -Parent $source) ('Dev\setup-'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($work)
Set-Content -LiteralPath "$work\Digest.cs" -Value ('static class Digest {public const string Value="'+$digest+'", Version="'+$version+'.0", Label="'+$label+'", Product="M&C v'+$label+'", Folder="'+$packageName+'";}') -Encoding ascii
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /codepage:65001 /target:winexe /platform:x64 /optimize+ "/win32icon:$source\assets\icon.ico" "/resource:$source\assets\brand\setup-logo.png,logo.png" "/win32manifest:$PSScriptRoot\installer.manifest" /reference:System.IO.Compression.dll /reference:System.Drawing.dll /reference:System.Windows.Forms.dll /reference:Microsoft.CSharp.dll "/resource:$PSScriptRoot\legacy-132.txt,legacy-132" "/resource:$zip,client.zip" "/out:$exe" "$PSScriptRoot\Setup.cs" "$PSScriptRoot\InstallWindow.cs" "$PSScriptRoot\Occupied.cs" "$PSScriptRoot\Registration.cs" "$PSScriptRoot\InstallTree.cs" "$work\Digest.cs"
if($LASTEXITCODE){throw 'Installer build failed'}
$empty=Join-Path $work 'empty'
[void][IO.Directory]::CreateDirectory($empty)
foreach($dest in @("$work\verified",$empty)){
    $check=Start-Process -FilePath $exe -ArgumentList '--extract', ('"'+$dest+'"') -PassThru -Wait -WindowStyle Hidden
    if($check.ExitCode){throw "Installer extraction failed: $dest"}
    foreach($file in $files){
        $p=Join-Path $dest ([IO.Path]::GetRelativePath($folder,$file.FullName))
        if((Get-FileHash -LiteralPath $p).Hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash){throw "Extraction mismatch: $p"}
    }
    Write-Output "Verified $($files.Count) files under $dest"
}
@("$digest  $packageName-win64.zip","$((Get-FileHash -LiteralPath $exe).Hash)  $packageName-Setup.exe") |Set-Content -LiteralPath $hashes -Encoding ascii
Get-Content -LiteralPath $hashes
