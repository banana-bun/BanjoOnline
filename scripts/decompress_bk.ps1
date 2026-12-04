param(
    [string]$InputRom = "C:\Users\honeybun\home\foragy\BanjoOnline\Banjo-Kazooie (USA).z64",
    [string]$OutputRom = "C:\Users\honeybun\home\foragy\BanjoOnline\BanjoCoop\vendor\BanjoRecomp\banjo.us.v10.decompressed.z64"
)

$ErrorActionPreference = 'Stop'
$bytes = [System.IO.File]::ReadAllBytes($InputRom)
if ($bytes.Length -ne 0x1000000) { throw "Unexpected ROM size: $($bytes.Length)" }
if ($bytes[0x3B] -ne [byte][char]'N' -or $bytes[0x3C] -ne [byte][char]'B' -or
    $bytes[0x3D] -ne [byte][char]'K' -or $bytes[0x3E] -ne [byte][char]'E') {
    throw "Not a Banjo-Kazooie US ROM"
}

$overlays = @(
    @{ text = 0xF19250; data = 0xF19250 + 0x1D09B },
    @{ text = 0xF37F90; data = 0xF37F90 + 0x64B50 },
    @{ text = 0xFA3FD0; data = 0xFA3FD0 + 0x1DC6 },
    @{ text = 0xFA5F50; data = 0xFA5F50 + 0x2D96 },
    @{ text = 0xFA9150; data = 0xFA9150 + 0x512E },
    @{ text = 0xFAE860; data = 0xFAE860 + 0x328B },
    @{ text = 0xFB24A0; data = 0xFB24A0 + 0x1E39 },
    @{ text = 0xFB44E0; data = 0xFB44E0 + 0x5130 },
    @{ text = 0xFB9A30; data = 0xFB9A30 + 0x4BB2 },
    @{ text = 0xFBEBE0; data = 0xFBEBE0 + 0x540F },
    @{ text = 0xFC4810; data = 0xFC4810 + 0x23FF },
    @{ text = 0xFC6F20; data = 0xFC6F20 + 0x1BDC },
    @{ text = 0xFC9150; data = 0xFC9150 + 0x6548 },
    @{ text = 0xFD0420; data = 0xFD0420 + 0x5640 },
    @{ text = 0xFD6190; data = 0xFD6190 + 0x416F },
    @{ text = 0xFDAA10; data = 0xFDAA10 + 0xE }
)
$overlaysEnd = 0xFDAA30

# Swap overlays 3 and 4 to match decompressed ROM order (per rom_decompression.cpp)
$tmp = $overlays[3]
$overlays[3] = $overlays[4]
$overlays[4] = $tmp

function Decompress-BkZip([byte[]]$rom, [int]$start, [int]$end, [System.IO.MemoryStream]$outMs) {
    $cStart = $start + 6
    $count = $end - $cStart
    if ($count -le 0) { $count = $rom.Length - $cStart }
    $decompSize = ([uint32]$rom[$start + 2] -shl 24) -bor
                  ([uint32]$rom[$start + 3] -shl 16) -bor
                  ([uint32]$rom[$start + 4] -shl 8)  -bor
                  ([uint32]$rom[$start + 5])
    $inMs = New-Object System.IO.MemoryStream($rom, $cStart, $count)
    $ds = New-Object System.IO.Compression.DeflateStream($inMs, [System.IO.Compression.CompressionMode]::Decompress)
    $buf = New-Object byte[] $decompSize
    $read = 0
    while ($read -lt $decompSize) {
        $n = $ds.Read($buf, $read, ($decompSize - $read))
        if ($n -le 0) { break }
        $read += $n
    }
    $ds.Dispose()
    $inMs.Dispose()
    $outMs.Write($buf, 0, $decompSize)
    $rem = $outMs.Length % 16
    if ($rem -ne 0) {
        $pad = New-Object byte[] (16 - $rem)
        $outMs.Write($pad, 0, $pad.Length)
    }
}

$outMs = New-Object System.IO.MemoryStream(0x2000000)
$outMs.Write($bytes, 0, $overlays[0].text)

for ($i = 0; $i -lt $overlays.Count; $i++) {
    $tStart = $overlays[$i].text
    $dStart = $overlays[$i].data
    $tEnd = $dStart
    $dEnd = if ($i -eq ($overlays.Count - 1)) { $overlaysEnd } else { $overlays[$i + 1].text }

    Decompress-BkZip $bytes $tStart $tEnd $outMs
    Decompress-BkZip $bytes $dStart $dEnd $outMs
}

[System.IO.File]::WriteAllBytes($OutputRom, $outMs.ToArray())
Write-Host "Decompressed ROM written: $OutputRom ($($outMs.Length) bytes)"
$outMs.Dispose()
