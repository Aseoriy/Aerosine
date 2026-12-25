// Kerosene - addon API 1.4: apps on the in-game phone. A part of addons.cpp, inside its unnamed namespace.
//
// ViceHook puts a tile of ours on the phone's home screen (undo.cpp keeps it, with the addon as its owner), and the game knows
// nothing else about it: no name, and choosing it opens nothing. The game tells its own phone script which tile has focus and
// when it's chosen. We listen in on that, and put a picture of ours over the phone's screen: the name under the tile, or the app.
// Everything happens in phoneTick, once a frame: an addon's functions are never called from inside its own phone_app_ call.
constexpr uint64_t kPhonePeek = 0x0D8086C86FDC8EFCull;  // EVENTS_UI_PEEK_MESSAGE(channel, out)
constexpr uint32_t kPhoneChannel = 0xC44A10D7;          // joaat("cellphone")
constexpr uint32_t kPhoneFocused = 0x984750E7;          // joaat("item_focused"): its parameter is the tile's id
constexpr uint32_t kPhoneSelected = 0xB841988C;         // joaat("item_selected"), with one of these two:
constexpr uint32_t kPhoneLaunch = 0xE15DE0A1;           // ... the tile with focus was chosen
constexpr uint32_t kPhoneExit = 0xDE4D21CB;             // ... joaat("temp_exit_screen"): the phone closes, or goes back from an app
constexpr double kPhoneGone = 0.3;                      // seconds without its screen until it counts as closed
constexpr double kPhoneRepeat = 0.4, kPhoneRepeatEvery = 0.1, kPhoneLetGo = 1.5;
constexpr double kPhoneBackOut = 1;                      // BACK held this long closes any app: none can keep the player in
constexpr double kPhoneWarm = 0.5;                       // seconds of an empty picture when the phone first opens: ViceHook's first one costs a moment
constexpr double kPhoneSettle = 1;                       // seconds in which the home screen's own first focus doesn't end an app

