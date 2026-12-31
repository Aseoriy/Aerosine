#!/usr/bin/env bash
# Kerosene - tests for release/install.sh and release/update.sh (the Linux installer and updater in the release zips).
#
#   bash tests/installer/run-tests.sh                  (from the repo; any Linux, WSL or Git Bash with bash 4+)
#   bash tests/installer/run-tests.sh <install.sh>     (another copy, for example the one in a built zip)
#
# Everything happens in a temporary folder: fake zips (small text files with the same marker strings as the real
# Kerosene.asi and ViceHook.dll), fake Wine prefixes and fake layer folders. HOME and XDG_DATA_HOME point there,
# prefixes are only looked for there (KEROSENE_PREFIX_SEARCH) and larp, Nerr, Vodka and bandaid too
# (KEROSENE_LARP_SEARCH): running programs aren't read then, so your real game folders are never touched.
# update.sh reads a fake release list (KEROSENE_UPDATE_FEED) and never goes online.
# Results go to last-run-sh.log beside this file, the installer's output to last-run-sh-installer.log.
# The same scenarios as run-tests.cmd (Windows) where they apply, plus the Wine ones (prefixes, Z:\ paths, Proton).

set -u
HERE="$(cd -P -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
INSTALLER="${1:-$HERE/../../release/install.sh}"
[ -f "$INSTALLER" ] || { echo "install.sh not found: $INSTALLER"; exit 1; }
INSTALLER="$(cd -P -- "$(dirname -- "$INSTALLER")" && pwd)/$(basename -- "$INSTALLER")"
UPDATER="$(dirname -- "$INSTALLER")/update.sh"
[ -f "$UPDATER" ] || { echo "update.sh not found: $UPDATER"; exit 1; }
for t in python3 sha256sum cmp; do command -v "$t" > /dev/null || { echo "needs $t"; exit 1; }; done

ROOT="$(mktemp -d "${TMPDIR:-/tmp}/kerosene-installer-test.XXXXXX")"
trap 'rm -rf -- "$ROOT"' EXIT
LOG="$HERE/last-run-sh-installer.log"
RESULTS="$HERE/last-run-sh.log"
: > "$LOG" 2>/dev/null || LOG="$ROOT.installer.log"
: > "$RESULTS" 2>/dev/null || RESULTS="$ROOT.results.log"
PASS=0; FAIL=0
OUT="$ROOT.out"
echo "Testing $INSTALLER and $UPDATER" | tee -a "$RESULTS"
echo "(installer output goes to $LOG)"
echo

