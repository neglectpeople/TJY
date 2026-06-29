<#
.SYNOPSIS
  Convert all .c / .h source files under the project to GB2312 (Windows CP936)
  so that Keil uVision (which on a Chinese-Windows host reads source as ANSI =
  CP936) renders Chinese comments / string literals correctly.

.DESCRIPTION
  For each *.c / *.h under the project root (default = parent of this script):
    1. Read raw bytes.
    2. If the file already starts with the UTF-8 BOM (EF BB BF), strip the BOM
       and decode the rest as UTF-8.
    3. Otherwise try a *strict* UTF-8 decode. If it succeeds the file is
       considered UTF-8 (no BOM). If it fails the file is considered to be
       already GB2312 / CP936 and is left untouched.
    4. Re-encode the text to CP936 and overwrite the file. The CP936 encoder
       used here will throw on un-mappable characters so we know early if any
       comment contains a character GB2312 cannot represent (e.g. an em-dash
       or a rare CJK glyph). In that case the script prints a hint and skips
       the file.

  After running this script every Chinese comment / Chinese string literal in
  the project is stored as CP936 bytes, which is what Keil expects by default
  on a Chinese-Windows host.

.NOTES
  Hardcoded GB2312 byte arrays (e.g. {0xBE,0xE0,0xC0,0xEB,...}) used to drive
  the LU6288 TTS module are pure ASCII source and are not affected by this
  conversion. They will keep their bytes intact regardless of source encoding.
#>

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
if (-not $root) { $root = (Resolve-Path .).Path }

Write-Host "Project root: $root" -ForegroundColor Cyan

$files = Get-ChildItem -Path $root -Recurse -Include *.c, *.h -File `
    | Where-Object {
        $_.FullName -notmatch '\\Listings\\' -and
        $_.FullName -notmatch '\\Objects\\'  -and
        $_.FullName -notmatch '\\Library\\'  -and
        $_.FullName -notmatch '\\Start\\'    -and
        $_.FullName -notmatch '\\FreeRTOS\\'
    }

Write-Host ("Found {0} .c/.h files to inspect" -f $files.Count) -ForegroundColor Cyan

# Strict UTF-8 decoder: throws on invalid sequences.
$utf8Strict = [System.Text.UTF8Encoding]::new($false, $true)

# CP936 (GB2312 superset) encoder: throws on un-mappable chars.
$cp936Strict = [System.Text.Encoding]::GetEncoding(
    936,
    [System.Text.EncoderExceptionFallback]::new(),
    [System.Text.DecoderExceptionFallback]::new())

$nConverted   = 0
$nAlreadyAnsi = 0
$nSkipped     = 0

foreach ($f in $files) {
    $bytes = [System.IO.File]::ReadAllBytes($f.FullName)
    if ($bytes.Length -eq 0) { continue }

    $text = $null
    $sourceEnc = $null

    # 1) UTF-8 with BOM
    if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) {
        try {
            $text = $utf8Strict.GetString($bytes, 3, $bytes.Length - 3)
            $sourceEnc = 'UTF-8 BOM'
        } catch {
            Write-Warning ("[skip] {0}: BOM present but body is not valid UTF-8" -f $f.FullName)
            $nSkipped++; continue
        }
    }
    else {
        # 2) Try strict UTF-8 (no BOM)
        try {
            $text = $utf8Strict.GetString($bytes)
            $sourceEnc = 'UTF-8 (no BOM)'
        } catch {
            # 3) Already CP936 / GB2312: nothing to do
            $nAlreadyAnsi++
            continue
        }
    }

    # Re-encode to CP936
    try {
        $cp936Bytes = $cp936Strict.GetBytes($text)
    } catch {
        Write-Warning ("[skip] {0}: contains characters not representable in CP936 ({1})" -f $f.FullName, $_.Exception.Message)
        $nSkipped++; continue
    }

    try {
        # Clear read-only attribute if any so we can overwrite vendor files.
        if ($f.IsReadOnly) { $f.IsReadOnly = $false }
        [System.IO.File]::WriteAllBytes($f.FullName, $cp936Bytes)
    } catch {
        Write-Warning ("[skip-write] {0}: {1}" -f $f.FullName, $_.Exception.Message)
        $nSkipped++
        continue
    }
    $rel = $f.FullName.Substring($root.Length).TrimStart('\','/')
    Write-Host ("  {0,-14} -> GB2312  {1}" -f $sourceEnc, $rel) -ForegroundColor Green
    $nConverted++
}

Write-Host ""
Write-Host ("Converted to GB2312 : {0}" -f $nConverted)   -ForegroundColor Green
Write-Host ("Already non-UTF8    : {0}" -f $nAlreadyAnsi) -ForegroundColor Yellow
Write-Host ("Skipped (see above) : {0}" -f $nSkipped)     -ForegroundColor Yellow
