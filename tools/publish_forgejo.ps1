<#
  Kerosene: publish one release on our Forgejo (git.kerosene.gg), with its notes and files. release_<version>_forgejo.cmd
  calls it after the tag is on Forgejo; you can also run it by hand. Safe to run again: it makes what's missing and
  leaves what's already there.

    powershell -NoProfile -ExecutionPolicy Bypass -File tools\publish_forgejo.ps1 `
      -Tag v0.11.1-alpha -Title "Kerosene 0.11.1-alpha" -NotesFile dist\RELEASE-0.11.1.md `
      -Assets "dist\Kerosene-0.11.1-alpha-victory-darner.zip;dist\Kerosene-0.11.1-alpha-larp.zip;dist\Kerosene-0.11.1-alpha-SHA256SUMS.txt"

  The SHA-256 list (release.bat makes it) must be attached too: update.bat only installs a release it can check, and it
  asks git.kerosene.gg when GitHub doesn't answer (the in-game update check asks it first).

  Needs an access token with the write:repository scope (Forgejo > Settings > Applications), read from FORGEJO_TOKEN or
  from %APPDATA%\Kerosene\forgejo-token.dat, which this asks for once and keeps encrypted for your Windows account only
  (DPAPI). Delete that file to enter a new token. -CheckOnly: only check the token and that the repository answers.

  Exit codes: 0 done; 1 failed (nothing half-made is left that a second run can't finish).
#>
param(
  [string]$Tag,
  [string]$Title,
  [string]$NotesFile,
  [string]$Assets,                                         # paths separated by ;
  [string]$Forge = 'https://git.kerosene.gg',
  [string]$ForgeRepo = 'ACDevKit/Kerosene',
  [switch]$CheckOnly
)

$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
Add-Type -AssemblyName System.Net.Http
Add-Type -AssemblyName System.Security

function Say([string]$msg) { Write-Host " $msg" }
function Fail([string]$msg) { Write-Host " $msg" -ForegroundColor Red }

$Forge = $Forge.TrimEnd('/')

# ---- The token -------------------------------------------------------------------------------------------------
function Get-ForgejoToken {
  if ($env:FORGEJO_TOKEN) { return $env:FORGEJO_TOKEN }
  $dir = Join-Path $env:APPDATA 'Kerosene'
  $file = Join-Path $dir 'forgejo-token.dat'
  if (Test-Path -LiteralPath $file) {
    $enc = [IO.File]::ReadAllBytes($file)
    $raw = [Security.Cryptography.ProtectedData]::Unprotect($enc, $null, 'CurrentUser')
    return [Text.Encoding]::UTF8.GetString($raw)
  }
  Write-Host ''
  Write-Host " A Forgejo access token is needed once: $Forge/user/settings/applications"
  Write-Host ' (Generate new token, scope write:repository). It is kept encrypted for your Windows account.'
  $sec = Read-Host ' Paste the token' -AsSecureString
  $plain = [Runtime.InteropServices.Marshal]::PtrToStringBSTR([Runtime.InteropServices.Marshal]::SecureStringToBSTR($sec))
  if (-not $plain) { throw 'No token entered.' }
  New-Item -ItemType Directory -Force -Path $dir | Out-Null
  $enc = [Security.Cryptography.ProtectedData]::Protect([Text.Encoding]::UTF8.GetBytes($plain), $null, 'CurrentUser')
  [IO.File]::WriteAllBytes($file, $enc)
  return $plain
}

# ---- The API ---------------------------------------------------------------------------------------------------
$api = "$Forge/api/v1/repos/$ForgeRepo"
$http = [System.Net.Http.HttpClient]::new()
$http.Timeout = [TimeSpan]::FromMinutes(30)   # the zips can take a while on a slow upload
$http.DefaultRequestHeaders.UserAgent.ParseAdd('kerosene-release')

function Call([string]$method, [string]$url, $json = $null) {
  $req = [System.Net.Http.HttpRequestMessage]::new([System.Net.Http.HttpMethod]::new($method), $url)
  if ($null -ne $json) {
    $body = $json | ConvertTo-Json -Depth 5
    $req.Content = [System.Net.Http.StringContent]::new($body, [Text.Encoding]::UTF8, 'application/json')
  }
  $res = $http.SendAsync($req).GetAwaiter().GetResult()
  $text = $res.Content.ReadAsStringAsync().GetAwaiter().GetResult()
  [pscustomobject]@{ Code = [int]$res.StatusCode; Body = $(if ($text) { try { $text | ConvertFrom-Json } catch { $text } } else { $null }) }
}

function Publish-Forgejo {
  Say "Forgejo ($Forge/$ForgeRepo):"
  $token = Get-ForgejoToken
  $http.DefaultRequestHeaders.Remove('Authorization') | Out-Null
  $http.DefaultRequestHeaders.TryAddWithoutValidation('Authorization', "token $token") | Out-Null

  $r = Call GET $api
  if ($r.Code -eq 401 -or $r.Code -eq 403) { Fail '  The token was refused. Delete %APPDATA%\Kerosene\forgejo-token.dat and run this again to enter a new one.'; return $false }
  if ($r.Code -ne 200) { Fail "  Can't reach $Forge/$ForgeRepo (HTTP $($r.Code))."; return $false }
  if (-not $r.Body.permissions.push) { Fail "  This token can't write to $ForgeRepo (no push permission)."; return $false }
  if ($CheckOnly) { Say ('  OK: the token works' + $(if ($r.Body.mirror) { '; the repository is a pull mirror' } else { '' }) + '.'); return $true }

  $files = @($Assets.Split(';') | Where-Object { $_.Trim() } | ForEach-Object { (Resolve-Path -LiteralPath $_.Trim()).Path })
  if (-not $files.Count) { Fail '  No files to attach (-Assets).'; return $false }
  # (0.15.0) A zip with an unsigned program is never published.
  $zips = @($files | Where-Object { $_ -like '*.zip' }) -join ';'
  if ($zips) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'check_signed.ps1') -Zips $zips | Out-Host
    if ($LASTEXITCODE) { Fail '  Not everything in the zips is signed (above). Nothing was published.'; return $false }
  }
  if (-not (Test-Path -LiteralPath $NotesFile)) { Fail "  Missing the release notes: $NotesFile"; return $false }
  $notes = [string][IO.File]::ReadAllText((Resolve-Path -LiteralPath $NotesFile).ProviderPath, [Text.Encoding]::UTF8)

  $tagUrl = "$api/tags/$([Uri]::EscapeDataString($Tag))"
  if ((Call GET $tagUrl).Code -ne 200) { Fail "  The tag $Tag isn't on Forgejo yet: push it (or let the mirror sync) first."; return $false }

  $g = Call GET "$api/releases/tags/$([Uri]::EscapeDataString($Tag))"
  if ($g.Code -eq 200) {
    $rel = $g.Body
    # A release the mirror's sync may have made for the tag: give it this release's title and notes.
    $p = Call PATCH "$api/releases/$($rel.id)" @{ name = $Title; body = $notes; draft = $false; prerelease = $false }
    if ($p.Code -eq 200) { $rel = $p.Body }
    Say "  The release $Tag is already there: adding any missing files."
  } else {
    # Not a pre-release, so it's the one /releases/latest returns (the in-game update check reads it).
    $c = Call POST "$api/releases" @{ tag_name = $Tag; name = $Title; body = $notes; draft = $false; prerelease = $false }
    if ($c.Code -ne 201) { Fail "  Making the release failed (HTTP $($c.Code)): $($c.Body | ConvertTo-Json -Compress)"; return $false }
    $rel = $c.Body
    Say "  Made the release $Tag."
  }
  $have = @{}
  foreach ($a in @($rel.assets)) { if ($a) { $have[[string]$a.name] = $a } }
  foreach ($f in $files) {
    $name = [IO.Path]::GetFileName($f)
    $len = (Get-Item -LiteralPath $f).Length
    if ($have.ContainsKey($name)) {
      if ([long]$have[$name].size -eq $len) { Say "  $name is already attached."; continue }
      # A half-uploaded or older copy: replace it.
      $d = Call DELETE "$api/releases/$($rel.id)/assets/$($have[$name].id)"
      if ($d.Code -ge 300) { Fail "  $name is attached at the wrong size and couldn't be removed (HTTP $($d.Code))."; return $false }
    }
    Say "  Uploading $name ($([math]::Round($len / 1MB, 1)) MB)..."
    $form = [System.Net.Http.MultipartFormDataContent]::new()
    $stream = [IO.File]::OpenRead($f)
    try {
      $part = [System.Net.Http.StreamContent]::new($stream)
      $type = if ($name -like '*.zip') { 'application/zip' } else { 'text/plain' }
      $part.Headers.ContentType = [System.Net.Http.Headers.MediaTypeHeaderValue]::Parse($type)
      $form.Add($part, 'attachment', $name)
      $res = $http.PostAsync("$api/releases/$($rel.id)/assets?name=$([Uri]::EscapeDataString($name))", $form).GetAwaiter().GetResult()
    } finally { $stream.Dispose() }
    if ([int]$res.StatusCode -ne 201) { Fail "  Uploading $name failed (HTTP $([int]$res.StatusCode))."; return $false }
  }
  # Read it back: every file there, the same size as here; and it's the latest release.
  $check = Call GET "$api/releases/tags/$([Uri]::EscapeDataString($Tag))"
  foreach ($f in $files) {
    $name = [IO.Path]::GetFileName($f)
    $a = @($check.Body.assets | Where-Object { $_.name -eq $name })[0]
    if (-not $a -or [long]$a.size -ne (Get-Item -LiteralPath $f).Length) { Fail "  $name isn't on the release at its full size."; return $false }
  }
  $latest = Call GET "$api/releases/latest"
  if ($latest.Code -eq 200 -and $latest.Body.tag_name -ne $Tag) { Say "  Note: Forgejo's latest release is $($latest.Body.tag_name), not $Tag (an older tag with a newer date?)." }
  Say "  Done: $Forge/$ForgeRepo/releases/tag/$Tag"
  return $true
}

$ok = $false
try { $ok = Publish-Forgejo } catch { Fail "  $($_.Exception.Message)" }
if (-not $ok) { Fail 'The Forgejo release is not done.'; exit 1 }
exit 0
