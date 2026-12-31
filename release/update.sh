#!/usr/bin/env bash
# =================================================================================================
#  Aerosine {VERSION} - updater for Linux (Wine, Proton, Steam Deck)
#
#  Run:  bash update.sh      (in the zip, or in the Aerosine folder of any install). Close the game first.
#  The same as update.bat on Windows, for the copies of Aerosine in your Wine prefixes and layer folders.
#
#  What it does, and nothing else:
#   - finds every copy of Aerosine the way install.sh [1] finds your layers, plus the folders install.sh
#     installed into before (~/.local/share/Aerosine/installs.txt). Only mods folders that already have
#     Aerosine.asi count, so it never installs anywhere new (unless you name a folder yourself);
#   - reads each copy's version from its Aerosine.asi;
#   - asks GitHub for the newest release (Aseoriy/Aerosine);
#   - for older copies only: downloads the zip(s) they need over HTTPS, and checks each against the release's
#     SHA-256 list (Aerosine-<version>-SHA256SUMS.txt): a download that doesn't match installs nothing;
#   - runs the new release's own install.sh for each of those copies, so the files go where that version puts
#     them. Your settings, bookmarks, outfits, saved NPCs and themes stay (they aren't in the zip), and what it
#     replaces is saved in the Aerosine-backup folder, as install.sh always does;
#   - never installs an older version over a newer one, and changes nothing when everything is up to date.
#  Downloads go to ~/.local/share/Aerosine/update and are deleted when it's done. Nothing about you or your
#  computer is sent anywhere: it only downloads. Needs curl (or wget), unzip (or bsdtar or python3), sha256sum
#  and python3 (or jq) to read the list of releases: every desktop Linux and SteamOS has them.
#
#  Options:
#    bash update.sh "<folder>"   only the Aerosine for this folder (the one you start the game from, a Wine
#                                prefix, or the mods folder Aerosine is in); installs it there if it isn't yet
#    --check     only show what would be updated (downloads nothing, changes nothing)
#    -y          don't ask
#    --nopause   accepted for scripts (nothing waits for a key here anyway)
#  Exit code: 0 updated or nothing to update, 1 something failed (it says what), 2 cancelled.
# =================================================================================================

if [ -z "${BASH_VERSION:-}" ]; then
  echo "Run this with bash:  bash update.sh" >&2
  exit 1
fi

main() {
VER="{VERSION}"
case "$VER" in "{"*) VER="dev" ;; esac
KS_DATA="${XDG_DATA_HOME:-$HOME/.local/share}/Aerosine"
UTMP="$KS_DATA/update"
HERE="$(cd -P -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
YES=""; CHECK=""; WANT=""; MODE="auto"

while [ $# -gt 0 ]; do
  case "$(lower "$1")" in
    -y|--yes|/y) YES=1 ;;
    --nopause|-nopause|/nopause) ;;
    --check|-check|/check) CHECK=1 ;;
    -h|--help) sed -n '2,/^# ====/p' "${BASH_SOURCE[0]}" | sed '$d; s/^#  \{0,1\}//'; return 0 ;;
    *) WANT="$1" ;;
  esac
  shift
done

say ""
say " Aerosine updater (Linux)"
say " ========================"
say ""

WORK="$UTMP/work"
rm -rf -- "$WORK" 2>/dev/null
mkdir -p -- "$WORK" 2>/dev/null
if [ ! -d "$WORK" ]; then say " Couldn't make \"$WORK\" for the downloads. Nothing was changed."; return 1; fi

# The installer that finds Aerosine's copies: the one beside this file (in the zip), or the copy in the Aerosine
# folder (Aerosine/updater/install.sh, beside Aerosine/update.sh). Only one that knows --list and --which counts.
DET=""
det_ok "$HERE/install.sh" DET
[ -z "$DET" ] && det_ok "$HERE/updater/install.sh" DET

# Without options: first, what to update.
if [ -z "$WANT" ] && [ -z "$YES" ] && [ -z "$CHECK" ]; then start_menu; fi
[ "$MODE" = "quit" ] && { cancelled; return 2; }
if [ "$MODE" = "paste" ]; then ask_folder; [ -n "$WANT" ] || { cancelled; return 2; }; fi

