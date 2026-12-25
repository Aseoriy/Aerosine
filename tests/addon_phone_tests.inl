// undo_addons_test.cpp: the tests of Phone Apps.
#include <atomic>
#include <thread>
constexpr uint64_t kPeekId = 0x0D8086C86FDC8EFCull;
struct PhoneSeen {  // what one app was told and drew
    const Api* api = nullptr;
    std::string told;        // a letter for each event: O C, u d l r, S B
    int draws = 0;
    KeroHudFrameV1 frame{};
    uint32_t handle = 0, size = 0;
    int32_t stays = 0;       // what it answers to BACK
    std::function<void()> onEvent, onDraw;
};
int32_t KEROSENE_CALL phoneTold(void* user, const KeroPhoneEventV1* e) {
    PhoneSeen& s = *static_cast<PhoneSeen*>(user);
    s.told += e->event >= 1 && e->event <= 8 ? "OCudlrSB"[e->event - 1] : '?', s.handle = e->app, s.size = e->size;
    if (s.onEvent) s.onEvent();
    return e->event == KEROSENE_PHONE_BACK ? s.stays : 1;
}
void KEROSENE_CALL phoneDrew(void* user, const KeroHudFrameV1* f) {
    PhoneSeen& s = *static_cast<PhoneSeen*>(user);
    ++s.draws, s.frame = *f;
    s.api->draw_text(s.api->context, 100, 200, "the app", 32, 0xFFFFFFFF, 0);
    if (s.onDraw) s.onDraw();
}
KeroPhoneAppDescV1 appDesc(PhoneSeen& s, const char* id, const char* name) {
    KeroPhoneAppDescV1 d{};
    d.size = sizeof d, d.id = id, d.name = name, d.draw = phoneDrew, d.event = phoneTold, d.user = &s;
    return d;
}
int32_t addApp(const Api* a, PhoneSeen& s, const char* id, KeroPhoneApp* out, const char* name = "Test App", float hz = 0) {
    s.api = a;
    KeroPhoneAppDescV1 d = appDesc(s, id, name);
    d.redraw_hz = hz;
    return a->phone_app_add(a->context, &d, out);
}
uint32_t tileOf(const char* addon, const char* id) { return util::joaat((std::string("phone_") + addon + "/" + id).c_str()); }
const char* const kMainId = "kerosene.apitest";
const char* const kPartnerId = "kerosene.apitest.partner";
// The game's own phone script peeks at its messages; ViceHook shows Kerosene what it got.
void gameSays(uint32_t event, uint32_t param, uint32_t channel = 0xC44A10D7, uint64_t got = 1) {
    uint64_t cells[3] = {0x500000000ull | event, param, 7};
    const uint64_t args[2] = {channel, reinterpret_cast<uint64_t>(cells)};
    if (g_ph.heard) g_ph.heard(kPeekId, args, 2, &got);
}
void focusTile(uint32_t tile) { gameSays(util::joaat("item_focused"), tile); }
void chooseTile() { gameSays(util::joaat("item_selected"), 0xE15DE0A1); }
void leaveScreen() { gameSays(util::joaat("item_selected"), util::joaat("temp_exit_screen")); }
void openPhone(uint32_t tile) { g_ph.drawn = true, frames(2), focusTile(tile), frame(); }
void openApp(uint32_t tile) { openPhone(tile), chooseTile(), frames(2); }
void tap(int bit) { g_ph.pad = bit, frame(), g_ph.pad = 0, frame(); }
bool keptNow() { return g_ph.padKept; }
bool offPhone() { return !g_ph.shown && !keptNow(); }

void phone(const char* name) { both(name), ui::g_open = false; }  // in the game, with Kerosene's menu closed

