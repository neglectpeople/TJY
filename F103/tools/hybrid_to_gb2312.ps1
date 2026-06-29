<#
.SYNOPSIS
  Recover a source file whose Chinese comments accidentally got mixed between
  UTF-8 and CP936 (GB2312 superset). Walks the file byte-by-byte trying UTF-8
  first, falling back to CP936, and writes the result back as a single
  consistent CP936 (GB2312) file that Keil can render correctly.

.NOTES
  - ASCII (< 0x80) bytes are passed through unchanged.
  - For high bytes the decoder GREEDILY tries UTF-8 first: if byte[i] is in
    0xE0..0xEF and byte[i+1], byte[i+2] are valid continuation bytes
    (0x80..0xBF) AND the decoded code point is a plausible CJK / fullwidth
    char, the 3-byte sequence is consumed. Otherwise the decoder tries the
    same byte as the lead of a CP936 pair (byte[i] in 0xA1..0xFE and
    byte[i+1] in 0x40..0xFE).
  - Bytes that match neither rule are written as '?' so the file stays
    well-formed CP936.
  - The script never deletes or moves files; it only rewrites in place.
#>

$ErrorActionPreference = 'Stop'

# --- 1) Inputs --------------------------------------------------------------

# Default target: User\main.c relative to this script (tools/).
$default = Join-Path (Split-Path -Parent $PSScriptRoot) 'User\main.c'

if ($args.Count -ge 1) {
    $targets = $args
} else {
    $targets = @($default)
}

# --- 2) Helpers -------------------------------------------------------------

$cp936 = [System.Text.Encoding]::GetEncoding(936)

function Is-ContinuationByte([byte]$b) { ($b -ge 0x80) -and ($b -le 0xBF) }

function Looks-LikeCjk([int]$cp) {
    # Plausible Chinese / punctuation / fullwidth ranges we care about.
    return ( ($cp -ge 0x3000 -and $cp -le 0x303F) -or   # CJK symbols / punctuation
             ($cp -ge 0x4E00 -and $cp -le 0x9FFF) -or   # CJK Unified Ideographs
             ($cp -ge 0xFF00 -and $cp -le 0xFFEF) -or   # Fullwidth forms
             ($cp -ge 0x2000 -and $cp -le 0x206F)       # General punctuation
           )
}

function Decode-Utf8-Cjk([byte[]]$bytes, [int]$i) {
    # Try to decode 3 bytes starting at $i as a UTF-8 BMP char in the CJK
    # plausibility range. Returns @{ok=$true; cp=<int>; consumed=3} or @{ok=$false}.
    if (($i + 2) -ge $bytes.Length) { return @{ ok = $false } }
    $b0 = $bytes[$i]; $b1 = $bytes[$i+1]; $b2 = $bytes[$i+2]
    if (-not (($b0 -ge 0xE0) -and ($b0 -le 0xEF))) { return @{ ok = $false } }
    if (-not (Is-ContinuationByte $b1)) { return @{ ok = $false } }
    if (-not (Is-ContinuationByte $b2)) { return @{ ok = $false } }
    $cp = (($b0 -band 0x0F) -shl 12) -bor (($b1 -band 0x3F) -shl 6) -bor ($b2 -band 0x3F)
    if (-not (Looks-LikeCjk $cp)) { return @{ ok = $false } }
    return @{ ok = $true; cp = $cp; consumed = 3 }
}

function Decode-Cp936-Pair([byte[]]$bytes, [int]$i) {
    if (($i + 1) -ge $bytes.Length) { return @{ ok = $false } }
    $b0 = $bytes[$i]; $b1 = $bytes[$i+1]
    # CP936 / GBK lead byte: 0x81..0xFE; trail byte: 0x40..0xFE (excluding 0x7F).
    if (-not (($b0 -ge 0x81) -and ($b0 -le 0xFE))) { return @{ ok = $false } }
    if (-not ((($b1 -ge 0x40) -and ($b1 -le 0x7E)) -or (($b1 -ge 0x80) -and ($b1 -le 0xFE)))) {
        return @{ ok = $false }
    }
    try {
        $s = $cp936.GetString([byte[]]@($b0, $b1))
        if ($s.Length -eq 0) { return @{ ok = $false } }
        return @{ ok = $true; s = $s; consumed = 2 }
    } catch { return @{ ok = $false } }
}

# --- 3) Convert -------------------------------------------------------------

foreach ($target in $targets) {
    if (-not (Test-Path $target)) {
        Write-Warning "Not found: $target"
        continue
    }
    $bytes = [System.IO.File]::ReadAllBytes($target)
    $sb = [System.Text.StringBuilder]::new($bytes.Length)
    $i = 0
    $nUtf8 = 0; $nCp936 = 0; $nReplace = 0
    # Skip UTF-8 BOM if present.
    if (($bytes.Length -ge 3) -and ($bytes[0] -eq 0xEF) -and ($bytes[1] -eq 0xBB) -and ($bytes[2] -eq 0xBF)) {
        $i = 3
    }
    while ($i -lt $bytes.Length) {
        $b = $bytes[$i]
        if ($b -lt 0x80) {
            [void]$sb.Append([char]$b)
            $i++
            continue
        }
        $u = Decode-Utf8-Cjk -bytes $bytes -i $i
        if ($u.ok) {
            [void]$sb.Append([char]$u.cp)
            $i += $u.consumed
            $nUtf8++
            continue
        }
        $g = Decode-Cp936-Pair -bytes $bytes -i $i
        if ($g.ok) {
            [void]$sb.Append($g.s)
            $i += $g.consumed
            $nCp936++
            continue
        }
        # Lone bad byte; preserve a placeholder.
        [void]$sb.Append('?')
        $i++
        $nReplace++
    }

    $text = $sb.ToString()
    $out = $cp936.GetBytes($text)
    [System.IO.File]::WriteAllBytes($target, $out)

    Write-Host ("{0}" -f $target) -ForegroundColor Cyan
    Write-Host ("    UTF-8 chars decoded : {0}" -f $nUtf8)    -ForegroundColor Green
    Write-Host ("    GB2312 chars decoded: {0}" -f $nCp936)   -ForegroundColor Green
    Write-Host ("    bad bytes replaced  : {0}" -f $nReplace) -ForegroundColor Yellow
    Write-Host ("    output size         : {0} bytes" -f $out.Length)
}