if [ -z "$CHECK" ]; then closed || return 1; fi
if [ -n "$CHECK" ] && [ -z "$DET" ]; then
  say " update.sh --check needs install.sh beside it (as in the zip) or in its updater folder (as in the"
  say " Aerosine folder). Run update.sh without --check, or from one of those."
  return 1
fi
need_tools || return 1

# ---- 1. The newest release ----------------------------------------------------------------------------------
say " Asking GitHub for the newest release..."
release
if [ -z "$REL_VER" ]; then
  say "   Couldn't get the newest release from GitHub: no internet, GitHub is down right"
  say "   now, or no release there has its SHA-256 list yet."
  say " Nothing was changed. Try again later, or download the newest zip from https://github.com/Aseoriy/Aerosine/releases"
  say " and run its install.sh."
  return 1
fi
say "   Newest release: Aerosine $REL_VER (from $REL_FROM)"
say ""

# ---- 2. Aerosine's copies, and which are older ---------------------------------------------------------------
Z_VD=""; Z_LARP=""; KS_SUMS=""
# Moved out of its folder (no installer beside it): the new release's installer finds them.
if [ -z "$DET" ]; then
  fetch vd || { failed; return 1; }
  det_ok "$Z_VD/install.sh" DET
  if [ -z "$DET" ]; then say "   The release's zip has no install.sh that can find Aerosine's copies. Nothing was changed."; return 1; fi
fi
C_KIND=(); C_ZIP=(); C_ARG=(); C_MODS=(); C_VER=(); C_STATE=()
if [ -n "$WANT" ]; then say " Looking at \"$WANT\"..."; else say " Looking for Aerosine on this computer (where install.sh puts it, and where it installed before)..."; fi
find_copies "$DET"
[ "${#C_MODS[@]}" -eq 0 ] && find_newest
if [ "${#C_MODS[@]}" -eq 0 ]; then none_found; return $?; fi
states
if [ -n "$CHECK" ]; then
  say ""; show; say ""
  if [ "$NTODO" -eq 0 ]; then say " Everything is up to date."; else say " Run update.sh without --check to update."; fi
  return 0
fi
if [ "$NTODO" -eq 0 ]; then all_current; return 0; fi

# ---- 3. Download what the older copies need; the new installer looks again --------------------------------------
say ""
fetch_needed || { failed; return 1; }
NEWDET=""
[ -n "$Z_LARP" ] && det_ok "$Z_LARP/install.sh" NEWDET
[ -z "$NEWDET" ] && [ -n "$Z_VD" ] && det_ok "$Z_VD/install.sh" NEWDET
if [ -z "$WANT" ] && [ -n "$NEWDET" ] && [ "$NEWDET" != "$DET" ]; then
  local nbefore="${#C_MODS[@]}"
  find_copies "$NEWDET"
  if [ "${#C_MODS[@]}" -ne "$nbefore" ]; then states; fetch_needed || { failed; return 1; }; fi
fi
plan
return $?
}

# =================================================================================================================
#  Helpers
# =================================================================================================================
say() { printf '%s\n' "$*"; }
lower() { printf '%s' "$1" | tr '[:upper:]' '[:lower:]'; }
cancelled() { say ""; say " Cancelled. Nothing was changed."; }
failed() { say " Nothing was changed. Help: https://github.com/Aseoriy/Aerosine/issues"; }

# An installer that can find Aerosine's copies (--list and --which)? $2: the variable to set.
det_ok() {
  [ -f "$1" ] || return 0
  grep -q -F -- "--which" "$1" 2>/dev/null && grep -q -F "AEROSINE-INSTALL|" "$1" 2>/dev/null || return 0
  printf -v "$2" '%s' "$(cd -P -- "$(dirname -- "$1")" && pwd)/$(basename -- "$1")"
}

need_tools() {
  local miss=""
  command -v curl > /dev/null 2>&1 || command -v wget > /dev/null 2>&1 || miss="$miss curl"
  command -v sha256sum > /dev/null 2>&1 || miss="$miss sha256sum"
  command -v unzip > /dev/null 2>&1 || command -v bsdtar > /dev/null 2>&1 || command -v python3 > /dev/null 2>&1 || miss="$miss unzip"
  command -v python3 > /dev/null 2>&1 || command -v jq > /dev/null 2>&1 || miss="$miss python3"
  [ -z "$miss" ] && return 0
  say " update.sh needs:$miss. Install it with your package manager (for example: sudo apt install$miss),"
  say " or download the newest zip from https://github.com/Aseoriy/Aerosine/releases and run its install.sh. Nothing was changed."
  return 1
}

