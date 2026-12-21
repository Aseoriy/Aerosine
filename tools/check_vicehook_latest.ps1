# Kerosene's release check (0.14.2): the zips ship the newest ViceHook release (github.com/0x000NULL/vicehook).
# release.bat calls it before zipping. It stops the release when build\ViceHook.dll or sdk\vicehook\VERSION is older
# than GitHub's latest release (update_vicehook.cmd brings both up to date), or when the two don't agree. When GitHub
# can't be reached it says so and lets the release go on (the local files are still checked against each other).
# To ship an older ViceHook on purpose: set KEROSENE_VICEHOOK_PIN=1 before release.bat.
param([string]$Dll = 'build\ViceHook.dll', [string]$Loader = 'build\xinput1_4.dll', [string]$Sdk = 'sdk\vicehook\VERSION')

$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
function Ver([string]$s) { $m = [regex]::Match("$s", '\d+\.\d+\.\d+'); if ($m.Success) { [version]$m.Value } else { $null } }

$dllVer = Ver (Get-Item -LiteralPath $Dll).VersionInfo.ProductVersion
$ldrVer = Ver (Get-Item -LiteralPath $Loader).VersionInfo.ProductVersion
$sdkVer = Ver (@(Get-Content -LiteralPath $Sdk)[0])
if (-not $dllVer -or -not $sdkVer) { Write-Host "ViceHook's version couldn't be read (${Dll}: ${dllVer}, ${Sdk}: ${sdkVer}): run update_vicehook.cmd."; exit 1 }
if ($dllVer -ne $sdkVer -or ($ldrVer -and $ldrVer -ne $dllVer)) {
  Write-Host "ViceHook's files disagree: $Dll is $dllVer, $Loader is $ldrVer, $Sdk says $sdkVer. Run update_vicehook.cmd so the zips ship the same ViceHook Kerosene was built against."
  exit 1
}
if ($env:KEROSENE_VICEHOOK_PIN -eq '1') { Write-Host "ViceHook $dllVer (KEROSENE_VICEHOOK_PIN=1: not checked against GitHub's latest)."; exit 0 }

try {
  [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
  $rel = Invoke-RestMethod -Uri 'https://api.github.com/repos/0x000NULL/vicehook/releases/latest' -TimeoutSec 20 -Headers @{ 'User-Agent' = 'kerosene-release-check' }
  $latest = Ver $rel.tag_name
} catch {
  Write-Host "ViceHook $dllVer. GitHub didn't answer, so it isn't checked against the latest release ($($_.Exception.Message))."
  exit 0
}
if ($latest -and $dllVer -lt $latest) {
  Write-Host "ViceHook $latest is out ($($rel.html_url)), and the zips would ship $dllVer. Run update_vicehook.cmd, build again, and release (or set KEROSENE_VICEHOOK_PIN=1 to ship $dllVer on purpose)."
  exit 1
}
Write-Host "ViceHook ${dllVer}: the newest release."
exit 0
