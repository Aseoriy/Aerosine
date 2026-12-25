<#
  Kerosene: is every program in the release zips signed? Read only. The release scripts and tools\publish_*.ps1 run it:
  a zip with an unsigned program isn't published.

    powershell -NoProfile -ExecutionPolicy Bypass -File tools\check_signed.ps1 -Zips "dist\a.zip;dist\b.zip"

  Every .asi, .dll and .exe (by its content too, whatever it's called) needs a valid signature by Ethan Aldrich, who
  owns the certificate that signs ViceHook and Kerosene, with a time stamp. SDL3.dll is SDL's own release, which SDL doesn't
  sign: it's known by its SHA-256 (tools\get_sdl3.cmd has the same one).

  Exit codes: 0 all signed; 1 not (each one is named).
#>
param(
  [Parameter(Mandatory = $true)][string]$Zips   # paths separated by ;
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$sdl = [regex]::Match([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'get_sdl3.cmd')), 'DLLSHA=([0-9a-f]{64})').Groups[1].Value
$tmp = Join-Path ([IO.Path]::GetTempPath()) "kerosene-check-signed-$PID"
$bad = 0; $seen = 0
try {
  New-Item -ItemType Directory -Force $tmp | Out-Null
  foreach ($z in @($Zips.Split(';') | Where-Object { $_.Trim() })) {
    $zip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $z.Trim()).Path)
    $asi = 0
    try {
      foreach ($e in $zip.Entries) {
        if (-not $e.Name) { continue }
        $m = New-Object IO.MemoryStream; $s = $e.Open(); try { $s.CopyTo($m) } finally { $s.Dispose() }
        $b = $m.ToArray()
        if (-not ($b.Length -ge 2 -and $b[0] -eq 0x4D -and $b[1] -eq 0x5A) -and $e.Name -notmatch '(?i)\.(asi|dll|exe)$') { continue }
        $seen++; if ($e.Name -eq 'Kerosene.asi') { $asi++ }
        $f = Join-Path $tmp "$seen.dll"; [IO.File]::WriteAllBytes($f, $b)
        $what = "$([IO.Path]::GetFileName($z.Trim())): $($e.FullName.Replace('\', '/'))"
        $g = Get-AuthenticodeSignature -LiteralPath $f
        if ($g.Status -eq 'Valid' -and $g.SignerCertificate.Subject -like 'CN=Ethan Aldrich,*' -and $g.TimeStamperCertificate) { Write-Host " signed      $what" }
        elseif ($e.Name -eq 'SDL3.dll' -and $sdl -and (Get-FileHash -Algorithm SHA256 -LiteralPath $f).Hash.ToLower() -eq $sdl) { Write-Host " SDL's own   $what" }
        else { Write-Host " NOT SIGNED  $what ($($g.Status)$(if ($g.SignerCertificate) { ', ' + $g.SignerCertificate.Subject }))" -ForegroundColor Red; $bad++ }
        Remove-Item -LiteralPath $f -Force
      }
    } finally { $zip.Dispose() }
    if (-not $asi) { Write-Host " $z has no Kerosene.asi in it." -ForegroundColor Red; $bad++ }
  }
} catch { Write-Host " Couldn't check the signatures: $($_.Exception.Message)" -ForegroundColor Red; $bad++ }
finally { if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force } }
if ($bad) { exit 1 }
exit 0