start_menu() {
  say " Updates Aerosine to the newest release wherever it's installed on this computer."
  say " Close the game first. Nothing is changed until you say yes."
  say ""
  say "   [1] Update every copy it finds   (recommended)"
  say "       Looks for Aerosine where install.sh puts it and where it installed before, and shows"
  say "       you what it found and which version each copy has before changing anything."
  say ""
  say "   [2] I'll paste the folder"
  say "       Only the Aerosine for the folder you paste: the one you start the game from (with its"
  say "       .exe), a Wine prefix, or the mods folder Aerosine is in."
  say ""
  say "   [Q] Quit"
  say ""
  local k
  while :; do
    IFS= read -r -p " Press 1, 2 or Q: " k || { MODE="quit"; return; }
    case "$(lower "${k:0:1}")" in 1) MODE="auto"; say ""; return ;; 2) MODE="paste"; return ;; q) MODE="quit"; return ;; esac
  done
}
ask_folder() {
  say ""
  say " Paste the folder you start the game from (the one with its .exe), a Wine prefix, or the mods folder"
  say " Aerosine is in, then press Enter (or drag the folder into this terminal). An empty line quits."
  say ""
  local p=""
  IFS= read -r -p " Folder: " p || p=""
  p="${p#"${p%%[![:space:]]*}"}"; p="${p%"${p##*[![:space:]]}"}"
  WANT="$p"
  say ""
}
ask_yn() {
  local k
  while :; do
    IFS= read -r -p "$1" k || return 1
    case "$(lower "${k:0:1}")" in y) return 0 ;; n) return 1 ;; esac
  done
}

# ---- The game must be closed: its files can't be replaced while it runs ------------------------------------------
closed() {
  local procs="victory.exe foxhound.exe OceanDrive.exe darner.exe larp.exe vodka.exe vodka-continued.exe tequila.exe MiniXS.exe bandaid.exe"
  [ -n "${AEROSINE_UPDATE_PROCS:-}" ] && procs="$AEROSINE_UPDATE_PROCS"
  local running
  while running="$(running_of $procs)" && [ -n "$running" ]; do
    say " $running is running. Close the game first: Aerosine's files can't be replaced while it runs."
    [ -n "$YES" ] && return 1
    IFS= read -r -p " Close it, then press Enter here to go on (or Ctrl+C to stop). " _ || return 1
    say ""
  done
  return 0
}
# The first of these programs (larp.exe ...) running now, by the .exe in its command line.
running_of() {
  if [ -n "${AEROSINE_TEST_RUNNING:-}" ]; then
    local n; for n in "$@"; do [[ " $(lower "$AEROSINE_TEST_RUNNING") " == *" $(lower "$n") "* ]] && { printf '%s' "$n"; return 0; }; done
    return 0
  fi
  local c arg exe n
  for c in /proc/[0-9]*/cmdline; do
    [ "$c" = "/proc/$$/cmdline" ] && continue
    while IFS= read -r -d '' arg; do
      case "$(lower "$arg")" in *.exe) ;; *) continue ;; esac
      exe="${arg//\\//}"; exe="$(lower "${exe##*/}")"
      for n in "$@"; do [ "$exe" = "$(lower "$n")" ] && { printf '%s' "$n"; return 0; }; done
      break
    done < "$c" 2>/dev/null
  done
  return 0
}