void testPhoneWay() {  // as a player uses it
    phone("phone: the way through an app");
    const Api* a = M::A;
    void* c = M::C;
    PhoneSeen s;
    KeroPhoneApp app = 5;
    g_ph.kept = true;
    check(!g_ph.asked, "nobody has an app: ViceHook isn't asked in any frame");
    check(addApp(a, s, "test", &app) == KEROSENE_OK && app && g.tiles.size() == 1 && g.tiles[tileOf(kMainId, "test")] == KEROSENE_PHONE_ICON_PLAIN, "added, with the plain icon");
    check(a->phone_is_open(c) == KEROSENE_PHONE_IS_CLOSED && a->phone_app_open(c, app) == KEROSENE_ERROR && a->phone_app_close(c, app) == KEROSENE_OK && a->phone_app_redraw(c, app) == KEROSENE_OK, "the phone is closed");
    frames(20);
    check(s.told.empty() && !s.draws && offPhone() && g_ph.layers.empty(), "and nothing happens");
    const uint32_t tile = tileOf(kMainId, "test");
    openPhone(0x2F0FBC23), frames(5);
    check(g_ph.shown && g_ph.layers[g_ph.shown].empty(), "the phone's first time open: an empty picture, so ViceHook's slow start isn't at the first tile");
    frames(40);
    check(offPhone() && a->phone_is_open(c) == KEROSENE_PHONE_IS_OPEN, "open, with another tile picked");
    const int before = g_ph.sets;
    g_ph.drawn = false, frames(40), openPhone(0x2F0FBC23), frames(5);
    check(offPhone() && g_ph.sets == before, "only once");
    focusTile(tile), frame();
    const PhoneItem* name = phoneItem('T', "Test App");
    check(name && name->x == 0.5f && name->y > 0.84f && name->y < 0.91f && s.told.empty() && !s.draws && !keptNow(), "ours has focus: its name is there, and the buttons are the game's");
    const int sets = g_ph.sets;
    frames(20);
    check(g_ph.sets == sets, "put there once");
    focusTile(0x2F0FBC23), frame();
    check(offPhone(), "gone with the focus");
    focusTile(tile), g_ph.pad = 0x1000, chooseTile(), frame();
    check(s.told == "O" && s.handle == app && s.size == sizeof(KeroPhoneEventV1) && s.draws == 1 && phoneItem('T', "the app") && !phoneItem('T', "Test App") && keptNow() && a->phone_is_open(c) == KEROSENE_PHONE_IS_YOURS, "chosen: it's open", s.told);
    check(g_ph.keysKept.count(VK_UP) && g_ph.keysKept.count(VK_BACK) && g_ph.keysKept.size() == 6, "the keys are kept from the game too");
    const PhoneItem* words = phoneItem('T', "the app");
    check(words && fabs(words->x - 100 / 512.f) < 1e-5f && fabs(words->y - 200 / 1024.f) < 1e-5f && fabs(words->h - 32 / 1024.f) < 1e-5f, "at its place and size on 512 x 1024");
    const auto& first = g_ph.layers[g_ph.shown].front();
    check(first.what == 'R' && first.w == 1 && first.h == 1 && first.color == 0xFF, "on black, so the game's screen doesn't show through");
    check(!s.frame.hud && s.frame.width == 512 && s.frame.height == 1024 && s.frame.scale == 1 && fabs(s.frame.window_width - 1920) < 1 && fabs(s.frame.window_height - 1080) < 1 && s.frame.dt == 0 && s.frame.size == sizeof(KeroHudFrameV1), "the frame");
    frames(5);
    check(s.told == "O" && s.draws == 6 && fabs(s.frame.dt - 0.02) < 1e-6, "the button that opened it isn't one for the app, and it draws every frame", s.told + num(s.draws));
    g_ph.pad = 0, frames(2);
    for (const int bit : {1, 2, 4, 8, 0x1000}) tap(bit);
    check(s.told == "OudlrS", "each button once", s.told);
    s.told.clear();
    for (const int vk : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN}) g_ph.keys = {vk}, frame(), g_ph.keys.clear(), frame();
    check(s.told == "udlrS", "and each key", s.told);
    s.told.clear(), g_ph.layerPad = 2, g_ph.keys = {VK_DOWN}, frame(), g_ph.layerPad = 0, g_ph.keys.clear(), frame();
    check(s.told == "d", "a key that the layer makes a button of counts once", s.told);
    s.told.clear(), g_ph.pad = 2, frames(15);
    check(s.told == "d", "held: once at first", s.told);
    frames(35);
    const size_t n = s.told.size();
    check(n >= 6 && n <= 8 && s.told == std::string(n, 'd'), "then again and again", s.told);
    g_ph.pad = 0, frame(), s.told.clear();
    g_ph.pad = 0x1000, frames(60), g_ph.pad = 0, frame();
    check(s.told == "S", "but not the select button", s.told);
    s.told.clear(), g_ph.pad = 0x101, frames(3), g_ph.pad = 0, frame();
    check(s.told.empty(), "a direction with LB held is a combo of Kerosene's");
    // Kerosene's own menu, and typing
    ui::g_open = true, tap(2), g_ph.pad = 1, frames(2), ui::g_open = false, frames(30);
    check(s.told.empty() && phoneItem('T', "the app") && keptNow(), "the menu's buttons aren't the app's, nor one still held after it", s.told);
    g_ph.pad = 0, frame(), g_ph.typing = true, tap(2), g_ph.typing = false, frame();
    check(s.told.empty(), "nor are they while typing");
    tap(2);
    check(s.told == "d", "then they are again", s.told);
    // BACK
    s.told.clear(), s.stays = 1, tap(0x2000);
    check(s.told == "B" && phoneItem('T', "the app"), "BACK, and it stays", s.told);
    s.told.clear(), s.stays = 0, g_ph.pad = 0x2000, frame();
    check(s.told == "BC" && phoneItem('T', "Test App") && a->phone_is_open(c) == KEROSENE_PHONE_IS_OPEN && keptNow(), "BACK, and it closes: the home screen is there again, and the game doesn't get this B", s.told);
    frames(5);
    check(keptNow(), "as long as it's held");
    g_ph.pad = 0, frame();
    check(!keptNow() && g_ph.shown, "let go: the buttons are the game's");
    chooseTile(), frame(), g_ph.pad = 0x2000, frames(2), g_ph.pad = 0, frame(), g_ph.pad = 0x2000, frames(200);
    check(!keptNow(), "a button that's stuck isn't kept for good");
    g_ph.pad = 0, s.told.clear();
    // The phone is put away
    chooseTile(), frame(), leaveScreen(), frame();
    check(s.told == "OC" && offPhone(), "put away: closed", s.told);
    s.told.clear(), focusTile(tile), chooseTile(), frames(2), g_ph.drawn = false, frames(10);
    check(s.told == "O" && keptNow(), "a phone that isn't drawn for a moment (a pause) is still open", s.told);
    frames(10);
    check(s.told == "OC" && offPhone() && a->phone_is_open(c) == KEROSENE_PHONE_IS_CLOSED, "but not longer", s.told);
    leaveScreen(), g_ph.drawn = true, frames(5);
    check(offPhone(), "opened again: no name until the game says what has focus");
    // Again, and removed
    const int32_t again = addApp(a, s, "test", &app, "Other Name");
    focusTile(tile), frames(2);
    check(again == KEROSENE_OK && phoneItem('T', "Other Name"), "another name");
    s.told.clear();
    check(a->phone_app_remove(c, app) == KEROSENE_OK && g.tiles.empty() && a->phone_app_remove(c, app) == KEROSENE_BAD_HANDLE && a->phone_app_open(c, app) == KEROSENE_BAD_HANDLE, "removed");
    frames(3);
    const int asked = g_ph.asked;
    frames(20);
    check(offPhone() && g_ph.layers.empty() && s.told.empty() && g_ph.asked == asked, "nothing is left, not even a question in each frame", num(int(g_ph.layers.size())));
    isBack();
}

