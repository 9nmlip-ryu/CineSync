param([Parameter(Mandatory)][string]$BuildDir,[Parameter(Mandatory)][string]$WorkerDir,
      [Parameter(Mandatory)][string]$DevDir,[Parameter(Mandatory)][string]$OutputDirectory,
      [Parameter(Mandatory)][string]$KeyFile)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Security
$raw=[Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($KeyFile),$null,[Security.Cryptography.DataProtectionScope]::CurrentUser)
try {
    [Convert]::ToBase64String($raw) | & node "$PSScriptRoot/pack.mjs" $BuildDir $WorkerDir $DevDir $OutputDirectory
    if($LASTEXITCODE){throw 'Signing failed'}
} finally {[Array]::Clear($raw,0,$raw.Length)}
