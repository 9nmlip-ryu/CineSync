param([Parameter(Mandatory=$true)][string]$Deployment,[string]$OutputDirectory)
$ErrorActionPreference='Stop'
$source=Split-Path -Parent $PSScriptRoot
$dist=Join-Path (Split-Path -Parent $source) dist
if($OutputDirectory){
    $dist=[IO.Path]::GetFullPath($OutputDirectory)
    [void][IO.Directory]::CreateDirectory($dist)
}
$folder=(Resolve-Path -LiteralPath $Deployment).Path
if(Test-Path -LiteralPath "$folder\app\addon"){throw "Only a clean standard desktop can be packaged"}
foreach ($entry in 'CineSync.exe','app\CineSync.exe','app\Qt6Core.dll','extension\local-update.js','extension\manifest.json','docs\README.md') {
    if (!(Test-Path -LiteralPath "$folder\$entry" -PathType Leaf)) {throw "Missing deployed file $entry"}
}
$zip="$dist\CineSync-v1.1.0-win64.zip"
$exe="$dist\CineSync-v1.1.0-Setup.exe"
$hashes="$dist\CineSync-v1.1.0-SHA256SUMS.txt"
foreach($name in $zip,$exe,$hashes){if(Test-Path -LiteralPath $name){throw "Output already exists: $name"}}
$files=Get-ChildItem -LiteralPath $folder -File -Recurse
foreach ($file in $files) {
    if($file.Extension -in '.csaddon','.csmodule','.pem','.pfx','.key','.ini','.dpapi','.sys' -or
       $file.Name -in 'provider.dll','Bridge.exe','PersonalRuntime.exe','private-build.json','runtime-approval.json'){
        throw "Unexpected private or profile data in standard distribution"
    }
}
$archive=[IO.Compression.ZipFile]::Open($zip,'Create')
try {
    foreach($file in $files){
        $rel=[IO.Path]::GetRelativePath($folder,$file.FullName).Replace('\','/')
        if($file.Extension -in '.ini','.pem','.key','.sqlite','.db','.log','.py','.pyd','.torrent','.dmp','.pdb'){throw "Unexpected file $rel"}
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,$file.FullName,"CineSync-v1.1.0/$rel",'Optimal')
    }
} finally { $archive.Dispose() }
$digest=(Get-FileHash -LiteralPath $zip).Hash
$work=Join-Path (Split-Path -Parent $source) ('Dev\setup-'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($work)
Set-Content -LiteralPath "$work\Digest.cs" -Value ('static class Digest {public const string Value="'+$digest+'";}') -Encoding ascii
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /codepage:65001 /target:winexe /platform:x64 /optimize+ "/win32icon:$source\assets\icon.ico" /reference:System.IO.Compression.dll /reference:System.Drawing.dll /reference:System.Windows.Forms.dll /reference:Microsoft.CSharp.dll "/resource:$zip,client.zip" "/out:$exe" "$PSScriptRoot\Setup.cs" "$work\Digest.cs"
if($LASTEXITCODE){throw 'Installer build failed'}
$check=Start-Process -FilePath $exe -ArgumentList '--extract', ('"'+$work+'\verified"') -PassThru -Wait -WindowStyle Hidden
if($check.ExitCode){throw 'Installer extraction failed'}
foreach($file in $files){
    $p=Join-Path "$work\verified" ([IO.Path]::GetRelativePath($folder,$file.FullName))
    if((Get-FileHash -LiteralPath $p).Hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash){throw "Extraction mismatch: $p"}
}
@("$digest  CineSync-v1.1.0-win64.zip","$((Get-FileHash -LiteralPath $exe).Hash)  CineSync-v1.1.0-Setup.exe") |Set-Content -LiteralPath $hashes -Encoding ascii
Write-Output "Verified $($files.Count) files under $work\verified"
Get-Content -LiteralPath $hashes