void testPhoneCalls() {
    phone("phone: the calls");
    const Api *a = M::A, *b = P::A;
    void *c = M::C, *d = P::C;
    PhoneSeen s, t, u;
    KeroPhoneApp app = 0, same = 0, two = 0, theirs = 0;
    g_ph.kept = true;
    check(addApp(a, s, "same-id", &app) == KEROSENE_OK && addApp(b, t, "same-id", &theirs) == KEROSENE_OK && app != theirs && g.tiles.size() == 2, "the same id in two addons: two apps");
    g.faultIn = 1;
    check(addApp(a, s, "same-id", &same) == KEROSENE_OK && same == app && g.faultIn == 1, "the same again: the same app, and ViceHook isn't asked");
    g.faultIn = 0;
    KeroPhoneAppDescV1 desc = appDesc(u, "same-id", "New Name");
    u.api = a, desc.icon = KEROSENE_PHONE_ICON_CAMERA;
    check(a->phone_app_add(c, &desc, &same) == KEROSENE_OK && same == app && g.tiles[tileOf(kMainId, "same-id")] == KEROSENE_PHONE_ICON_CAMERA && g.tiles.size() == 2, "with another icon and other functions: the same app");
    check(a->phone_app_add(c, &desc, nullptr) == KEROSENE_OK && a->phone_app_remove(c, theirs) == KEROSENE_BAD_HANDLE && a->phone_app_open(c, theirs) == KEROSENE_BAD_HANDLE && a->phone_app_close(c, theirs) == KEROSENE_BAD_HANDLE &&
          a->phone_app_redraw(c, theirs) == KEROSENE_BAD_HANDLE, "another addon's app isn't mine");
    // Two ids that would join to one
    PhoneSeen v;
    addons::Addon *x = addons::byContext(c), *y = addons::byContext(d);
    const std::string xi = x->info.id, yi = y->info.id;
    strcpy_s(x->info.id, "a"), strcpy_s(y->info.id, "a.b");
    KeroPhoneApp j = 0, k = 0;
    check(addApp(a, v, "b.c", &j) == KEROSENE_OK && addApp(b, v, "c", &k) == KEROSENE_OK && g.tiles.size() == 4, "\"a\" with \"b.c\" isn't \"a.b\" with \"c\"");
    a->phone_app_remove(c, j), b->phone_app_remove(d, k);
    strcpy_s(x->info.id, xi.c_str()), strcpy_s(y->info.id, yi.c_str());

    // Opened by the addon
    check(a->phone_app_open(c, app) == KEROSENE_ERROR, "not while the phone is closed");
    g_ph.drawn = true;
    check(a->phone_is_open(c) == KEROSENE_PHONE_IS_OPEN && a->phone_app_open(c, app) == KEROSENE_OK && u.told.empty(), "open: not from inside the call");
    frame();
    check(u.told == "O" && u.draws == 1 && s.told.empty() && a->phone_is_open(c) == KEROSENE_PHONE_IS_YOURS && b->phone_is_open(d) == KEROSENE_PHONE_IS_OPEN, "opened in the next frame, with the new functions", u.told);
    check(b->phone_app_open(d, theirs) == KEROSENE_ERROR && a->phone_app_open(c, app) == KEROSENE_OK, "another addon's app has the screen: KEROSENE_ERROR");
    frames(3);
    check(u.told == "O" && t.told.empty(), "and nothing changed", u.told);
    check(addApp(a, s, "two", &two) == KEROSENE_OK && a->phone_app_open(c, two) == KEROSENE_OK, "another of mine");
    frame();
    check(u.told == "OC" && s.told == "O" && s.draws == 1, "takes its place", u.told + " " + s.told);
    a->phone_app_close(c, app), frame();
    check(s.told == "O", "closing the one that isn't open changes nothing");
    a->phone_app_close(c, two), frame();
    check(s.told == "OC" && offPhone() && a->phone_is_open(c) == KEROSENE_PHONE_IS_OPEN, "closed", s.told);
    check(b->phone_app_open(d, theirs) == KEROSENE_OK, "now the other addon may"), frame();
    check(t.told == "O" && phoneItem('T', "the app"), "and does", t.told);
    s.told.clear(), focusTile(tileOf(kMainId, "two")), chooseTile(), frame();
    check(t.told == "OC" && s.told == "O", "the player chose mine: theirs closes", t.told + " " + s.told);
    s.told.clear(), focusTile(0x25584DB6), chooseTile(), frame();
    check(s.told == "C" && offPhone(), "the player chose the game's: mine closes", s.told);

    // How often it draws
    s.told.clear(), s.draws = 0;
    addApp(a, s, "two", &two, "Two", 10), a->phone_app_open(c, two), frames(51);
    check(s.draws >= 10 && s.draws <= 12, "10 a second", num(s.draws));
    s.draws = 0, a->phone_app_redraw(c, two), frame();
    check(s.draws == 1, "phone_app_redraw: at once", num(s.draws));
    tap(2);
    check(s.draws >= 2, "and by itself after an event", num(s.draws));

    // The shares
    s.told.clear(), g_logs.clear();
    int made = 0;
    KeroPhoneApp more[8] = {};
    for (int i = 0; i < 4; ++i) made += addApp(a, u, ("more" + num(i)).c_str(), &more[i]) == KEROSENE_OK;
    KeroPhoneApp no = 5;
    check(made == 2 && addApp(a, u, "one-more", &no) == KEROSENE_LIMIT && !no && logged("its share of phone tiles is used up (4 of 4") == 1, "4 of its own, then KEROSENE_LIMIT, once in the log", num(made));
    check(addApp(a, s, "two", &same, "Renamed") == KEROSENE_OK && same == two, "one it has can still change");
    a->phone_app_remove(c, more[0]);
    check(addApp(a, u, "one-more", &no) == KEROSENE_OK && no > more[1], "one removed makes room, and a handle is never given twice");
    // Another plugin's tile
    a->phone_app_remove(c, no), g.tiles[tileOf(kMainId, "taken")] = 7;
    check(addApp(a, u, "taken", &no) == KEROSENE_ERROR && !no && g.tiles[tileOf(kMainId, "taken")] == 7, "a tile that another plugin has under the same number stays");
    g.tiles.erase(tileOf(kMainId, "taken"));
    press(kSettings, "API Test"), press(kSettings, "API Test Partner"), frames(3);
    check(offPhone() && g_ph.layers.empty(), "both stopped: nothing is left");
    isBack();
}

