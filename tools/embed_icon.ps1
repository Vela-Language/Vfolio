<#
Embed a .ico as the PE resource icon of a Windows executable built by Vela.
Vela's own PE writer has no resource section, so this appends a minimal .rsrc
section (RT_ICON + RT_GROUP_ICON) and updates the resource data directory.
#>
param(
    [Parameter(Mandatory=$true)][string]$Exe,
    [Parameter(Mandatory=$true)][string]$Ico
)

$ErrorActionPreference = 'Stop'

function Align-Up([uint64]$value, [uint64]$align) {
    if ($value -eq 0) { return [uint64]0 }
    return [uint64]([System.Math]::Ceiling([double]$value / [double]$align) * [double]$align)
}

$exePath = [System.IO.Path]::GetFullPath($Exe)
$icoPath = [System.IO.Path]::GetFullPath($Ico)
$bytes = [System.IO.File]::ReadAllBytes($exePath)
$icoBytes = [System.IO.File]::ReadAllBytes($icoPath)

if ([BitConverter]::ToUInt16($icoBytes, 0) -ne 0 -or [BitConverter]::ToUInt16($icoBytes, 2) -ne 1) {
    throw 'not an ICO file'
}
$iconCount = [BitConverter]::ToUInt16($icoBytes, 4)
if ($iconCount -lt 1) { throw 'ICO has no images' }

$peOff = [BitConverter]::ToInt32($bytes, 0x3C)
if ([BitConverter]::ToUInt32($bytes, $peOff) -ne 0x00004550) { throw 'not a PE file' }
$numSec = [int][BitConverter]::ToUInt16($bytes, $peOff + 6)
$optSize = [int][BitConverter]::ToUInt16($bytes, $peOff + 20)
$opt = $peOff + 24
if ([BitConverter]::ToUInt16($bytes, $opt) -ne 0x20B) { throw 'not PE32+' }
$secTab = $opt + $optSize
$sizeOfHeaders = [int][BitConverter]::ToUInt32($bytes, $opt + 60)
if ($secTab + ($numSec + 1) * 40 -gt $sizeOfHeaders) { throw 'no room for another section header' }

$fileAlign = [int][BitConverter]::ToUInt32($bytes, $opt + 36)
$sectAlign = [int][BitConverter]::ToUInt32($bytes, $opt + 32)
$sizeOfImage = [uint32][BitConverter]::ToUInt32($bytes, $opt + 56)
$sizeOfInit = [uint32][BitConverter]::ToUInt32($bytes, $opt + 8)

$lastSec = $secTab + ($numSec - 1) * 40
$lastVSize = [uint32][BitConverter]::ToUInt32($bytes, $lastSec + 8)
$lastVA = [uint32][BitConverter]::ToUInt32($bytes, $lastSec + 12)
$lastRawSize = [uint32][BitConverter]::ToUInt32($bytes, $lastSec + 16)
$lastRaw = [uint32][BitConverter]::ToUInt32($bytes, $lastSec + 20)

$maxVAEnd = [uint64]0
for ($i = 0; $i -lt $numSec; $i++) {
    $s = $secTab + $i * 40
    $va = [uint64][BitConverter]::ToUInt32($bytes, $s + 12)
    $vs = [uint64][BitConverter]::ToUInt32($bytes, $s + 8)
    if ($va + $vs -gt $maxVAEnd) { $maxVAEnd = $va + $vs }
}
$newVA = [uint32](Align-Up ([uint64]$maxVAEnd) ([uint64]$sectAlign))
$newRaw = [uint32](Align-Up ([uint64]$bytes.Length) ([uint64]$fileAlign))

# --- parse ICO entries ---
$entries = @()
for ($i = 0; $i -lt $iconCount; $i++) {
    $o = 6 + $i * 16
    $size = [int][BitConverter]::ToUInt32($icoBytes, $o + 8)
    $off = [int][BitConverter]::ToUInt32($icoBytes, $o + 12)
    $blob = New-Object byte[] $size
    [Array]::Copy($icoBytes, $off, $blob, 0, $size)
    $entries += [pscustomobject]@{
        Width = [int]$icoBytes[$o]
        Height = [int]$icoBytes[$o + 1]
        ColorCount = [int]$icoBytes[$o + 2]
        Planes = [BitConverter]::ToUInt16($icoBytes, $o + 4)
        BitCount = [BitConverter]::ToUInt16($icoBytes, $o + 6)
        Size = $size
        Data = $blob
    }
}

# --- build group icon data ---
$groupMs = New-Object System.IO.MemoryStream
$gbw = New-Object System.IO.BinaryWriter($groupMs)
$gbw.Write([uint16]0)
$gbw.Write([uint16]1)
$gbw.Write([uint16]$iconCount)
for ($i = 0; $i -lt $iconCount; $i++) {
    $e = $entries[$i]
    $gbw.Write([byte]$e.Width)
    $gbw.Write([byte]$e.Height)
    $gbw.Write([byte]$e.ColorCount)
    $gbw.Write([byte]0)
    $gbw.Write([uint16]$e.Planes)
    $gbw.Write([uint16]$e.BitCount)
    $gbw.Write([uint32]$e.Size)
    $gbw.Write([uint16]($i + 1))
}
$gbw.Flush()
$groupData = $groupMs.ToArray()

