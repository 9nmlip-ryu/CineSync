# Windows release operator helper. Keep the protected key outside the checkout.
param(
    [Parameter(Mandatory)][string]$KeyFile,
    [Parameter(Mandatory)][string]$Stable,
    [Parameter(Mandatory)][string]$Beta,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][string]$Version
)
$ErrorActionPreference='Stop'
if(!$IsWindows -or $PSVersionTable.PSVersion.Major -lt 7){throw 'PowerShell 7 on Windows is required'}
$encrypted=(Resolve-Path -LiteralPath $KeyFile).ProviderPath
$source=(Resolve-Path -LiteralPath $Stable).ProviderPath
$preview=(Resolve-Path -LiteralPath $Beta).ProviderPath
$dest=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
foreach($dir in @((Split-Path -Parent $PSScriptRoot),$source,$preview,$dest)){
    if($encrypted.StartsWith($dir.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){
        throw 'The protected key must be stored separately from source and deployments'
    }
}
$start=[Diagnostics.ProcessStartInfo]::new((Get-Command node -CommandType Application).Source)
$start.UseShellExecute=$false
$start.CreateNoWindow=$true
$start.RedirectStandardInput=$true
foreach($item in @((Join-Path $PSScriptRoot 'build-feed.mjs'),$source,$dest,$Version,$preview)){
    $start.ArgumentList.Add($item)
}
$entropy=[Text.Encoding]::UTF8.GetBytes('CineSync/windows-update/ed25519/v1')
$key=[Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($encrypted),$entropy,[Security.Cryptography.DataProtectionScope]::CurrentUser)
try {
    $signer=[Diagnostics.Process]::Start($start)
    $signer.StandardInput.BaseStream.Write($key,0,$key.Length)
} finally {
    [Array]::Clear($key,0,$key.Length)
    if($signer){$signer.StandardInput.Close()}
}
try {
    $signer.WaitForExit()
    if($signer.ExitCode -ne 0){throw 'Release signing failed'}
} finally {
    $signer.Dispose()
}