void testPhoneStick() {
    phone("phone: a pad that the game still gets");
    PhoneSeen s;
    KeroPhoneApp app = 0;
    addApp(M::A, s, "test", &app);
    const uint32_t tile = tileOf(kMainId, "test");
    openApp(tile), focusTile(tile), frame();
    check(s.told == "O", "its own tile again is no move", s.told);
    focusTile(0x25584DB6), frame();
    check(s.told == "OC" && offPhone(), "the focus moves on the home screen under it: it closes", s.told);
    g_ph.kept = true, s.told.clear();
    focusTile(tile), chooseTile(), frame(), focusTile(0x25584DB6), frames(3);
    check(s.told == "O" && phoneItem('T', "the app"), "with the pad kept, the stick can't end it", s.told);
    // What isn't for us
    leaveScreen(), frame(), s.told.clear(), focusTile(tile), frame();
    gameSays(util::joaat("item_selected"), 0xE15DE0A1, 0x1234), gameSays(util::joaat("item_selected"), 0xE15DE0A1, 0xC44A10D7, 0), gameSays(util::joaat("item_selected"), 0x5555);
    g_ph.heard(kPeekId, nullptr, 0, nullptr);
    const uint64_t bad[2] = {0xC44A10D7, 0x10}, one = 1;
    g_ph.heard(kPeekId, bad, 2, &one), g_ph.heard(kPeekId, bad, 2, nullptr);
    frames(2);
    check(s.told.empty() && phoneItem('T', "Test App"), "other channels, no message, other choices and a bad pointer: nothing", s.told);
    // More than there's room for between two frames
    for (int i = 0; i < 1000; ++i) focusTile(uint32_t(i) + 10);
    focusTile(tile), chooseTile(), frame();
    check(s.told == "O", "a thousand messages in a frame: the last ones count", s.told);
    // From several threads at once
    int lost = 0;
    for (int round = 0; round < 300; ++round) {
        std::atomic<bool> stop{false};
        std::vector<std::thread> threads;
        for (uint32_t i = 0; i < 8; ++i) threads.emplace_back([&, i] { while (!stop) focusTile(i + 10), chooseTile(), leaveScreen(); });
        for (const uint32_t from = addons::g_phoneCount; addons::g_phoneCount - from < 2000;) frame();  // until they're all at it
        stop = true;
        for (auto& th : threads) th.join();
        leaveScreen(), frames(2), s.told.clear();
        focusTile(tile), chooseTile(), frame();
        lost += s.told != "O";
    }
    check(!lost, "and after eight threads at once it still works, each time", num(lost));
}

