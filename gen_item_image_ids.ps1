$bytes = [System.IO.File]::ReadAllBytes('C:\Users\Erwann\Documents\client-files\dat\Item.dat')
$text = [System.Text.Encoding]::GetEncoding(1252).GetString($bytes)
$lines = $text -split "`r"

$map = @{}
$currentVnum = -1
$maxVnum = 0
$maxImageId = 0

foreach ($line in $lines) {
    $line = $line.Trim()
    if ($line -eq '' -or $line.StartsWith('#')) { continue }
    $tokens = $line -split "`t" | Where-Object { $_ -ne '' }
    if ($tokens.Count -eq 0) { continue }

    if ($tokens[0] -eq 'VNUM') {
        [int]$v = 0
        if ([int]::TryParse($tokens[1], [ref]$v) -and $v -gt 0) {
            $currentVnum = $v
            if ($v -gt $maxVnum) { $maxVnum = $v }
        }
    }
    elseif ($tokens[0] -eq 'INDEX' -and $currentVnum -gt 0) {
        [int]$imageId = 0
        if ($tokens.Count -ge 6 -and [int]::TryParse($tokens[5], [ref]$imageId) -and $imageId -gt 0) {
            $map[$currentVnum] = $imageId
            if ($imageId -gt $maxImageId) { $maxImageId = $imageId }
        }
    }
}

Write-Host "Items: $($map.Count), max vnum: $maxVnum, max imageId: $maxImageId"

$arraySize = $maxVnum + 1
$arr = New-Object int[] $arraySize
foreach ($kv in $map.GetEnumerator()) {
    $arr[$kv.Key] = $kv.Value
}

$outPath = 'C:\Users\Erwann\Documents\SDK\ClientModding\ItemImageIds.h'
$out = New-Object System.IO.StreamWriter($outPath, $false, [System.Text.Encoding]::UTF8)

$out.WriteLine('// Auto-generated from Item.dat - do not edit manually.')
$out.WriteLine('// Maps item vnum -> display imageId. Index = vnum. 0 = no entry.')
$out.WriteLine('#pragma once')
$out.WriteLine('#include <cstdint>')
$out.WriteLine('')
$out.WriteLine('namespace ItemData')
$out.WriteLine('{')
$out.WriteLine("    // $($map.Count) items, vnum range 0-$maxVnum, max imageId $maxImageId")
$out.WriteLine("    constexpr int16_t kImageIds[$arraySize] =")
$out.WriteLine('    {')

$perLine = 16
for ($i = 0; $i -lt $arraySize; $i += $perLine) {
    $end = [Math]::Min($i + $perLine, $arraySize)
    $chunk = $arr[$i..($end-1)] -join ', '
    $out.WriteLine("        $chunk,")
}

$out.WriteLine('    };')
$out.WriteLine('')
$out.WriteLine('    inline int16_t GetImageId(int16_t vnum) noexcept')
$out.WriteLine('    {')
$out.WriteLine("        if (vnum <= 0 || static_cast<int>(vnum) >= $arraySize)")
$out.WriteLine('            return 0;')
$out.WriteLine('        return kImageIds[vnum];')
$out.WriteLine('    }')
$out.WriteLine('} // namespace ItemData')

$out.Close()

$fileSize = (Get-Item $outPath).Length
Write-Host "Written: $outPath ($fileSize bytes)"
