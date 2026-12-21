# Kerosene's ViceHook, from the official release (0x000NULL/vicehook on GitHub): the files Kerosene builds against and
# ships, nothing of our own. Run it with update_vicehook.cmd (double-click).
#
#   update_vicehook.cmd              the newest release
#   update_vicehook.cmd tag v0.14.0  that release
#   update_vicehook.cmd source       ViceHook built from your own checkout (..\vicehook-darner, as it is checked out)
#   update_vicehook.cmd test         then run test_build.cmd (installs it into your launchers)
#   update_vicehook.cmd nopause      don't wait at the end
#
# What it does:
#   1. downloads ViceHook-<version>-windows-x64.zip and ViceHook-loader-<version>-x64.zip from the release, and checks
#      each against the SHA-256 the release lists (and ViceHook.dll against vicehook-bundle.json)
#   2. checks ViceHook.dll and the loader carry ViceHook's version info for that version (release.bat refuses files
#      without it)
#   3. puts them in build\ (ViceHook.dll, xinput1_4.dll; the old ones in build\backup), where test_build.cmd and
#      release.bat take them from
#   4. refreshes sdk\vicehook: the SDK's headers, LICENSE and NOTICE.md, ViceHook.def (every export main.h declares,
#      which build.bat turns into ViceHook.lib) and VERSION (which release it is, for the release notes and scripts)
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest)

$ErrorActionPreference = 'Continue'
$ProgressPreference = 'SilentlyContinue'  # Windows PowerShell's progress bar makes downloads many times slower
Set-Location -LiteralPath $PSScriptRoot
$Repo = '0x000NULL/vicehook'
$Source = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\vicehook-darner'))
$Build = Join-Path $PSScriptRoot 'build'
$Sdk = Join-Path $PSScriptRoot 'sdk\vicehook'

$Opt = @{ Tag = ''; Source = $false; Test = $false }
for ($i = 0; $i -lt $Rest.Count; $i++) {
  switch -Regex ($Rest[$i]) {
    '^(-)?tag$'     { $i++; $Opt.Tag = $Rest[$i] }
    '^v?\d+\.\d+\.\d+$' { $Opt.Tag = $Rest[$i] }
    '^(-)?source$'  { $Opt.Source = $true }
    '^(-)?test$'    { $Opt.Test = $true }
    '^(-)?nopause$' { }
    default         { Write-Host " Unknown option: $($Rest[$i])" -ForegroundColor Yellow }
  }
}
if ($Opt.Tag -and $Opt.Tag -notmatch '^v') { $Opt.Tag = 'v' + $Opt.Tag }

function Say([string]$m) { Write-Host " $m" }
function Head([string]$m) { Write-Host ''; Write-Host $m -ForegroundColor Cyan }
function Good([string]$m) { Write-Host " $m" -ForegroundColor Green }
function Warn([string]$m) { Write-Host " $m" -ForegroundColor Yellow }
function Fail([string]$m) { Write-Host ''; Write-Host " $m" -ForegroundColor Red; Write-Host ' Nothing in Kerosene was changed.'; Write-Host ''; exit 1 }
function Same-Text([string]$a, [string]$b) {
  if (-not (Test-Path -LiteralPath $a) -or -not (Test-Path -LiteralPath $b)) { return $false }
  return (([IO.File]::ReadAllText($a) -replace "`r`n", "`n") -eq ([IO.File]::ReadAllText($b) -replace "`r`n", "`n"))
}
function Sha([string]$f) { return (Get-FileHash -Algorithm SHA256 -LiteralPath $f).Hash.ToLower() }
function Version-Info([string]$f) { return (Get-Item -LiteralPath $f).VersionInfo }
function Find-CMake {
  if (Get-Command cmake -ErrorAction SilentlyContinue) { return 'cmake' }
  foreach ($e in 'Community', 'Professional', 'Enterprise', 'BuildTools') {
    $p = "$env:ProgramFiles\Microsoft Visual Studio\2022\$e\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    if (Test-Path -LiteralPath $p) { return $p }
  }
  return $null
}