void testPhoneDrawing() {
    phone("phone: every drawing call");
    const Api* a = M::A;
    void* c = M::C;
    const auto was = hud::g_vh;
    hud::g_vh.textFont = [](const char* t, float x, float y, float size, uint32_t col, int, int font) { phoneItemAdd('T', x, y, float(font), size, col, t); };
    hud::g_vh.poly = [](const float* xy, int n, uint32_t col) {
        float x0 = 9, y0 = 9, x1 = -9, y1 = -9;
        for (int i = 0; i < n; ++i) x0 = std::min(x0, xy[i * 2]), x1 = std::max(x1, xy[i * 2]), y0 = std::min(y0, xy[i * 2 + 1]), y1 = std::max(y1, xy[i * 2 + 1]);
        phoneItemAdd('P', x0, y0, x1 - x0, y1 - y0, col);
    };
    hud::g_vh.line = [](float x, float y, float x2, float, float w, uint32_t col) { phoneItemAdd('L', x, y, x2, w, col); };
    hud::g_vh.maskOn = [](const uint8_t* m, int w, int h) { g_ph.mask.assign(m, m + w * h), g_ph.maskW = w, g_ph.maskH = h, phoneItemAdd('M', 0, 0, 0, 0, 0), ++g_ph.clips; };
    hud::g_vh.maskOff = [] { phoneItemAdd('m', 0, 0, 0, 0, 0), --g_ph.clips; };
    hud::g_vh.glow = [](int, float x, float y, float w, float h, uint32_t col) { phoneItemAdd('G', x, y, w, h, col); };
    PhoneSeen s;
    KeroPhoneApp app = 0;
    g_ph.kept = true;
    addApp(a, s, "test", &app), openApp(tileOf(kMainId, "test"));
    const uint32_t px = 0xFFFFFFFF;
    const KeroTexture pic = a->texture_create(c, 1, 1, &px);
    std::string order;
    // Draws one thing and gives back what came of it, without the black under it and the words phoneDrew writes.
    const auto drawn = [&](std::function<void()> what) {
        s.onDraw = std::move(what), frame(), s.onDraw = nullptr, order.clear();
        std::vector<PhoneItem> all = g_ph.layers[g_ph.shown];
        all.erase(all.begin(), all.begin() + 2);
        for (const PhoneItem& i : all) order += i.what;
        return all;
    };
    const auto at = [](const PhoneItem& i, float x, float y, float w, float h) { return fabs(i.x * 512 - x) < 0.01f && fabs(i.y * 1024 - y) < 0.01f && fabs(i.w * 512 - w) < 0.01f && fabs(i.h * 1024 - h) < 0.01f; };
    auto i = drawn([&] { a->draw_rect(c, 10.4f, 20.6f, 100, 50, 0x112233FF); });
    check(order == "R" && at(i[0], 10, 21, 100, 50) && i[0].color == 0x112233FF, "a rectangle, on whole pixels", order);
    i = drawn([&] { a->draw_circle(c, 256, 512, 100, 0, px); });
    check(order.size() == 1 && fabs(i[0].w * 512 - 200) < 1 && fabs(i[0].h * 1024 - 200) < 1, "a circle is round", util::fmt("%s %g %g", order.c_str(), i[0].w * 512, i[0].h * 1024));
    i = drawn([&] { a->draw_line(c, 0, 0, 512, 0, 4, px); });
    check(order == "L" && fabs(i[0].h * 1024 - 4) < 0.01f && i[0].w == 1, "a line, as wide as asked", order);
    KeroBoxStyleV1 box{};
    box.size = sizeof box, box.fill = 0xFF0000FF, box.fill_to = 0x0000FFFF, box.radius = 20;
    i = drawn([&] { a->draw_box(c, 100, 100, 200, 300, &box); });
    float low = 0;
    for (const PhoneItem& p : i) low = std::max(low, (p.y + p.h) * 1024);
    check(order.size() > 10 && fabs(low - 400) < 0.01f, "a box with a fade ends where it should", util::fmt("%d bands, to %g", int(order.size()), low));
    for (uint32_t font = 0; font < 6; ++font) {
        KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(40, 0xFFFFFFFF);
        st.font = font;
        i = drawn([&] { a->draw_text_ex(c, 50, 60, "Words", &st); });
        check(order == "T" && fabs(i[0].h * 1024 - 40) < 0.01f && i[0].w == float(font), "text in font " + num(int(font)), order);
    }
    i = drawn([&] { a->draw_image(c, pic, 10, 20, 200, 100, 1); });
    check(order == "I" && at(i[0], 10, 20, 200, 100), "a picture", order);
    drawn([&] { a->draw_image_glow(c, pic, 10, 20, 200, 100, px); });
    check(order == "G", "a glow", order);
    i = drawn([&] { a->clip_begin(c, 10.4f, 20, 100, 200, 0), a->draw_rect(c, 0, 0, 512, 1024, px), a->draw_image_glow(c, pic, 0, 0, 9, 9, px), a->clip_end(c), a->draw_image_glow(c, pic, 0, 0, 9, 9, px); });
    check(order == "CRcG" && at(i[0], 10, 20, 100, 200), "a square clip is ViceHook's, on whole pixels; a glow isn't drawn inside", order);
    drawn([&] { a->clip_begin(c, 100, 200, 200, 400, 50), a->draw_rect(c, 0, 0, 512, 1024, px), a->clip_end(c); });
    const auto cell = [](int x, int y) { return int(g_ph.mask[size_t(y / 2) * 512 + size_t(x)]); };
    check(order == "MRm" && g_ph.maskW == 512 && g_ph.maskH == 512 && cell(200, 400) == 255 && cell(102, 400) == 255 && cell(97, 400) == 0 && cell(102, 202) == 0 && cell(200, 203) == 255 && cell(200, 196) == 0 &&
          cell(200, 596) == 255 && cell(200, 604) == 0, "a round clip is a mask of 512 x 512, at its place", order);
    drawn([&] { a->clip_begin(c, 0, 0, 100, 100, 0), a->clip_begin(c, 0, 0, 100, 100, 30), a->clip_begin(c, 0, 0, 50, 50, 0), a->clip_end(c), a->clip_end(c), a->clip_end(c), a->clip_end(c); });
    check(order == "CMCcmc", "one in another, each closed by its own end, and one end too many", order);
    drawn([&] { a->clip_begin(c, 0, 0, 100, 100, 30), a->clip_begin(c, 0, 0, 100, 100, 0); });
    check(order == "MCcm", "left open: closed for it", order);
    int32_t world = -1;
    const float xyz[3] = {1, 2, 3};
    float out[2] = {};
    drawn([&] { world = a->world_to_screen(c, xyz, out); });
    check(world == KEROSENE_ERROR, "a place in the world has none on the phone", num(world));
    g_logs.clear();
    drawn([&] { for (int n = 0; n < 9000; ++n) a->draw_rect(c, 1, 1, 9, 9, px); });
    check(order.size() == 8191 && logged("kerosene.apitest's phone app test draws more than 8192 things at once") == 1, "no more than a widget may", num(int(order.size())));
    s.onDraw = nullptr, frame(), g_logs.clear();
    const int before = int(g_ph.layers[g_ph.shown].size());
    a->draw_rect(c, 1, 1, 9, 9, px), a->draw_rect(c, 1, 1, 9, 9, px), frame();
    check(int(g_ph.layers[g_ph.shown].size()) == before && logged("the function you gave hud_create or phone_app_add") == 1, "outside of the draw function: nothing, and the log says so once");
    // The name's pill
    PhoneSeen t;
    KeroPhoneApp longOne = 0;
    a->phone_app_close(c, app);
    const std::string name(60, 'W');
    addApp(a, t, "long", &longOne, name.c_str()), focusTile(tileOf(kMainId, "long")), frames(2);
    const PhoneItem *pill = phoneItem('P'), *words = phoneItem('T');
    check(pill && words && pill->x * 512 >= 15.9f && pill->w * 512 <= 480.1f && has(words->text, "WW...") && fabs((pill->x + pill->w / 2) - 0.5f) < 1e-3f && pill->y * 1024 > 865 && (pill->y + pill->h) * 1024 < 935, "a long name is cut to fit its pill",
          pill ? util::fmt("%g to %g", pill->x * 512, (pill->x + pill->w) * 512) : "");
    addApp(a, t, "long", &longOne, "Hi"), frames(2);
    pill = phoneItem('P');
    check(pill && pill->w * 512 < 130, "a short one has a short pill");
    hud::g_vh = was;
    press(kSettings, "API Test"), isBack();
}

// Everything an addon can do to itself while Kerosene is calling it.
void testPhoneInside() {
    static PhoneSeen s, t;
    static KeroPhoneApp app, other;
    const uint32_t tile = tileOf(kMainId, "test");
    struct Act { const char* name; void (*what)(); const char* told; };
    const Act acts[] = {
        {"removes it", [] { check(M::A->phone_app_remove(M::C, app) == KEROSENE_OK, "it can"); }, ""},
        {"closes it", [] { M::A->phone_app_close(M::C, app); }, "C"},
        {"opens another", [] { M::A->phone_app_open(M::C, other); }, "C"},
        {"adds it again", [] { check(addApp(M::A, s, "test", &app) == KEROSENE_OK, "it can"); }, "-"},
        {"leaves", [] { M::A->unregister_addon(M::C); }, ""},
        {"is switched off", [] { press(kSettings, "API Test"); }, ""},
        {"crashes", [] { crashNow(); }, "-"},
        {"turns everything off", [] { addons::effectsOff(); }, "C"},
    };
    for (const Act& act : acts)
        for (const int where : {0, 1, 2, 3}) {  // in its draw function, in OPENED, in a button, in CLOSED
            phone((std::string("phone: an app that ") + act.name + " in " + (where == 0 ? "its draw" : where == 1 ? "OPENED" : where == 2 ? "a button" : "CLOSED")).c_str());
            s = {}, t = {}, app = other = 0, g_ph.kept = true;
            addApp(M::A, s, "test", &app), addApp(M::A, t, "other", &other);
            openPhone(tile);
            const auto once = [&act] { s.onDraw = s.onEvent = nullptr, act.what(); };
            if (where == 0) s.onDraw = once;
            if (where == 1) s.onEvent = once;
            chooseTile(), frame();
            if (where == 2) frame(), s.onEvent = once, g_ph.pad = 2, frame(), g_ph.pad = 0;
            if (where == 3) s.onEvent = once, M::A->phone_app_close(M::C, app), frame();
            const size_t then = s.told.size();
            frames(5);
            const std::string after = s.told.substr(then);
            if (*act.told != '-' && where != 3) check(after == act.told || (after.empty() && s.told.back() == 'C'), "what it hears after that", s.told + " then " + after);
            if (!strcmp(act.name, "opens another")) check(t.told == "O" && g_ph.shown, "the other is open", t.told);
            const bool gone = !*act.told || !strcmp(act.name, "turns everything off");
            if (gone) check(offPhone() && !g.tiles.count(tile), "it's off the phone");
            check(count(s.told.begin(), s.told.end(), 'O') - count(s.told.begin(), s.told.end(), 'C') <= 1, "never opened twice", s.told);
            g_ph.drawn = false, frames(60);
            check(offPhone(), "and nothing is kept once the phone is away");
            if (addons::byContext(M::C)) press(kSettings, "API Test");
            frames(3);
            isBack();
        }
    // A draw function that always crashes: as a widget's, so its addon is switched off
    phone("phone: a draw function that crashes");
    s = {}, app = 0, addApp(M::A, s, "test", &app), s.onDraw = crashNow, openApp(tile), frames(10);
    check(logged("faulted in phone draw (access violation)") == 3 && logged("switched off after") == 1 && offPhone() && g.tiles.empty(), "it's switched off", num(logged("faulted in phone draw")));
    s = {}, isBack();
}

