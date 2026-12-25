// API Test: Phone Apps (1.4). api_test_addon.cpp includes this once, inside its own code.
KeroMenu g_phonePage;
KeroPhoneApp g_phoneApp;
KeroTexture g_phonePic;
std::string g_phoneLast = "nothing yet";
int g_phoneRow, g_phoneInside, g_phoneEvents;  // the row that's picked; 1: the page inside is up
const char* const kPhoneRows[] = {"Clip and fonts", "A picture", "Row 3", "Row 4", "Row 5", "Row 6", "Row 7", "Row 8", "Row 9", "Row 10", "Row 11", "Row 12"};
constexpr int kPhoneRowCount = int(sizeof kPhoneRows / sizeof *kPhoneRows), kPhoneRowsSeen = 8;
constexpr float kPhoneRowHeight = 90, kPhoneListTop = 180;

KeroPhoneAppDescV1 phoneDesc(const char* id, const char* name, KeroHudDrawFn draw, KeroPhoneEventFn event) {
    KeroPhoneAppDescV1 d;
    memset(&d, 0, sizeof d);
    d.size = sizeof d, d.id = id, d.name = name, d.icon = KEROSENE_PHONE_ICON_WEATHER, d.draw = draw, d.event = event;
    return d;
}
std::string phoneEventName(int32_t e) {
    static const char* const kNames[] = {"", "OPENED", "CLOSED", "UP", "DOWN", "LEFT", "RIGHT", "SELECT", "BACK"};
    return e > 0 && e <= KEROSENE_PHONE_BACK ? kNames[e] : F("event %d", e);
}
KeroTextStyleV1 phoneText(KeroFont font, float size, uint32_t color, uint32_t flags = 0) {
    KeroTextStyleV1 s = KEROSENE_TEXT_STYLE(size, color);
    s.font = font, s.flags = flags;
    return s;
}
void drawPhonePage() {  // the page inside: what the draw_* calls do on the phone
    const struct { KeroFont font; const char* text; } fonts[] = {{KEROSENE_FONT_DEFAULT, "Default"}, {KEROSENE_FONT_IMPACT, "Impact"}, {KEROSENE_FONT_CONDENSED, "Condensed 0123456789"},
        {KEROSENE_FONT_SERIF, "Serif"}, {KEROSENE_FONT_PRICEDOWN, "Pricedown"}, {KEROSENE_FONT_PRICEDOWN_GOLD, "Pricedown gold"}};
    float y = 170;
    for (const auto& f : fonts) {
        const KeroTextStyleV1 s = phoneText(f.font, 40, 0xFFFFFFFF, KEROSENE_TEXT_SHADOW);
        A->draw_text_ex(C, 30, y, f.text, &s), y += 60;
    }
    A->draw_image(C, g_phonePic, 30, 560, 200, 200, 1);
    A->clip_begin(C, 282, 560, 200, 200, 100);  // the same picture in a circle
    A->draw_image(C, g_phonePic, 282, 560, 200, 200, 1);
    A->clip_end(C);
    A->clip_begin(C, 30, 800, 226, 60, 0);  // the right half is cut off, sharp
    A->draw_rect(C, 30, 800, 452, 60, 0x2FA36BFF);
    A->clip_end(C);
    for (int i = 0; i < 4; ++i) A->draw_circle(C, 300 + 50 * float(i), 830, 20, float(i) * 3, 0xE8618CFF);
}
void KEROSENE_CALL drawPhoneApp(void*, const KeroHudFrameV1* f) {
    A->draw_rect(C, 0, 0, f->width, f->height, 0x141A24FF);
    A->draw_rect(C, 0, 0, f->width, 140, 0x7A3E9DFF);
    const KeroTextStyleV1 title = phoneText(KEROSENE_FONT_DEFAULT, 44, 0xFFFFFFFF, KEROSENE_TEXT_MIDDLE);
    A->draw_text_ex(C, 30, 80, g_phoneInside ? kPhoneRows[g_phoneRow] : "API Test", &title);
    if (g_phoneInside) drawPhonePage();
    else {
        const int first = (std::max)(0, (std::min)(g_phoneRow - kPhoneRowsSeen / 2, kPhoneRowCount - kPhoneRowsSeen));  // the picked row stays in sight
        A->clip_begin(C, 0, kPhoneListTop, f->width, kPhoneRowHeight * kPhoneRowsSeen, 0);
        for (int i = first; i < kPhoneRowCount && i <= first + kPhoneRowsSeen; ++i) {
            const float y = kPhoneListTop + kPhoneRowHeight * float(i - first);
            if (i == g_phoneRow) A->draw_rect(C, 16, y + 4, f->width - 32, kPhoneRowHeight - 8, 0x2F6FDBFF);
            const KeroTextStyleV1 s = phoneText(KEROSENE_FONT_DEFAULT, 34, 0xFFFFFFFF, KEROSENE_TEXT_MIDDLE);
            A->draw_text_ex(C, 40, y + kPhoneRowHeight / 2, kPhoneRows[i], &s);
        }
        A->clip_end(C);
    }
    const KeroTextStyleV1 foot = phoneText(KEROSENE_FONT_DEFAULT, 26, 0x9FB0C8FF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
    A->draw_text_ex(C, f->width / 2, 970, F("%d events, the last: %s", g_phoneEvents, g_phoneLast.c_str()).c_str(), &foot);
}
int32_t KEROSENE_CALL onPhoneEvent(void*, const KeroPhoneEventV1* e) {
    ++g_phoneEvents, g_phoneLast = phoneEventName(e->event);
    switch (e->event) {
    case KEROSENE_PHONE_OPENED: g_phoneRow = g_phoneInside = 0; break;
    case KEROSENE_PHONE_UP: if (!g_phoneInside) g_phoneRow = (std::max)(0, g_phoneRow - 1); break;
    case KEROSENE_PHONE_DOWN: if (!g_phoneInside) g_phoneRow = (std::min)(kPhoneRowCount - 1, g_phoneRow + 1); break;
    case KEROSENE_PHONE_SELECT: g_phoneInside = 1; break;
    case KEROSENE_PHONE_BACK:
        if (!g_phoneInside) return 0;
        g_phoneInside = 0;
        return 1;
    }
    return 0;
}
void phoneAway() {
    if (g_phoneApp) A->phone_app_remove(C, g_phoneApp);
    if (g_phonePic) A->texture_release(C, g_phonePic);
    g_phoneApp = g_phonePic = 0;
}
void KEROSENE_CALL phoneAdd(void*) {
    if (!g_phonePic) {
        std::vector<uint32_t> px(64 * 64);
        for (uint32_t i = 0; i < 64 * 64; ++i) px[i] = (i % 64 * 4) << 24 | (i / 64 * 4) << 16 | 0x80FF;
        g_phonePic = A->texture_create(C, 64, 64, px.data());
    }
    const KeroPhoneAppDescV1 d = phoneDesc("test", "API Test", drawPhoneApp, onPhoneEvent);
    const int32_t r = A->phone_app_add(C, &d, &g_phoneApp);
    A->notify(C, r == KEROSENE_OK ? "API Test: the app is added. Close the phone and open it again to see its tile." : F("API Test: phone_app_add said no (%d)", r).c_str());
}
void KEROSENE_CALL phoneOpenNow(void*) {
    const int32_t r = A->phone_app_open(C, g_phoneApp);
    if (r != KEROSENE_OK) A->notify(C, r == KEROSENE_BAD_HANDLE ? "API Test: add the test app first" : "API Test: open the phone first");
}
void KEROSENE_CALL phoneBack(void*) { phoneAway(), g_phoneLast = "nothing yet", g_phoneEvents = 0; }

void testPhone() {  // the automatic checks
    if (!worksHere("phone_app", "phone apps")) return;
    const auto mine = [] { return U->count(C, UNDOTEST_TILE); };
    const auto nothing = [](void*, const KeroHudFrameV1*) {};
    const int had = mine();
    KeroPhoneAppDescV1 d = phoneDesc("auto", "API Test Auto", nothing, nullptr);
    KeroPhoneApp a = 0, same = 0;
    const int32_t r = A->phone_app_add(C, &d, &a);
    if (!ok(r == KEROSENE_OK && a && mine() == had + 1, "a phone app of our own", F("%d", r))) return;
    d.name = "Another Name", d.icon = KEROSENE_PHONE_ICON_NEWS;
    ok(A->phone_app_add(C, &d, &same) == KEROSENE_OK && same == a && mine() == had + 1, "the same id again: the same app, with another name and icon");
    ok(A->phone_app_redraw(C, a) == KEROSENE_OK && A->phone_app_close(C, a) == KEROSENE_OK, "one that isn't open: closed and drawn again without harm");
    if (A->phone_is_open(C) == KEROSENE_PHONE_IS_CLOSED) ok(A->phone_app_open(C, a) == KEROSENE_ERROR, "the phone is closed: no app opens");
    else note("a phone app while the phone is closed", "the phone is open: not tried");
    const UndoTestShare s = shareNow(UNDOTEST_SHARE_TILES);
    const int room = (std::min)(s.share - s.mine, s.most - s.used);
    std::vector<KeroPhoneApp> more;
    int32_t last = KEROSENE_OK;
    while (last == KEROSENE_OK && int(more.size()) <= room) {
        const std::string id = F("auto%d", int(more.size()));
        KeroPhoneApp one = 0;
        d.id = id.c_str();
        if ((last = A->phone_app_add(C, &d, &one)) == KEROSENE_OK) more.push_back(one);
    }
    ok(last == KEROSENE_LIMIT && int(more.size()) == room, "no more than our share: KEROSENE_LIMIT", F("%d more, then %d", int(more.size()), last));
    bool gone = true;
    for (KeroPhoneApp one : more) gone &= A->phone_app_remove(C, one) == KEROSENE_OK;
    ok(gone && A->phone_app_remove(C, a) == KEROSENE_OK && A->phone_app_remove(C, a) == KEROSENE_BAD_HANDLE && A->phone_app_open(C, a) == KEROSENE_BAD_HANDLE && mine() == had, "removed; removed twice: KEROSENE_BAD_HANDLE");
}
void buildPhonePage() {  // its page, and the link to it on the main page
    g_phoneApp = g_phonePic = 0, g_phoneLast = "nothing yet", g_phoneEvents = 0;  // a new start: Kerosene took the last one's away
    g_phonePage = A->menu_create(C, "API Test: Phone Apps");
    A->add_link(C, g_main, "Phone Apps", "An app of our own on the in-game phone: its tile, its name, its screen and the buttons.", g_phonePage);
    A->add_action(C, g_phonePage, "Add a Test App", "Then close this menu, open the phone and move to the new tile after the game's own (a weather icon). Its name should be under it, in a blue pill. "
                  "Choose it: a list in purple and blue. Up and down move and scroll it, and the game's phone must not move. Choose the first row for a page with six fonts, a picture, the same "
                  "picture in a circle and half a green bar. Back leaves that page, back again leaves the app, and the phone stays open.", phoneAdd, nullptr);
    A->add_action(C, g_phonePage, "Open It Now", "With the phone open: the app comes up without its tile.", phoneOpenNow, nullptr);
    A->add_info(C, g_phonePage, "Last Event", "What the app was told last. It's on the app's own screen too, at the bottom.",
                [](void*, char* out, uint32_t cap) { putText(out, cap, F("%s, %d in all", g_phoneLast.c_str(), g_phoneEvents)); }, nullptr);
    A->add_info(C, g_phonePage, "The Phone", "What phone_is_open says.", [](void*, char* out, uint32_t cap) {
        const int32_t is = A->phone_is_open(C);
        putText(out, cap, is == KEROSENE_PHONE_IS_YOURS ? "open, with our app on it" : is == KEROSENE_PHONE_IS_OPEN ? "open" : "closed");
    }, nullptr);
    A->add_action(C, g_phonePage, "Put It All Back", "The app goes, also while it's open. Its tile is gone the next time you open the phone.", phoneBack, nullptr);
}