Write-Host ''
Write-Host ' Kerosene: ViceHook from the official release' -ForegroundColor White
$was = ''
if (Test-Path -LiteralPath (Join-Path $Sdk 'VERSION')) { $was = (Get-Content -LiteralPath (Join-Path $Sdk 'VERSION') | Select-Object -First 1) }
elseif (Test-Path -LiteralPath (Join-Path $Build 'ViceHook.dll')) { $was = (Version-Info (Join-Path $Build 'ViceHook.dll')).ProductVersion }
if ($was) { Say "Kerosene has: ViceHook $was" }

if (-not $Opt.Source) {
  # ---- 1. the release ----------------------------------------------------------------------------------------------------
  Head 'Downloading'
  [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
  $api = if ($Opt.Tag) { "https://api.github.com/repos/$Repo/releases/tags/$($Opt.Tag)" } else { "https://api.github.com/repos/$Repo/releases/latest" }
  try { $rel = Invoke-RestMethod -Uri $api -TimeoutSec 20 -Headers @{ 'User-Agent' = 'kerosene-update-vicehook' } }
  catch { Fail "GitHub didn't answer ($api): $($_.Exception.Message)" }
  $tag = "$($rel.tag_name)"
  $ver = $tag.TrimStart('v')
  Say "Release: ViceHook $ver ($tag, $($rel.published_at))"
  $assets = @{}
  foreach ($a in $rel.assets) { $assets["$($a.name)"] = "$($a.browser_download_url)" }
  $dir = Join-Path ([IO.Path]::GetTempPath()) "kerosene-vicehook\$tag"
  New-Item -ItemType Directory -Force -Path $dir | Out-Null
  $files = @{}
  foreach ($want in "ViceHook-$ver-windows-x64.zip", "ViceHook-loader-$ver-x64.zip") {
    if (-not $assets.ContainsKey($want)) { Fail "The release has no $want." }
    if (-not $assets.ContainsKey("$want.sha256")) { Fail "The release has no $want.sha256 to check it against." }
    $zip = Join-Path $dir $want
    try {
      Invoke-WebRequest -UseBasicParsing -Uri $assets["$want.sha256"] -OutFile "$zip.sha256" -TimeoutSec 60
      if (-not (Test-Path -LiteralPath $zip) -or (Sha $zip) -ne ((Get-Content -LiteralPath "$zip.sha256" -Raw).Trim() -split '\s+')[0].ToLower()) {
        Invoke-WebRequest -UseBasicParsing -Uri $assets[$want] -OutFile $zip -TimeoutSec 300
      }
    } catch { Fail "Couldn't download $want`: $($_.Exception.Message)" }
    $expect = ((Get-Content -LiteralPath "$zip.sha256" -Raw).Trim() -split '\s+')[0].ToLower()
    $got = Sha $zip
    if ($got -ne $expect) { Remove-Item -LiteralPath $zip -Force; Fail "$want doesn't match the release's SHA-256 ($got, expected $expect): not used." }
    Say "$want ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB): SHA-256 checked"
    $files[$want] = $zip
  }
  $out = Join-Path $dir 'files'
  if (Test-Path -LiteralPath $out) { Remove-Item -Recurse -Force -LiteralPath $out }
  Expand-Archive -LiteralPath $files["ViceHook-$ver-windows-x64.zip"] -DestinationPath (Join-Path $out 'vicehook') -Force
  Expand-Archive -LiteralPath $files["ViceHook-loader-$ver-x64.zip"] -DestinationPath (Join-Path $out 'loader') -Force
  $dll = Join-Path $out 'vicehook\bin\ViceHook.dll'
  $loader = Join-Path $out 'loader\xinput1_4.dll'
  $inc = Join-Path $out 'vicehook\SDK\inc'
  $root = Join-Path $out 'vicehook'
  # ViceHook.dll against the release's own list of files (vicehook-bundle.json), when it has one
  if ($assets.ContainsKey('vicehook-bundle.json')) {
    try {
      $bundle = Invoke-RestMethod -Uri $assets['vicehook-bundle.json'] -TimeoutSec 30 -Headers @{ 'User-Agent' = 'kerosene-update-vicehook' }
      $entry = @($bundle.files | Where-Object { $_.path -eq 'bin/ViceHook.dll' })[0]
      if ($entry -and (Test-Path -LiteralPath $dll) -and (Sha $dll) -ne "$($entry.sha256)".ToLower()) { Fail 'ViceHook.dll in the zip doesn''t match vicehook-bundle.json: not used.' }
      if ($entry) { Say 'ViceHook.dll matches vicehook-bundle.json' }
    } catch { Warn 'vicehook-bundle.json couldn''t be read: ViceHook.dll checked by the zip''s SHA-256 only.' }
  }
  $from = "the official release $tag (https://github.com/$Repo/releases/tag/$tag)"
} else {
  # ---- 1'. your own build --------------------------------------------------------------------------------------------
  Head "Building ViceHook from $Source"
  if (-not (Test-Path -LiteralPath (Join-Path $Source 'CMakeLists.txt'))) { Fail "No ViceHook source at $Source." }
  $cmake = Find-CMake
  if (-not $cmake) { Fail 'CMake not found: install Visual Studio 2022 with the C++ tools (or CMake 3.21 or newer).' }
  Push-Location -LiteralPath $Source
  $commit = (& git rev-parse --short HEAD 2>$null)
  # ViceHook 0.26.0's and 0.27.0's radio.cpp calls _ReturnAddress() without <intrin.h>; newer Visual Studio headers bring it in, 2022's
  # (MSVC 14.38) don't, and the build fails. The compiler includes it for this build only (MSVC's CL variable), so
  # ViceHook's source stays upstream's. Harmless for a ViceHook that includes it itself.
  $oldCl = $env:CL
  if ("$env:CL" -notmatch 'intrin\.h') { $env:CL = ("$env:CL /FIintrin.h").Trim() }
  & $cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 | Out-Null
  if ($LASTEXITCODE -eq 0) { & $cmake --build build --config Release --target ViceHook ViceHookLoader -- /m /v:m }
  $code = $LASTEXITCODE
  $env:CL = $oldCl
  Pop-Location
  if ($code -ne 0) { Fail 'The ViceHook build failed (above).' }
  $dll = Join-Path $Source 'build\Release\ViceHook.dll'
  $loader = Join-Path $Source 'build\loader\Release\xinput1_4.dll'
  $inc = Join-Path $Source 'sdk\inc'
  $root = $Source
  $ver = (Version-Info $dll).ProductVersion
  $tag = "source $commit"
  $from = "your own build of $Source at $commit"
}

# ---- 2. checks -------------------------------------------------------------------------------------------------------------
Head 'Checking'
foreach ($f in $dll, $loader, (Join-Path $inc 'main.h')) { if (-not (Test-Path -LiteralPath $f)) { Fail "Missing: $f" } }
foreach ($f in $dll, $loader) {
  $v = Version-Info $f
  if ($v.ProductName -ne 'ViceHook' -or -not $v.ProductVersion) { Fail "$f has no ViceHook version info (release.bat would refuse it)." }
  if (-not $Opt.Source -and $v.ProductVersion -ne $ver) { Warn "$([IO.Path]::GetFileName($f)) says ViceHook $($v.ProductVersion), the release $ver." }
}
Say "ViceHook.dll $((Version-Info $dll).ProductVersion), xinput1_4.dll $((Version-Info $loader).ProductVersion): version info present"

# ---- 3. build\ -------------------------------------------------------------------------------------------------------------
Head 'Installing into Kerosene'
New-Item -ItemType Directory -Force -Path (Join-Path $Build 'backup') | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($pair in @(@($dll, 'ViceHook.dll'), @($loader, 'xinput1_4.dll'))) {
  $to = Join-Path $Build $pair[1]
  if ((Test-Path -LiteralPath $to) -and (Sha $to) -eq (Sha $pair[0])) { Say "build\$($pair[1]): already this one"; continue }
  if (Test-Path -LiteralPath $to) { Copy-Item -LiteralPath $to -Destination (Join-Path $Build "backup\$($pair[1]).$stamp") }
  Copy-Item -LiteralPath $pair[0] -Destination $to -Force
  Good "build\$($pair[1]): ViceHook $((Version-Info $to).ProductVersion)"
}

# ---- 4. sdk\vicehook -------------------------------------------------------------------------------------------------------
$changed = @()
New-Item -ItemType Directory -Force -Path (Join-Path $Sdk 'inc') | Out-Null
foreach ($h in Get-ChildItem -LiteralPath $inc -Filter '*.h') {
  $to = Join-Path $Sdk "inc\$($h.Name)"
  if (-not (Same-Text $h.FullName $to)) { Copy-Item -LiteralPath $h.FullName -Destination $to -Force; $changed += "inc\$($h.Name)" }
}
foreach ($f in 'LICENSE', 'NOTICE.md') {
  $src = Join-Path $root $f
  if ((Test-Path -LiteralPath $src) -and -not (Same-Text $src (Join-Path $Sdk $f))) { Copy-Item -LiteralPath $src -Destination (Join-Path $Sdk $f) -Force; $changed += $f }
}
# ViceHook.def: every export main.h declares, in its order.
$names = @(Get-Content -LiteralPath (Join-Path $Sdk 'inc\main.h') | ForEach-Object { if ($_ -match '^VH_API\s+[^(]*?\b(\w+)\s*\(') { $Matches[1] } })
$def = @(
  "; ViceHook exports, from sdk/inc/main.h of ViceHook $ver ($(if ($Opt.Source) { 'built from source' } else { "the official release, https://github.com/$Repo" })),",
  '; for building Kerosene without a ViceHook build of your own. build.bat (lib.exe) and the Makefile (llvm-lib) turn',
  '; this into ViceHook.lib. Written by update_vicehook.cmd.',
  'LIBRARY ViceHook.dll',
  'EXPORTS') + @($names | ForEach-Object { "    $_" })
$defText = ($def -join "`r`n") + "`r`n"
$defPath = Join-Path $Sdk 'ViceHook.def'
if (-not (Test-Path -LiteralPath $defPath) -or ($defText -replace "`r`n", "`n") -ne ([IO.File]::ReadAllText($defPath) -replace "`r`n", "`n")) {
  [IO.File]::WriteAllText($defPath, $defText, (New-Object Text.UTF8Encoding $false)); $changed += "ViceHook.def ($($names.Count) exports)"
}
$verText = "$ver`r`n$from`r`n"
$verPath = Join-Path $Sdk 'VERSION'
if (-not (Test-Path -LiteralPath $verPath) -or ([IO.File]::ReadAllText($verPath) -replace "`r`n", "`n") -ne ($verText -replace "`r`n", "`n")) {
  [IO.File]::WriteAllText($verPath, $verText, (New-Object Text.UTF8Encoding $false)); $changed += 'VERSION'
}
if ($changed.Count) { Good "sdk\vicehook: $($changed -join ', ')" } else { Say 'sdk\vicehook: already this version' }

Write-Host ''
Good "Done: Kerosene builds against and ships ViceHook $ver, from $from."
Say 'build.bat and test_build.cmd use it from now on, and release.bat puts it in the zips.'
if ($Opt.Test) {
  if (Test-Path -LiteralPath (Join-Path $PSScriptRoot 'test_build.cmd')) { & cmd /c (Join-Path $PSScriptRoot 'test_build.cmd') }
  else { Warn 'No test_build.cmd here.' }
} else { Say 'To try it in game: test_build.cmd (or run this with "test").' }
exit 0
