# Build Vfolio and its NSIS installer.
# Usage: .\build_installer.ps1 [-Version 1.1.0] [-SkipAppBuild]
param(
    [string]$Version = '1.1.0',
    [switch]$SkipAppBuild
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

if (-not $SkipAppBuild) {
    & (Join-Path $root 'build.ps1')
    if ($LASTEXITCODE -ne 0) { throw "app build failed: $LASTEXITCODE" }
}

$makensis = Join-Path $root 'third_party\nsis\makensis.exe'
if (-not (Test-Path $makensis)) { throw 'makensis.exe not found at third_party\nsis\makensis.exe' }
$nsi = Join-Path $root 'installer\vfolio.nsi'
$out = Join-Path $root 'dist'
if (-not (Test-Path (Join-Path $out 'vfolio.exe'))) { throw 'missing dist\vfolio.exe; run build.ps1 first' }

& $makensis /V3 "/DAPP_VERSION=$Version" "/DROOT=$root" "/DOUTDIR=$out" $nsi
if ($LASTEXITCODE -ne 0) { throw "makensis failed: $LASTEXITCODE" }
$setup = Join-Path $out "Vfolio-Setup-$Version.exe"
if (-not (Test-Path $setup)) { throw "installer not produced: $setup" }
$hash = (Get-FileHash $setup -Algorithm SHA256).Hash
Write-Host "built $setup ($((Get-Item $setup).Length) bytes, SHA256 $hash)"
