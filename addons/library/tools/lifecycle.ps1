# Called by accept.ps1 with a new isolated profile and both signed builds.
param([string]$Scratch,[string]$Install,[string]$BaselineVersion,[string]$Version,[string]$WorkerHash)
$ErrorActionPreference='Stop'
$update="$Scratch/update/library.csaddon"
$baseline="$Install/app/addons/library.csaddon"
$changed=[IO.File]::ReadAllBytes($update)
$changed[$changed.Length-1]=$changed[$changed.Length-1] -bxor 1
[IO.File]::WriteAllBytes("$Scratch/invalid.csaddon",$changed)
Invoke-ModuleCase main reject $BaselineVersion "$Scratch/invalid.csaddon"
Invoke-ModuleCase main update $BaselineVersion $update
Invoke-ModuleCase main check $Version
Invoke-ModuleCase main reject $Version $baseline
Invoke-ModuleCase main toggle $Version
Invoke-ModuleCase main toggle absent
Invoke-ModuleCase main rollback $Version
Invoke-ModuleCase main check $BaselineVersion
Invoke-ModuleCase main update $BaselineVersion $update
Invoke-ModuleCase main remove $Version
Invoke-ModuleCase main check absent
if(Get-ChildItem -LiteralPath "$Scratch/main/fixture/addon-host" -Recurse -Filter 'provider.dll'){throw 'Uninstall left an installed provider'}
Invoke-ModuleCase main install absent
Invoke-ModuleCase main check $BaselineVersion
Invoke-ModuleCase main update $BaselineVersion $update
Invoke-ModuleCase main check $Version
Invoke-ModuleCase integrity init $BaselineVersion
Invoke-ModuleCase integrity update $BaselineVersion $update
# Both versions may contain the same worker. Only alter the staged test copy.
$staged=(Get-FileHash -LiteralPath "$Scratch/update/library.json").Hash.ToLowerInvariant()
$workers=@(Get-ChildItem -LiteralPath "$Scratch/integrity/fixture/addon-host/$staged" -Filter CineSyncTransfer.exe -File -Recurse|
    Where-Object {(Get-FileHash $_.FullName).Hash -eq $workerHash})
if($workers.Count -ne 1 -or !$workers[0].FullName.StartsWith($Scratch,[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected worker fixture'}
[IO.File]::AppendAllText($workers[0].FullName,'tampered test copy')
Invoke-ModuleCase integrity check $BaselineVersion
Write-InstallHashes after
if((Get-FileHash "$Scratch/before.sha256").Hash -ne (Get-FileHash "$Scratch/after.sha256").Hash){throw 'Installation changed'}
Write-Output "All $((Get-Content "$Scratch/before.sha256").Count) installed files unchanged."
