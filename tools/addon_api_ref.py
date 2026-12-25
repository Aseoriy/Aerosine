# The addon API's return codes, types, flags and constants, written once (0.13.5): makes the "Return codes" and "Types,
# flags and constants" sections of docs/ADDONS.md and the website's src/data/addonApiRef.ts (Docs > Addons), so the two
# never differ. Text uses `code` marks; the website gets them as <code>. When kerosene_addon.h gains something, add it
# here, then:
#   python3 tools/addon_api_ref.py md     the Markdown, for docs/ADDONS.md (from "### Return codes" to "### Settings")
#   python3 tools/addon_api_ref.py ts     the website's src/data/addonApiRef.ts
# A row about a newer API starts with its mark, "(1.4) ", in the first cell. Newer words inside an older cell go last,
# after "; (1.4) ". The website hides both while the release it's built from hasn't got that API.
import html, re, sys

G = []  # (id, title, intro, header, rows)
def group(gid, title, intro, header, rows, since=0): G.append((gid, title, intro, header, rows, since))  # since: the API minor it came in

group('handles', 'Handles', 'Numbers Kerosene gives you for the things you make. 0 means none (or the call failed). They are only valid for your addon, until it stops.',
      ['Type', 'Is'], [
    ['`KeroMenu`', 'a page (`menu_create`)'],
    ['`KeroItem`', 'a row (`add_*`); a removed row\'s handle is never reused'],
    ['(1.3) `KeroHud`', 'a HUD widget (`hud_create`)'],
    ['(1.3) `KeroTexture`', 'a picture (`texture_load`, `texture_create`)'],
    ['(1.3) `KeroFont`', 'a font: a `KEROSENE_FONT_*` or one `font_load` gave'],
    ['(1.3) `KeroHotkey`', 'a hotkey (`register_hotkey`)'],
    ['(1.4) `KeroMarker`', 'a marker on the game\'s map (`marker_add`, `marker_add_entity`)'],
    ['(1.4) `KeroSound`', 'a sound that plays (`sound_play_at`)'],
    ['(1.4) `KeroStation`', 'a station of the car\'s radio, yours (`radio_station_add`) or the game\'s'],
    ['(1.4) `KeroPhoneApp`', 'an app of yours on the in-game phone (`phone_app_add`)'],
])
group('callbacks', 'Your functions', 'The functions you hand Kerosene. Every one gets your `user` pointer back first. All run on the menu fiber and must return quickly, except a job, which runs on the worker fiber and may `WAIT`. In C, declare them `KEROSENE_CALL` (on 64-bit Windows a plain function is the same).',
      ['Type', 'Called', 'With'], [
    ['`KeroActionFn`', 'a button is pressed (`add_action`)', '`(user)`'],
    ['`KeroToggleFn`', 'a switch changes (`add_toggle`)', '`(user, value)`: 0 or 1'],
    ['`KeroIntFn`', 'a whole number or a list changes (`add_int`, `add_list`)', '`(user, value)`: the number, or the list\'s index'],
    ['`KeroFloatFn`', 'a decimal number changes (`add_float`)', '`(user, value)`'],
    ['`KeroStringFn`', 'text is typed and confirmed (`add_text_input`)', '`(user, text)`: UTF-8; the player can type up to 40 characters'],
    ['`KeroTextFn`', 'a live row is drawn (`add_info`)', '`(user, out, capacity)`: write its text into `out`, UTF-8, ending in a 0'],
    ['`KeroTickFn`', 'every frame (`register_tick`)', '`(user, dt_seconds)`: seconds since the last frame'],
    ['`KeroJobFn`', 'on the worker fiber (`post_job`)', '`(user)`: may `WAIT`'],
    ['`KeroEventFn`', 'an event arrives (`subscribe`, `subscribe_named`)', '`(user, event)`: a `KeroEventV1`'],
    ['(1.3) `KeroHudDrawFn`', 'a widget draws (`hud_create`); (1.4) an app on the phone draws (`phone_app_add`)', '`(user, frame)`: a `KeroHudFrameV1`'],
    ['(1.3) `KeroHotkeyFn`', 'a hotkey is pressed (`register_hotkey`)', '`(user, hotkey, event)`: `KEROSENE_HOTKEY_DOWN`, `_UP` (with `RELEASE`) or `_REPEATED` (with `REPEAT`)'],
    ['(1.3) `KeroServiceFn`', 'another addon calls your service (`publish`)', '`(user, call)`: a `KeroCallV1`; return `KEROSENE_OK`, an error, or a code of your own of 100 or more'],
    ['(1.4) `KeroPhoneEventFn`', 'your app on the phone opens, closes or gets a button (`phone_app_add`)', '`(user, event)`: a `KeroPhoneEventV1`; return 1 for `KEROSENE_PHONE_BACK` to stay open, else 0'],
])
group('table', 'What Kerosene tells you', 'Fields of the API table (`KeroseneApiV1`) besides its calls, and of your `KeroseneAddonInfoV1`.',
      ['Field', 'Means'], [
    ['`api->size`', 'how big this Kerosene\'s table is: `KEROSENE_API_HAS(api, call)` checks it for you'],
    ['`api->abi_major`, `abi_minor`', 'the addon API this Kerosene has (1.4 in 0.15.0)'],
    ['`KEROSENE_ADDON_ABI_MAJOR`, `KEROSENE_ADDON_ABI_MINOR`', 'the API your copy of `kerosene_addon.h` describes'],
    ['`api->init_reason`', '`KEROSENE_INIT_FIRST_START`; `KEROSENE_INIT_REENABLED` when the player switched your addon (or all addons) back on. `KEROSENE_INIT_KEROSENE_RELOAD` and `KEROSENE_INIT_OWNERSHIP_CHANGE` are reserved: not sent yet; (1.3) `KEROSENE_INIT_DEPENDENCY` when an addon you require stopped and is back'],
    ['`api->kerosene_version`', 'Kerosene\'s version as text, such as `"0.14.1-alpha"`'],
    ['`api->kerosene_major`, `kerosene_minor`, `kerosene_patch`', 'the same as numbers'],
    ['`api->game_build`', 'the game\'s build number'],
    ['`api->context`', 'pass it first to every call'],
    ['`KeroseneAddonInfoV1`: `abi_major`, `abi_minor`', 'the API you were built for: `abi_minor` is the oldest you need'],
    ['`KeroseneAddonInfoV1`: `id`, `name`, `version`', 'yours (up to 64, 96 and 32 characters)'],
    ['`KeroseneAddonInfoV1`: `size`, `flags`', 'leave both as they are: Kerosene sets `size`, and `flags` stays 0'],
])
group('macros', 'Macros', 'Shortcuts the header gives you.', ['Macro', 'Does'], [
    ['`KEROSENE_EXPORT`, `KEROSENE_CALL`', 'before and in the functions your .asi exports (`KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(...)`): makes them visible to Kerosene, and called the way it expects'],
    ['`KEROSENE_API_HAS(api, call)`', 'true when this Kerosene has that call: use it before anything newer than the `abi_minor` you ask for'],
    ['(1.3) `KEROSENE_ADDON_MANIFEST(id, name, version, abi_minor)`', 'once, at file scope: who your addon is, for tools that read the .asi without running it'],
    ['(1.3) `KEROSENE_ADDON_REQUIRES(...)`', 'once, at file scope: the addons you need'],
    ['(1.3) `KEROSENE_TEXT_STYLE(size, color)`', 'a `KeroTextStyleV1` with everything else at its default'],
    ['(1.4) `KEROSENE_HANDLING_GEAR(n)`', 'the handling field of gear n'],
    ['(1.3) `KEROSENE_MANIFEST_LINKAGE`', 'used by the two `KEROSENE_ADDON_` macros: you don\'t need it'],
])
group('text-limits', 'Text and count limits', 'Longer text is cut. The page, row and subscription counts are the defaults of limits the player can change in Addon Settings > Limits.',
      ['Constant', 'Value'], [
    ['`KEROSENE_MAX_ID`', '64 characters (your id, a widget\'s or hotkey\'s id)'],
    ['`KEROSENE_MAX_LABEL`', '96 (labels, names)'],
    ['`KEROSENE_MAX_DESCRIPTION`', '512'],
    ['`KEROSENE_MAX_OPTION`, `KEROSENE_MAX_OPTIONS`', '96 per list option, 128 options per list'],
    ['`KEROSENE_MAX_TEXT`', '128: the text `add_text_input` and `item_set_text` give a row. The player can type up to 40'],
    ['`KEROSENE_MAX_MENUS`, `KEROSENE_MAX_ITEMS_PER_MENU`', '32 pages, 128 rows shown per page'],
    ['`KEROSENE_MAX_SUBSCRIPTIONS`', '32 event subscriptions'],
    ['(1.3) `KEROSENE_MAX_REQUIRE`, `KEROSENE_MAX_REQUIRES`', '128 bytes a requirement line (127 characters), 32 lines'],
])
group('small', 'Small sets', '', ['Constants', 'For'], [
    ['`KEROSENE_BADGE_NONE`, `KEROSENE_BADGE_EXP`, `KEROSENE_BADGE_NA`', '`item_set_badge`: no badge (0), EXP (1), N/A (2)'],
    ['`KEROSENE_LOG_INFO`, `KEROSENE_LOG_WARNING`, `KEROSENE_LOG_ERROR`', '`log`: 0, 1, 2'],
    ['`KEROSENE_DATA_VEHICLE`, `KEROSENE_DATA_PED`, `KEROSENE_DATA_SCENARIO`', '`add_data`: 0, 1, 2'],
    ['`KEROSENE_ENTITY_PED`, `KEROSENE_ENTITY_VEHICLE`, `KEROSENE_ENTITY_OBJECT`', '0, 1, 2: `model_kind` (or -1: no such model), `KeroEntitySpawnedV1.kind` (never an object)'],
    ['`KEROSENE_STATE_MENU_OPEN`, `KEROSENE_STATE_CLEAN_MODE`, `KEROSENE_STATE_HIDDEN_FROM_CAPTURE`', '`get_state`, added together: the menu is open (1); clean recording mode is on (2: draw nothing of your own); Kerosene is hidden from screen capture (4)'],
    ['(1.4) `KEROSENE_FEATURE_NO`, `KEROSENE_FEATURE_YES`, `KEROSENE_FEATURE_UNKNOWN`', '`has_feature`: don\'t call it (0); it works here (1); it\'s there, but only trying tells (2)'],
])
group('manifest', 'The manifest: KeroseneAddonManifestV1', 'What `KEROSENE_ADDON_MANIFEST` puts in your .asi. You never fill it in yourself. Its id and version must be the same as in `kerosene_addon_info`.', ['Field', 'Means'], [
    ['`magic`', '`KEROSENE_MANIFEST_MAGIC`: how a tool knows it\'s one'],
    ['`size`', '`sizeof(KeroseneAddonManifestV1)`'],
    ['`abi_major`, `abi_minor`', 'the addon API: the major version of your header, and the oldest minor version you need (the macro\'s last argument)'],
    ['`id`, `name`, `version`', 'yours: up to 64, 96 and 32 characters'],
], since=3)
group('event-types', 'Event types', 'What you give `subscribe`, and find in the event\'s `type`. The structs are in the next table.', ['Constant', 'Value', 'Comes when', 'Data'], [
    ['`KEROSENE_EVENT_MENU_OPENED`', '1', 'Kerosene\'s menu opened', 'none'],
    ['`KEROSENE_EVENT_MENU_CLOSED`', '2', 'it closed', 'none'],
    ['`KEROSENE_EVENT_ENTITY_SPAWNED`', '3', 'Kerosene or another addon made a ped or a vehicle', '`KeroEntitySpawnedV1`'],
    ['`KEROSENE_EVENT_PLAYER_MODEL_CHANGED`', '4', 'Kerosene changed the player\'s model, or put the old one back', '`KeroModelChangedV1`'],
    ['`KEROSENE_EVENT_EFFECTS_OFF`', '5', 'the player used *Turn Everything Off* or reset Kerosene\'s settings: switch off what you apply', 'none'],
    ['`KEROSENE_EVENT_DATA_RELOADED`', '6', '*Reload Data Files* finished', 'none'],
    ['`KEROSENE_EVENT_TELEPORTED`', '7', 'Kerosene moved the player to a place', '`KeroTeleportedV1`'],
    ['`KEROSENE_EVENT_CLEAN_MODE_CHANGED`', '8', 'clean recording mode went on or off', '`KeroCleanModeV1`'],
    ['(1.3) `KEROSENE_EVENT_ADDON_UPDATE_READY`', '9', 'the Workshop put a new version of an addon in place', '`KeroAddonUpdateV1`'],
    ['(1.3) `KEROSENE_EVENT_PLAYER_SPAWNED`', '10', 'the player has a new ped, or is alive again', '`KeroPlayerEventV1`'],
    ['(1.3) `KEROSENE_EVENT_PLAYER_DIED`', '11', 'the player died', '`KeroPlayerEventV1`'],
    ['(1.3) `KEROSENE_EVENT_VEHICLE_ENTERED`', '12', 'the player got into a vehicle', '`KeroVehicleEventV1`'],
    ['(1.3) `KEROSENE_EVENT_VEHICLE_EXITED`', '13', 'the player left one', '`KeroVehicleEventV1`'],
    ['(1.3) `KEROSENE_EVENT_WANTED_CHANGED`', '14', 'the wanted stars changed', '`KeroWantedEventV1`'],
    ['(1.3) `KEROSENE_EVENT_MISSION_STARTED`', '15', 'a story mission began (game build 1.0.2.1 and ViceHook 0.14.1 or later)', 'none'],
    ['(1.3) `KEROSENE_EVENT_MISSION_ENDED`', '16', 'it ended, passed or not (the same)', 'none'],
    ['(1.3) `KEROSENE_EVENT_SAVE_STARTED`', '17', 'the free-roam autosave began', 'none'],
    ['(1.3) `KEROSENE_EVENT_SAVE_DONE`', '18', 'it finished', 'none'],
    ['(1.3) `KEROSENE_EVENT_NAMED`', '19', 'a named event arrived', '`KeroNamedEventV1`'],
    ['(1.3) `KEROSENE_EVENT_ADDON_STARTED`', '20', 'another addon started', '`KeroAddonEventV1`'],
    ['(1.3) `KEROSENE_EVENT_ADDON_STOPPED`', '21', 'another addon stopped', '`KeroAddonEventV1`'],
    ['(1.3) `KEROSENE_EVENT_SERVICE_ADDED`', '22', 'another addon\'s service can be called now', '`KeroServiceEventV1`'],
    ['(1.3) `KEROSENE_EVENT_SERVICE_REMOVED`', '23', 'another addon\'s service is gone', '`KeroServiceEventV1`'],
    ['(1.4) `KEROSENE_EVENT_WHEEL_ITEM_CHOSEN`', '24', 'the player took a weapon of `wheel_item_add` in hand', '`KeroWheelItemEventV1`'],
    ['(1.4) `KEROSENE_EVENT_PHONE_SELECT`', '25', 'the player chose something on the in-game phone', '`KeroPhoneSelectEventV1`'],
    ['(1.4) `KEROSENE_EVENT_PED_DRESSED`', '26', 'the game dressed a ped (often: return quickly)', '`KeroPedDressedEventV1`'],
])
group('events', 'Events and their data', 'Your event function gets a `KeroEventV1`: `type` (a `KEROSENE_EVENT_*`), `time` (seconds, Kerosene\'s clock), and `data` / `data_size`: cast `data` to the struct below. It is valid only during the call.',
      ['Struct', 'Fields'], [
    ['`KeroEntitySpawnedV1`', '`kind` (`KEROSENE_ENTITY_PED` or `_VEHICLE`), `model` (its key), `entity[2]` (the game\'s 16-byte reference)'],
    ['`KeroModelChangedV1`', '`old_model`, `new_model`'],
    ['`KeroTeleportedV1`', '`x`, `y`, `z`, `water` (1 on a water surface)'],
    ['`KeroCleanModeV1`', '`on` (1: clean recording mode is on)'],
    ['(1.3) `KeroAddonUpdateV1`', '`id`, `version`: whose update is in place (check it\'s yours)'],
    ['(1.3) `KeroPlayerEventV1`', '`ped[2]`, `model`'],
    ['(1.3) `KeroVehicleEventV1`', '`vehicle[2]` (left: it may be gone already), `model` (0 if not known), `driver` (1 in, or leaving, the driver\'s seat)'],
    ['(1.3) `KeroWantedEventV1`', '`level` (stars now, 0 to 6), `was`'],
    ['(1.3) `KeroNamedEventV1`', '`name`, `json` (`json_length` bytes, then a 0), `sender` (an addon id, or `""` from a ViceHook plugin or Lua mod)'],
    ['(1.3) `KeroAddonEventV1`', '`ADDON_STARTED`, `_STOPPED`: `id`, `name`, `version`, `reason` (stopped: a `KEROSENE_STOPPED_*`)'],
    ['(1.3) `KeroServiceEventV1`', '`SERVICE_ADDED`, `_REMOVED`: `name`, `provider` (its addon id), `kind` (a `KEROSENE_SERVICE_*`)'],
    ['(1.4) `KeroWheelItemEventV1`', '`weapon`'],
    ['(1.4) `KeroPhoneSelectEventV1`', '`app` (the tile that last had focus on the home screen: a `KEROSENE_PHONE_APP_*`, another one\'s number, or 0 when there was none yet), `home` (1: that tile was chosen. 0: something inside an app was), `item` (the game\'s own number of what was chosen: only good to compare)'],
    ['(1.4) `KeroPedDressedEventV1`', '`ped[2]`, `model` (its key)'],
    ['(1.4) `KEROSENE_PHONE_APP_MESSAGES`, `_CONTACTS`, `_CAMERA`, `_FITNESS`, `_GALLERY`, `_SOCIAL`, `_NEWS`, `_WEATHER`, `_SETTINGS`', 'for `KeroPhoneSelectEventV1`\'s `app`: the game\'s own apps'],
])
group('json', 'JSON kinds', '`json_get` returns one of these.', ['Constant', 'Value', 'out holds'], [
    ['`KEROSENE_JSON_NONE`', '-1', 'nothing: no such path, or the text isn\'t JSON'],
    ['`KEROSENE_JSON_NULL`', '0', '`null`'],
    ['`KEROSENE_JSON_BOOL`', '1', '`true` or `false`'],
    ['`KEROSENE_JSON_NUMBER`', '2', 'the number as text (`12`, `0.5`), or a count from a path ending in `#`'],
    ['`KEROSENE_JSON_STRING`', '3', 'the string, unescaped, without its quotes'],
    ['`KEROSENE_JSON_ARRAY`', '4', 'the array as compact JSON'],
    ['`KEROSENE_JSON_OBJECT`', '5', 'the object as compact JSON'],
], since=3)
group('hud-desc', 'Widgets: KeroHudDescV1', 'What you give `hud_create`. Set `size` to `sizeof` it first.', ['Field', 'Means'], [
    ['`id`', 'yours alone among your widgets (letters, digits, `.` `_` `-`, up to 64): the player\'s layout is saved under it, so don\'t change it'],
    ['`name`, `description`', 'its row in Settings > HUD Widgets (`description` may be NULL)'],
    ['`width`, `height`', 'the box, in units, up to 8000 (ignored with `KEROSENE_HUD_FULLSCREEN`)'],
    ['`anchor`, `x`, `y`', 'where it starts: a `KEROSENE_ANCHOR_*`, then moved by `x`, `y` units (+ right, + down)'],
    ['`scale`', 'its size at first: 0 or 1 is 100% (the player can pick 25% to 400%)'],
    ['`redraw_hz`', 'draws a second, up to 240: 0 every frame, 30 smooth, 10 for numbers (ignored with `ON_DEMAND`)'],
    ['`flags`', '`KEROSENE_HUD_*`, below'],
    ['`draw`, `user`', 'your `KeroHudDrawFn`, and what it gets back'],
], since=3)
group('hud-flags', 'Widgets: flags and anchors', '', ['Constant', 'Means'], [
    ['`KEROSENE_HUD_FULLSCREEN`', 'the whole window, never moved or resized: for markers over the world'],
    ['`KEROSENE_HUD_OFF_BY_DEFAULT`', 'hidden until the player turns it on'],
    ['`KEROSENE_HUD_HIDE_IN_MENU`', 'hidden while Kerosene\'s menu is open (the player can change it)'],
    ['`KEROSENE_HUD_ON_DEMAND`', 'drawn only after `hud_redraw` (and when the player resizes it)'],
    ['`KEROSENE_ANCHOR_TOP_LEFT`, `_TOP`, `_TOP_RIGHT`', '0, 1, 2'],
    ['`KEROSENE_ANCHOR_LEFT`, `_CENTER`, `_RIGHT`', '3, 4, 5'],
    ['`KEROSENE_ANCHOR_BOTTOM_LEFT`, `_BOTTOM`, `_BOTTOM_RIGHT`', '6, 7, 8 (any other value starts at the top left, and is logged)'],
], since=3)
group('hud-frame', 'Widgets: KeroHudFrameV1 and KeroHudInfoV1', 'Your draw function gets a frame; `hud_get_info` fills an info (set its `size` first).', ['Field', 'Means'], [
    ['frame `hud`', 'which widget'],
    ['frame `flags`', '`KEROSENE_FRAME_EDITING` (the player has its settings open: draw it even with nothing to show), `KEROSENE_FRAME_MENU_OPEN`, `KEROSENE_FRAME_RECORDING` (clean recording mode, and the player chose to keep this widget)'],
    ['frame `width`, `height`', 'your box in units (a full-screen widget: the window, 1080 tall)'],
    ['frame `scale`', 'window pixels per unit now, the player\'s size included (for one-pixel lines)'],
    ['frame `window_width`, `window_height`', 'the game window, pixels'],
    ['frame `time`, `dt`', 'Kerosene\'s clock, and seconds since this widget last drew'],
    ['info `enabled`, `on_screen`', 'the player\'s switch is on; it was drawn on the last frame'],
    ['info `x`, `y`, `width`, `height`', 'where it is, in fractions of the window (0 to 1)'],
    ['info `scale`, `opacity`', 'the player\'s size (1 is 100%) and opacity (0 to 1)'],
], since=3)
group('text', 'Text: KeroTextStyleV1, flags and fonts', '`KEROSENE_TEXT_STYLE(size, color)` makes a style with everything else at its default.', ['Name', 'Means'], [
    ['`font`', 'a `KEROSENE_FONT_*` or one `font_load` gave'],
    ['`font_size`, `color`', 'units (24 is a menu row\'s text), `0xRRGGBBAA`'],
    ['`flags`', 'one horizontal and one vertical alignment, then any effects (below)'],
    ['`max_width`, `max_lines`', 'for `WRAP` and `ELLIPSIS`: the width in units (0: no limit); at most this many lines, the last cut with "..." (0: no limit)'],
    ['`line_height`', 'line to line, times `font_size` (0: 1.25 with `WRAP`, else the font\'s own)'],
    ['`effect_color`, `effect_size`', 'the shadow\'s or outline\'s colour (0: black, a little more see-through than the text) and offset or width in units (0: `font_size` / 14, and at least one window pixel)'],
    ['`letter_spacing`', 'units between letters (Pricedown and `font_load` fonts)'],
    ['`KEROSENE_TEXT_LEFT`, `_CENTER`, `_RIGHT`', 'x is the text\'s left edge, middle or right edge'],
    ['`KEROSENE_TEXT_TOP`, `_MIDDLE`, `_BASELINE`, `_BOTTOM`', 'y is the top of the line, the middle of the capitals (centre text in a box), the line letters sit on, or the bottom of the last line'],
    ['`KEROSENE_TEXT_SHADOW`, `_OUTLINE`', 'a shadow (the text once more, down and to the right); an outline all round (reads on anything)'],
    ['`KEROSENE_TEXT_WRAP`, `_ELLIPSIS`', 'broken into lines within `max_width`; cut to fit with "..." (`draw_text_ex` and `measure_text`)'],
    ['`KEROSENE_FONT_DEFAULT`', 'Segoe UI Semibold, the menu\'s (any language)'],
    ['`KEROSENE_FONT_IMPACT`, `_CONDENSED`, `_SEMICONDENSED`, `_LIGHT`, `_SERIF`', 'Impact; Bahnschrift Bold Condensed (numbers, speedometers), SemiBold SemiCondensed, Light; Georgia'],
    ['`KEROSENE_FONT_PRICEDOWN`, `_PRICEDOWN_GOLD`', 'the game\'s own Pricedown, white or gold (Latin letters with accents, and Cyrillic, drawn in their own colours: alpha still fades them); the default font when it can\'t be had'],
], since=3)
group('box', 'Panels: KeroBoxStyleV1', 'For `draw_box`. Every field but `size` may be 0: nothing of that part.', ['Field', 'Means'], [
    ['`fill`, `fill_to`, `horizontal`', 'the inside; a gradient to `fill_to` if its alpha isn\'t 00, top to bottom (or left to right with `horizontal`)'],
    ['`radius`', 'rounded corners, units'],
    ['`border`, `border_width`', 'the border\'s colour, and width in units (0 with a border: 1)'],
    ['`shadow`, `shadow_size`', 'a soft shadow under the box, and how far it spreads in units (0 with a shadow: 8)'],
    ['`shadow_x`, `shadow_y`', 'the shadow\'s offset, units'],
], since=3)
group('hotkeys', 'Hotkeys: KeroHotkeyDescV1, KeroHotkeyInfoV1 and flags', 'Set `size` to `sizeof` the struct first.', ['Name', 'Means'], [
    ['desc `id`', 'yours alone among your hotkeys: the player\'s choice is kept under it'],
    ['desc `name`, `description`', 'its row in Settings > Hotkeys > Addon Hotkeys (`description` may be NULL)'],
    ['desc `key`, `mods`', 'the default key, a virtual-key code (0: none), with `KEROSENE_MOD_CTRL`, `KEROSENE_MOD_ALT`, `KEROSENE_MOD_SHIFT` held (0: the key alone)'],
    ['desc `pad`', 'the default pad combo: two `KEROSENE_PAD_*` (0: none)'],
    ['desc `flags`', '`KEROSENE_HOTKEY_*`, below'],
    ['desc `callback`, `user`', 'your `KeroHotkeyFn` (may be NULL: then read `hotkey_state`)'],
    ['`KEROSENE_HOTKEY_IN_MENU`', 'also while Kerosene\'s menu is open'],
    ['`KEROSENE_HOTKEY_KEEP_FROM_GAME`', 'its key doesn\'t reach the game (a combination: while its modifiers are held)'],
    ['`KEROSENE_HOTKEY_ON_FOOT`, `_IN_VEHICLE`', 'only on foot, only in a vehicle (neither: both)'],
    ['`KEROSENE_HOTKEY_RELEASE`, `_REPEAT`', 'your callback is also told `KEROSENE_HOTKEY_UP`; it runs again while held (`KEROSENE_HOTKEY_REPEATED`)'],
    ['`KEROSENE_HOTKEY_OFF_BY_DEFAULT`', 'no key and no combo until the player picks one (Right on its row puts yours on it)'],
    ['`KEROSENE_HOTKEY_DOWN`, `_UP`, `_REPEATED`', 'what your callback is told'],
    ['info `key`, `mods`, `pad`', 'what the player has it on now (0: none)'],
    ['info `enabled`', 'your own switch (`hotkey_set_enabled`)'],
    ['info `key_text`, `pad_text`', 'their names to show: "Ctrl+F6", "RB + Left" (in the labels of the pad in use: "R1 + Left"); "" for none'],
], since=3)
group('input', 'Input: state bits, pad and mouse', '`key_state` and `hotkey_state` return the `KEROSENE_INPUT_*` bits; `pad_state` fills a `KeroPadStateV1` ("pad" below) and `mouse_state` a `KeroMouseStateV1` ("mouse"): set its `size` first.', ['Name', 'Means'], [
    ['`KEROSENE_INPUT_DOWN`', 'held'],
    ['`KEROSENE_INPUT_PRESSED`, `_RELEASED`', 'went down, came up, this frame (both: pressed and let go within one frame)'],
    ['`KEROSENE_INPUT_REPEATED`', 'a held key\'s typing repeat'],
    ['`KEROSENE_PAD_UP`, `_DOWN`, `_LEFT`, `_RIGHT`', 'the d-pad'],
    ['`KEROSENE_PAD_A`, `_B`, `_X`, `_Y`', 'the face buttons (Cross, Circle, Square, Triangle on PlayStation)'],
    ['`KEROSENE_PAD_LB`, `_RB`, `_LT`, `_RT`', 'bumpers, and triggers pulled past half way'],
    ['`KEROSENE_PAD_START`, `_BACK`, `_L3`, `_R3`', 'Start, Back (View), the sticks pressed in'],
    ['`KEROSENE_PAD_KIND_NONE`, `_XBOX`, `_PLAYSTATION`, `_NINTENDO`', 'which labels to show'],
    ['pad `connected`, `kind`, `in_use`', 'a pad is read (the game is in front, or in plain view behind another program); its kind; the player\'s last press was on it (show pad prompts)'],
    ['pad `buttons`, `pressed`, `released`', '`KEROSENE_PAD_*` held, went down this frame, came up'],
    ['pad `left_x`, `left_y`, `right_x`, `right_y`', 'the sticks, -1 to 1, right and up positive, small movements (the dead zone) read as 0'],
    ['pad `left_trigger`, `right_trigger`', '0 to 1'],
    ['`KEROSENE_MOUSE_LEFT`, `_RIGHT`, `_MIDDLE`', 'mouse buttons'],
    ['mouse `inside`', 'the game\'s window is in front and the pointer is over it'],
    ['mouse `x`, `y`', 'the pointer, 0 to 1 of the window (outside: past those)'],
    ['mouse `dx`, `dy`', 'how far it moved since the last frame, window pixels'],
    ['mouse `buttons`, `pressed`, `released`, `wheel`', '`KEROSENE_MOUSE_*` held, went down, came up; wheel notches this frame (+ away from you)'],
    ['`KEROSENE_CAPTURE_KEYBOARD`', '`input_capture`: every key (Key Bindings and other addons\' hotkeys wait; yours and Kerosene\'s work)'],
    ['`KEROSENE_CAPTURE_PAD`, `_PAD_NAV`', 'every pad button, both sticks and the triggers; or only the d-pad, A and B'],
    ['`KEROSENE_CAPTURE_MOUSE`', 'clicks and the wheel over the game\'s window (needs ViceHook 0.12.0)'],
], since=3)
group('services', 'Services and dependencies', 'What one addon offers another, and what it needs. Set a struct\'s `size` to `sizeof` it first.', ['Name', 'Means'], [
    ['`KEROSENE_ADDON_REQUIRES(...)`', 'the addons you need: one string each (`"io.x.lib >= 1.2"`, `"? id"` optional, `"! id"` can\'t run beside it), at file scope'],
    ['`KeroCallV1`', 'what your service gets: `size`, `name` (the service called), `json` (its arguments, `json_length` bytes), `caller` (an addon id, or `""` from a ViceHook plugin or Lua mod)'],
    ['`KeroServiceInfoV1`', '`service_info` fills it: `kind`, `provider` (its addon id), `version` (that addon\'s)'],
    ['`KEROSENE_SERVICE_FUNCTION`, `KEROSENE_SERVICE_INTERFACE`', 'what a service is: called with `call`, or a pointer from `get_interface`'],
    ['`KeroAddonStatusV1`', '`addon_info` fills it: `state`, `name`, `version`'],
    ['`KEROSENE_ADDON_RUNNING`, `KEROSENE_ADDON_WAITING`, `KEROSENE_ADDON_OFF`, `KEROSENE_ADDON_FAILED`', 'an addon\'s state: running; on, but waiting for what it needs; switched off; faulted, or its init failed'],
    ['`KEROSENE_STOPPED_OFF`, `KEROSENE_STOPPED_FAULTED`, `KEROSENE_STOPPED_WAITING`, `KEROSENE_STOPPED_GONE`', 'why an addon stopped (`KeroAddonEventV1.reason`): switched off (or removed); too many faults; something it needs stopped (it comes back with it); its .asi was unloaded, or it called `unregister_addon`'],
    ['`KEROSENE_INIT_DEPENDENCY`', '`init_reason`: started again because an addon you require is back'],
], since=3)
group('workshop', 'The Workshop: KeroWorkshopInfoV1', '`get_workshop_info` fills it (set its `size` first).', ['Name', 'Means'], [
    ['`flags`', '`KEROSENE_WORKSHOP_*`, below'],
    ['`installed_version`', 'what the Workshop installed ("" if it didn\'t)'],
    ['`latest_version`', 'the newest on the Workshop ("" if it isn\'t listed, or the list hasn\'t loaded)'],
    ['`KEROSENE_WORKSHOP_INSTALLED`', 'the Workshop installed this addon (not copied in by hand)'],
    ['`KEROSENE_WORKSHOP_LISTED`', 'the Workshop lists it'],
    ['`KEROSENE_WORKSHOP_UPDATE_AVAILABLE`', 'a newer version is on the Workshop'],
    ['`KEROSENE_WORKSHOP_UPDATE_STAGED`', 'a newer version is in place: it starts at the next plugin reload'],
    ['`KEROSENE_WORKSHOP_REVOKED`', 'the installed version was taken off the Workshop (Kerosene switches it off)'],
], since=3)
group('handling', 'Vehicles: handling fields', 'What `vehicle_handling_get`, `vehicle_handling_set` and `vehicle_handling_reset` work on. A number outside the range is `KEROSENE_BAD_ARG`.', ['Constant', 'Means', 'Range'], [
    ['`KEROSENE_HANDLING_ALL`', 'only for `vehicle_handling_reset`: all the handling you set on that car', ''],
    ['`KEROSENE_HANDLING_MASS`', 'its weight in kg. A sports car has about 1500', '10 to 500000'],
    ['`KEROSENE_HANDLING_GRIP`', 'its tires\' grip: lower slides more and stops later. Usually about 1', '0.01 to 9'],
    ['`KEROSENE_HANDLING_GRIP_BALANCE`', 'how the grip is split front to back. Usually about 0.5', '0 to 1'],
    ['`KEROSENE_HANDLING_BRAKES`', 'the brakes\' strength. Usually about 0.5', '0.01 to 9'],
    ['`KEROSENE_HANDLING_BRAKE_BALANCE`', 'how the brakes are split front to back (needs ViceHook 0.30.0)', '0 to 1'],
    ['`KEROSENE_HANDLING_HANDBRAKE`', 'the handbrake\'s strength. Usually about 0.5', '0.01 to 9'],
    ['`KEROSENE_HANDLING_STEERING`', 'how far the front wheels turn, in radians. Usually about 0.7', '0.01 to 1.5'],
    ['`KEROSENE_HANDLING_GEAR_COUNT`', 'how many gears it has, reverse included', 'can only be read'],
    ['`KEROSENE_HANDLING_GEAR(n)`', 'the ratio of gear n: 0 is reverse, 1 the first gear, up to the gear count less 1. Higher pulls harder and runs out of revs sooner (`KEROSENE_HANDLING_GEAR_RATIO` is the first of them)', 'reverse -50 to -0.05, the others 0.05 to 50'],
], since=4)
group('markers', 'Map markers: kinds, colors and icons', 'For `marker_add` and `marker_add_entity` (the kind) and `marker_look` (icon and color).', ['Constant', 'Means'], [
    ['`KEROSENE_MARKER_KIND_PIN`', 'kind: the green pin'],
    ['`KEROSENE_MARKER_KIND_DOT`', 'kind: a small blue dot. On the minimap it stays a dot whatever icon you give it'],
    ['`KEROSENE_MARKER_KIND_OBJECTIVE`', 'kind: the pink dot of a mission\'s objective'],
    ['`KEROSENE_MARKER_KIND_ICON`', 'kind: the one to give an icon; a house until then. The big map lists it with the safehouses'],
    ['`KEROSENE_MARKER_COLOR_KEEP`, `KEROSENE_MARKER_COLOR_OWN`', 'color: as it is now (0); back to the one it was made with'],
    ['`KEROSENE_MARKER_COLOR_RED`, `_GREEN`, `_LIGHT_BLUE`, `_YELLOW`, `_GOLD`, `_ORANGE`, `_PURPLE`, `_PINK`, `_WHITE`, `_GREY`', 'color: the game\'s own'],
    ['`KEROSENE_MARKER_ICON_KEEP`', 'icon: as it is now (0)'],
    ['`KEROSENE_MARKER_ICON_ATTENTION`, `_BANK`, `_BOAT`, `_CAR`, `_CASH`, `_GARAGE`, `_HOUSE`, `_LOCK`, `_PLANE`, `_TAXI`', 'icon: some of the game\'s own. Another one is the joaat of its name in lower case'],
], since=4)
group('messages', 'The game\'s own messages: kinds, KeroGameOptionsV1 and KeroGameInfoV1', 'For `game_show`, `game_hide`, `game_poll` and `game_info`. Set a struct\'s `size` to `sizeof` it first. In the options 0 and NULL are the usual way, and one that isn\'t for that kind is ignored. Texts are UTF-8 and never cut: a longer one is `KEROSENE_BAD_ARG`.', ['Name', 'Means'], [
    ['`KEROSENE_GAME_ALL`', 'only for `game_hide`: everything of yours'],
    ['`KEROSENE_GAME_OBJECTIVE`', 'kind: the line at the bottom that says what to do'],
    ['`KEROSENE_GAME_HINT`', 'kind: the box in the corner, with or without a title'],
    ['`KEROSENE_GAME_SUBTITLE`', 'kind: a line of speech'],
    ['`KEROSENE_GAME_NOTICE`', 'kind: a short line, like the game\'s tips'],
    ['`KEROSENE_GAME_PROMPT`', 'kind: a button and what it does, which the player can press'],
    ['`KEROSENE_GAME_ALERT`', 'kind: a pop-up in the middle of the screen with 1 to 4 buttons'],
    ['`KEROSENE_GAME_BUTTON_A`, `_B`, `_X`, `_Y`', 'which prompt, by its button on a pad: 1 to 4 (options `place`, and the place of `game_hide`, `game_poll` and `game_info`)'],
    ['`KEROSENE_GAME_LOOK_TIP`, `_TOAST`', 'a notice\'s look: like the game\'s tips; a small pop-up line, which the game doesn\'t always take'],
    ['`KEROSENE_GAME_TEXT_MAX`', '255 bytes: an objective, hint, notice or prompt, and a hint\'s title'],
    ['`KEROSENE_GAME_SUBTITLE_MAX`', '511 bytes'],
    ['`KEROSENE_GAME_ALERT_MAX`, `_ALERT_TITLE_MAX`, `_ALERT_BUTTON_MAX`', 'a pop-up\'s text 4095 bytes, its title 127, each button 63'],
    ['options `seconds`', 'how long it stays: 1 to 3600, a hint or a notice up to 60, a subtitle up to 30 (0: an objective, a prompt and a pop-up until you hide them, the others 4 to 15 s, by their length)'],
    ['options `title`', 'a hint\'s (NULL: none) or a pop-up\'s (NULL: your addon\'s name)'],
    ['options `buttons`', 'a pop-up\'s, 1 to 4 lines: `"Yes\\nNo"` (NULL: one that says Back)'],
    ['options `place`', 'a prompt\'s button (0: A), or a notice\'s place, 1 to 3 (0: a free one, else your oldest one\'s)'],
    ['options `look`', 'a notice\'s: `KEROSENE_GAME_LOOK_*`'],
    ['options `action`', '**experimental**, a prompt\'s: another control of the game, as the joaat of its name in lower case (0: the button\'s own). Only the four buttons are known to work'],
    ['info `up`, `covered`', '1: you have one there; another addon\'s is shown instead, and yours is back when that one goes'],
    ['info `in_game`', '1: the game says it has it. 0: it doesn\'t (yet, or any more). -1: it can\'t be asked (a subtitle)'],
    ['info `seconds_left`', '0: until you hide it, or you have none'],
    ['info `line`', 'for the objective: what the line says now, the game\'s own too. "" for the others'],
], since=4)
group('world', 'Sounds, the world and the picture', 'Set a struct\'s `size` to `sizeof` it first: `KeroSoundOptionsV1 o = {sizeof o};`. In options, 0 and NULL are the usual way.', ['Name', 'Means'], [
    ['`KeroSoundOptionsV1`', 'for `sound_play_at`: `volume` (0: full), `range` in metres (0: 40), `loop`, `entity` (zeros: none)'],
    ['`KEROSENE_SOUND_EVERYWHERE`', 'a `range`: the same everywhere'],
    ['`KEROSENE_STATION_SYMPHONY`', 'the game\'s Symphony FM, for `radio_station_tune`. Any station of the game\'s is the joaat of its name in lower case'],
    ['`KeroWorldOptionsV1`', 'for `world_list`: `radius` in metres (0: all), `at` (NULL: the player), `owner` (NULL: any)'],
    ['`KeroSpawnBudgetV1`', 'from `spawn_budget`: `left` (how many more you can spawn now), `yours`, `share` (the most you may have), `all` (everyone\'s), `most` (where addons are stopped; 0: nowhere)'],
    ['`KEROSENE_ENTITY_PICKUP`', 'a kind for `world_list` only'],
    ['`KEROSENE_PICTURE_EXPOSURE`, `KEROSENE_PICTURE_SUNLIGHT`', 'names for `picture_value_get`, `_set` and `_clear`'],
    ['`KEROSENE_PRESET_NONE`, `_WAITING`, `_ON`, `_COVERED`', 'what `picture_preset_state` answers: 0 to 3'],
], since=4)
group('bodies', 'Bodies and clothes: KeroBodyPartV1 and KeroWornV1', '`ped_body_info` fills the first (set its `size` first), and `ped_worn_list` an array of the second, which has no `size`.', ['Name', 'Means'], [
    ['`KeroBodyPartV1`: `name`', 'the part, for the other `ped_body_` calls: `"belly_fat"`'],
    ['`KeroBodyPartV1`: `low`, `high`', 'the lowest and the highest number `ped_body_set` takes for it'],
    ['`KeroWornV1`: `item`', 'the piece, for `ped_worn_equip` and `ped_worn_remove`'],
    ['`KeroWornV1`: `slot`', 'where it is worn, for `ped_worn_remove`: `"hats"`. "" when Kerosene has no name for it: then it can only be read'],
    ['`KeroWornV1`: `category`', 'the same slot as a number: the joaat of its name'],
], since=4)
group('values', 'Live game values: KeroGameValueV1', '`game_value_info` fills it (set its `size` first).', ['Name', 'Means'], [
    ['`name`', 'the value, for the other `game_value_` calls: `"vehicle.rpm"`'],
    ['`on`', 'whose it is, a `KEROSENE_VALUE_*`'],
    ['`KEROSENE_VALUE_WORLD`, `_VEHICLE`, `_PED`', '0: the world\'s, so give NULL for the entity. 1: give a vehicle. 2: give a ped'],
    ['`can_set`', '1: it can be set. 0: it can only be read'],
    ['`whole`', '1: always a whole number, and `game_value_set` takes no other'],
    ['`low`, `high`', 'the lowest and the highest number `game_value_set` takes. Both 0 when it can only be read'],
], since=4)
group('phone', 'Apps on the phone: KeroPhoneAppDescV1 and KeroPhoneEventV1', '`phone_app_add` takes the first (set its `size` first). Your event function gets the second.', ['Name', 'Means'], [
    ['desc `id`', 'yours alone among your apps: 1 to 32 letters, digits, `.` `_` `-`'],
    ['desc `name`', 'shown under the icon while the player is on your tile, up to 63 bytes'],
    ['desc `icon`', 'a `KEROSENE_PHONE_ICON_*`, or the name64 of another of the game\'s UI pictures (0: the plain one)'],
    ['desc `redraw_hz`', 'draws a second while it\'s open: 0 is every frame'],
    ['desc `draw`, `event`, `user`', 'your `KeroHudDrawFn`, your `KeroPhoneEventFn` (may be NULL), and what both get back'],
    ['desc `flags`', '0'],
    ['`KEROSENE_PHONE_ICON_PLAIN`', 'icon: a plain gray tile'],
    ['`KEROSENE_PHONE_ICON_CAMERA`, `_GALLERY`, `_NEWS`, `_WEATHER`', 'icon: the game\'s own'],
    ['`KEROSENE_PHONE_WIDTH`, `KEROSENE_PHONE_HEIGHT`', 'the size of the phone\'s screen in units: 512 and 1024'],
    ['event `app`', 'which of your apps'],
    ['event `event`', 'what happened: one of the next three rows'],
    ['`KEROSENE_PHONE_OPENED`, `KEROSENE_PHONE_CLOSED`', '1, 2: it\'s on the phone\'s screen now; it isn\'t any more'],
    ['`KEROSENE_PHONE_UP`, `_DOWN`, `_LEFT`, `_RIGHT`', '3 to 6: the d-pad or the arrow keys'],
    ['`KEROSENE_PHONE_SELECT`, `KEROSENE_PHONE_BACK`', '7: A, or Enter. 8: B, or Backspace'],
    ['`KEROSENE_PHONE_IS_CLOSED`, `KEROSENE_PHONE_IS_OPEN`, `KEROSENE_PHONE_IS_YOURS`', 'what `phone_is_open` answers: 0, 1, or 2 when one of your apps is on the screen'],
], since=4)
group('weapons', 'Weapons: KeroWeaponV1', '`weapon_ammo_get` fills one, and `weapon_list` an array of them. It has no `size`.', ['Name', 'Means'], [
    ['`weapon`', 'its number, for the other weapon calls'],
    ['`in_hand`', '1: the ped holds it now'],
    ['`magazine`, `rounds`, `total`', 'how many its magazine holds, how many are in it now, and those and the spare ones together'],
    ['`name[64]`', 'its name in the player\'s language. "" when Kerosene has none'],
    ['`KEROSENE_WEAPON_IN_HAND`, `KEROSENE_WEAPON_REPLACE`', 'flags of `weapon_give`, 1 and 2: into the ped\'s hands; and with no room the game takes one of its kind away for it, for good'],
    ['`KEROSENE_AMMO_KEEP`', '-1, for `weapon_ammo_set`: leave this number as it is'],
    ['`KEROSENE_WEAPON_SPREAD`', 'stat 1: how far the bullets scatter. 0: they go where you aim'],
    ['`KEROSENE_WEAPON_BLOOM`, `KEROSENE_WEAPON_BLOOM_TIME`', 'stats 2 and 3: how wide the aim circle can get while you shoot, and how long it stays wide'],
    ['`KEROSENE_WEAPON_RECOVERY`', 'stat 4: how fast it gets small again'],
], since=4)
group('screenshots', 'Screenshots', 'What `screenshot_state` answers.', ['Name', 'Value', 'Means'], [
    ['`KEROSENE_SHOT_WAITING`', '0', 'it is being saved'],
    ['`KEROSENE_SHOT_SAVED`', '1', 'the file is complete'],
    ['`KEROSENE_SHOT_FAILED`', '-1', 'it wasn\'t written, or that\'s no screenshot of yours (only your last 16 are remembered)'],
], since=4)