# ---- Versions ---------------------------------------------------------------------------------------------------
# A sortable key for a version (0.12.1-alpha), as update.bat's K: release type alpha < beta < rc < none.
vkey() {
  local v="${1#v}" re='^([0-9]+)\.([0-9]+)\.([0-9]+)(-([A-Za-z]+)([0-9]*))?$' t r=9 n=0
  [[ "$v" =~ $re ]] || return 1
  t="$(lower "${BASH_REMATCH[5]}")"
  case "$t" in alpha) r=1 ;; beta) r=2 ;; rc) r=3 ;; "") r=9 ;; *) r=0 ;; esac
  [ -n "${BASH_REMATCH[6]}" ] && n="${BASH_REMATCH[6]}"
  printf '%06d.%06d.%06d.%d.%06d' "$((10#${BASH_REMATCH[1]}))" "$((10#${BASH_REMATCH[2]}))" "$((10#${BASH_REMATCH[3]}))" "$r" "$((10#$n))"
}
# CMP: older (or unknown), same, newer, or new (a folder without Aerosine yet).
cmp_ver() {
  CMP="older"
  [ "$1" = "-" ] && { CMP="new"; return; }
  [ "$1" = "?" ] && return
  local a b
  a="$(vkey "$1")" || return
  b="$(vkey "$REL_VER")" || return
  if [[ "$a" < "$b" ]]; then CMP="older"; elif [ "$a" = "$b" ]; then CMP="same"; else CMP="newer"; fi
}

# ---- Downloads -----------------------------------------------------------------------------------------------------
# $1 an https address   $2 where to save it   $3 json for a list of releases
dl() {
  rm -f -- "$2"
  if command -v curl > /dev/null 2>&1; then
    local hdr=()
    [ "$3" = "json" ] && hdr=(-H "Accept: application/json" --max-time 60) || hdr=(--max-time 900)
    curl -fsSL --proto =https --proto-redir =https --connect-timeout 20 --retry 2 -A "Aerosine-updater" "${hdr[@]}" -o "$2" "$1" 2> "$WORK/curl.txt"
  else
    wget -q --https-only --timeout=20 --tries=3 -U "Aerosine-updater" -O "$2" "$1" 2> "$WORK/curl.txt"
  fi
  local r=$?
  [ "$r" -eq 0 ] || rm -f -- "$2"
  return $r
}