// What the game's phone was told, from the game's threads: they may only leave it here. An entry has its number in it, so one
// that isn't written yet, or is written over, is seen.
enum : uint32_t { PHONE_FOCUS = 1, PHONE_LAUNCH = 2, PHONE_EXIT = 3 };
constexpr uint32_t kPhoneNews = 32;
std::atomic<uint32_t> g_phoneCount{0};
std::atomic<uint64_t> g_phoneNews[kPhoneNews];
void phoneSaw(uint32_t what, uint32_t id) {
    const uint32_t n = g_phoneCount.fetch_add(1);
    std::atomic<uint64_t>& at = g_phoneNews[n % kPhoneNews];
    uint64_t was = at;
    do {  // a slow thread must not put an old one over a newer one: phoneNews would wait for that one for good
        if (was && !((uint32_t(was >> 34) - n) & 0x20000000)) return;
    } while (!at.compare_exchange_weak(was, uint64_t(n << 2 | what) << 32 | id));
}
bool phoneCells(uint64_t from, uint64_t out[2]) {  // a function of its own: __try and destructors don't go together
#ifdef _MSC_VER
    __try {
        memcpy(out, reinterpret_cast<const void*>(from), 16);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    memcpy(out, reinterpret_cast<const void*>(from), 16);
#endif
    return true;
}
void phoneHeard(uint64_t, const uint64_t* args, int argc, const uint64_t* ret) {
    uint64_t cell[2];
    if (argc < 2 || !args || !ret || !(ret[0] & 0xFF) || uint32_t(args[0]) != kPhoneChannel || !args[1] || !phoneCells(args[1], cell)) return;
    const uint32_t event = uint32_t(cell[0]), id = uint32_t(cell[1]);
    if (event == kPhoneFocused) phoneSaw(PHONE_FOCUS, id);
    else if (event == kPhoneSelected && id == kPhoneLaunch) phoneSaw(PHONE_LAUNCH, 0);
    else if (event == kPhoneSelected && id == kPhoneExit) phoneSaw(PHONE_EXIT, 0);
}

struct PhoneApp {
    KeroPhoneApp h = 0;
    Addon* a = nullptr;
    uint32_t tile = 0;
    std::string id, name;
    float hz = 0;
    KeroHudDrawFn draw = nullptr;
    KeroPhoneEventFn event = nullptr;
    void* user = nullptr;
    bool gone = false;  // its tile was taken away (Turn Everything Off): it's only still here to be told CLOSED
};
using PhoneAppPtr = std::shared_ptr<PhoneApp>;  // one that's removed inside its own function lives until that returns
struct Phone {
    std::vector<PhoneAppPtr> apps;
    KeroPhoneApp last = 0;              // the last handle given: never the same again
    KeroPhoneApp front = 0, told = 0;   // the app that should be on the screen, and the one that was told it is
    uint32_t read = 0, focus = 0;       // how much of g_phoneNews is read; the tile that has focus
    bool open = false;
    double closedFor = 0, at = 0;
    bool works = false, broken = false;
    double askAgain = -1e9, lookAgain = -1e9;
    int noes = 0, slow = 0;             // phoneWorks' and phoneIsOpen's: three, and it's no until Kerosene starts again
    bool seen = false;                  // the phone was seen open: ViceHook's hooks are in
    uint32_t held = 0, repeats = 0;     // buttons
    double repeatAt = 0, letGoBy = 0, backAt = 0;  // backAt: since when BACK is held, 0 when it isn't
    double settled = 0;
    double warmTo = 0;                  // until then an empty picture is on the phone, 0 before its first time open
    int refused = 0;                    // frames in a row in which it wouldn't show our picture again
    int layer = 0, shown = 0;           // ViceHook's layer of ours, and the one we put on the phone's screen (0: none)
    bool recording = false;
    std::string pill;                   // the name that is recorded now
} g_phone;

PhoneAppPtr phoneFind(KeroPhoneApp h) {
    for (const PhoneAppPtr& p : g_phone.apps) if (h && p->h == h) return p;
    return nullptr;
}
void phoneErase(KeroPhoneApp h) {
    auto& v = g_phone.apps;
    v.erase(std::remove_if(v.begin(), v.end(), [h](const PhoneAppPtr& p) { return p->h == h; }), v.end());
}
// Is its tile still there? Without it nobody can open it, so the app goes too.
bool phoneAlive(const PhoneAppPtr& p) {
    if (!p || p->gone) return false;
    if (undo::onTop(p->a, undo::phoneTile(p->tile))) return true;
    p->gone = true;
    if (g_phone.front == p->h) g_phone.front = 0;
    if (g_phone.told != p->h) phoneErase(p->h);
    return false;
}
PhoneAppPtr phoneOf(const Addon* a, KeroPhoneApp h) {
    const PhoneAppPtr p = phoneFind(h);
    return p && p->a == a && phoneAlive(p) ? p : nullptr;
}
PhoneAppPtr phoneAt(uint32_t tile) {
    for (const PhoneAppPtr& p : g_phone.apps) if (tile && p->tile == tile && !p->gone) return phoneAlive(PhoneAppPtr(p)) ? phoneFind(p->h) : nullptr;
    return nullptr;
}

void phoneHide() {
    if (g_phone.shown) vhx::calls().phoneScreenShow(0);
    g_phone.shown = 0;
}
// ViceHook keeps a layer, and what it shows on the phone, when it reloads the plugins.
void phoneUnload() {
    phoneHide();
    if (g_phone.layer) vhx::calls().layerFree(g_phone.layer);
    g_phone.layer = 0;
}
// A ViceHook call faulted, or it no longer takes our picture: better no apps than one more fault in every frame.
void phoneBreak() {
    Phone& s = g_phone;
    if (s.broken) return;
    s.broken = true, s.works = false;
    util::log("phone: ViceHook couldn't draw on the phone's screen: addons' phone apps stay closed until Aerosine starts again");
    guarded(nullptr, "phone", [&] {
        if (s.recording) vhx::calls().layerEnd();
        vhx::calls().phoneScreenShow(0);
    });
    s.recording = false, s.shown = 0;
}
// Can an app open here? ViceHook only says so by hooking what it needs, once. A failure costs it a graphics device and two log
// lines each time, so after a no we ask again a minute later, and three times in all.
bool phoneWorks() {
    Phone& s = g_phone;
    if (s.works || s.broken || s.noes >= 3 || util::now() < s.askAgain || !vhx::ready(VF::PhoneApps) || !vhx::ready(VF::PhoneScreens)) return s.works;
    const vhx::Calls& c = vhx::calls();
    s.askAgain = util::now() + 60;
    // phoneScreenOpen also starts ViceHook's search for the phone's screen, so ask early. It says no to a closed phone too: then
    // "show nothing" is the question. That takes another plugin's picture off the phone, and ViceHook has no way to ask without:
    // it only happens with the one yes there is in a session.
    ++s.noes;
    return s.works = c.nativeWatch(kPhonePeek, &phoneHeard) && (c.phoneScreenOpen() || c.phoneScreenShow(0));
}
// It never asks phoneWorks: that can take a picture off. Until the phone was seen open once, a no can also be a ViceHook that
// can't hook. That one makes a graphics device each time, which shows in how long it takes: three in a row, and we stop asking.
bool phoneIsOpen() {
    Phone& s = g_phone;
    if (s.works || s.seen) return !s.broken && (s.open || vhx::calls().phoneScreenOpen());
    if (s.broken || s.slow >= 3 || util::now() < s.lookAgain || !vhx::ready(VF::PhoneApps) || !vhx::ready(VF::PhoneScreens)) return false;
    s.lookAgain = util::now() + 1;
    const auto from = std::chrono::steady_clock::now();
    s.seen = vhx::calls().phoneScreenOpen();
    s.slow = !s.seen && std::chrono::steady_clock::now() - from > std::chrono::milliseconds(2) ? s.slow + 1 : 0;
    return s.seen;
}

// ---- the calls ---------------------------------------------------------------------------------------------------------
int32_t KEROSENE_CALL api_phone_app_add(void* ctx, const KeroPhoneAppDescV1* d, KeroPhoneApp* out) {
    if (out) *out = 0;
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    std::string id, name;
    if (!d || d->size < sizeof(KeroPhoneAppDescV1) || d->flags || !d->draw || !(d->redraw_hz >= 0 && d->redraw_hz <= 1000) || !d->id ||
        !gameText(d->id, 32, false, &id) || !d->name || !gameText(d->name, 63, false, &name))
        return KEROSENE_BAD_ARG;
    for (const char c : id)
        if (!isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '_' && c != '-') return KEROSENE_BAD_ARG;
    if (!phoneWorks()) return KEROSENE_ERROR;
    Phone& s = g_phone;
    undo::Value v;
    v.u = d->icon ? d->icon : KEROSENE_PHONE_ICON_PLAIN;
    const uint32_t tile = util::joaat(util::fmt("phone_%s/%s", a->info.id, id.c_str()).c_str());  // no id has a '/': "a.b" and "c" isn't "a" and "b.c"
    const undo::Key key = undo::phoneTile(tile);
    PhoneAppPtr app = phoneAt(tile);
    if (!undo::same(a, key, v))
        if (const int32_t bad = change(*a, key, v)) return bad;
    if (!app) {
        static const bool s_unload = util::onPluginUnload(&phoneUnload);
        (void)s_unload;
        if (s.apps.empty()) s.read = g_phoneCount, s.focus = 0;  // what was chosen before there was an app is over
        app = std::make_shared<PhoneApp>();
        app->h = ++s.last, app->a = a, app->tile = tile, app->id = std::move(id);
        s.apps.push_back(app);
    }
    app->name = std::move(name), app->hz = std::min(d->redraw_hz, 240.f), app->draw = d->draw, app->event = d->event, app->user = d->user;
    if (s.told == app->h) hud::phoneRedraw();
    if (out) *out = app->h;
    return KEROSENE_OK;
}
void phoneDrop(KeroPhoneApp h) {  // at once, and nobody is told
    Phone& s = g_phone;
    if (s.front == h) s.front = 0;
    if (s.told == h) s.told = 0, hud::phoneForget(), s.pill.clear(), phoneHide();
    phoneErase(h);
}
int32_t KEROSENE_CALL api_phone_app_remove(void* ctx, KeroPhoneApp h) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const PhoneAppPtr app = phoneOf(a, h);
    if (!app) return KEROSENE_BAD_HANDLE;
    phoneDrop(h);
    undo::unset(a, undo::phoneTile(app->tile));
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_phone_app_open(void* ctx, KeroPhoneApp h) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!phoneOf(a, h)) return KEROSENE_BAD_HANDLE;
    const PhoneAppPtr now = phoneFind(g_phone.front);
    if ((now && now->a != a) || !phoneIsOpen()) return KEROSENE_ERROR;
    if (g_phone.front != h) g_phone.settled = util::now() + kPhoneSettle;
    g_phone.front = h, g_phone.open = true;
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_phone_app_close(void* ctx, KeroPhoneApp h) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!phoneOf(a, h)) return KEROSENE_BAD_HANDLE;
    if (g_phone.front == h) g_phone.front = 0;
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_phone_app_redraw(void* ctx, KeroPhoneApp h) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!phoneOf(a, h)) return KEROSENE_BAD_HANDLE;
    if (g_phone.told == h) hud::phoneRedraw();
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_phone_is_open(void* ctx) {
    const Addon* a = byContext(ctx);
    if (!a || !phoneIsOpen()) return KEROSENE_PHONE_IS_CLOSED;
    const PhoneAppPtr on = g_phone.told == g_phone.front ? phoneFind(g_phone.told) : nullptr;
    return on && on->a == a ? KEROSENE_PHONE_IS_YOURS : KEROSENE_PHONE_IS_OPEN;
}