# ---- Checks ---------------------------------------------------------------------------------------------------------
ok() { PASS=$((PASS + 1)); echo "ok    $1" >> "$RESULTS"; }
bad() { FAIL=$((FAIL + 1)); echo "FAIL  $1" | tee -a "$RESULTS"; [ -n "${2:-}" ] && echo "      $2" | tee -a "$RESULTS"; }
rc() { if [ "$RC" = "$1" ]; then ok "$2"; else bad "$2" "exit code $RC, wanted $1"; fi; }
same() { if cmp -s -- "$1" "$2"; then ok "$3"; else bad "$3" "differ: $1 / $2"; fi; }
exists() { if [ -e "$1" ]; then ok "$2"; else bad "$2" "missing: $1"; fi; }
missing() { if [ -e "$1" ]; then bad "$2" "still there: $1"; else ok "$2"; fi; }
has() { if grep -q -F -- "$2" "$1" 2>/dev/null; then ok "$3"; else bad "$3" "no \"$2\" in $1"; fi; }
hasnt() { if grep -q -F -- "$2" "$1" 2>/dev/null; then bad "$3" "\"$2\" in $1"; else ok "$3"; fi; }
says() { if grep -q -F -- "$1" "$OUT"; then ok "$2"; else bad "$2" "output has no \"$1\""; fi; }
saysnt() { if grep -q -F -- "$1" "$OUT"; then bad "$2" "output has \"$1\""; else ok "$2"; fi; }
backup_has() { local f; for f in "$1"/Kerosene-backup/*/"$2"; do [ -e "$f" ] && { ok "$3"; return; }; done; bad "$3" "no $2 in $1/Kerosene-backup/*"; }
count_dirs() { local n=0 d; for d in $1; do [ -d "$d" ] && n=$((n + 1)); done; if [ "$n" = "$2" ]; then ok "$3"; else bad "$3" "$n, wanted $2"; fi; }
crlf() { if grep -q $'\r' "$1"; then ok "$2"; else bad "$2" "no CRLF in $1"; fi; }
nocrlf() { if grep -q $'\r' "$1"; then bad "$2" "CRLF in $1"; else ok "$2"; fi; }
one_kerosene() {
  local n=0 f
  for f in "$1"/*.asi "$1"/*.ASI; do [ -f "$f" ] && grep -a -q -F "Despawn Previous" "$f" && grep -a -q -F "[Kerosene] " "$f" && n=$((n + 1)); done
  if [ "$n" = 1 ]; then ok "$2"; else bad "$2" "$n Kerosene .asi files in $1"; fi
}

# ---- Fixtures -------------------------------------------------------------------------------------------------------
# reset: an empty test home. PFX: the folder prefixes are made in; GAMES: where layer folders go.
reset() {
  rm -rf -- "${ROOT:?}"/* "$OUT"
  mkdir -p "$ROOT/home" "$ROOT/data" "$ROOT/pfx" "$ROOT/games"
  PFX="$ROOT/pfx"; GAMES="$ROOT/games"; DATA="$ROOT/data/Kerosene"
  INPUT=""; PADS=0; RUNNING_NOW=""
}
# A Wine prefix (Proton's layout: user steamuser, dosdevices c: and z:). Sets LOCAL to its AppData/Local.
prefix() {
  local p="$PFX/$1"
  mkdir -p "$p/drive_c/users/steamuser/AppData/Local" "$p/drive_c/users/Public" "$p/dosdevices"
  ln -sfn ../drive_c "$p/dosdevices/c:"
  ln -sfn / "$p/dosdevices/z:"
  LOCAL="$p/drive_c/users/steamuser/AppData/Local"
}
# A zip's files: $1 folder, $2 version, $3 larp for the larp zip.
zip_files() {
  local z="$1" v="$2"
  mkdir -p "$z/mods/Kerosene/updater" "$z/licenses"
  printf 'MZ fake Kerosene [Kerosene] Despawn Previous\0KEROSENE-VERSION:%s:\0v%s\0' "$v" "$v" > "$z/mods/Kerosene.asi"
  printf 'MZ fake ViceHook: no .asi plugins in the ViceHook folder %s\0' "$v" > "$z/mods/ViceHook.dll"
  printf 'banner %s' "$v" > "$z/mods/Kerosene/banner.png"
  printf 'strings %s' "$v" > "$z/mods/Kerosene/en-US.ini"
  sed "s/{VERSION}/$v/g" "$INSTALLER" > "$z/install.sh"
  sed "s/{VERSION}/$v/g" "$UPDATER" > "$z/update.sh"
  cp "$z/update.sh" "$z/mods/Kerosene/update.sh"
  cp "$z/install.sh" "$z/mods/Kerosene/updater/install.sh"
  if [ "${3:-}" = "larp" ]; then
    mkdir -p "$z/bin" "$z/sdl3"
    printf 'MZ fake ViceHook loader %s' "$v" > "$z/bin/xinput1_4.dll"
    printf 'MZ fake SDL3 %s' "$v" > "$z/sdl3/SDL3.dll"
  fi
}
zip_vd() { zip_files "$1" "${2:-0.12.1-alpha}"; }
zip_larp() { zip_files "$1" "${2:-0.12.1-alpha}" larp; }
old_kerosene() { mkdir -p "$(dirname -- "$1")"; printf 'MZ old [Kerosene] Despawn Previous\0v0.11.0-alpha\0' > "$1"; }
larp_dir() { mkdir -p "$1/bin" "$1/mods"; printf 'MZ larp' > "$1/bin/larp.exe"; printf '@echo off' > "$1/series-x.cmd"; }

# run <zip folder> <args...>: install.sh from that folder, with the test's environment. RC: its exit code.
env_run() {
  env -u WINEPREFIX -u STEAM_COMPAT_DATA_PATH HOME="$ROOT/home" XDG_DATA_HOME="$ROOT/data" \
    KEROSENE_PREFIX_SEARCH="$PFX" KEROSENE_LARP_SEARCH="$GAMES" KEROSENE_TEST_OTHER_PADS="$PADS" \
    KEROSENE_TEST_RUNNING="$RUNNING_NOW" KEROSENE_UPDATE_FEED="${FEED:-}" "$@"
}
run() {
  local z="$1"; shift
  { echo; echo "===== install.sh $*  (in $z)"; } >> "$LOG"
  (cd "$z" && printf '%b' "$INPUT" | env_run bash ./install.sh "$@") > "$OUT" 2>&1
  RC=$?
  cat "$OUT" >> "$LOG"
}
run_file() {
  local f="$1"; shift
  { echo; echo "===== $f $*"; } >> "$LOG"
  (cd "$ROOT" && printf '%b' "$INPUT" | env_run bash "$f" "$@") > "$OUT" 2>&1
  RC=$?
  cat "$OUT" >> "$LOG"
}

# =============================== VIctory / darner zip ===============================
Z="$ROOT/zips/vd"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"
run "$Z" -y
rc 0 "V1 fresh VIctory in a Proton prefix: succeeds"
same "$Z/mods/Kerosene.asi" "$LOCAL/victory/mods/Kerosene.asi" "V1 Kerosene.asi installed"
same "$Z/mods/ViceHook.dll" "$LOCAL/victory/mods/ViceHook.dll" "V1 ViceHook.dll installed"
same "$Z/mods/Kerosene/banner.png" "$LOCAL/victory/mods/Kerosene/banner.png" "V1 data folder installed"
same "$Z/mods/Kerosene/update.sh" "$LOCAL/victory/mods/Kerosene/update.sh" "V1 update.sh in the Kerosene folder"
missing "$LOCAL/darner" "V1 darner folder not made"
missing "$LOCAL/victory/Kerosene-backup" "V1 no backup when there was nothing to replace"
has "$LOCAL/victory/mods/Kerosene/version.txt" "0.12.1-alpha" "V1 version.txt written"
has "$DATA/installs.txt" "VIctory / foxhound / Ocean Drive|vd|$LOCAL/victory|$LOCAL/victory/mods" "V1 remembered in installs.txt"
says "open the menu with F7" "V1 says the menu key"

reset; zip_vd "$Z"; prefix p1; M="$LOCAL/victory/mods"
mkdir -p "$M/Kerosene" "$M/mods/Kerosene"
old_kerosene "$M/Kerosene.asi"; old_kerosene "$M/Kerosene - Copy.asi"; old_kerosene "$M/kerosene.asi"; old_kerosene "$M/mods/Kerosene.asi"
printf '[ViceVI] old Vice VI Despawn Previous' > "$M/ViceVI.asi"
printf 'some other mod, also has a Despawn Previous row' > "$M/OtherMod.asi"
printf 'no .asi plugins in the ViceHook folder OLD' > "$M/ViceHook.dll"
printf 'no .asi plugins in the ViceHook folder OLD COPY' > "$M/ViceHook (1).dll"
printf 'an unrelated dll' > "$M/Other.dll"
printf 'user=1' > "$M/Kerosene/settings.ini"
printf 'old banner' > "$M/Kerosene/banner.png"
run "$Z" victory -y
rc 0 "V2 update with second copies: succeeds"
same "$Z/mods/Kerosene.asi" "$M/Kerosene.asi" "V2 Kerosene.asi replaced"
same "$Z/mods/ViceHook.dll" "$M/ViceHook.dll" "V2 ViceHook.dll replaced"
same "$Z/mods/Kerosene/banner.png" "$M/Kerosene/banner.png" "V2 data file replaced"
missing "$M/Kerosene - Copy.asi" "V2 renamed Kerosene copy moved out"
missing "$M/kerosene.asi" "V2 lower-case kerosene.asi (a second file on Linux) moved out"
missing "$M/ViceVI.asi" "V2 Vice VI copy moved out"
missing "$M/ViceHook (1).dll" "V2 ViceHook copy moved out"
missing "$M/mods" "V2 mods/mods moved out"
exists "$M/OtherMod.asi" "V2 another mod's .asi kept"
exists "$M/Other.dll" "V2 an unrelated .dll kept"
has "$M/Kerosene/settings.ini" "user=1" "V2 settings kept"
backup_has "$LOCAL/victory" "Kerosene.asi" "V2 old Kerosene.asi saved"
backup_has "$LOCAL/victory" "Kerosene - Copy.asi" "V2 the copy saved"
backup_has "$LOCAL/victory" "ViceVI.asi" "V2 ViceVI.asi saved"
backup_has "$LOCAL/victory" "ViceHook (1).dll" "V2 the ViceHook copy saved"
backup_has "$LOCAL/victory" "Kerosene/settings.ini" "V2 old data folder saved"
one_kerosene "$M" "V2 exactly one Kerosene .asi left"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory" "$LOCAL/darner"
run "$Z" -y
rc 0 "V3 both found, -y: succeeds"
exists "$LOCAL/victory/mods/Kerosene.asi" "V3 VIctory installed"
exists "$LOCAL/darner/mods/Kerosene.asi" "V3 darner installed"

reset; zip_vd "$Z"; prefix p1
run "$Z" -y
rc 1 "V4 nothing found, -y: stops"
missing "$LOCAL/victory" "V4 no VIctory folder made"
missing "$LOCAL/darner" "V4 no darner folder made"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory" "$LOCAL/darner"
run "$Z" darner -y
rc 0 "V5 darner only: succeeds"
exists "$LOCAL/darner/mods/Kerosene.asi" "V5 darner installed"
missing "$LOCAL/victory/mods" "V5 VIctory left alone"
says "F6" "V5 darner's key is F6"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"
run "$Z" larp -y
rc 1 "V6 unknown option: stops"
missing "$LOCAL/victory/mods" "V6 nothing installed"

reset; mkdir -p "$ROOT/zips/empty"; cp "$INSTALLER" "$ROOT/zips/empty/install.sh"
run "$ROOT/zips/empty" -y
rc 1 "V7 run without the zip's files: stops"
says "Extract the whole zip" "V7 says to extract the zip"

reset; zip_vd "$Z"; prefix p1; B="$LOCAL/victory/Kerosene-backup"
mkdir -p "$B/2020-01-01_000001" "$B/2020-01-02_000001" "$B/2020-01-03_000001" "$B/2020-01-04_000001" "$B/2020-01-05_000001" "$B/keep-me"
mkdir -p "$LOCAL/victory/mods/Kerosene"; printf 'user=1' > "$LOCAL/victory/mods/Kerosene/settings.ini"
run "$Z" victory -y
rc 0 "V8 with old backups: succeeds"
count_dirs "$B/20??-??-??_*" 3 "V8 only the newest 3 dated backups kept"
exists "$B/keep-me" "V8 a backup folder it didn't name is kept"
missing "$B/2020-01-01_000001" "V8 the oldest went"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/darner"
run "$Z" darner -y
D="$LOCAL/darner/darner-settings.txt"
rc 0 "V9 darner without settings: succeeds"
has "$D" "DARNER_MODS=1" "V9 darner-settings.txt made with DARNER_MODS=1"
has "$D" "DARNER_MENU_SETTINGS_VERSION=3" "V9 with the settings version"
crlf "$D" "V9 Windows line endings (darner's own)"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/darner"; D="$LOCAL/darner/darner-settings.txt"
printf 'DARNER_MENU_SETTINGS_VERSION=3\nSOME_KEY=abc\n darner_mods = 0\nDARNER_NO_MODS=1\nLAST=1\n\n' > "$D"
run "$Z" darner -y
rc 0 "V10 darner with mods turned off: succeeds"
has "$D" "DARNER_MODS=1" "V10 DARNER_MODS=1 added"
hasnt "$D" "darner_mods = 0" "V10 the old DARNER_MODS line gone"
hasnt "$D" "DARNER_NO_MODS" "V10 DARNER_NO_MODS gone"
has "$D" "SOME_KEY=abc" "V10 other settings kept"
has "$D" "LAST=1" "V10 the last setting kept"
nocrlf "$D" "V10 its LF line endings kept"
backup_has "$LOCAL/darner" "darner-settings.txt" "V10 old settings saved"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/darner"; D="$LOCAL/darner/darner-settings.txt"
printf 'A=1\r\nDARNER_MODS=1\r\n' > "$D"; cp "$D" "$ROOT/before.txt"
run "$Z" darner -y
rc 0 "V11 darner already on: succeeds"
same "$ROOT/before.txt" "$D" "V11 darner-settings.txt unchanged"
says "darner's mods folder is on" "V11 says it's on"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/darner" "$PFX/p1/drive_c/Games/dhome"
printf 'DARNER_HOME=C:\\Games\\dhome\r\n' > "$LOCAL/darner/folders.txt"
run "$Z" darner -y
rc 0 "V12 darner home moved (folders.txt, a C:\\ path): succeeds"
exists "$PFX/p1/drive_c/Games/dhome/mods/Kerosene.asi" "V12 installed into the DARNER FOLDER, read through the prefix"
missing "$LOCAL/darner/mods/Kerosene.asi" "V12 not into the default home"
has "$PFX/p1/drive_c/Games/dhome/darner-settings.txt" "DARNER_MODS=1" "V12 its darner-settings.txt turned on"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"; prefix p2; mkdir -p "$LOCAL/darner"
run "$Z" "$PFX/p2" -y
rc 0 "V13 a Wine prefix named: succeeds"
exists "$LOCAL/darner/mods/Kerosene.asi" "V13 installed into that prefix's darner"
missing "$PFX/p1/drive_c/users/steamuser/AppData/Local/victory/mods" "V13 the other prefix left alone"

reset; zip_vd "$Z"; mkdir -p "$ROOT/own/mods"
run "$Z" "$ROOT/own/mods" -y
rc 0 "V14 a mods folder named: succeeds"
exists "$ROOT/own/mods/Kerosene.asi" "V14 installed there"
has "$DATA/installs.txt" "mods folder|vd|$ROOT/own/mods|$ROOT/own/mods" "V14 remembered"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$PFX/p1/drive_c/Games/VIctory"; printf 'MZ' > "$PFX/p1/drive_c/Games/VIctory/VIctory.exe"
run "$Z" "$PFX/p1/drive_c/Games/VIctory/VIctory.exe" -y
rc 0 "V15 VIctory's .exe named (inside its prefix): succeeds"
exists "$LOCAL/victory/mods/Kerosene.asi" "V15 installed into that prefix's VIctory home"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"; L1="$LOCAL"; prefix p2; mkdir -p "$LOCAL/victory"
run "$Z" victory -y
rc 0 "V16 VIctory in two prefixes, victory -y: succeeds"
exists "$L1/victory/mods/Kerosene.asi" "V16 first prefix installed"
exists "$LOCAL/victory/mods/Kerosene.asi" "V16 second prefix installed"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"; INPUT='1\ny\n'
run "$Z"
rc 0 "V17 interactive, [1] then Y: succeeds"
exists "$LOCAL/victory/mods/Kerosene.asi" "V17 installed"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"; INPUT='1\nq\n'
run "$Z"
rc 0 "V18 interactive, Q: exits cleanly"
missing "$LOCAL/victory/mods" "V18 nothing changed"
says "Cancelled" "V18 says cancelled"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/darner"; INPUT="2\n'$LOCAL/darner/mods/'\n"
run "$Z"
rc 0 "V19 [2], a quoted darner mods folder pasted: succeeds"
exists "$LOCAL/darner/mods/Kerosene.asi" "V19 installed"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"; INPUT="2\nZ:${LOCAL//\//\\\\}\\\\victory\n"
run "$Z"
rc 0 "V20 [2], a Z:\\ path pasted (copied from a Wine program): succeeds"
exists "$LOCAL/victory/mods/Kerosene.asi" "V20 installed"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"; RUNNING_NOW="VIctory.exe"
run "$Z" -y
rc 1 "V21 VIctory running, -y: stops"
missing "$LOCAL/victory/mods" "V21 nothing changed"

reset; zip_vd "$Z"; larp_dir "$GAMES/larp"
run "$Z" "$GAMES/larp" -y
rc 1 "V22 larp's folder given to the VIctory/darner zip: stops"
says "larp.zip" "V22 names the other zip"
missing "$GAMES/larp/mods/Kerosene.asi" "V22 nothing installed"

reset; zip_vd "$Z"; prefix p1; M="$LOCAL/victory/mods"; mkdir -p "$M/kerosene"; printf 'k=1' > "$M/kerosene/bookmarks.ini"
run "$Z" victory -y
rc 0 "V23 a lower-case kerosene folder: succeeds"
exists "$M/Kerosene/bookmarks.ini" "V23 it became Kerosene, with your files"
missing "$M/kerosene" "V23 no second folder left"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"
run "$Z" victory -y; run "$Z" victory -y
rc 0 "V24 the same version twice: succeeds"
missing "$LOCAL/victory/Kerosene-backup" "V24 nothing saved when nothing differs"
says "Installed: Kerosene.asi" "V24 still checked"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory/mods"; cp -r "$Z" "$LOCAL/victory/mods/Kerosene-0.12.1-alpha-victory-darner"
run "$LOCAL/victory/mods/Kerosene-0.12.1-alpha-victory-darner" victory -y
rc 0 "V25 run from a zip extracted into the mods folder: succeeds"
exists "$LOCAL/victory/mods/Kerosene.asi" "V25 installed"
says "you can delete" "V25 says the extracted zip can go"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory"
run "$Z/mods/Kerosene/updater"
rc 1 "V26 the Kerosene folder's updater copy: refuses to install"
missing "$LOCAL/victory/mods" "V26 nothing installed"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/larp/mods"
run "$Z" minixs -y
rc 0 "V27 minixs with the VIctory/darner zip: succeeds"
exists "$LOCAL/larp/mods/Kerosene.asi" "V27 installed into AppData/Local/larp/mods"
has "$DATA/installs.txt" "MiniXS|any|" "V27 remembered as MiniXS"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/larp/mods"; prefix p2; mkdir -p "$LOCAL/larp/mods"
run "$Z" minixs -y
rc 1 "V28 MiniXS in two prefixes, not named: stops"
says "more than one Wine prefix" "V28 says why"

reset; zip_vd "$Z"; prefix p1; mkdir -p "$LOCAL/victory/mods"; chmod 555 "$LOCAL/victory/mods"
if [ -w "$LOCAL/victory/mods" ]; then ok "V29 (skipped: running as root)"; else
run "$Z" victory -y
rc 1 "V29 a mods folder that can't be written: stops"
fi
chmod 755 "$LOCAL/victory/mods"

# =============================== larp zip ===============================
Z="$ROOT/zips/larp"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"
run "$Z" -y
rc 0 "L1 fresh larp: succeeds"
same "$Z/mods/Kerosene.asi" "$R/mods/Kerosene.asi" "L1 Kerosene.asi installed"
same "$Z/bin/xinput1_4.dll" "$R/bin/xinput1_4.dll" "L1 loader installed"
same "$Z/sdl3/SDL3.dll" "$R/bin/SDL3.dll" "L1 SDL3.dll for plain larp"
has "$DATA/installs.txt" "larp|larp|$R|$R/mods" "L1 remembered"
has "$DATA/installer-larp-folder.txt" "$R" "L1 folder remembered for next time"
says "F4" "L1 says F4"
says "xinput1_4=n,b" "L1 the Proton DLL override tip"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; prefix p1; mkdir -p "$LOCAL/victory"; rm "$Z/bin/xinput1_4.dll"
run "$Z" -y
rc 1 "L20 larp zip without its loader (#408): stops"
says "a file is missing from it" "L20 says a file is missing"
missing "$LOCAL/victory/mods/Kerosene.asi" "L20 nothing put into VIctory's folder"
missing "$R/mods/Kerosene.asi" "L20 nothing put into larp's folder"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; printf 'another mod' > "$R/bin/xinput1_4.dll"
run "$Z" -y
rc 0 "L2 another mod's xinput1_4.dll, -y: succeeds"
same "$Z/bin/xinput1_4.dll" "$R/bin/xinput1_4.dll" "L2 replaced"
backup_has "$R" "xinput1_4.dll" "L2 the old one saved"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; printf 'another mod' > "$R/bin/xinput1_4.dll"; INPUT='1\ny\nn\n'
run "$Z"
rc 0 "L3 another mod's xinput1_4.dll, answered N: exits cleanly"
has "$R/bin/xinput1_4.dll" "another mod" "L3 left alone"
missing "$R/mods/Kerosene.asi" "L3 nothing installed"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; printf 'old loader' > "$R/bin/xinput1_4.dll"; printf 'no .asi plugins in the ViceHook folder' > "$R/mods/ViceHook.dll"; INPUT='1\ny\n'
run "$Z"
rc 0 "L4 an older ViceHook loader: replaced without asking"
same "$Z/bin/xinput1_4.dll" "$R/bin/xinput1_4.dll" "L4 replaced"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; old_kerosene "$R/bin/Kerosene.asi"; printf 'x' > "$R/ViceHook.dll"
run "$Z" -y
rc 0 "L5 Kerosene in the wrong folders: succeeds"
missing "$R/bin/Kerosene.asi" "L5 bin/Kerosene.asi moved out"
missing "$R/ViceHook.dll" "L5 ViceHook.dll in larp's folder moved out"

reset; zip_larp "$Z"; N="$GAMES/Nerr-Linux-x64"; larp_dir "$N/runtime"; printf 'MZ' > "$N/Nerr Launcher.exe"; printf 'load_mods = on\n' > "$N/runtime/options.ini"
run "$Z" -y
rc 0 "L6 Nerr: succeeds"
exists "$N/runtime/mods/Kerosene.asi" "L6 installed into runtime/mods"
exists "$N/runtime/bin/xinput1_4.dll" "L6 loader in runtime/bin"
has "$DATA/installs.txt" "Nerr|larp|$N/runtime" "L6 remembered as Nerr"
says "F5" "L6 says F5"
says "Load local DLL and ASI mods" "L6 warns about Nerr's own mod loading"

reset; zip_larp "$Z"; V="$GAMES/vodka"; mkdir -p "$V"; printf 'MZ' > "$V/vodka.exe"; printf 'MZ' > "$V/vodka-launcher.exe"
run "$Z" -y
rc 0 "L7 Vodka: succeeds"
exists "$V/mods/Kerosene.asi" "L7 installed into Vodka's mods"
same "$Z/bin/xinput1_4.dll" "$V/xinput1_4.dll" "L7 loader beside vodka.exe"
missing "$V/bin" "L7 no bin folder made"
has "$DATA/installs.txt" "Vodka|larp|$V" "L7 remembered as Vodka"
has "$DATA/installer-vodka-folder.txt" "$V" "L7 Vodka folder remembered"

# Vodka's forks (0.15.5): their own program names, and Vodka Continued unpacked over a Vodka folder.
for f in "Vodka Continued|vodka-continued" "Tequila|tequila"; do
  n="${f%%|*}"; x="${f##*|}"
  reset; zip_larp "$Z"; V="$GAMES/$x"; mkdir -p "$V"; printf 'MZ' > "$V/$x.exe"; printf 'MZ' > "$V/$x-launcher.exe"
  [ "$x" = "vodka-continued" ] && printf 'MZ' > "$V/vodka.exe"
  run "$Z" -y
  rc 0 "L7b $n: found by itself, succeeds"
  same "$Z/mods/Kerosene.asi" "$V/mods/Kerosene.asi" "L7b $n: installed into its mods"
  same "$Z/bin/xinput1_4.dll" "$V/xinput1_4.dll" "L7b $n: loader beside $x.exe"
  says "beside $x.exe" "L7b $n: names its program"
  missing "$V/bin" "L7b $n: no bin folder made"
  has "$DATA/installs.txt" "$n|larp|$V" "L7b $n: remembered by name"
  has "$DATA/installer-$x-folder.txt" "$V" "L7b $n: its folder remembered"
  run "$Z" --list
  says "KEROSENE-INSTALL|$n|larp|$V|$V/mods|" "L7b $n: listed once it's in"
  run "$Z" --which "$V/$x.exe"
  says "KEROSENE-INSTALL|$n|larp|$V|$V/mods|" "L7b $n: its program names it"
  run "$Z" --which "$V/$x-launcher.exe"
  says "KEROSENE-INSTALL|$n|larp|$V|$V/mods|" "L7b $n: its launcher names it too"
done

# Tequila's native version has a tequila.exe of its own in native; the mods are the ones above it (0.15.5).
for a in "/native/tequila.exe" "/native"; do
  reset; zip_larp "$Z"; V="$GAMES/teq"; mkdir -p "$V/native"; printf 'MZ' > "$V/tequila.exe"; printf 'MZ' > "$V/native/tequila.exe"
  run "$Z" "$V$a" -y
  rc 0 "L7c Tequila $a: succeeds"
  same "$Z/mods/Kerosene.asi" "$V/mods/Kerosene.asi" "L7c Tequila $a: installed beside the main program"
  same "$Z/bin/xinput1_4.dll" "$V/xinput1_4.dll" "L7c Tequila $a: its loader too"
  missing "$V/native/mods" "L7c Tequila $a: nothing in native"
done
reset; zip_larp "$Z"; V="$GAMES/teq"; mkdir -p "$V/native/mods/Kerosene"; printf 'MZ' > "$V/tequila.exe"; printf 'MZ' > "$V/native/tequila.exe"
printf 'old' > "$V/native/mods/Kerosene.asi"; printf 'old' > "$V/native/mods/ViceHook.dll"; printf 'x' > "$V/native/mods/ViceHookLoader.log"; printf 'old' > "$V/native/xinput1_4.dll"; printf 'mine' > "$V/native/mods/Kerosene/settings.ini"
run "$Z" "$V" -y
rc 0 "L7d Tequila with Kerosene in native: succeeds"
has "$V/mods/Kerosene/settings.ini" "mine" "L7d its settings come along"
missing "$V/native/mods/Kerosene.asi" "L7d the copy in native is out"
missing "$V/native/xinput1_4.dll" "L7d and its loader"

reset; zip_larp "$Z"; V="$GAMES/vodka-old"; mkdir -p "$V"; printf 'MZ' > "$V/larp.exe"; printf 'MZ' > "$V/vodka-launcher.exe"
run "$Z" "$V" -y
rc 0 "L8 an older Vodka (larp.exe beside vodka-launcher.exe): succeeds"
exists "$V/xinput1_4.dll" "L8 loader beside it"

reset; zip_larp "$Z"; B="$GAMES/bandaid"; mkdir -p "$B/target/release"; printf 'MZ' > "$B/target/release/bandaid.exe"
run "$Z" -y
rc 0 "L9 bandaid: succeeds"
exists "$B/target/release/mods/Kerosene.asi" "L9 installed into target/release/mods"
exists "$B/target/release/xinput1_4.dll" "L9 loader beside bandaid.exe"
has "$DATA/installs.txt" "bandaid|larp|$B/target/release" "L9 remembered as bandaid"

reset; zip_larp "$Z"; B="$GAMES/larp-src"; mkdir -p "$B/target/release"; : > "$B/.larp-root"; printf 'MZ' > "$B/target/release/larp.exe"
run "$Z" "$B" -y
rc 0 "L10 larp built from source: succeeds"
exists "$B/target/release/mods/Kerosene.asi" "L10 installed into target/release/mods"
has "$DATA/installs.txt" "larp (built from source)|larp|" "L10 remembered as built from source"

reset; zip_larp "$Z"; prefix p1; mkdir -p "$LOCAL/larp/mods"
run "$Z" -y
rc 0 "L11 MiniXS found in a prefix: succeeds"
exists "$LOCAL/larp/mods/Kerosene.asi" "L11 installed into AppData/Local/larp/mods"
missing "$LOCAL/larp/bin" "L11 no loader for MiniXS"

reset; zip_larp "$Z"; larp_dir "$GAMES/a/larp"; larp_dir "$GAMES/b/larp"
run "$Z" -y
rc 1 "L12 two larp folders, -y: stops"
missing "$GAMES/a/larp/mods/Kerosene.asi" "L12 nothing installed"
says "Name the folder" "L12 says how to name one"

reset; zip_larp "$Z"; larp_dir "$GAMES/a/larp"; larp_dir "$GAMES/b/larp"; INPUT='1\n2\n'
run "$Z"
rc 0 "L13 two larp folders, picked [2]: succeeds"
exists "$GAMES/b/larp/mods/Kerosene.asi" "L13 the one picked installed"
missing "$GAMES/a/larp/mods/Kerosene.asi" "L13 the other left alone"

reset; zip_larp "$Z"; larp_dir "$GAMES/a/larp"; larp_dir "$GAMES/b/larp"; INPUT='1\na\n'
run "$Z"
rc 0 "L14 two larp folders, [A]: succeeds"
exists "$GAMES/a/larp/mods/Kerosene.asi" "L14 first installed"
exists "$GAMES/b/larp/mods/Kerosene.asi" "L14 second installed"

# SDL 3 (install.bat's rule): a layer that reads PlayStation pads itself gets SDL3.dll only for another kind of pad.
reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; printf 'MZ PlayStation pad connected' > "$R/bin/larp.exe"
run "$Z" -y
rc 0 "S1 a layer with its own pad reader, no other pads: succeeds"
missing "$R/bin/SDL3.dll" "S1 SDL3.dll not installed"
says "Not installed: bin/SDL3.dll" "S1 says why"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; printf 'MZ PlayStation pad connected' > "$R/bin/larp.exe"; PADS=1
run "$Z" -y
rc 0 "S2 own pad reader, an 8BitDo connected: succeeds"
same "$Z/sdl3/SDL3.dll" "$R/bin/SDL3.dll" "S2 SDL3.dll installed"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; printf 'MZ PlayStation pad connected' > "$R/bin/larp.exe"; cp "$Z/sdl3/SDL3.dll" "$R/bin/SDL3.dll"
run "$Z" -y
rc 0 "S3 own pad reader, Kerosene's earlier SDL3.dll: succeeds"
missing "$R/bin/SDL3.dll" "S3 taken out"
backup_has "$R" "SDL3.dll" "S3 saved in the backup"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; printf 'the layer own SDL' > "$R/bin/SDL3.dll"
run "$Z" -y
has "$R/bin/SDL3.dll" "the layer own SDL" "S4 the layer's own SDL3.dll kept"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; printf 'MZ PlayStation pad connected' > "$R/bin/larp.exe"; cp "$Z/sdl3/SDL3.dll" "$R/bin/SDL3.dll"; : > "$R/bin/SDL3.keep"
run "$Z" -y
exists "$R/bin/SDL3.dll" "S5 SDL3.keep: left alone"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; mkdir -p "$R/Kerosene-zip"; cp -r "$Z/." "$R/Kerosene-zip/"; GAMES="$ROOT/nowhere"; mkdir -p "$GAMES"
run "$R/Kerosene-zip" -y
rc 0 "L15 the zip extracted inside larp's folder: succeeds"
exists "$R/mods/Kerosene.asi" "L15 installed into that larp"
says "This zip was extracted into" "L15 says where"

reset; zip_larp "$Z"; mkdir -p "$ROOT/dar"; printf 'MZ' > "$ROOT/dar/darner.exe"; INPUT="2\n$ROOT/dar\n"
run "$Z"
rc 1 "L16 darner's folder given to the larp zip: stops"
says "victory-darner.zip" "L16 names the other zip"

reset; zip_larp "$Z"; R="$ROOT/elsewhere/larp"; larp_dir "$R"; mkdir -p "$DATA"; printf '%s\n' "$R" > "$DATA/installer-larp-folder.txt"
run "$Z" -y
rc 0 "L17 larp remembered from last time: succeeds"
exists "$R/mods/Kerosene.asi" "L17 installed there"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"; RUNNING_NOW="larp.exe"
run "$Z" -y
rc 1 "L18 larp running, -y: stops"
missing "$R/mods/Kerosene.asi" "L18 nothing changed"

reset; zip_larp "$Z"; R="$GAMES/larp"; larp_dir "$R"
run "$Z" "$R/bin/larp.exe" -y
rc 0 "L19 larp.exe itself named: succeeds"
exists "$R/mods/Kerosene.asi" "L19 installed"

# larp-more-better loads mods itself: no loader. 0.9 has larp.exe beside larp-launcher.exe, made by its Native Setup.
lmb9_dir() { mkdir -p "$1/bin/fsr"; for f in larp-launcher.exe larp_runtime.dll release-manifest.json bin/fsr/a.dll; do printf 'x' > "$1/$f"; done; }
reset; zip_larp "$Z"; R="$GAMES/LarpMoreBetter-0.9.1"; lmb9_dir "$R"
run "$Z" -y
rc 0 "M1 larp-more-better 0.9 found before its setup: succeeds"
same "$Z/mods/Kerosene.asi" "$R/mods/Kerosene.asi" "M1 Kerosene.asi in mods"
missing "$R/bin/xinput1_4.dll" "M1 no loader in bin"
missing "$R/xinput1_4.dll" "M1 no loader beside larp.exe"
has "$DATA/installs.txt" "larp-more-better|larp|$R|$R/mods" "M1 noted as larp-more-better"
printf 'MZ' > "$R/larp.exe"; cp "$Z/bin/xinput1_4.dll" "$R/xinput1_4.dll"; printf 'V\0i\0c\0e\0H\0o\0o\0k\0' > "$R/bin/xinput1_4.dll"; printf 'older' > "$R/bin/ViceHook.dll"; printf 'mine' > "$R/mods/Kerosene/settings.ini"
run "$Z" "$R/larp-launcher.exe" -y
rc 0 "M2 its launcher named, with older loaders: succeeds"
missing "$R/xinput1_4.dll" "M2 the loader beside larp.exe is out"
missing "$R/bin/xinput1_4.dll" "M2 the one in bin too"
missing "$R/bin/ViceHook.dll" "M2 and the older ViceHook"
backup_has "$R" "ViceHook.dll" "M2 they're saved"
has "$R/mods/Kerosene/settings.ini" "mine" "M2 settings stay"
run "$Z" --which "$R"
says "KEROSENE-INSTALL|larp-more-better|larp|$R|$R/mods|" "M3 --which knows it"
printf 'another mod' > "$R/xinput1_4.dll"; printf 'MZ' > "$R/bin/larp.exe"
run "$Z" "$R/bin" -y
rc 0 "M4 larp.exe copied into bin: succeeds"
has "$R/xinput1_4.dll" "another mod" "M4 another mod's file stays"
says "another mod's xinput1_4.dll" "M4 and is named"
missing "$R/bin/xinput1_4.dll" "M4 no loader in bin"

reset; zip_larp "$Z"; R="$GAMES/lmb"; larp_dir "$R"; printf 'LarpMoreBetter 0.8.1 for Windows x64\r\n' > "$R/bin/BUILD.txt"; cp "$Z/bin/xinput1_4.dll" "$R/bin/xinput1_4.dll"
run "$Z" -y
rc 0 "M5 larp-more-better 0.8.1: succeeds"
same "$Z/mods/Kerosene.asi" "$R/mods/Kerosene.asi" "M5 Kerosene.asi in mods"
missing "$R/bin/xinput1_4.dll" "M5 the loader is out"

# =============================== --list and --which (for update.sh) ===============================
Z="$ROOT/zips/vd"
reset; zip_vd "$Z"; zip_larp "$ROOT/zips/larp"; prefix p1; mkdir -p "$LOCAL/victory" "$LOCAL/darner/mods"; R="$GAMES/larp"; larp_dir "$R"
run "$Z" victory -y; run "$ROOT/zips/larp" "$R" -y
run "$Z" --list
rc 0 "T1 --list: succeeds"
says "KEROSENE-INSTALL|VIctory / foxhound / Ocean Drive|vd|$LOCAL/victory|$LOCAL/victory/mods|0.12.1-alpha" "T1 VIctory listed with its version"
says "KEROSENE-INSTALL|larp|larp|$R|$R/mods|0.12.1-alpha" "T1 larp listed"
saysnt "$LOCAL/darner/mods|" "T1 a mods folder without Kerosene isn't listed"
run "$Z" --which darner
says "KEROSENE-INSTALL|darner|vd|$LOCAL/darner|$LOCAL/darner/mods|-" "T2 --which darner: not installed yet, version -"
old_kerosene "$LOCAL/darner/mods/Kerosene.asi"
run "$Z" --which "$LOCAL/darner/mods"
says "$LOCAL/darner/mods|0.11.0-alpha" "T3 --which reads an old version (no marker)"
run "$Z" --which "$ROOT/nothing-here"
rc 1 "T4 --which on a folder that isn't one: fails"

# =============================== update.sh ===============================
# A fake release 0.12.2 (both zips and the SHA-256 list) in a feed folder, as GitHub would list it.
make_release() {
  local v="$1" f="$ROOT/feed"
  rm -rf "$f"; mkdir -p "$f/src-vd" "$f/src-larp"
  zip_vd "$f/src-vd" "${2:-$v}"; zip_larp "$f/src-larp" "${2:-$v}"
  (cd "$f/src-vd" && python3 -c 'import sys,zipfile,os
z=zipfile.ZipFile(sys.argv[1],"w")
for r,d,fs in os.walk("."):
  for n in fs: z.write(os.path.join(r,n))' "$f/Kerosene-$v-victory-darner.zip")
  (cd "$f/src-larp" && python3 -c 'import sys,zipfile,os
z=zipfile.ZipFile(sys.argv[1],"w")
for r,d,fs in os.walk("."):
  for n in fs: z.write(os.path.join(r,n))' "$f/Kerosene-$v-larp.zip")
  (cd "$f" && sha256sum "Kerosene-$v-victory-darner.zip" "Kerosene-$v-larp.zip" > "Kerosene-$v-SHA256SUMS.txt")
  python3 - "$f" "$v" <<'PY'
import json, os, sys
f, v = sys.argv[1], sys.argv[2]
def a(n): p = os.path.join(f, n); return {"name": n, "size": os.path.getsize(p), "browser_download_url": p}
rel = [{"tag_name": "v" + v, "draft": False, "assets": [a("Kerosene-%s-victory-darner.zip" % v), a("Kerosene-%s-larp.zip" % v), a("Kerosene-%s-SHA256SUMS.txt" % v)]},
       {"tag_name": "v0.13.0", "draft": True, "assets": []},
       {"tag_name": "v0.12.9", "draft": False, "assets": []}]
json.dump(rel, open(os.path.join(f, "github.json"), "w"))
PY
  FEED="$f"
}
setup_installed() {
  reset; zip_vd "$ROOT/zips/vd"; zip_larp "$ROOT/zips/larp"; prefix p1; mkdir -p "$LOCAL/victory"; R="$GAMES/larp"; larp_dir "$R"
  FEED=""
  run "$ROOT/zips/vd" victory -y; run "$ROOT/zips/larp" "$R" -y
  printf 'user=1' > "$LOCAL/victory/mods/Kerosene/settings.ini"
}

setup_installed; make_release 0.12.2
run_file "$LOCAL/victory/mods/Kerosene/update.sh" --check
rc 0 "U1 --check: succeeds"
says "Newest release: Kerosene 0.12.2" "U1 finds the newest release (drafts and releases without zips skipped)"
says "0.12.1-alpha: update to 0.12.2" "U1 shows the older copies"
has "$LOCAL/victory/mods/Kerosene/version.txt" "0.12.1-alpha" "U1 nothing changed"

setup_installed; make_release 0.12.2
run_file "$LOCAL/victory/mods/Kerosene/update.sh" -y
rc 0 "U2 update both copies from the installed update.sh: succeeds"
same "$FEED/src-vd/mods/Kerosene.asi" "$LOCAL/victory/mods/Kerosene.asi" "U2 VIctory updated"
same "$FEED/src-larp/mods/Kerosene.asi" "$R/mods/Kerosene.asi" "U2 larp updated"
same "$FEED/src-larp/bin/xinput1_4.dll" "$R/bin/xinput1_4.dll" "U2 larp's loader updated"
has "$LOCAL/victory/mods/Kerosene/settings.ini" "user=1" "U2 settings kept"
same "$FEED/src-vd/mods/Kerosene/update.sh" "$LOCAL/victory/mods/Kerosene/update.sh" "U2 update.sh replaced itself safely"
says "Done: Kerosene 0.12.2" "U2 says done"
missing "$ROOT/data/Kerosene/update" "U2 downloads cleaned up"

setup_installed; make_release 0.12.1-alpha
run_file "$UPDATER" -y
rc 0 "U3 already the newest: succeeds"
says "Everything is up to date" "U3 says so"
missing "$LOCAL/victory/Kerosene-backup" "U3 nothing changed"

setup_installed; make_release 0.12.2; printf 'tampered' >> "$FEED/Kerosene-0.12.2-larp.zip"
python3 - "$FEED" <<'PY'
import json, os, sys
f = sys.argv[1]; p = os.path.join(f, "github.json"); r = json.load(open(p))
for a in r[0]["assets"]: a["size"] = os.path.getsize(a["browser_download_url"])
json.dump(r, open(p, "w"))
PY
run_file "$UPDATER" -y
rc 1 "U4 a download that doesn't match its SHA-256: fails"
says "SHA-256 does not match" "U4 says why"
has "$R/mods/Kerosene/version.txt" "0.12.1-alpha" "U4 larp unchanged"
has "$LOCAL/victory/mods/Kerosene/version.txt" "0.12.1-alpha" "U4 VIctory unchanged (nothing installs until every download checks out)"

setup_installed; make_release 0.12.0
run_file "$UPDATER" -y
rc 0 "U5 local copies newer than the release: succeeds"
says "newer than the newest release, left alone" "U5 left alone"

setup_installed; FEED="$ROOT/empty-feed"; mkdir -p "$FEED"
run_file "$UPDATER" -y
rc 1 "U6 no release list: fails"
says "Couldn't get the newest release" "U6 says why"

setup_installed; make_release 0.12.2 0.12.3
run_file "$UPDATER" -y
rc 1 "U7 a zip holding another version than its release: fails"
has "$R/mods/Kerosene/version.txt" "0.12.1-alpha" "U7 unchanged"

setup_installed; make_release 0.12.2; RUNNING_NOW="darner.exe"
run_file "$UPDATER" -y
rc 1 "U8 the game running: stops"
has "$LOCAL/victory/mods/Kerosene/version.txt" "0.12.1-alpha" "U8 unchanged"

setup_installed; make_release 0.12.2; mkdir -p "$LOCAL/darner"
run_file "$UPDATER" darner -y
rc 0 "U9 a folder without Kerosene named: installs it"
same "$FEED/src-vd/mods/Kerosene.asi" "$LOCAL/darner/mods/Kerosene.asi" "U9 installed into darner"
has "$LOCAL/victory/mods/Kerosene/version.txt" "0.12.1-alpha" "U9 only that one"

setup_installed; make_release 0.12.2; INPUT='1\nn\n'
run_file "$UPDATER"
rc 2 "U10 answered N: cancelled"
has "$LOCAL/victory/mods/Kerosene/version.txt" "0.12.1-alpha" "U10 unchanged"

setup_installed; make_release 0.12.2; rm -rf "$R"
run_file "$UPDATER" -y
rc 0 "U11 a remembered copy that's gone: skipped, the rest updated"
same "$FEED/src-vd/mods/Kerosene.asi" "$LOCAL/victory/mods/Kerosene.asi" "U11 VIctory updated"

# The installer beside update.sh is older than the emulator's new layout: the newest release's looks too (issue #570).
blind_lmb9() {
  reset; zip_larp "$ROOT/zips/larp"; make_release 0.12.2; R="$GAMES/LarpMoreBetter-0.9.1"; lmb9_dir "$R"; printf 'MZ' > "$R/larp.exe"
  mkdir -p "$R/mods"; cp -r "$ROOT/zips/larp/mods/." "$R/mods/"; printf 'mine' > "$R/mods/Kerosene/settings.ini"
  sed 's/^is_lmb9() {/is_lmb9() { return 1/' "$ROOT/zips/larp/install.sh" > "$R/mods/Kerosene/updater/install.sh"
}
blind_lmb9
run_file "$R/mods/Kerosene/update.sh" --check
rc 1 "U12 --check with an older installer: not found"
saysnt "Downloading" "U12 and nothing is downloaded"
run_file "$R/mods/Kerosene/update.sh" -y
rc 0 "U13 the newest installer finds it: succeeds"
same "$FEED/src-larp/mods/Kerosene.asi" "$R/mods/Kerosene.asi" "U13 updated"
has "$R/mods/Kerosene/settings.ini" "mine" "U13 settings kept"
missing "$R/bin/xinput1_4.dll" "U13 no loader"

# Vodka Continued with an older Kerosene: its own update.sh.
reset; zip_larp "$ROOT/zips/larp"; make_release 0.12.2; V="$GAMES/Vodka-Continued-1.1.3"; mkdir -p "$V"; printf 'MZ' > "$V/vodka-continued.exe"
run "$ROOT/zips/larp" "$V" -y; printf 'mine' > "$V/mods/Kerosene/settings.ini"
run_file "$V/mods/Kerosene/update.sh" -y
rc 0 "U14 Vodka Continued: succeeds"
same "$FEED/src-larp/mods/Kerosene.asi" "$V/mods/Kerosene.asi" "U14 updated"
same "$FEED/src-larp/bin/xinput1_4.dll" "$V/xinput1_4.dll" "U14 its loader updated"
has "$V/mods/Kerosene/settings.ini" "mine" "U14 settings kept"

# =============================== The scripts themselves ===============================
for f in "$INSTALLER" "$UPDATER"; do
  n="$(basename -- "$f")"
  if LC_ALL=C grep -q -P '[^\x00-\x7F]' "$f"; then bad "F1 $n is plain ASCII"; else ok "F1 $n is plain ASCII"; fi
  if grep -q $'\r' "$f"; then bad "F2 $n has LF line endings"; else ok "F2 $n has LF line endings"; fi
  if bash -n "$f"; then ok "F3 $n parses"; else bad "F3 $n parses"; fi
  if command -v shellcheck > /dev/null; then
    if shellcheck -s bash -S warning "$f" > "$ROOT.sc" 2>&1; then ok "F4 $n passes shellcheck"; else bad "F4 $n passes shellcheck" "$(head -5 "$ROOT.sc")"; fi
  fi
done

echo
echo "$PASS passed, $FAIL failed" | tee -a "$RESULTS"
[ "$FAIL" -eq 0 ]