# The newest release with both zips and its SHA-256 list (REL_*): GitHub (Aseoriy/Aerosine). Releases are listed
# (not just "latest", which leaves out pre-releases), and the highest version wins.
release() {
  REL_VER=""; REL_FROM=""
  release_from "GitHub" "https://api.github.com/repos/Aseoriy/Aerosine/releases?per_page=20" github.json
  [ -n "$REL_VER" ] && return 0
  return 0
}
release_from() {
  local json="$WORK/releases.json" out="$WORK/release.txt" l
  rm -f -- "$json" "$out"
  if [ -n "${AEROSINE_UPDATE_FEED:-}" ]; then cp -f -- "$AEROSINE_UPDATE_FEED/$3" "$json" 2>/dev/null
  else dl "$2" "$json" json; fi
  [ -s "$json" ] || return 0
  if command -v python3 > /dev/null 2>&1; then
    KS_FROM="$1" KS_JSON="$json" python3 - > "$out" 2>/dev/null <<'PY'
import json, os, re
def key(v):
    m = re.match(r'^v?(\d+)\.(\d+)\.(\d+)(?:-([A-Za-z]+)(\d*))?$', str(v))
    if not m: return None
    t = (m.group(4) or '').lower()
    r = {'alpha': 1, 'beta': 2, 'rc': 3, '': 9}.get(t, 0)
    return '%06d.%06d.%06d.%d.%06d' % (int(m.group(1)), int(m.group(2)), int(m.group(3)), r, int(m.group(5) or 0))
feed = os.environ.get('AEROSINE_UPDATE_FEED')
try:
    rels = json.load(open(os.environ['KS_JSON'], encoding='utf-8'))
except Exception:
    raise SystemExit
best = None
for r in rels if isinstance(rels, list) else []:
    if r.get('draft'): continue
    v = re.sub(r'^v', '', str(r.get('tag_name', '')))
    k = key(v)
    if not k: continue
    a = {str(x.get('name', '')).lower(): x for x in (r.get('assets') or []) if x.get('name')}
    vd, lp, sm = (a.get(('aerosine-%s-%s' % (v, s)).lower()) for s in ('victory-darner.zip', 'larp.zip', 'sha256sums.txt'))
    if not (vd and lp and sm): continue
    if not feed and not all(str(x.get('browser_download_url', '')).startswith('https://') for x in (vd, lp, sm)): continue
    if best is None or k > best[0]: best = (k, v, vd, lp, sm)
if best:
    k, v, vd, lp, sm = best
    print('REL_VER=' + v); print('REL_FROM=' + os.environ['KS_FROM'])
    for n, x in (('VD', vd), ('LARP', lp), ('SUMS', sm)):
        print('REL_%s_URL=%s' % (n, x['browser_download_url'])); print('REL_%s_SIZE=%s' % (n, x.get('size', 0))); print('REL_%s_NAME=%s' % (n, x['name']))
PY
  else
    KS_FROM="$1" jq -r --arg feed "${AEROSINE_UPDATE_FEED:-}" '
      def key: (capture("^v?(?<a>[0-9]+)\\.(?<b>[0-9]+)\\.(?<c>[0-9]+)(-(?<t>[A-Za-z]+)(?<n>[0-9]*))?$") // null) as $m
        | if $m == null then null else
          ([$m.a,$m.b,$m.c] | map(tonumber)) + [({"alpha":1,"beta":2,"rc":3,"":9}[($m.t // "" | ascii_downcase)] // 0), (($m.n // "") | if . == "" then 0 else tonumber end)] end;
      [ .[] | select(.draft | not) | (.tag_name | sub("^v";"")) as $v | ($v | key) as $k | select($k != null)
        | (.assets // [] | map({key: (.name | ascii_downcase), value: .}) | from_entries) as $a
        | {k: $k, v: $v, vd: $a[("aerosine-" + $v + "-victory-darner.zip" | ascii_downcase)],
           lp: $a[("aerosine-" + $v + "-larp.zip" | ascii_downcase)], sm: $a[("aerosine-" + $v + "-sha256sums.txt" | ascii_downcase)]}
        | select(.vd and .lp and .sm)
        | select($feed != "" or ([.vd,.lp,.sm] | all(.browser_download_url | startswith("https://")))) ]
      | sort_by(.k) | last // empty
      | "REL_VER=\(.v)", "REL_FROM=\(env.KS_FROM)",
        "REL_VD_URL=\(.vd.browser_download_url)", "REL_VD_SIZE=\(.vd.size)", "REL_VD_NAME=\(.vd.name)",
        "REL_LARP_URL=\(.lp.browser_download_url)", "REL_LARP_SIZE=\(.lp.size)", "REL_LARP_NAME=\(.lp.name)",
        "REL_SUMS_URL=\(.sm.browser_download_url)", "REL_SUMS_SIZE=\(.sm.size)", "REL_SUMS_NAME=\(.sm.name)"' "$json" > "$out" 2>/dev/null
  fi
  while IFS= read -r l; do
    case "$l" in
      REL_VER=*|REL_FROM=*|REL_VD_URL=*|REL_VD_SIZE=*|REL_VD_NAME=*|REL_LARP_URL=*|REL_LARP_SIZE=*|REL_LARP_NAME=*|REL_SUMS_URL=*|REL_SUMS_SIZE=*|REL_SUMS_NAME=*)
        printf -v "${l%%=*}" '%s' "${l#*=}" ;;
    esac
  done < "$out"
  # Names with a path in them are never used.
  case "${REL_VD_NAME:-}${REL_LARP_NAME:-}${REL_SUMS_NAME:-}" in */*|*..*) REL_VER="" ;; esac
  return 0
}

# $1 where to save KS_URL (KS_SIZE: its size; KS_SUMS: the SHA-256 list to check it against; KS_NAME: its name there)
get() {
  local o="$1" p="$1.part" len want got
  rm -f -- "$p"
  if [ -n "${AEROSINE_UPDATE_FEED:-}" ]; then cp -f -- "$KS_URL" "$p" 2>/dev/null
  elif ! dl "$KS_URL" "$p"; then
    say "   Download failed: $KS_NAME"
    [ -s "$WORK/curl.txt" ] && sed 's/^/   /' "$WORK/curl.txt"
    return 1
  fi
  if [ ! -f "$p" ]; then say "   Download failed: nothing was downloaded"; return 1; fi
  len="$(wc -c < "$p" | tr -d ' ')"
  if [ -n "$KS_SIZE" ] && [ "$KS_SIZE" -gt 0 ] 2>/dev/null && [ "$len" != "$KS_SIZE" ]; then
    rm -f -- "$p"; say "   Download failed: got $len bytes, the release lists $KS_SIZE (the download was cut short)"; return 1
  fi
  if [ -n "$KS_SUMS" ]; then
    want="$(awk -v n="$KS_NAME" '{ h=$1; f=$0; sub(/^[^[:space:]]+[[:space:]]+\*?/, "", f); sub(/[[:space:]\r]+$/, "", f); if (h ~ /^[0-9a-fA-F]{64}$/ && f == n) w=tolower(h) } END { print w }' "$KS_SUMS")"
    if [ -z "$want" ]; then rm -f -- "$p"; say "   Download failed: $KS_NAME is not in the release's SHA-256 list"; return 1; fi
    got="$(sha256sum -- "$p" | awk '{print tolower($1)}')"
    if [ "$got" != "$want" ]; then rm -f -- "$p"; say "   Download failed: its SHA-256 does not match the release's list (a damaged download, or not the release's file)"; return 1; fi
  fi
  mv -f -- "$p" "$o"
}
fetch_sums() {
  [ -n "$KS_SUMS" ] && return 0
  KS_URL="$REL_SUMS_URL"; KS_SIZE="$REL_SUMS_SIZE"; KS_NAME="$REL_SUMS_NAME"
  get "$WORK/$REL_SUMS_NAME" || return 1
  KS_SUMS="$WORK/$REL_SUMS_NAME"
}
unzip_to() {
  rm -rf -- "$2"; mkdir -p -- "$2" || return 1
  if command -v unzip > /dev/null 2>&1; then unzip -q -o -- "$1" -d "$2" 2>/dev/null && return 0; fi
  if command -v bsdtar > /dev/null 2>&1; then bsdtar -xf "$1" -C "$2" 2>/dev/null && return 0; fi
  if command -v python3 > /dev/null 2>&1; then python3 -m zipfile -e "$1" "$2" 2>/dev/null && return 0; fi
  return 1
}
asi_version() {
  local v
  v="$(LC_ALL=C grep -a -o -E 'AEROSINE-VERSION:[0-9A-Za-z.+-]+:' -- "$1" 2>/dev/null | head -n 1)"
  if [ -n "$v" ]; then v="${v#AEROSINE-VERSION:}"; printf '%s' "${v%:}"; return; fi
  v="$(LC_ALL=C tr '\000' '\n' < "$1" 2>/dev/null | LC_ALL=C grep -a -x -E 'v[0-9]+\.[0-9]+\.[0-9]+(-[A-Za-z]+[0-9]*)?' | head -n 1)"
  if [ -n "$v" ]; then printf '%s' "${v#v}"; return; fi
  printf '?'
}
# $1 vd or larp: download, check and unpack that zip (Z_VD, Z_LARP).
fetch() {
  [ "$1" = "vd" ] && [ -n "$Z_VD" ] && return 0
  [ "$1" = "larp" ] && [ -n "$Z_LARP" ] && return 0
  fetch_sums || return 1
  if [ "$1" = "vd" ]; then KS_URL="$REL_VD_URL"; KS_SIZE="$REL_VD_SIZE"; KS_NAME="$REL_VD_NAME"
  else KS_URL="$REL_LARP_URL"; KS_SIZE="$REL_LARP_SIZE"; KS_NAME="$REL_LARP_NAME"; fi
  say " Downloading $KS_NAME..."
  get "$WORK/$KS_NAME" || return 1
  say "   Checked: it matches the release's SHA-256."
  local d="$WORK/$1" zv
  if ! unzip_to "$WORK/$KS_NAME" "$d"; then say "   Couldn't unpack it."; return 1; fi
  if [ ! -f "$d/install.sh" ] || [ ! -f "$d/mods/Aerosine.asi" ]; then
    say "   It isn't an Aerosine release zip with install.sh (no install.sh or mods/Aerosine.asi): not used."
    return 1
  fi
  # The zip must hold the version the release says it is.
  zv="$(asi_version "$d/mods/Aerosine.asi")"
  if [ "$(lower "$zv")" != "$(lower "$REL_VER")" ]; then say "   Its Aerosine.asi is version $zv, not $REL_VER: not used."; return 1; fi
  if [ "$1" = "vd" ]; then Z_VD="$d"; else Z_LARP="$d"; fi
}
fetch_needed() {
  if [ -n "$NEED_VD" ]; then fetch vd || return 1; fi
  if [ -n "$NEED_LARP" ]; then fetch larp || return 1; fi
  # MiniXS takes either zip: the one already here, or the larp one.
  if [ -n "$NEED_ANY" ] && [ -z "$Z_VD" ] && [ -z "$Z_LARP" ]; then fetch larp || return 1; fi
  return 0
}

# ---- Ask installer $1 which copies there are (a copy already listed isn't added) -----------------------------------
find_copies() {
  local line k z a m v i dup
  local out="$WORK/list-$RANDOM.txt"
  if [ -n "$WANT" ]; then bash "$1" --which "$WANT" --nopause > "$out" 2>/dev/null
  else bash "$1" --list --nopause > "$out" 2>/dev/null; fi
  while IFS='|' read -r line k z a m v; do
    [ "$line" = "AEROSINE-INSTALL" ] || continue
    dup=""
    for i in "${!C_MODS[@]}"; do [ "${C_MODS[$i]}" = "$m" ] && dup=1; done
    [ -n "$dup" ] && continue
    C_KIND+=("$k"); C_ZIP+=("$z"); C_ARG+=("$a"); C_MODS+=("$m"); C_VER+=("$v"); C_STATE+=("")
  done < "$out"
}
kname() { [ "$1" = "mods folder" ] && printf 'the mods folder you named' || printf '%s' "$1"; }
vshow() { case "$1" in "?") printf 'an unknown version' ;; "-") printf 'nothing' ;; *) printf '%s' "$1" ;; esac; }
# Each copy against the release. NTODO: copies to update; NEED_VD / NEED_LARP / NEED_ANY: the zips they need.
states() {
  local i s
  NTODO=0; NEED_VD=""; NEED_LARP=""; NEED_ANY=""
  for i in "${!C_MODS[@]}"; do
    s="${C_STATE[$i]}"
    if [ -z "$s" ]; then cmp_ver "${C_VER[$i]}"; s="$CMP"; C_STATE[i]="$s"; fi
    case "$s" in same|newer|done) continue ;; esac
    NTODO=$((NTODO + 1))
    case "$(lower "${C_ZIP[$i]}")" in vd) NEED_VD=1 ;; larp) NEED_LARP=1 ;; any) NEED_ANY=1 ;; esac
  done
}
show() {
  local i
  say " Aerosine on this computer:"
  for i in "${!C_MODS[@]}"; do
    say ""
    say "   $(kname "${C_KIND[$i]}"): \"${C_MODS[$i]}\""
    case "${C_STATE[$i]}" in
      older) say "     $(vshow "${C_VER[$i]}"): update to $REL_VER" ;;
      new) say "     Aerosine isn't there yet: this installs $REL_VER" ;;
      same) say "     ${C_VER[$i]}: up to date" ;;
      newer) say "     ${C_VER[$i]}: newer than the newest release, left alone" ;;
    esac
  done
}
all_current() {
  say ""; show; say ""
  say " Everything is up to date: nothing was downloaded or changed."
  say " Aerosine somewhere else too? Run update.sh again and pick [2], or: bash update.sh \"<folder>\""
}
# Nothing found: the newest release's installer looks too, unless DET is that one. As :find_newest in update.bat.
find_newest() {
  [ -z "$CHECK" ] && [ -z "$Z_VD" ] && [ -z "$Z_LARP" ] || return 0
  grep -q -F -- "$REL_VER" "$DET" && return 0
  say " Not found yet. Looking again with the newest release's installer..."
  fetch larp || return 0
  local newest=""
  det_ok "$Z_LARP/install.sh" newest
  [ -n "$newest" ] || return 0
  DET="$newest"
  find_copies "$DET"
}
none_found() {
  say ""
  if [ -n "$WANT" ]; then
    say " \"$WANT\" isn't a folder Aerosine installs into: paste the folder you start the game from (with"
    say " its .exe), the Wine prefix, or the mods folder Aerosine is in."
  else
    say " Couldn't find Aerosine on this computer (in the places install.sh puts it, or where it installed before)."
  fi
  { [ -n "$YES" ] || [ -n "$CHECK" ]; } && return 1
  local k
  while :; do
    IFS= read -r -p " P = paste the folder, Q = quit: " k || { cancelled; return 2; }
    case "$(lower "${k:0:1}")" in q) cancelled; return 2 ;; p) break ;; esac
  done
  WANT=""; ask_folder
  [ -n "$WANT" ] || { cancelled; return 2; }
  find_copies "$DET"
  [ "${#C_MODS[@]}" -eq 0 ] && find_newest
  [ "${#C_MODS[@]}" -eq 0 ] && { none_found; return $?; }
  states
  [ "$NTODO" -eq 0 ] && { all_current; return 0; }
  say ""
  fetch_needed || { failed; return 1; }
  plan
}

# ---- Say what will happen, ask, update --------------------------------------------------------------------------------
plan() {
  say ""; show; say ""
  if [ -z "$YES" ]; then ask_yn " Update now? Y = yes, N = no: " || { cancelled; return 2; }; fi
  closed || return 1
  install_all
  report
}
install_all() {
  local i zd irc
  NOK=0; NFAIL=0
  for i in "${!C_MODS[@]}"; do
    case "${C_STATE[$i]}" in older|new) ;; *) continue ;; esac
    case "$(lower "${C_ZIP[$i]}")" in
      vd) zd="$Z_VD" ;;
      larp) zd="$Z_LARP" ;;
      *) zd="${Z_LARP:-$Z_VD}" ;;
    esac
    say ""
    say " ---- $(kname "${C_KIND[$i]}") ------------------------------------------------------------"
    bash "$zd/install.sh" -y --nopause "${C_ARG[$i]}"
    irc=$?
    # Installed only if the copy there is now the release's, byte for byte.
    cmp -s -- "$zd/mods/Aerosine.asi" "${C_MODS[$i]}/Aerosine.asi" || irc=1
    if [ "$irc" -eq 0 ]; then C_STATE[i]="done"; NOK=$((NOK + 1)); else C_STATE[i]="failed"; NFAIL=$((NFAIL + 1)); fi
  done
}
menu_key() {
  case "$1" in
    "VIctory / foxhound / Ocean Drive") printf 'F7' ;;
    darner) printf 'F6' ;;
    Nerr) printf 'F5' ;;
    "mods folder") printf 'F7, F6 under darner' ;;
    *) printf 'F4' ;;
  esac
}
report() {
  local i k
  say ""
  say " ==================================================================================="
  for i in "${!C_MODS[@]}"; do
    k="$(kname "${C_KIND[$i]}")"
    case "${C_STATE[$i]}" in
      done)
        if [ "${C_VER[$i]}" = "-" ]; then say " Installed $k: Aerosine $REL_VER (menu $(menu_key "${C_KIND[$i]}"))"
        else say " Updated $k: $(vshow "${C_VER[$i]}") to $REL_VER (menu $(menu_key "${C_KIND[$i]}"), unless you set your own)"; fi
        say "     \"${C_MODS[$i]}\"" ;;
      failed) say " FAILED $k: \"${C_MODS[$i]}\" (install.sh says why above; anything it replaced is in Aerosine-backup)" ;;
      same) say " Up to date: $k (\"${C_MODS[$i]}\")" ;;
      newer) say " Left alone: $k has ${C_VER[$i]}, newer than the newest release (\"${C_MODS[$i]}\")" ;;
    esac
  done
  say ""
  if [ "$NFAIL" -gt 0 ]; then
    say " Not everything was updated. Close the game and run update.sh again, or download the newest zip"
    say " from https://github.com/Aseoriy/Aerosine/releases and run its install.sh. Help: https://github.com/Aseoriy/Aerosine/issues"
    return 1
  fi
  say " Done: Aerosine $REL_VER. Start the game: a message says \"Aerosine v$REL_VER ready\"."
  return 0
}

# The update can replace this very file (the Aerosine folder's update.sh) while it runs: bash has read everything
# up to and including this line before it starts, so the rest of this run is unaffected.
main "$@"; rc=$?; rm -rf -- "${WORK:-/nonexistent}" 2>/dev/null; rmdir -- "${UTMP:-/nonexistent}" 2>/dev/null; exit $rc