# --- compute resource directory layout ---
$N = $iconCount
$rootOff = 0
$type3Off = 32                       # root dir(16)+2 entries(16)
$type3Size = 16 + $N * 8
$type14Off = $type3Off + $type3Size
$type14Size = 16 + 8
$langBase = $type14Off + $type14Size
$type3Lang = @()
for ($i = 0; $i -lt $N; $i++) { $type3Lang += ($langBase + $i * 24) }
$type14Lang = $langBase + $N * 24
$dataEntryBase = $type14Lang + 24
$dataEntrySize = 16
$iconDataEntry = @()
for ($i = 0; $i -lt $N; $i++) { $iconDataEntry += ($dataEntryBase + $i * $dataEntrySize) }
$groupDataEntry = $dataEntryBase + $N * $dataEntrySize
$dataStart = $groupDataEntry + $dataEntrySize
if ($dataStart % 4 -ne 0) { $dataStart += 4 - ($dataStart % 4) }

$iconDataOff = @()
$cursor = $dataStart
for ($i = 0; $i -lt $N; $i++) {
    $iconDataOff += $cursor
    $cursor += $entries[$i].Size
    if ($cursor % 4 -ne 0) { $cursor += 4 - ($cursor % 4) }
}
$groupDataOff = $cursor
$rsrcLen = $groupDataOff + $groupData.Length
$rsrcPadLen = $rsrcLen
if ($rsrcPadLen % 4 -ne 0) { $rsrcPadLen += 4 - ($rsrcPadLen % 4) }
$rsrcRawSize = [int](Align-Up ([uint64]$rsrcPadLen) ([uint64]$fileAlign))

$rsrc = New-Object byte[] $rsrcRawSize
$ms = [System.IO.MemoryStream]::new($rsrc)
$bw = [System.IO.BinaryWriter]::new($ms)

function Write-Dir([int]$off, [int]$ids) {
    $ms.Position = $off
    $bw.Write([uint32]0); $bw.Write([uint32]0)
    $bw.Write([uint16]0); $bw.Write([uint16]0)
    $bw.Write([uint16]0); $bw.Write([uint16]$ids)
}
function Write-DirEntry([int]$off, [uint32]$name, [uint32]$child) {
    $ms.Position = $off
    $bw.Write($name); $bw.Write([uint32]($child -bor 0x80000000))
}
function Write-LangEntry([int]$off, [uint32]$id, [int]$dataEntryOff) {
    $ms.Position = $off
    $bw.Write([uint32]$id); $bw.Write([uint32]$dataEntryOff)
}
function Write-DataEntry([int]$off, [int]$blobOff, [int]$size) {
    $ms.Position = $off
    $bw.Write([uint32]($newVA + $blobOff)); $bw.Write([uint32]$size)
    $bw.Write([uint32]0); $bw.Write([uint32]0)
}

Write-Dir $rootOff 2
Write-DirEntry ($rootOff + 16 + 0) 3 $type3Off
Write-DirEntry ($rootOff + 16 + 8) 14 $type14Off
Write-Dir $type3Off $N
for ($i = 0; $i -lt $N; $i++) {
    Write-DirEntry ($type3Off + 16 + $i * 8) ($i + 1) $type3Lang[$i]
}
Write-Dir $type14Off 1
Write-DirEntry ($type14Off + 16) 1 $type14Lang
for ($i = 0; $i -lt $N; $i++) {
    Write-Dir $type3Lang[$i] 1
    Write-LangEntry ($type3Lang[$i] + 16) 0x0409 $iconDataEntry[$i]
    Write-DataEntry $iconDataEntry[$i] $iconDataOff[$i] $entries[$i].Size
}
Write-Dir $type14Lang 1
Write-LangEntry ($type14Lang + 16) 0x0409 $groupDataEntry
Write-DataEntry $groupDataEntry $groupDataOff $groupData.Length
for ($i = 0; $i -lt $N; $i++) {
    [Array]::Copy($entries[$i].Data, 0, $rsrc, $iconDataOff[$i], $entries[$i].Size)
}
[Array]::Copy($groupData, 0, $rsrc, $groupDataOff, $groupData.Length)
$bw.Flush()

# --- patch PE headers ---
[BitConverter]::GetBytes([uint16]($numSec + 1)).CopyTo($bytes, $peOff + 6)
$newInit = [uint32]($sizeOfInit + $rsrcRawSize)
[BitConverter]::GetBytes($newInit).CopyTo($bytes, $opt + 8)
$newImage = [uint32](Align-Up ([uint64]$newVA + [uint64]$rsrcPadLen) ([uint64]$sectAlign))
[BitConverter]::GetBytes($newImage).CopyTo($bytes, $opt + 56)
[BitConverter]::GetBytes([uint32]$newVA).CopyTo($bytes, $opt + 112 + 2 * 8)
[BitConverter]::GetBytes([uint32]$rsrcLen).CopyTo($bytes, $opt + 112 + 2 * 8 + 4)

$sec = $secTab + $numSec * 40
$name = [System.Text.Encoding]::ASCII.GetBytes('.rsrc')
[Array]::Copy($name, 0, $bytes, $sec, 5)
[BitConverter]::GetBytes([uint32]$rsrcLen).CopyTo($bytes, $sec + 8)
[BitConverter]::GetBytes([uint32]$newVA).CopyTo($bytes, $sec + 12)
[BitConverter]::GetBytes([uint32]$rsrcRawSize).CopyTo($bytes, $sec + 16)
[BitConverter]::GetBytes([uint32]$newRaw).CopyTo($bytes, $sec + 20)
[BitConverter]::GetBytes([uint32]0x40000040).CopyTo($bytes, $sec + 36)

$outMs = New-Object System.IO.MemoryStream
$outMs.Write($bytes, 0, $bytes.Length)
if ($newRaw -gt $bytes.Length) {
    $pad = New-Object byte[] ($newRaw - $bytes.Length)
    $outMs.Write($pad, 0, $pad.Length)
}
$outMs.Write($rsrc, 0, $rsrc.Length)
[System.IO.File]::WriteAllBytes($exePath, $outMs.ToArray())
Write-Host "embedded icon: $exePath (+$iconCount icons, rsrc $rsrcLen bytes)"