CODES = [
    ['0', '`KEROSENE_OK`', 'It worked'],
    ['1', '`KEROSENE_ERROR`', 'Something failed: `ViceHook.log` says what'],
    ['2', '`KEROSENE_BAD_ARG`', 'A null or out-of-range argument (a model of the wrong kind, a name or JSON `emit_event` or `call` won\'t take, a struct whose `size` isn\'t set); (1.4) a message that\'s too long or not UTF-8, a game value that can only be read, a part of the body where a piece of clothing is asked for, or a path that can\'t be a screenshot\'s'],
    ['3', '`KEROSENE_BAD_HANDLE`', 'That page, row, widget, picture, hotkey or entity isn\'t yours, or is gone (`call_reply`: not inside that call); (1.4) that vehicle or ped is gone, or is something else'],
    ['4', '`KEROSENE_QUEUE_FULL`', 'Too many of your jobs, or too many named events, wait: try again next frame'],
    ['5', '`KEROSENE_UNSUPPORTED_ABI`', 'Return it from `kerosene_addon_init` when the API is one you weren\'t built for'],
    ['6', '`KEROSENE_DUPLICATE_ID`', '(1.3) A service of that name is published already. (An addon whose id another loaded addon has isn\'t started at all: the log says so)'],
    ['7', '`KEROSENE_LIMIT`', 'A limit was reached (Addon Settings > Limits), a buffer was too small (`get_data_dir`), or 16 service calls ran inside each other; (1.4) what all addons share is used up (Shared Limits), too many new messages, sounds, stations or changes of clothes came at once (`game_show`, `sound_play_at`, `radio_station_add`, `ped_worn_equip`, `ped_worn_remove`), too many of your screenshots are still being saved, the ped has no room for that weapon (`weapon_give`), or a buffer was too small (`get_game_dir`, `get_tools_dir`, `vehicle_plate_get`, `entity_owner_get`)'],
    ['8', '`KEROSENE_NOT_ACTIVE`', 'Your addon is off, faulted or going away (`open_workshop_page`: the Workshop is off)'],
    ['9', '`KEROSENE_NOT_IN_JOB`', '(1.2) A spawn call made outside one of your jobs; (1.4) `weapon_give` or `wheel_item_add` too'],
    ['10', '`KEROSENE_NOT_FOUND`', '(1.3) No running addon offers that service, or no such addon is installed; (1.4) the game\'s folder isn\'t known yet (`get_game_dir`), the car has no plate text (`vehicle_plate_get`), your sound file or folder of songs isn\'t there, nobody owns that (`entity_owner_get`), this game has no such picture name, the ped hasn\'t got that body part, bone or piece of clothing (always when you change a child), there\'s no game value of that name, an index is past the end (`ped_body_info`, `game_value_info`), or the ped or the game has no such weapon'],
    ['11', '`KEROSENE_BUSY`', '(1.4) The player\'s own setting in Kerosene has it now, and that one wins: nothing of yours was changed. `weapon_give`, `wheel_item_add`: the ped owns that weapon, but it\'s in their weapon locker'],
    ['100+', '(yours)', '(1.3) A service\'s own answer: anything from 100 up is the service\'s to mean (its header says what)'],
]