// ---- each frame --------------------------------------------------------------------------------------------------------
int32_t phoneTell(const PhoneAppPtr& app, int32_t event) {  // 0 when its function faulted or it has none
    int32_t r = 0;
    if (!app->event || app->a->state != State::Active) return 0;
    const KeroPhoneEventV1 ev{sizeof ev, app->h, event};
    if (!guarded(app->a, "phone event", [&, fn = app->event, user = app->user] { r = fn(user, &ev); })) r = 0;
    if (g_phone.told == app->h) hud::phoneRedraw();
    return r;
}
void phoneNews() {
    Phone& s = g_phone;
    const uint32_t count = g_phoneCount;
    if (count - s.read > kPhoneNews) s.read = count - kPhoneNews;
    for (; s.read != count; ++s.read) {
        const uint64_t v = g_phoneNews[s.read % kPhoneNews];
        const uint32_t tag = uint32_t(v >> 32), ahead = ((tag >> 2) - s.read) & 0x3FFFFFFF;
        if (!tag || ahead & 0x20000000) return;  // it isn't written yet
        if (ahead) continue;                     // written over already
        const PhoneAppPtr on = phoneFind(s.front);
        switch (tag & 3) {
        case PHONE_FOCUS:
            s.focus = uint32_t(v);
            // The game still gets the pad here, so the player is walking its home screen under the app: that ends it.
            // Not right after phone_app_open: then it can be the home screen that has just come up.
            if (on && on->tile != s.focus && !pads::cameraPadKept() && util::now() >= s.settled) s.front = 0;
            break;
        case PHONE_LAUNCH: {
            const PhoneAppPtr app = phoneAt(s.focus);
            s.front = app ? app->h : 0;
            if (app) s.open = true, s.closedFor = 0;
            break;
        }
        case PHONE_EXIT: s.focus = s.front = 0; break;
        }
    }
}
constexpr struct { uint32_t pad; int vk; int32_t event; } kPhoneKeys[] = {
    {0x0001, VK_UP, KEROSENE_PHONE_UP},      {0x0002, VK_DOWN, KEROSENE_PHONE_DOWN},     {0x0004, VK_LEFT, KEROSENE_PHONE_LEFT},
    {0x0008, VK_RIGHT, KEROSENE_PHONE_RIGHT}, {0x1000, VK_RETURN, KEROSENE_PHONE_SELECT}, {0x2000, VK_BACK, KEROSENE_PHONE_BACK}};
