<#
  Kerosene: get the signed Kerosene.asi for one commit. The release scripts call it; the way
  Kerosene Installer's tools\get_signed_installer.ps1 does it.

    powershell -NoProfile -ExecutionPolicy Bypass -File tools\get_signed.ps1 -Commit <full commit ID> -Version 0.15.0-alpha

  It opens an issue on github.com/0x000NULL/kerosene-signing. A workflow there builds Kerosene from that commit of
  github.com/ACDevkit/Kerosene (build.bat), signs it with Azure and closes the issue. This waits for that, downloads the files, checks
  them and puts them in -Out, with the commit's ID in commit.txt. The commit has to be on main on GitHub, or be what the
  branch "signing" points to. Your gh login must be ACDevkit: requests from other accounts are ignored.
  Run again for the same commit, it takes the answer that's already there instead of asking twice.

  What comes back is GitHub's own build of the commit, not the one in build\: another compiler version makes another
  file from the same source. So try a signed build in game before a release (see "Signing" in docs\DEVELOPING.md).

  Exit codes: 0 done; 1 no signed Kerosene.asi.
#>
param(
  [Parameter(Mandatory = $true)][string]$Commit,
  [Parameter(Mandatory = $true)][string]$Version,
  [string]$Out = 'dist\signed',
  [string]$Repo = '0x000NULL/kerosene-signing',
  [int]$Minutes = 40,
  [int]$Every = 15,
  [switch]$Again              # ask anew, also when this commit was answered before
)
$ErrorActionPreference = 'Stop'
function Fail([string]$m) { Write-Host " $m" -ForegroundColor Red; exit 1 }
# Windows PowerShell 5.1 turns a program's error output into a stopping error under Stop: judge gh by its exit code.
function Run([scriptblock]$b) { $ErrorActionPreference = 'Continue'; & $b }
function From-Json($lines) { try { return (($lines -join "`n") | ConvertFrom-Json) } catch { return $null } }

if ($Commit -cnotmatch '^[0-9a-f]{40}$') { Fail "-Commit needs the full 40-character commit ID, not '$Commit'." }
$title = "sign $Commit"
$names = @('Kerosene.asi')
if (Test-Path -LiteralPath $Out) { foreach ($x in $names + 'commit.txt') { if (Test-Path -LiteralPath "$Out\$x") { Remove-Item -LiteralPath "$Out\$x" -Force } } }

# What the workflow itself said on an issue (anyone can comment there), and the run that has the signed files, or ''.
function Said($i) { return (@($i.comments | Where-Object { $_.author.login -in 'github-actions', 'github-actions[bot]' } | ForEach-Object { $_.body }) -join "`n") }
function Answer($i) {
  if ((Said $i) -match 'gh run download (\d+)') { return $Matches[1] }
  return ''
}
function Issue([string]$n) {
  $json = Run { & gh issue view $n -R $Repo --json 'state,comments' 2>$null }
  if ($LASTEXITCODE) { return $null }   # a lost connection: asked again
  return (From-Json $json)
}
function Wait-For([string]$n) {
  $until = (Get-Date).AddMinutes($Minutes)
  while ($true) {
    $i = Issue $n
    if ($i -and $i.state -eq 'CLOSED') { return $i }
    if ((Get-Date) -gt $until) { Fail "No answer after $Minutes minutes: https://github.com/$Repo/issues/$n. Run this again later: it takes the answer then. If the workflow never ran (its Actions page says), close that issue first and it asks anew." }
    Start-Sleep -Seconds $Every
  }
}
$tmp = Join-Path ([IO.Path]::GetTempPath()) "kerosene-signed-$PID"
function Download([string]$id) {
  if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
  Run { & gh run download $id -R $Repo -n signed -D $tmp } | Out-Host
  return ($LASTEXITCODE -eq 0)
}

try {
  $got = $false
  # Asked before for this very commit (this stopped half way, or the release is run again)?
  $old = Run { & gh issue list -R $Repo --state all --author '@me' --limit 50 --json 'number,title,state' 2>$null }
  $before = @(@(From-Json $old) | Where-Object { $_ -and $_.title -ceq $title } | Sort-Object { [int]$_.number } -Descending)[0]
  if ($before -and -not $Again) {
    Write-Host " Already asked for this commit: https://github.com/$Repo/issues/$($before.number)"
    $id = Answer (Wait-For "$($before.number)")
    if ($id) { $got = Download $id }
    if (-not $got) { Write-Host ' That one has no files (any more): asking again.' }
  }
  if (-not $got) {
    $url = "$(Run { & gh issue create -R $Repo --title $title --body "Kerosene $Version" })".Trim()
    if ($LASTEXITCODE -or $url -notmatch '/issues/(\d+)$') { Fail "Couldn't ask for a signature on github.com/$Repo (above)." }
    $n = $Matches[1]
    Write-Host " Asked for a signed Kerosene.asi: $url (about 5 minutes)"
    $i = Wait-For $n
    $id = Answer $i
    if (-not $id) { Fail "It wasn't signed. $(Said $i)" }
    if (-not (Download $id)) { Fail "Downloading the signed files failed (above). Run this again: it doesn't ask twice." }
  }

  # Nothing is taken over before every file is checked.
  $have = @($names | Where-Object { Test-Path -LiteralPath (Join-Path $tmp $_) })
  if ($have -notcontains 'Kerosene.asi') { Fail 'The signed files have no Kerosene.asi in them.' }
  foreach ($x in $have) {
    $f = Join-Path $tmp $x
    $s = Get-AuthenticodeSignature -LiteralPath $f
    if ($s.Status -ne 'Valid') { Fail "The $x that came back isn't signed: $($s.Status) $($s.StatusMessage)" }
    if ($s.SignerCertificate.Subject -notlike 'CN=Ethan Aldrich,*') { Fail "The $x that came back is signed by $($s.SignerCertificate.Subject)." }
    # The certificate lasts days: without a time stamp the signature would end with it.
    if (-not $s.TimeStamperCertificate) { Fail "The $x that came back has no time stamp in its signature." }
    $v = (Get-Item -LiteralPath $f).VersionInfo
    if ($v.ProductName -ne 'Kerosene' -or $v.ProductVersion -ne $Version) { Fail "The $x that came back is $($v.ProductName) $($v.ProductVersion), not Kerosene $Version." }
    if (-not (Test-Path -LiteralPath "$f.sha256") -or [IO.File]::ReadAllText("$f.sha256").Trim() -cne ((Get-FileHash -Algorithm SHA256 -LiteralPath $f).Hash.ToLower() + "  $x")) { Fail "The checksum that came back isn't this $x's." }
  }
  New-Item -ItemType Directory -Force $Out | Out-Null
  foreach ($x in $have) {
    Copy-Item -LiteralPath (Join-Path $tmp $x) -Destination "$Out\$x" -Force
    Write-Host " Signed: $Out\$x ($((Get-FileHash -Algorithm SHA256 -LiteralPath "$Out\$x").Hash.ToLower()))"
  }
  [IO.File]::WriteAllText((Join-Path (Resolve-Path -LiteralPath $Out).Path 'commit.txt'), "$Commit`n")
} finally { if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force } }
exit 0
