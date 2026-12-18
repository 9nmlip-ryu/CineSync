param([Parameter(Mandatory)][string]$KeyFile)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Security
if(Test-Path -LiteralPath $KeyFile){throw 'Key exists'}
$pair = & node -e "const {privateKey:p,publicKey:q}=require('crypto').generateKeyPairSync('ed25519'); console.log(p.export({type:'pkcs8',format:'der'}).toString('base64'));console.log(q.export({type:'spki',format:'der'}).subarray(-32).toString('hex'))"
if($LASTEXITCODE -or $pair.Count -ne 2){throw 'Key generation failed'}
$sealed=[Security.Cryptography.ProtectedData]::Protect([Convert]::FromBase64String($pair[0]),$null,[Security.Cryptography.DataProtectionScope]::CurrentUser)
$out=[IO.File]::Open($KeyFile,'CreateNew','Write','None')
try{$out.Write($sealed,0,$sealed.Length)}finally{$out.Close()}
$pair[1]
