# The addon API's return codes, types, flags and constants, written once (0.13.5): makes the "Return codes" and "Types,
# flags and constants" sections of docs/ADDONS.md and the website's src/data/addonApiRef.ts (Docs > Addons), so the two
# never differ. Text uses `code` marks; the website gets them as <code>. When kerosene_addon.h gains something, add it
# here, then:
#   python3 tools/addon_api_ref.py md     the Markdown, for docs/ADDONS.md (from "### Return codes" to "### Settings")
#   python3 tools/addon_api_ref.py ts     the website's src/data/addonApiRef.ts
import html, re, sys

G = []  # (id, title, intro, header, rows)
def group(gid, title, intro, header, rows, since=0): G.append((gid, title, intro, header, rows, since))  # since: the API minor it came in

group('handles', 'Handles', 'Numbers Kerosene gives you for the things you make. 0 means none (or the call failed). They are only valid for your addon, until it stops.',
      ['Type', 'Is'], [
    ['`KeroMenu`', 'a page (`menu_create`)'],
    ['`KeroItem`', 'a row (`add_*`); a removed row\'s handle is never reused'],
    ['`KeroHud`', '(1.3) a HUD widget (`hud_create`)'],
    ['`KeroTexture`', '(1.3) a picture (`texture_load`, `texture_create`)'],
    ['`KeroFont`', '(1.3) a font: a `KEROSENE_FONT_*` or one `font_load` gave'],
    ['`KeroHotkey`', '(1.3) a hotkey (`register_hotkey`)'],
])
group('callbacks', 'Your functions', 'The functions you hand Kerosene. Every one gets your `user` pointer back first. All run on the menu fiber and must return quickly, except a job, which runs on the worker fiber and may `WAIT`. In C, declare them `KEROSENE_CALL` (on 64-bit Windows a plain function is the same).',
      ['Type', 'Called', 'With'], [
    ['`KeroActionFn`', 'a button is pressed (`add_action`)', '`(user)`'],
    ['`KeroToggleFn`', 'a switch changes (`add_toggle`)', '`(user, value)`: 0 or 1'],
    ['`KeroIntFn`', 'a whole number or a list changes (`add_int`, `add_list`)', '`(user, value)`: the number, or the list\'s index'],
    ['`KeroFloatFn`', 'a decimal number changes (`add_float`)', '`(user, value)`'],
    ['`KeroStringFn`', 'text is typed and confirmed (`add_text_input`)', '`(user, text)`: UTF-8, up to 128 characters'],
    ['`KeroTextFn`', 'a live row is drawn (`add_info`)', '`(user, out, capacity)`: write its text into `out`, UTF-8, ending in a 0'],
    ['`KeroTickFn`', 'every frame (`register_tick`)', '`(user, dt_seconds)`: seconds since the last frame'],
    ['`KeroJobFn`', 'on the worker fiber (`post_job`)', '`(user)`: may `WAIT`'],
    ['`KeroEventFn`', 'an event arrives (`subscribe`, `subscribe_named`)', '`(user, event)`: a `KeroEventV1`'],
    ['`KeroHudDrawFn`', '(1.3) a widget draws (`hud_create`)', '`(user, frame)`: a `KeroHudFrameV1`'],
    ['`KeroHotkeyFn`', '(1.3) a hotkey is pressed (`register_hotkey`)', '`(user, hotkey, event)`: `KEROSENE_HOTKEY_DOWN`, `_UP` (with `RELEASE`) or `_REPEATED` (with `REPEAT`)'],
    ['`KeroServiceFn`', '(1.3) another addon calls your service (`publish`)', '`(user, call)`: a `KeroCallV1`; return `KEROSENE_OK`, an error, or a code of your own of 100 or more'],
])
group('table', 'What Kerosene tells you', 'Fields of the API table (`KeroseneApiV1`) besides its calls, and of your `KeroseneAddonInfoV1`.',
      ['Field', 'Means'], [
    ['`api->size`', 'how big this Kerosene\'s table is: `KEROSENE_API_HAS(api, call)` checks it for you'],
    ['`api->abi_major`, `abi_minor`', 'the addon API this Kerosene has (1.3 in 0.13.5)'],
    ['`KEROSENE_ADDON_ABI_MAJOR`, `KEROSENE_ADDON_ABI_MINOR`', 'the API your copy of `kerosene_addon.h` describes'],
    ['`api->init_reason`', '`KEROSENE_INIT_FIRST_START`; `KEROSENE_INIT_REENABLED` when the player switched your addon (or all addons) back on; (1.3) `KEROSENE_INIT_DEPENDENCY` when an addon you require stopped and is back. `KEROSENE_INIT_KEROSENE_RELOAD` and `KEROSENE_INIT_OWNERSHIP_CHANGE` are reserved: not sent yet'],
    ['`api->kerosene_version`', 'Kerosene\'s version as text, such as `"0.14.0-alpha"`'],
    ['`api->kerosene_major`, `kerosene_minor`, `kerosene_patch`', 'the same as numbers'],
    ['`api->game_build`', 'the game\'s build number'],
    ['`api->context`', 'pass it first to every call'],
    ['`KeroseneAddonInfoV1`: `abi_major`, `abi_minor`', 'the API you were built for: `abi_minor` is the oldest you need'],
    ['`KeroseneAddonInfoV1`: `id`, `name`, `version`', 'yours (up to 64, 96 and 32 characters)'],
    ['`KeroseneAddonInfoV1`: `flags`', 'leave it 0'],
])
group('text-limits', 'Text and count limits', 'Longer text is cut. The page, row and subscription counts are the defaults of limits the player can change in Addon Settings > Limits.',
      ['Constant', 'Value'], [
    ['`KEROSENE_MAX_ID`', '64 characters (your id, a widget\'s or hotkey\'s id)'],
    ['`KEROSENE_MAX_LABEL`', '96 (labels, names)'],
    ['`KEROSENE_MAX_DESCRIPTION`', '512'],
    ['`KEROSENE_MAX_OPTION`, `KEROSENE_MAX_OPTIONS`', '96 per list option, 128 options per list'],
    ['`KEROSENE_MAX_TEXT`', '128 (typed text)'],
    ['`KEROSENE_MAX_MENUS`, `KEROSENE_MAX_ITEMS_PER_MENU`', '32 pages, 128 rows shown per page'],
    ['`KEROSENE_MAX_SUBSCRIPTIONS`', '32 event subscriptions'],
    ['`KEROSENE_MAX_REQUIRE`, `KEROSENE_MAX_REQUIRES`', '(1.3) 128 bytes a requirement line (127 characters), 32 lines'],
])
group('small', 'Small sets', '', ['Constants', 'For'], [
    ['`KEROSENE_BADGE_NONE`, `KEROSENE_BADGE_EXP`, `KEROSENE_BADGE_NA`', '`item_set_badge`: no badge, EXP, N/A'],
    ['`KEROSENE_LOG_INFO`, `KEROSENE_LOG_WARNING`, `KEROSENE_LOG_ERROR`', '`log`'],
    ['`KEROSENE_DATA_VEHICLE`, `KEROSENE_DATA_PED`, `KEROSENE_DATA_SCENARIO`', '`add_data`'],
    ['`KEROSENE_ENTITY_PED`, `KEROSENE_ENTITY_VEHICLE`, `KEROSENE_ENTITY_OBJECT`', '`model_kind` (or -1: no such model), `KeroEntitySpawnedV1.kind` (never an object)'],
    ['`KEROSENE_STATE_MENU_OPEN`, `KEROSENE_STATE_CLEAN_MODE`, `KEROSENE_STATE_HIDDEN_FROM_CAPTURE`', '`get_state`: the menu is open; clean recording mode is on (draw nothing of your own); Kerosene is hidden from screen capture'],
])
group('events', 'Events and their data', 'Your event function gets a `KeroEventV1`: `type` (a `KEROSENE_EVENT_*`), `time` (seconds, Kerosene\'s clock), and `data` / `data_size`: cast `data` to the struct below. It is valid only during the call.',
      ['Struct', 'Fields'], [
    ['`KeroEntitySpawnedV1`', '`kind` (`KEROSENE_ENTITY_PED` or `_VEHICLE`), `model` (its key), `entity[2]` (the game\'s 16-byte reference)'],
    ['`KeroModelChangedV1`', '`old_model`, `new_model`'],
    ['`KeroTeleportedV1`', '`x`, `y`, `z`, `water` (1 on a water surface)'],
    ['`KeroCleanModeV1`', '`on` (1: clean recording mode is on)'],
    ['`KeroAddonUpdateV1`', '(1.3) `id`, `version`: whose update is in place (check it\'s yours)'],
    ['`KeroPlayerEventV1`', '(1.3) `ped[2]`, `model`'],
    ['`KeroVehicleEventV1`', '(1.3) `vehicle[2]` (left: it may be gone already), `model` (0 if not known), `driver` (1 in, or leaving, the driver\'s seat)'],
    ['`KeroWantedEventV1`', '(1.3) `level` (stars now, 0 to 6), `was`'],
    ['`KeroNamedEventV1`', '(1.3) `name`, `json` (`json_length` bytes, then a 0), `sender` (an addon id, or `""` from a ViceHook plugin or Lua mod)'],
    ['`KeroAddonEventV1`', '(1.3) `ADDON_STARTED`, `_STOPPED`: `id`, `name`, `version`, `reason` (stopped: a `KEROSENE_STOPPED_*`)'],
    ['`KeroServiceEventV1`', '(1.3) `SERVICE_ADDED`, `_REMOVED`: `name`, `provider` (its addon id), `kind` (a `KEROSENE_SERVICE_*`)'],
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
    ['`width`, `height`', 'the box, in units (ignored with `KEROSENE_HUD_FULLSCREEN`)'],
    ['`anchor`, `x`, `y`', 'where it starts: a `KEROSENE_ANCHOR_*`, then moved by `x`, `y` units (+ right, + down)'],
    ['`scale`', 'its size at first: 0 or 1 is 100% (the player can pick 25% to 400%)'],
    ['`redraw_hz`', 'draws a second: 0 every frame, 30 smooth, 10 for numbers (ignored with `ON_DEMAND`)'],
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
    ['`line_height`', 'line to line, times `font_size` (0: 1.25)'],
    ['`effect_color`, `effect_size`', 'the shadow\'s or outline\'s colour (0: black) and offset or width in units (0: `font_size` / 14, at least 1)'],
    ['`letter_spacing`', 'units between letters (Pricedown and `font_load` fonts)'],
    ['`KEROSENE_TEXT_LEFT`, `_CENTER`, `_RIGHT`', 'x is the text\'s left edge, middle or right edge'],
    ['`KEROSENE_TEXT_TOP`, `_MIDDLE`, `_BASELINE`, `_BOTTOM`', 'y is the top of the line, the middle of the capitals (centre text in a box), the line letters sit on, or the bottom of the last line'],
    ['`KEROSENE_TEXT_SHADOW`, `_OUTLINE`', 'a soft drop shadow; an outline all round (reads on anything)'],
    ['`KEROSENE_TEXT_WRAP`, `_ELLIPSIS`', 'broken into lines within `max_width`; cut to fit with "..." (`draw_text_ex` and `measure_text`)'],
    ['`KEROSENE_FONT_DEFAULT`', 'Segoe UI Semibold, the menu\'s (any language)'],
    ['`KEROSENE_FONT_IMPACT`, `_CONDENSED`, `_SEMICONDENSED`, `_LIGHT`, `_SERIF`', 'Impact; Bahnschrift Bold Condensed (numbers, speedometers), SemiBold SemiCondensed, Light; Georgia'],
    ['`KEROSENE_FONT_PRICEDOWN`, `_PRICEDOWN_GOLD`', 'Kerosene\'s heading font, white or gold (Latin letters, drawn in their own colours: alpha still fades them)'],
], since=3)
group('box', 'Panels: KeroBoxStyleV1', 'For `draw_box`. Every field but `size` may be 0: nothing of that part.', ['Field', 'Means'], [
    ['`fill`, `fill_to`, `horizontal`', 'the inside; not 0: a gradient to `fill_to`, top to bottom (or left to right with `horizontal`)'],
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
    ['pad `connected`, `kind`, `in_use`', 'a pad is read (and the game is in front); its kind; the player\'s last press was on it (show pad prompts)'],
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
    ['`KEROSENE_CAPTURE_MOUSE`', 'clicks and the wheel over the game\'s window'],
], since=3)
group('services', 'Services and dependencies', 'What one addon offers another, and what it needs. Set a struct\'s `size` to `sizeof` it first.', ['Name', 'Means'], [
    ['`KEROSENE_ADDON_REQUIRES(...)`', 'the addons you need: one string each (`"io.x.lib >= 1.2"`, `"? id"` optional, `"! id"` can\'t run beside it), at file scope'],
    ['`KeroCallV1`', 'what your service gets: `size`, `name` (the service called), `json` (its arguments, `json_length` bytes), `caller` (an addon id, or `""` from a ViceHook plugin or Lua mod)'],
    ['`KeroServiceInfoV1`', '`service_info` fills it: `kind`, `provider` (its addon id), `version` (that addon\'s)'],
    ['`KEROSENE_SERVICE_FUNCTION`, `KEROSENE_SERVICE_INTERFACE`', 'what a service is: called with `call`, or a pointer from `get_interface`'],
    ['`KeroAddonStatusV1`', '`addon_info` fills it: `state`, `name`, `version`'],
    ['`KEROSENE_ADDON_RUNNING`, `KEROSENE_ADDON_WAITING`, `KEROSENE_ADDON_OFF`, `KEROSENE_ADDON_FAILED`', 'an addon\'s state: running; on, but waiting for what it needs; switched off; faulted, or its init failed'],
    ['`KEROSENE_STOPPED_OFF`, `KEROSENE_STOPPED_FAULTED`, `KEROSENE_STOPPED_WAITING`, `KEROSENE_STOPPED_GONE`', 'why an addon stopped (`KeroAddonEventV1.reason`): switched off (or removed); too many faults; something it needs stopped (it comes back with it); its .asi was unloaded'],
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

CODES = [
    ['0', '`KEROSENE_OK`', 'It worked'],
    ['1', '`KEROSENE_ERROR`', 'Something failed: `ViceHook.log` says what'],
    ['2', '`KEROSENE_BAD_ARG`', 'A null or out-of-range argument (a model of the wrong kind, a name or JSON `emit_event` or `call` won\'t take, a struct whose `size` isn\'t set)'],
    ['3', '`KEROSENE_BAD_HANDLE`', 'That page, row, widget, picture, hotkey or entity isn\'t yours, or is gone (`call_reply`: not inside that call)'],
    ['4', '`KEROSENE_QUEUE_FULL`', 'Too many of your jobs, or too many named events, wait: try again next frame'],
    ['5', '`KEROSENE_UNSUPPORTED_ABI`', 'Return it from `kerosene_addon_init` when the API is one you weren\'t built for'],
    ['6', '`KEROSENE_DUPLICATE_ID`', 'Another loaded addon already uses this id, or (1.3) a service of that name is published already'],
    ['7', '`KEROSENE_LIMIT`', 'A limit was reached (Addon Settings > Limits), a buffer was too small (`get_data_dir`), or (1.3) 16 calls ran inside each other'],
    ['8', '`KEROSENE_NOT_ACTIVE`', 'Your addon is off, faulted or going away (`open_workshop_page`: the Workshop is off)'],
    ['9', '`KEROSENE_NOT_IN_JOB`', '(1.2) A spawn call made outside one of your jobs'],
    ['10', '`KEROSENE_NOT_FOUND`', '(1.3) No running addon offers that service, or no such addon is installed'],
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
    t = html.escape(t, quote=False)
    return re.sub(r'`([^`]+)`', r'<code>\1</code>', t)

def ts():
    def arr(rows): return '[' + ', '.join('[' + ', '.join(repr(cell(c)) for c in r) + ']' for r in rows) + ']'
    out = ['// Made by Kerosene\'s tools/addon_api_ref.py ts, from the same data as docs/ADDONS.md\'s reference: edit it there.',
           'export const codesRef: string[][] = ' + arr(CODES) + ';',
           '// since: the addon API minor version a group came in; a row that starts "(1.3)" came in 1.3.',
           'export const typesRef: { id: string; title: string; intro: string; since: number; head: string[]; rows: string[][] }[] = [']
    for gid, title, intro, header, rows, since in G:
        out.append('  { id: %r, title: %r, intro: %r, since: %d, head: %s, rows: %s },' % (gid, title, cell(intro), since, repr(header), arr(rows)))
    out.append('];')
    return '\n'.join(out) + '\n'

print(markdown() if sys.argv[1:] == ['md'] else ts(), end='')