void testPhoneStops() {
    for (const Way& w : kWays) {
        if (!strcmp(w.name, "Undo It Myself")) continue;  // API Test's own undo page: it doesn't know this page's app
        phone((std::string("phone: ") + w.name).c_str());
        static PhoneSeen s, t;
        s = {}, t = {};
        KeroPhoneApp app = 0, theirs = 0;
        g_ph.kept = true;
        change();
        addApp(M::A, s, "test", &app), addApp(P::A, t, "test", &theirs);
        openApp(tileOf(kMainId, "test"));
        check(s.told == "O" && g_ph.shown && keptNow(), "it's open");
        w.stop();
        if (!strcmp(w.name, "an Insert reload")) addons::phoneUnload();  // its own handler: the stand-in only keeps the undo's
        const bool off = !strcmp(w.name, "Turn Everything Off");
        check(off || !g_ph.shown, "its picture goes at once");
        if (!w.again && !strcmp(w.name, "an Insert reload")) { check(g_ph.layers.empty() && !g_ph.shown, "and the layer"); isBack(); continue; }
        const size_t told = s.told.size();
        frames(3);
        check(offPhone() && !g.tiles.count(tileOf(kMainId, "test")), "off the phone, and the buttons are the game's");
        check(s.told == (off ? "OC" : "O") && (off || told == 1), "only Turn Everything Off tells it, the addon goes on then", s.told);
        check(g.tiles.size() == (w.both ? 0u : 1u), "the partner's stays unless it stopped too", num(int(g.tiles.size())));
        if (off) {
            check(M::A->phone_app_open(M::C, app) == KEROSENE_BAD_HANDLE, "the old handle is no good");
            KeroPhoneApp fresh = 0;
            check(addApp(M::A, s, "test", &fresh) == KEROSENE_OK && fresh != app, "it can be added again");
            s.told.clear(), focusTile(tileOf(kMainId, "test")), chooseTile(), frame();
            check(s.told == "O", "and opens", s.told);
        }
        if (addons::byContext(M::C)) press(kSettings, "API Test");
        if (addons::byContext(P::C)) press(kSettings, "API Test Partner");
        frames(3), isBack();
        check(g_ph.layers.empty(), "and no layer is left");
    }
}

// A ViceHook without the calls, one that can't here, and one that faults.
void testPhoneCant() {
    using F = vhx::Feature;
    char why[300];
    PhoneSeen s;
    KeroPhoneApp app = 5;
    const auto refused = [&](const char* what, bool reason = true) {
        app = 5;
        check(addApp(M::A, s, "test", &app) == KEROSENE_ERROR && !app && g.tiles.empty(), std::string(what) + ": KEROSENE_ERROR, and no tile");
        check(M::A->has_feature(M::C, "phone_app", why, sizeof why) == KEROSENE_FEATURE_NO && (!reason || *why) && !M::A->phone_is_open(M::C), std::string(what) + ": has_feature says no, and why", why);
    };
    phone("phone: an older ViceHook");
    g_oldViceHook = true, refused("too old");
    frames(5), g_oldViceHook = false;
    for (const F f : {F::PhoneApps, F::PhoneScreens}) g_say[f] = vhx::State::NotThisGame, refused("half of it"), g_say.clear();
    phone("phone: the game doesn't say which tile was chosen");
    g_ph.watches = false, refused("no watcher");
    check(has(why, "this game version"), "the reason", why);
    for (int i = 0; i < 100; ++i) addApp(M::A, s, "test", &app), M::A->has_feature(M::C, "phone_app", why, sizeof why), M::A->phone_is_open(M::C), frame();
    check(g_ph.watchTries == 1, "ViceHook isn't asked again and again", num(g_ph.watchTries));
    g_ph.watches = true, g_time += 61;
    check(addApp(M::A, s, "test", &app) == KEROSENE_OK && M::A->has_feature(M::C, "phone_app", why, sizeof why) == KEROSENE_FEATURE_YES, "a minute later it may work");
    phone("phone: no hooks for its screen");
    g_ph.hooks = false, refused("no screen");
    for (int i = 0; i < 100; ++i) addApp(M::A, s, "test", &app), M::A->phone_is_open(M::C), frame();
    check(g_ph.tries == 1, "asked once", num(g_ph.tries));
    phone("phone: the layer isn't taken");
    addApp(M::A, s, "test", &app), g_ph.layersWork = false, openApp(tileOf(kMainId, "test")), frames(5);
    check(s.told.empty() || s.told.back() == 'C', "no app without a picture", s.told);
    check(offPhone() && logged("phone: ViceHook couldn't draw on the phone's screen") == 1 && M::A->has_feature(M::C, "phone_app", why, sizeof why) == KEROSENE_FEATURE_NO, "off for this start, said once");

    // Whichever call faults, in the calls and in the frames
    int faulted = 0;
    const int before = g_fail;
    for (int n = 1; n < 120 && g_fail == before; ++n) {
        phone("phone: a ViceHook call faults");
        s = {}, app = 0, g_ph.kept = true, g.faultIn = n;
        s.onDraw = [] { M::A->clip_begin(M::C, 0, 0, 9, 9, 0), M::A->clip_end(M::C); };
        M::A->post_job(M::C, "add", [](void* p) { KeroPhoneApp h = 0; addApp(M::A, *static_cast<PhoneSeen*>(p), "test", &h); }, &s);
        frame();
        openApp(tileOf(kMainId, "test")), tap(2), tap(0x2000), leaveScreen(), frames(3), g_ph.drawn = false, frames(20);
        const bool did = !g.faultIn;
        faulted += did, g.faultIn = 0;
        if (addons::byContext(M::C)) press(kSettings, "API Test");
        frames(3);
        check(!keptNow() && !g_ph.recording && !g_ph.shown, "no picture, no recording and no button is left", num(n) + " " + g.faultedIn);
        isBack();
        if (!did) break;
    }
    check(faulted > 40, "enough of them did", num(faulted));
}

