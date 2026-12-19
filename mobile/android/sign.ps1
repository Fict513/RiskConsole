# Run from the checkout root on Windows. Keep both files outside the checkout.
param([switch]$Create)
$ErrorActionPreference = 'Stop'
$dir = Join-Path $env:LOCALAPPDATA 'RiskConsole\Signing'
$key = Join-Path $dir 'android-release.p12'
$pass = Join-Path $dir 'android-release.dpapi'
if ($Create) {
    if ((Test-Path $key) -or (Test-Path $pass)) { throw 'Signing files already exist' }
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $secret = [Convert]::ToBase64String([Security.Cryptography.RandomNumberGenerator]::GetBytes(36))
    $secret | ConvertTo-SecureString -AsPlainText -Force | ConvertFrom-SecureString | Set-Content -LiteralPath $pass
    try {
        $env:RISK_STORE_PASS = $secret
        & "$env:JAVA_HOME\bin\keytool.exe" -genkeypair -keystore $key -storetype PKCS12 -alias riskconsole -storepass:env RISK_STORE_PASS -keyalg RSA -keysize 3072 -validity 11000 -dname 'CN=RiskConsole Mobile, O=Fict513'
        if ($LASTEXITCODE) { throw 'Failed to create Android signing key' }
    } finally {
        $env:RISK_STORE_PASS = $null
        $secret = $null
    }
    return
}
try {
    $env:RISK_KEYSTORE = $key
    $env:RISK_STORE_PASS = Get-Content -LiteralPath $pass | ConvertTo-SecureString | ConvertFrom-SecureString -AsPlainText
    python -B mobile/build.py --android --release --ios
    if ($LASTEXITCODE) { throw 'Mobile build failed' }
} finally {
    $env:RISK_STORE_PASS = $null
    $env:RISK_KEYSTORE = $null
}
