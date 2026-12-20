// Kerosene - version information. Bump these for every build you hand out, and add a CHANGELOG.md entry.
// src/Kerosene.rc includes this file too (0.12.0): the version info Windows shows for Kerosene.asi comes from here.
#ifndef RC_INVOKED  // the resource compiler reads only the #defines
#pragma once
#endif

// Aerosine's own version (1.0.0: its first release as Aerosine). Releases, the update check (Aseoriy/Aerosine),
// the version info on Aerosine.asi and the installer's version marker use it. Bump it for every build you hand out.
#define AEROSINE_VERSION_MAJOR  1
#define AEROSINE_VERSION_MINOR  0
#define AEROSINE_VERSION_PATCH  0
#define AEROSINE_VERSION_TAG    "alpha"          // "alpha", "beta", "rc1", "" for a release
#define AEROSINE_VERSION_STRING "1.0.0-alpha"

// The Kerosene version Aerosine is based on. Addons and the Workshop check "kerosene >= x" against it, and the menu's
// NEW tags follow its release series, so it moves only when Kerosene's code is merged in.
#define KEROSENE_NAME           "Aerosine"
#define KEROSENE_VERSION_MAJOR  0
#define KEROSENE_VERSION_MINOR  14
#define KEROSENE_VERSION_PATCH  0
#define KEROSENE_VERSION_TAG    "alpha"          // "alpha", "beta", "rc1", "" for a release
#define KEROSENE_VERSION_STRING "0.14.0-alpha"

// The one game build every address-free native id in this plugin was checked against.
#define KEROSENE_GAME_BUILD     1794606036u      // Xbox Series 1.0.2.1 (game_scarlett_master.exe PE timestamp)
#define KEROSENE_GAME_BUILD_STR "Xbox Series 1.0.2.1"
