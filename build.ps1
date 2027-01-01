# Vfolio build script (PowerShell only; no Python project files).
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$dist = Join-Path $root 'dist'
$native = Join-Path $root 'native'
$pdfium = Join-Path $root 'third_party\pdfium'

New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item (Join-Path $native 'python315.dll') (Join-Path $dist 'python315.dll') -Force
Copy-Item (Join-Path $pdfium 'bin\pdfium.dll') (Join-Path $dist 'pdfium.dll') -Force
Copy-Item (Join-Path $root 'assets\vfolio.ico') (Join-Path $dist 'vfolio.ico') -Force

$pyinc = $null
foreach ($cand in 'H:\Python3.15.2\include', 'C:\Python313\include') {
    if (Test-Path (Join-Path $cand 'Python.h')) { $pyinc = $cand; break }
}
if (-not $pyinc) {
    throw 'Python.h not found (expected H:\Python3.15.2\include or C:\Python313\include)'
}

$gcc = (Get-Command gcc -ErrorAction SilentlyContinue).Source
if (-not $gcc) { throw 'gcc not found on PATH' }

& $gcc -shared -O2 -static-libgcc -D_CRT_SECURE_NO_WARNINGS `
    -I $pyinc `
    (Join-Path $native 'vfolio_pdf.c') `
    -o (Join-Path $dist 'vfolio_pdf.pyd') `
    (Join-Path $native 'python315.dll') `
    -lgdiplus -lgdi32 -luser32 -lwinmm -lcomdlg32 -lshell32 -lcomctl32 -lmsimg32
if ($LASTEXITCODE -ne 0) { throw "gcc failed: $LASTEXITCODE" }

Push-Location $root
try {
    & vela build vfolio.vl -o (Join-Path $dist 'vfolio.exe') --boxed
    if ($LASTEXITCODE -ne 0) { throw "vela build failed: $LASTEXITCODE" }
    & vela build vfolio.vl -o (Join-Path $dist 'vfolio_cli.exe') --boxed
    if ($LASTEXITCODE -ne 0) { throw "vela build (cli) failed: $LASTEXITCODE" }
} finally {
    Pop-Location
}

# Embed assets\vfolio.ico as the PE RT_GROUP_ICON / RT_ICON resources of both exe builds.
$ico = Join-Path $root 'assets\vfolio.ico'
& (Join-Path $root 'tools\embed_icon.ps1') -Exe (Join-Path $dist 'vfolio.exe') -Ico $ico
& (Join-Path $root 'tools\embed_icon.ps1') -Exe (Join-Path $dist 'vfolio_cli.exe') -Ico $ico

# Vela's PE writer emits the console subsystem (3). Flip the GUI build to
# WINDOWS_GUI (2) so double-clicking vfolio.exe never flashes a console window.
$exe = Join-Path $dist 'vfolio.exe'
$bytes = [System.IO.File]::ReadAllBytes($exe)
$pe = [System.BitConverter]::ToInt32($bytes, 0x3C)
$magic = [System.BitConverter]::ToUInt16($bytes, $pe + 24)
$subOff = $pe + 24 + 68
$oldSub = [System.BitConverter]::ToUInt16($bytes, $subOff)
if ($magic -ne 0x20b -or $oldSub -ne 3) {
    throw "unexpected PE layout: magic=0x$($magic.ToString('x')) subsystem=$oldSub"
}
$bytes[$subOff] = 2
$bytes[$subOff + 1] = 0
[System.IO.File]::WriteAllBytes($exe, $bytes)

Write-Host "built $dist\vfolio.exe"
Write-Host "built $dist\vfolio_cli.exe"