// What a review of it found.
void testPhoneReview() {
    const uint32_t tile = tileOf(kMainId, "test");
    char why[300];
    PhoneSeen s, t;
    KeroPhoneApp app = 0, two = 0;
    const auto start = [&](const char* name, bool kept) { phone(name), s = {}, t = {}, app = two = 0, g_ph.kept = kept; };
    const auto end = [&] { g_ph.pad = 0, press(kSettings, "API Test"), frames(3), isBack(); };

    start("phone: an app that never lets BACK close it", true);
    s.stays = 1, addApp(M::A, s, "test", &app), openApp(tile);
    for (int i = 0; i < 30; ++i) tap(0x2000);
    g_ph.pad = 0x2000, frames(45), g_ph.pad = 0, frame();
    check(s.told == "O" + std::string(31, 'B') && keptNow(), "pressed, or held for 0.9 seconds: it stays", s.told);
    s.told.clear(), g_ph.pad = 0x2000, frames(55);
    check(s.told == "BC" && phoneItem('T', "Test App"), "held for a second: it closes", s.told);
    frames(100);
    check(!keptNow(), "and the buttons are the game's");
    g_ph.pad = 0, frame(), s.told.clear(), chooseTile(), frames(2), g_ph.keys = {VK_BACK}, frames(55), g_ph.keys.clear(), frame();
    check(s.told == "OBC", "Backspace too", s.told);
    s.told.clear(), g_ph.pad = 0x2000, chooseTile(), frames(100);
    check(s.told == "O", "a BACK that was held before it opened doesn't count", s.told);
    end();

    start("phone: another plugin's picture on a closed phone", true);
    g_ph.layers[7] = {}, g_ph.shown = 7;
    for (int i = 0; i < 100; ++i) M::A->phone_is_open(M::C), frame();
    check(g_ph.shown == 7, "phone_is_open leaves it there");
    check(M::A->has_feature(M::C, "phone_app", why, sizeof why) == KEROSENE_FEATURE_YES, "has_feature: yes", why);
    g_ph.shown = 7;
    for (int i = 0; i < 100; ++i) M::A->has_feature(M::C, "phone_app", why, sizeof why), M::A->phone_is_open(M::C), g_time += 5;
    addApp(M::A, s, "test", &app), frames(5);
    check(g_ph.shown == 7, "asked again, and an app added: it isn't taken off once more");
    g_ph.shown = 0, g_ph.layers.erase(7), g_ph.drawn = true;
    check(M::A->phone_is_open(M::C) == KEROSENE_PHONE_IS_OPEN, "open");
    end();
    start("phone: phone_is_open alone", true);
    M::A->phone_is_open(M::C), g_ph.drawn = true, g_time += 1.1;
    check(M::A->phone_is_open(M::C) == KEROSENE_PHONE_IS_OPEN && !g_ph.sets, "it sees the phone open, and no picture is touched");
    g_ph.drawn = false;
    check(!M::A->phone_is_open(M::C), "and closed again at once"), g_ph.drawn = true;
    check(M::A->phone_is_open(M::C) == KEROSENE_PHONE_IS_OPEN, "and open"), g_ph.drawn = false;
    end();

    start("phone: a ViceHook that never can", true);
    g_ph.hooks = false;
    for (int i = 0; i < 300; ++i) M::A->has_feature(M::C, "phone_app", why, sizeof why), addApp(M::A, s, "test", &app), g_time += 10;
    check(g_ph.watchTries == 3 && g_ph.tries == 3, "asked three times in an hour, no more", num(g_ph.watchTries));
    for (int i = 0; i < 300; ++i) M::A->phone_is_open(M::C), g_time += 10;
    check(g_ph.devices <= 9, "phone_is_open gives up too", num(g_ph.devices));
    g_ph.hooks = true;
    check(M::A->has_feature(M::C, "phone_app", why, sizeof why) == KEROSENE_FEATURE_NO && *why, "no for this start", why);
    end();

    start("phone: another plugin takes the screen", true);
    addApp(M::A, s, "test", &app), openApp(tile), g_ph.layers[90] = {}, fScreenShow(90), frame();
    check(phoneItem('T', "the app") && keptNow(), "an open app takes it back: who has the buttons is seen");
    M::A->phone_app_close(M::C, app), frames(2), fScreenShow(90), frames(5);
    check(g_ph.shown == 90, "a name leaves it to the other");
    fScreenShow(0), g_ph.layers.erase(90);
    end();

    start("phone: opened again quickly", true);
    addApp(M::A, s, "test", &app), openPhone(tile), leaveScreen(), g_ph.drawn = false, frames(10), focusTile(tile), frames(10), g_ph.drawn = true, frames(3);
    check(phoneItem('T', "Test App"), "the focus told meanwhile isn't lost: its name is there");
    chooseTile(), frames(2);
    check(s.told == "O", "and it opens", s.told);
    end();

    start("phone: opened by the addon just as the phone opens", false);
    addApp(M::A, s, "test", &app), g_ph.drawn = true, frame();
    check(M::A->phone_app_open(M::C, app) == KEROSENE_OK, "it may"), frame(), focusTile(77), frames(3);
    check(s.told == "O", "the home screen's first focus doesn't close it", s.told);
    for (int i = 0; i < 100; ++i) M::A->phone_app_open(M::C, app), frame();
    focusTile(78), frame();
    check(s.told == "OC", "a later one does, also when the addon keeps on opening it", s.told);
    end();

    start("phone: ids and capitals", true);
    check(addApp(M::A, s, "Test", &app, "Upper") == KEROSENE_OK && addApp(M::A, t, "test", &two, "Lower") == KEROSENE_OK && app == two && g.tiles.size() == 1, "one app, as the header says");
    end();
}