uint32_t phoneKeysHeld() {
    uint32_t pad = uint32_t(ui::padBitsNow()), layer = 0, keys = 0;
    if (pads::layerButtons(&layer)) pad |= layer;  // the stand-in pad that the layer makes from the keyboard
    if (pad & 0x0300) pad &= ~0x000Fu;             // LB or RB with a direction is a combo of Kerosene's
    for (const auto& k : kPhoneKeys) if ((pad & k.pad) || ui::keyDown(k.vk)) keys |= k.pad;
    return keys;
}
void phoneKeep() {
    pads::block(VH_BLOCK_PAD_NAV);
    for (const auto& k : kPhoneKeys) input::blockKey(k.vk);
}
void phoneButtons(double now) {
    Phone& s = g_phone;
    const KeroPhoneApp h = s.told;
    if (ui::isOpen() || ui::textInputActive() || ui::capturingKey() || ui::pickingRow()) {  // the keys are the menu's
        s.held = ~0u, s.repeats = 0, s.backAt = 0;
        return;
    }
    const uint32_t keys = phoneKeysHeld(), fresh = keys & ~s.held;
    s.held = keys;
    if (!(keys & s.repeats)) s.repeats = 0;
    if (fresh & 0x2000) s.backAt = now;
    else if (!(keys & 0x2000)) s.backAt = 0;
    if (s.backAt && now - s.backAt >= kPhoneBackOut) {
        s.front = 0;
        return;
    }
    for (const auto& k : kPhoneKeys) {
        const bool again = s.repeats == k.pad && now >= s.repeatAt;
        if (!(fresh & k.pad) && !again) continue;
        if (k.event <= KEROSENE_PHONE_RIGHT) s.repeats = k.pad, s.repeatAt = now + (again ? kPhoneRepeatEvery : kPhoneRepeat);
        const PhoneAppPtr app = phoneFind(h);
        if (!app || s.told != h || s.front != h) return;  // one before it closed the app
        const int32_t stay = phoneTell(app, k.event);
        if (k.event == KEROSENE_PHONE_BACK && !stay && s.front == h) s.front = 0;
    }
}
void phoneSwitch() {
    Phone& s = g_phone;
    if (s.told == s.front) return;
    if (const PhoneAppPtr old = phoneFind(s.told)) {
        s.told = 0;
        hud::phoneForget(), s.pill.clear();
        if (old->gone) phoneErase(old->h);
        phoneTell(old, KEROSENE_PHONE_CLOSED);  // it may open another one, or stop its addon
    }
    s.told = 0;
    const PhoneAppPtr app = phoneFind(s.front);
    if (!app || app->gone) {
        s.front = 0;
        return;
    }
    s.told = app->h, s.held = ~0u, s.repeats = 0, s.backAt = 0;  // the button that opened it isn't one for the app
    hud::phoneForget(), s.pill.clear();
    phoneTell(app, KEROSENE_PHONE_OPENED);
}
// What belongs on the phone's screen now is recorded in hud.cpp. 0: nothing, 1: a name, 2: an app, 3: an empty one.
int phonePicture(double now) {
    Phone& s = g_phone;
    if (!s.open || s.broken) return 0;
    if (const PhoneAppPtr app = phoneFind(s.told)) {
        if (s.front != s.told) return 0;  // it closed itself just now
        s.warmTo = now;
        hud::phoneDraw(app->a, app->a->info.id, app->id, app->hz, [app](const KeroHudFrameV1& f) {
            return app->a->state == State::Active && guarded(app->a, "phone draw", [&, fn = app->draw, user = app->user] { fn(user, &f); });
        }, now);
        return s.told == app->h && s.front == app->h ? 2 : 0;
    }
    const PhoneAppPtr app = s.front ? nullptr : phoneAt(s.focus);
    if (!app) {  // the first picture makes ViceHook ready to draw there: now, and not when the player moves onto a tile
        if (!s.warmTo) s.warmTo = now + kPhoneWarm;
        return !s.front && now < s.warmTo ? 3 : 0;
    }
    s.warmTo = now;
    if (s.pill != app->name) hud::phonePill(app->name), s.pill = app->name;
    return 1;
}
void phoneShow(int what) {
    Phone& s = g_phone;
    if (!what) return phoneHide();
    // Again in every frame: it costs nothing while it's the same, and a moving picture (GIF) moves by it.
    const vhx::Calls& c = vhx::calls();
    const int layer = c.layerBegin(s.layer);
    if (layer <= 0) return phoneBreak();
    s.layer = layer, s.recording = true;
    if (what != 3) hud::phoneReplay(what == 2);
    c.layerEnd();
    s.recording = false;
    // An open app has the buttons, so it takes the screen back when another plugin's picture came. A name doesn't fight for it.
    if (s.shown == layer && what != 2) return;
    if (!c.phoneScreenShow(layer)) {
        if (s.shown == layer && ++s.refused < 120) return;  // it worked before: maybe the game is just making its screen anew
        return phoneBreak();
    }
    s.shown = layer, s.refused = 0;
}
void phoneFrame(double now) {
    Phone& s = g_phone;
    const double dt = std::clamp(now - s.at, 0.0, 0.05);  // frames that didn't come (the pause menu) don't count
    s.at = now;
    if (!s.broken && vhx::calls().phoneScreenOpen()) s.open = true, s.closedFor = 0;
    else if (s.open && (s.broken || (s.closedFor += dt) > kPhoneGone)) s.open = false;  // the focus stays: the next one may be told already
    phoneNews();
    if (s.front) phoneAlive(phoneFind(s.front));
    if (!s.open) s.front = 0;
    if (s.told && s.told == s.front) phoneButtons(now);
    phoneSwitch();
    if (s.told && s.told == s.front) s.letGoBy = now + kPhoneLetGo, phoneKeep();
    else if (s.open && now < s.letGoBy && phoneKeysHeld()) phoneKeep();  // or the B that closed the app would close the phone too
    else s.letGoBy = 0;
    phoneShow(phonePicture(now));
}
void phoneTick(double now) {
    Phone& s = g_phone;
    if (s.apps.empty() && !s.shown) {
        if (s.layer && !s.broken) vhx::calls().layerFree(s.layer);
        s.layer = 0, s.open = false, s.front = s.told = 0;
        return;
    }
    if (!guarded(nullptr, "phone", [&] { phoneFrame(now); })) phoneBreak();
}
void phoneStop(Addon& a) {
    std::vector<KeroPhoneApp> its;
    for (const PhoneAppPtr& p : g_phone.apps) if (p->a == &a) its.push_back(p->h);
    if (its.empty()) return;
    if (!guarded(nullptr, "phone", [&] {
            for (const KeroPhoneApp h : its) phoneDrop(h);
            if (!g_phone.told) phoneHide();  // a name under one of its tiles
        })) {
        phoneBreak();
        for (const KeroPhoneApp h : its) phoneErase(h);
    }
}