def md_table(header, rows):
    out = ['| ' + ' | '.join(header) + ' |', '|' + '---|' * len(header)]
    out += ['| ' + ' | '.join(c.replace('|', '\\|') for c in r) + ' |' for r in rows]
    return '\n'.join(out)

def markdown():
    s = ['### Return codes', '', md_table(['Value', 'Name', 'Means'], CODES), '',
         '### Types, flags and constants', '',
         'Everything else `kerosene_addon.h` defines, grouped. The header itself has a comment on every one.', '']
    for gid, title, intro, header, rows, since in G:
        s += ['#### ' + title, '']
        if intro: s += [intro, '']
        s += [md_table(header, rows), '']
    return '\n'.join(s).rstrip() + '\n'

def cell(t):
    out = []
    for i, part in enumerate(html.escape(t, quote=False).split('`')):  # every second part is code
        if i % 2: part = '<code>' + part + '</code>'
        else:
            part = re.sub(r'\*\*(\w[^*]*)\*\*', r'<strong>\1</strong>', part)
            part = re.sub(r'(?<![\w*"])\*(\w[^*]*)\*(?![\w*"])', r'<em>\1</em>', part)
        out.append(part)
    return ''.join(out)

def ts():
    def arr(rows): return '[' + ', '.join('[' + ', '.join(repr(cell(c)) for c in r) + ']' for r in rows) + ']'
    out = ['// Made by Kerosene\'s tools/addon_api_ref.py ts, from the same data as docs/ADDONS.md\'s reference: edit it there.',
           'export const codesRef: string[][] = ' + arr(CODES) + ';',
           '// since: the addon API minor version a group came in; a row that starts "(1.3)" came in 1.3, and what follows',
           '// "; (1.4)" inside a cell is about 1.4.',
           'export const typesRef: { id: string; title: string; intro: string; since: number; head: string[]; rows: string[][] }[] = [']
    for gid, title, intro, header, rows, since in G:
        out.append('  { id: %r, title: %r, intro: %r, since: %d, head: %s, rows: %s },' % (gid, title, cell(intro), since, repr(header), arr(rows)))
    out.append('];')
    return '\n'.join(out) + '\n'

sys.stdout.reconfigure(encoding='utf-8', newline='\n')  # the same on Windows
print(markdown() if sys.argv[1:] == ['md'] else ts(), end='')
