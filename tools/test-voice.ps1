# Local Mumble peers (TLS only, then TLS with UDP). Only synthetic audio, no microphone or persisted key.
param([string]$TestExe="$PSScriptRoot\..\..\Dev\desktop\CineSyncDesktopTests.exe")
$ErrorActionPreference='Stop'
$rsa=[Security.Cryptography.RSA]::Create(2048)
$req=[Security.Cryptography.X509Certificates.CertificateRequest]::new('CN=localhost',$rsa,[Security.Cryptography.HashAlgorithmName]::SHA256,[Security.Cryptography.RSASignaturePadding]::Pkcs1)
$cert=$req.CreateSelfSigned([DateTimeOffset]::Now.AddMinutes(-5),[DateTimeOffset]::Now.AddHours(1))
try {
    $inputData=@{
        cert=[Convert]::ToBase64String($cert.RawData)
        key=[Convert]::ToBase64String($rsa.ExportPkcs8PrivateKey())
    }|ConvertTo-Json -Compress
    $inputData | node "$PSScriptRoot\..\tests\voice-peer.cjs" (Resolve-Path -LiteralPath $TestExe).Path
    if($LASTEXITCODE){throw "Voice test failed $LASTEXITCODE"}
    # Same client against a peer that also offers UDP voice.
    $inputData | node "$PSScriptRoot\..\tests\voice-udp-peer.cjs" (Resolve-Path -LiteralPath $TestExe).Path
    if($LASTEXITCODE){throw "UDP voice test failed $LASTEXITCODE"}
} finally {
    $rsa.Dispose()
    $cert.Dispose()
}