// Two addons and a player do anything at any time. The rules hold in every frame.
void testPhoneAtRandom() {
    uint32_t seed = 4711;
    const auto dice = [&](int n) { return seed = seed * 1664525 + 1013904223, int((seed >> 8) % uint32_t(n)); };
    int opened = 0, did = 0;
    for (int round = 0; round < 40; ++round) {
        phone("phone: at random");
        struct App { PhoneSeen s; KeroPhoneApp h = 0; bool there = false; std::string id; uint32_t tile = 0; const Api* a = nullptr; } apps[6];
        g_ph.kept = round % 3 != 0;
        for (int i = 0; i < 6; ++i) apps[i].a = i < 3 ? M::A : P::A, apps[i].id = "app" + num(i), apps[i].tile = tileOf(i < 3 ? kMainId : kPartnerId, apps[i].id.c_str());
        std::string trouble;
        for (int step = 0; step < 400 && trouble.empty(); ++step) {
            App& x = apps[dice(6)];
            ++did;
            const auto one = [&] {
                switch (dice(12)) {
                case 0: case 1: x.there = addApp(x.a, x.s, x.id.c_str(), &x.h, "Name", float(dice(3) * 10)) == KEROSENE_OK; break;
                case 2: if (x.a->phone_app_remove(x.a->context, x.h) == KEROSENE_OK) x.there = false, x.s.told.clear(); break;
                case 3: x.a->phone_app_open(x.a->context, x.h); break;
                case 4: x.a->phone_app_close(x.a->context, x.h); break;
                case 5: focusTile(x.tile), chooseTile(); break;
                case 6: focusTile(dice(2) ? x.tile : 77u); break;
                case 7: leaveScreen(); break;
                case 8: g_ph.pad = dice(3) ? 0 : 1 << dice(14); break;
                case 9: x.s.stays = dice(2); break;
                case 10: ui::g_open = dice(4) == 0; break;
                case 11: if (dice(20) == 0) addons::effectsOff(); break;
                }
            };
            if (dice(3) == 0) x.s.onEvent = [&] { x.s.onEvent = nullptr, one(); };
            else if (dice(4) == 0) x.s.onDraw = [&] { x.s.onDraw = nullptr, one(); };
            else one();
            if (dice(30) == 0) g_ph.drawn = !g_ph.drawn, frames(g_ph.drawn ? 1 : 25);
            frame();
            int on = 0;
            for (App& p : apps) {
                bool is = false;
                for (const char e : p.s.told) {
                    if (e == 'O' ? is : !is) trouble = "app " + p.id + " was told " + p.s.told;
                    is = e == 'O' ? ++opened, true : e != 'C' && is;
                }
                on += is, p.s.told = is ? "O" : "";
            }
            if (on > 1) trouble = "two apps are open";
            if (!on && phoneItem('T', "the app")) trouble = "a picture of an app that isn't open";
            if (!g_ph.drawn && !addons::g_phone.open && (g_ph.shown || g_ph.padKept)) trouble = "something is on a closed phone";
        }
        check(trouble.empty(), "the rules hold", trouble);
        for (App& p : apps) p.s.onEvent = p.s.onDraw = nullptr;
        press(kSettings, "API Test"), press(kSettings, "API Test Partner"), g_ph.pad = 0, frames(30);
        check(offPhone() && g_ph.layers.empty(), "and at the end nothing is left");
        isBack();
    }
    printf("phone at random: %d steps, %d times opened\n", did, opened);
    check(opened > 1000, "enough opened", num(opened));
}

void testPhonePage() {  // API Test's own page, pressed as a player would
    phone("phone: API Test's page");
    const char* const page = "API Test: Phone Apps";
    g_ph.kept = true;
    press(page, "Open It Now"), check(logged("add the test app first") == 1, "nothing to open yet");
    frames(30), press(page, "Add a Test App");
    check(g.tiles.size() == 1 && g.tiles.begin()->second == KEROSENE_PHONE_ICON_WEATHER, "added");
    openPhone(g.tiles.begin()->first);
    check(phoneItem('T', "API Test"), "its name");
    chooseTile(), frame();
    check(phoneItem('T', "Clip and fonts") && phoneItem('T', "Row 8") && !phoneItem('T', "Row 12") && phoneItem('C'), "the list");
    for (int i = 0; i < 20; ++i) tap(2);
    frame();
    check(phoneItem('T', "Row 12") && !phoneItem('T', "Clip and fonts"), "scrolled to its end");
    for (int i = 0; i < 20; ++i) tap(1);
    tap(0x1000), frame();
    check(phoneItem('T', "Pricedown") && phoneItem('I') && !phoneItem('T', "Row 8"), "the page inside");
    tap(0x2000), frame();
    check(phoneItem('T', "Row 8"), "back to the list");
    check(text(page, "The Phone") == "open, with our app on it" && has(text(page, "Last Event"), "BACK, "), "what the page says", text(page, "Last Event"));
    tap(0x2000), frames(2);
    check(phoneItem('T', "API Test") && !keptNow() && has(text(page, "Last Event"), "CLOSED"), "back to the home screen");
    press(page, "Open It Now"), frames(2);
    check(phoneItem('T', "Row 8"), "opened from the menu");
    press(page, "Put It All Back"), frames(2);
    check(offPhone() && g.tiles.empty(), "all of it is back");
    isBack();
}

void testPhone() {
    testPhoneWay();
    testPhoneCalls();
    testPhoneStick();
    testPhoneDrawing();
    testPhoneInside();
    testPhoneStops();
    testPhoneCant();
    testPhoneReview();
    testPhoneAtRandom();
    testPhonePage();
}
