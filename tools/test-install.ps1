# Installer, update helper and uninstaller against stand-ins in a temporary folder.
# Never opens the profile of an installed CineSync and removes its own registry entries.
$ErrorActionPreference='Stop'
$source=Split-Path -Parent $PSScriptRoot
$csc="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$work=Join-Path ([IO.Path]::GetTempPath()) ('cinesync-tools-'+[guid]::NewGuid().ToString('N').Substring(0,8))
[void][IO.Directory]::CreateDirectory($work)
$common='/nologo','/codepage:65001','/platform:x64','/optimize+','/warnaserror+','/reference:System.Windows.Forms.dll','/reference:System.Drawing.dll','/reference:System.IO.Compression.dll','/reference:Microsoft.CSharp.dll'
$look="/win32icon:$source\assets\icon.ico","/win32manifest:$PSScriptRoot\installer.manifest","/resource:$source\assets\brand\setup-logo.png,logo.png"
$logo="/resource:$source\assets\brand\setup-logo.png,logo.png"
$legacy="/resource:$PSScriptRoot\legacy-132.txt,legacy-132"
function Build([string]$name,[string[]]$options,[string[]]$files){
    & $csc @common @options "/out:$work\$name.exe" @($files|ForEach-Object{if([IO.Path]::IsPathRooted($_)){$_}else{"$PSScriptRoot\$_.cs"}})
    if($LASTEXITCODE){throw "$name does not compile"}
}
# A dialog of the tools, found by its title among the windows of one or any process.
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
function Find-Window([string]$title){
    $root=[Windows.Automation.AutomationElement]::RootElement
    for($i=0;$i -lt 150;$i++){
        foreach($w in $root.FindAll('Children',[Windows.Automation.Condition]::TrueCondition)){if($w.Current.Name -eq $title){return $w}}
        Start-Sleep -Milliseconds 200
    }
    throw "No window: $title. Open: $(@($root.FindAll('Children',[Windows.Automation.Condition]::TrueCondition)|ForEach-Object{$_.Current.Name}) -join ' | ')"
}
function Press($window,[string]$text){
    $named=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::NameProperty,$text)
    for($i=0;$i -lt 150;$i++){
        $button=$window.FindFirst('Descendants',$named)
        if($button -and $button.Current.IsEnabled){$button.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke();return}
        Start-Sleep -Milliseconds 200
    }
    throw "No button: $text"
}
try{
    foreach($v in '1.0.0','1.1.0','1.2.0','1.3.0'){
        Set-Content -LiteralPath "$work\v$v.cs" -Encoding ascii -Value ('[assembly:System.Reflection.AssemblyInformationalVersion("'+$v+'")][assembly:System.Reflection.AssemblyVersion("'+$v+'.0")] static class Build {public const string Version="'+$v+'";}')
        Build "FakeApp-$v" @('/target:winexe') @('FakeApp',"$work\v$v.cs")
    }
    Build Update @('/target:winexe',$legacy) @('Update','Registration','InstallTree')
    Build Uninstall (@('/target:winexe')+$look) @('Uninstall','InstallWindow','Removal','Occupied','Registration','InstallTree')
    Build Tests @('/target:exe') @('InstallTests','Removal','Occupied','Registration','InstallTree')
    & "$work\Tests.exe" --tools $work "$source\extension"
    if($LASTEXITCODE){throw 'Installed copy tests failed'}

    $stage="$work\payload\CineSync-vtest"
    foreach($d in 'app','docs','extension'){[void][IO.Directory]::CreateDirectory("$stage\$d")}
    Copy-Item "$work\FakeApp-1.0.0.exe" "$stage\CineSync.exe"
    Copy-Item "$work\FakeApp-1.0.0.exe" "$stage\app\CineSync.exe"
    Copy-Item "$work\Update.exe" "$stage\app\CineSync.Update.exe"
    Copy-Item "$work\Uninstall.exe" "$stage\app\CineSync.Uninstall.exe"
    Set-Content "$stage\docs\README.md" 'test'; Set-Content "$stage\extension\manifest.json" '{}'
    Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem
    $archive=[IO.Compression.ZipFile]::Open("$work\client.zip",'Create')
    try{foreach($f in Get-ChildItem $stage -File -Recurse){
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,$f.FullName,[IO.Path]::GetRelativePath("$work\payload",$f.FullName).Replace('\','/'))
    }}finally{$archive.Dispose()}
    Set-Content -LiteralPath "$work\Digest.cs" -Encoding ascii -Value ('static class Digest {public const string Value="'+(Get-FileHash "$work\client.zip").Hash+'", Version="1.0.0.0", Label="1.0.0", Product="M&C v1.0.0", Folder="CineSync-vtest";}')
    Build Setup (@('/target:winexe',$legacy,"/resource:$work\client.zip,client.zip")+$look) @('Setup','InstallWindow','Registration','Occupied','InstallTree',"$work\Digest.cs")
    # Every page of both windows at 100 to 200 %: nothing covered, nothing cut off.
    Build PagesUninstall @('/target:exe','/main:WindowTests',$logo) @('WindowTests','Uninstall','InstallWindow','Removal','Occupied','Registration','InstallTree')
    Build PagesSetup @('/target:exe','/main:WindowTests',$logo,$legacy,"/resource:$work\client.zip,client.zip") @('WindowTests','Setup','InstallWindow','Registration','Occupied','InstallTree',"$work\Digest.cs")
    foreach($pages in 'PagesUninstall','PagesSetup'){& "$work\$pages.exe"; if($LASTEXITCODE){throw "$pages failed"}}
    $target="$work\Installed here\CineSync"
    foreach($round in 1,2){
        $run=Start-Process "$work\Setup.exe" -ArgumentList '--extract',('"'+$target+'"') -PassThru -Wait
        if($run.ExitCode){throw "Extraction $round failed"}
    }
    & "$work\Tests.exe" --registered $target
    if(!$LASTEXITCODE){throw 'Unpacking alone must not register anything'}

    # The window itself opens, stays responsive and closes without installing.
    $setup=Start-Process "$work\Setup.exe" -PassThru
    try{Press (Find-Window 'M&C v1.0.0  ·  安装') '取消'; if(!$setup.WaitForExit(20000)){throw 'Installer did not close'}}
    finally{if(!$setup.HasExited){$setup.Kill()}}

    # A whole uninstall by hand, with a film in the folder. Personal data is not selected.
    Set-Content "$target\Film.mkv" 'mine'
    & "$work\Tests.exe" --register $target
    if($LASTEXITCODE){throw 'Not registered'}
    Start-Process "$target\app\CineSync.Uninstall.exe"
    $window=Find-Window 'M&C  ·  卸载'
    $helper=Get-Process -Id $window.Current.ProcessId
    $self=$helper.Path
    Press $window '卸载'
    Press $window '完成'
    if(!$helper.WaitForExit(20000)){throw 'Uninstaller did not close'}
    if((Get-ChildItem $target -Recurse -File).Name -ne 'Film.mkv'){throw 'Unexpected files after uninstalling'}
    & "$work\Tests.exe" --registered $target
    if(!$LASTEXITCODE){throw 'The entry is still there'}
    for($i=0;$i -lt 40 -and (Test-Path -LiteralPath $self);$i++){Start-Sleep 1}
    if(Test-Path -LiteralPath $self){throw 'The temporary uninstaller is still there'}
    Write-Output 'Installer, update helper and uninstaller passed'
    # The last program call was meant to answer no. That must not become the result of this script.
    $global:LASTEXITCODE=0
}finally{Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
