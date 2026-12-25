# The Workshop

The **Workshop** (Kerosene 0.13.5) lists themes and addons people made for Kerosene, and installs, updates and removes
them from the menu: **Main Menu > Workshop**. It is [kerosene.gg/workshop](https://kerosene.gg/workshop/) in the game: the same
listings, once the team has checked a release and it scanned clean. This page has three parts: [using it](#using-the-workshop),
[putting something on it](#putting-something-on-the-workshop), and [running it](#running-the-workshop) (kerosene.gg's
side), with [how it stays safe](#how-it-stays-safe) and the [reference](#reference) at the end. For addons themselves,
see [ADDONS.md](ADDONS.md); for themes, `data/themes/README.txt`.

## Using the Workshop

1. Open the menu and go to **Workshop**. The first time, it says what it does and asks: nothing reaches the network until
   you press **Turn On the Workshop**.
2. **Themes** and **Addons** list everything, with a picture beside the menu for the selected one. **Sort By** (Popular,
   Newest, Recently Updated, Name), **Tag**, and **Search** narrow it down; Search All (`/`) finds Workshop items too, and
   `=` puts one on Favorites.
3. Open an item: **Install**, **Update to ...**, **Remove**. A theme also has **Preview**: you wear it while its page is
   open, without installing anything, and your own theme comes back when you leave. An installed theme has **Use This
   Theme**, and shows in *Settings > Appearance > Theme* as *Workshop: name*.
4. An addon starts at the next plugin reload: **Reload Plugins Now** on its page (or the Workshop's **Reload Plugins to
   Finish**), or ViceHook's reload key (Insert). The first time you install an addon, Kerosene reminds you that addons are
   code: press Install again to go ahead.
5. **Installed** lists everything the Workshop installed, and addons on the Workshop that you put in the mods folder by
   hand: **Let the Workshop Manage It** replaces your copy with the Workshop's, which it then keeps up to date.
6. **Updates** lists newer versions; **Update All** installs them. When the game starts, the Workshop asks kerosene.gg
   once what's new (usually a 304: nothing to download): theme updates install themselves, addon updates wait for you
   (both can be changed in Workshop Settings).

**Remove** deletes what the Workshop installed and nothing else. An addon's saved settings (`values.ini`, and settings
files you changed) stay, so a reinstall finds them; **Remove With Its Settings** deletes them too.

### Workshop Settings

*Settings > Advanced > Workshop* (or **Workshop Settings** on the Workshop page). Everything is kept in
`Kerosene\settings.ini`.

| Row | What it does | settings.ini |
|---|---|---|
| **Workshop** | Off: the Workshop doesn't reach kerosene.gg at all. Installed themes and addons keep working | `workshop_enabled` |
| **Check at Start** | One small request a few seconds after the game starts | `workshop_check_start` |
| **Auto-Update Themes** | New theme versions install themselves at the start (on) | `workshop_auto_themes` |
| **Auto-Update Addons** | The same for addons (off: they wait on Updates) | `workshop_auto_addons` |
| **Show Addons** | Off: the Workshop lists themes only | `workshop_show_addons` |
| **Picture Cache** | Room for the pictures on disk (50 MB) | `workshop_picture_cache_mb` |
| **Clear Cache** | Deletes the saved list and pictures (nothing installed is touched) | |

Each item also has its own **Auto-Update** switch. `workshop_consent` is the yes from the first page;
`workshop_sequence` the newest catalog seen (see below); `workshop_url` where the files come from (a kerosene.gg
`https://` address only).

### Where it keeps things

| Path (in the mods folder) | What |
|---|---|
| `Kerosene\workshop\installed.json` | What the Workshop installed, file by file, with each file's SHA-256 |
| `Kerosene\workshop\pending-actions.json` | Declarative game patches, external tool requests and setup prompts from an addon's optional `addon.json`, written down for a setup program to apply or restore outside the game. No Kerosene Setup reads it yet |
| `Kerosene\workshop\cache\` | The last good catalog, its signature and ETag; `thumbs\` (pictures) |
| `Kerosene\workshop\themes\<id>\` | Installed themes |
| An addon's own files | Where its release zip puts them: `HeavyWeight.asi` beside Kerosene.asi, `Kerosene\addons\heavy-weight\...`, `Multi\settings.ini` |
| `Kerosene\workshop\staging\`, `preview\` | Downloads in progress, a theme being tried on (emptied at every start) |

`update.bat` and `install.bat` leave all of this alone: none of it is in a Kerosene zip.

**Your settings are kept.** An addon's settings file (`.ini`, `.json`, `.cfg`, `.toml`, `.txt`, `.xml`) that you changed
stays as you left it when the addon updates, and when you **Remove** it; **Remove With Its Settings** takes it, and the
addon's own folders, too. Files the addon writes itself (`values.ini`) are never the Workshop's to touch.

## Putting something on the Workshop

The Workshop in the game is [kerosene.gg/workshop](https://kerosene.gg/workshop/): a listing there is in the game too,
once it's ready. There is nothing to upload twice and no separate format.

1. **Make a listing** on kerosene.gg/workshop (the team does it with you, or links your GitHub repository so new
   releases come in on their own).
2. **Release a zip laid out like the mods folder**, the way players install it by hand: your `.asi` at the top (or in
   `mods\`), a DLL it loads beside it, and its data in `Kerosene\addons\<your folder>\` or in a folder named like your
   `.asi` (`Multi.asi` and `Multi\settings.ini`). A single top folder (`MyAddon-1.2\...`) and `mods\` are taken off.
   README, LICENSE, CREDITS, `source\`, `docs\` and `licenses\` stay on the site and out of the mods folder. A theme: its
   `.ini` (a folder theme's `theme.ini`, and any theme it imports) and the pictures, font files and sounds it uses. The
   easiest way to make one: *Settings > Appearance > Theme Studio > Export as Workshop Theme* writes
   `Kerosene\exports\<name>-<version>.zip`, laid out like a mods folder (`Kerosene\themes\<name>\theme.ini` and its
   files), and the next export of the same theme is the next version. `kws inspect <theme.zip>` says what the Workshop
   would take from a zip, and why not. A theme with the 0.13.5 keys (`select_radius`, `corner_radius`, `particles`...)
   needs Kerosene 0.13.5, which the Studio and `kws` set for it, so older Kerosene greys it out.
3. **The team checks it**: every file is scanned (VirusTotal) and someone tries the release in game and marks it
   checked. Then it's in the game's list, within a minute or two, on its own.

What a release may install, so every player's copy accepts it:

- **Kinds of file**: an addon `.asi`, `.dll`, `.ini`, `.txt`, `.json`, `.png`, `.bin`, `.cfg`, `.toml`, `.lua`, `.dat`,
  `.xml`, `.csv`, `.lsix`, `.bc1`; a theme `.ini` (64 KB), `.png`, `.jpg`, `.gif` (4096 x 4096, a GIF at most 120 frames), `.ttf`, `.otf`
  (4 MB) and `.wav`, `.mp3` (1 MB, 5 seconds). Each of a theme's files is read through before it's listed (a PNG's
  chunks and image data, a JPEG's segments, a GIF's frames, a font's tables, a WAV's format and an MP3's frames), the
  same checks in `kws` (`tools/workshop/themefiles.mjs`), the website (`theme-files.ts`) and the game's limits. A release that would install a program or script (`.exe`, `.bat`, `.cmd`, `.ps1`, `.vbs`, `.js`, `.msi`...)
  stays off the in-game list. Documents (`.md`, `.pdf`...) are left out quietly.
- **Places**: `.asi` and `.dll` beside Kerosene.asi only; nothing of Kerosene's own (`Kerosene.asi`, `ViceHook.dll`,
  `Kerosene\settings.ini`...), and inside `Kerosene\` only `Kerosene\addons\<folder>\`. No DLL named like one of
  Windows' or the game's (`version.dll`, `dinput8.dll`, `dxgi.dll`...).
- **Paths**: plain names (letters, digits, space, `. _ - ( )`), at most five folders deep. **Size**: an addon 64 MB
  unpacked, a theme 8 MB, 64 files.
- **Versions**: `1.2` or `1.2.3` (a `v` in front is fine). A pre-release stays off the in-game list.
- **Which download it's for**: the listing's *Works with* (VIctory / darner, larp family). Players on the other one see
  a warning on its page; nothing is hidden.

Put `KEROSENE_ADDON_MANIFEST` in your addon (addon API 1.3, [ADDONS.md](ADDONS.md#the-workshop-api-13)) so Kerosene can
tell players which version they run. An addon that needs game-file patches (such as a `ttdb_ui.ttpf` texture slot or a
loose game-file override), optional shared external tools (`ffmpeg`, `yt-dlp`), or pre-launch configure prompts may also
include a declarative `Kerosene/addons/<folder>/addon.json` (`"schema": 1`, with `game_patches`, `external_tools`, and
`setup_prompts`), one per addon. Kerosene never modifies game files or runs installers in-game: it validates the paths, flags target
conflicts, and stages the intent in `Kerosene\workshop\pending-actions.json` (and switches `game_patches` to `"restore"`
when the addon is removed) for a setup program outside the game. **No Kerosene Setup does this yet**, so for now tell
players on your page how to do these steps by hand. A public repository earns the listing the *Open source* badge and makes the
team's check quick.

## Running the Workshop

kerosene.gg makes the game's list itself, from the Workshop's listings (`src/lib/workshop/game.ts` in the website repo).
Nobody publishes anything by hand: GitHub releases come in on their own (the site's GitHub sync), VirusTotal scans them,
and a release goes into the game's list as soon as the team marks it **checked** and every file in it has scanned clean.
A newer release that isn't both yet waits, and players keep the last good one.

| Address | |
|---|---|
| `/workshop/v1/index.json`, `index.json.sig` | The list and its signature (`max-age=60`, ETag: Kerosene asks with If-None-Match) |
| `/workshop/v1/files/<sha256>`, `thumbs/<sha256>.png` | The files and pictures, by hash (`immutable`) |
| `/workshop/v1/status.json` | Which listings are in the game's list, and why the others aren't |

The same is on the Workshop admin's **Settings > In the game**, listing by listing.

- **When it changes**: the list is rebuilt within seconds of any change to the Workshop's data (a release checked, a scan
  finished, a sync, a listing published or made a draft), and every hour for the download counts. A release zip is read
  once (cached in `WORKSHOP_DIR/game/packs.json`); files and pictures are kept under their hash in `WORKSHOP_DIR/game/`.
- **The sequence** only goes up, and is at least the time in seconds, so a lost `state.json` can't make players refuse
  the next list.
- **Revoking**: a version that was in the list and is later flagged by virus scanners is listed as revoked, and every
  Kerosene that has it switches it off and says why. Taking a listing down (draft, or deleted) only stops new installs.
- **Themes that ship with Kerosene** (Midnight Gold, Neon Glass) are never listed.
- **Downloads** from the game count like downloads from the site (once per address and file per hour).

### The signing key

The list is signed (Ed25519) with a key only the server has; Kerosene has the public half built in
(`src/workshop_keys.inc`) and refuses any list it didn't sign.

```
node tools/workshop/kws.mjs keygen       once: %USERPROFILE%\.kerosene-workshop\workshop-key.pem, and its public half into src\workshop_keys.inc
node tools/workshop/kws.mjs server-key   prints the one-line value for the server
```

On Coolify: the website's **Environment Variables**, add `WORKSHOP_SIGNING_KEY` with that value and mark it a secret
(or mount the `.pem` and set `WORKSHOP_SIGNING_KEY_FILE` to its path). Never commit the key, and back it up: whoever has
it can publish to every player. Without it the site serves no list (Kerosene keeps the one it had) and Settings > In the
game says so. To change keys, add the new public key next to the old one, release, switch the server's key, and drop the
old public key once the builds that need it are gone.

### kws

`tools/workshop/kws.mjs` (Node 18+) also holds a self-contained Workshop (`init`, `add`, `scan`, `review`, `publish`,
`verify`, `inspect`...) that the simulator's tests use to make a test kerosene.gg, and that can check a list by hand
(`kws verify <folder> --pub <key>`). `node tools/workshop/kws.mjs` lists its commands.

## How it stays safe

| Risk | What stops it |
|---|---|
| A changed file on the server or on the way | Every file's SHA-256 and size are in the catalog; Kerosene checks them before anything is moved into place |
| A changed catalog | It's signed (Ed25519) with a key only the server holds (a secret, never in a repository); Kerosene checks the signature with the keys built into it |
| An old catalog served again (to hide a revocation) | Kerosene keeps the highest `sequence` it has seen and refuses anything older, or a different catalog with the same number |
| A path that escapes the mods folder | Paths are plain names, checked by the site and again by Kerosene; an addon's files go only beside Kerosene.asi (`.asi`, `.dll`), in a folder of its own or `Kerosene\addons\<folder>\` |
| A file posing as Windows' or Kerosene's | No `Kerosene.asi`, `ViceHook.dll`, Kerosene settings, or DLL named like a system or game one, on the site or in Kerosene |
| Overwriting someone else's file | Kerosene only replaces files listed in `installed.json`; anything else in the way stops the install |
| A half-finished install | Downloads go to staging; old files are renamed aside, then the new ones moved in; any failure puts the old ones back |
| A bad addon | Only releases the team checked and that scanned clean are listed; a later flag revokes it (switched off on every PC at the next check). Themes can't run code at all |

**Antivirus**: what makes antivirus suspicious is a program that downloads code and runs it, starts command lines or
PowerShell, writes executables to Temp, talks to many hosts or comes packed. The Workshop does none of that: it uses
Windows' own WinHTTP (the update check already does), talks to kerosene.gg only, over HTTPS, starts no process,
writes nothing to Temp or the registry, and never loads code itself: an addon's `.asi` is written next to Kerosene.asi and
ViceHook loads it at its next reload, as it would a file copied by hand. Signing Kerosene.asi and ViceHook.dll with
Authenticode (in `release.bat`) gives them a reputation of their own; don't sign other people's addons with Kerosene's
certificate.

**Privacy**: Kerosene sends nothing about the player. Requests carry a User-Agent naming Kerosene, its version and the
purpose (`workshop catalog`, `workshop download`, `workshop picture`); there are no ids, no POSTs, no counters.

## Reference

### The catalog (index.json)

```json
{
  "kerosene_workshop": 1,
  "sequence": 1797532487,
  "generated": 1797520000,
  "base": "https://kerosene.gg/workshop/v1/",
  "revoked": [{"id": "io.github.x.bad", "version": "*", "reason": "..."}],
  "items": [{
    "id": "...", "type": "theme" | "addon", "name": "...", "author": "...", "summary": "...", "description": "...",
    "tags": ["..."], "version": "1.2.0", "min_kerosene": "0.13.5", "api": 3, "targets": ["larp"],
    "created": "2026-12-01", "updated": "2026-12-17", "downloads": 120, "featured": true,
    "reviewed": true, "scanned": "2026-12-17", "homepage": "https://...", "source": "https://...", "changelog": "...",
    "thumb": "<sha256 of the picture>", "page": "https://kerosene.gg/workshop/addons/<id>/",
    "files": [{"path": "HeavyWeight.asi", "sha256": "...", "size": 3820544},
              {"path": "Kerosene/addons/heavy-weight/garments.ini", "sha256": "...", "size": 1713}],
    "addon_id": "io.github.x.heavyweight", "requires": ["kerosene >= 0.13.5", "io.github.x.lib >= 1.2"]
  }]
}
```

An addon's paths are the mods folder's; a theme's are inside its own folder (`Kerosene\workshop\themes\<id>\`).
`targets` (`victory-darner`, `larp`) only warns. `addon_id` (an addon whose manifest's id isn't the item's) and
`requires` (its `KEROSENE_ADDON_REQUIRES` lines) are read from the addon's `.asi` (the website's `asiFacts`, kws's
`parsePe`): the item page shows what it needs, and installing it installs each required addon the catalog lists that
isn't there yet, and what those need. kws refuses a requirement line Kerosene couldn't read. `index.json.sig` is the Ed25519 signature of `index.json`'s exact
bytes, as 128 hex digits. A file's URL is
`<base>files/<sha256>`, a picture's `<base>thumbs/<sha256>.png`. An item Kerosene can't accept (a bad path, a missing
`.ini`, too big) is skipped and logged; the rest of the catalog still loads. Limits: a catalog 4 MB, a picture 256 KB,
a theme 8 MB, an addon 64 MB, 64 files an item.

### The code

| File | |
|---|---|
| `src/workshop.cpp` | The catalog, installs, updates, removal, previews, pictures, and the Workshop's pages |
| `src/net.cpp` | One HTTPS GET through WinHTTP (shared with `updates.cpp`), streamed to a file and hashed |
| `src/wcrypto.cpp` | SHA-256, and Ed25519 verification (TweetNaCl's, public domain) |
| `src/json.cpp` | A strict JSON reader and writer |
| `src/workshop_keys.inc` | The public keys this build trusts |
| `tools/workshop/kws.mjs` | The key (`keygen`, `server-key`), and a self-contained Workshop for tests; `test.mjs` its self-test |
| `tests/sim/workshop_test.cpp` | The simulator's Workshop runs: `workshop_fixture.mjs` makes a test kerosene.gg; with `KEROSENE_WEBSITE` set, the third run uses the list the website makes from its real listings |
| Website: `src/lib/workshop/game.ts` | Makes and signs the list from the Workshop's listings; `src/pages/workshop/v1/` serves it; `npm run test:game` checks it |

The network and the disk work run on one background thread, as the update check does; the game and the menu never wait
for them. `ViceHook.log` lines start with `workshop:`.
