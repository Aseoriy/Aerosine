// API Test: every call of kerosene_addon.h with bad input. api_test_addon.cpp includes this once, inside its own code.
//
// Adding a call to the API? Give it a line at the end of kCalls. Without one this file doesn't compile, so neither does
// API Test, nor tests\undo_addons_test.cpp, which runs all of this without the game.
//
//   ANY(name, <the call with x as its context>, <what it answers then>, <its other bad input>)
//
// x is each context that isn't a running addon's (none, one Kerosene never gave, a stopped addon's). The other bad input is
// zero or more is(what, got, want). IN_DRAW is for calls that only work in a widget's draw function, IN_JOB in a job's.
// A { , } in the call or the answer needs a function of its own: a macro splits at the comma. A call that gives a handle answers
// 0 to bad input, the others a KEROSENE_* code. For a car or ped (uint64_t[2]) see badVehicles.
// Never here: a wild pointer (nothing can check one), another thread (the header rules it out), or a call that would change
// something for the player if it did work: check that in tests\undo_addons_test.cpp.

std::string g_wrong;  // what the call being tested answered wrongly
int g_inputs = 0;     // how many bad inputs it got
template <class T, class U> void is(const char* what, T got, U want) {
    ++g_inputs;
    if (got == T(want)) return;
    g_wrong += F("%s%s: %lld, not %lld", g_wrong.empty() ? "" : "; ", what, (long long)got, (long long)T(want));
}
void sent() { ++g_inputs; }  // for a call that answers nothing: that it comes back is the check
int (*g_commands)() = nullptr;  // how much the widget has drawn so far (only undo_addons_test.cpp can tell)
template <class F2> void nothing(const char* what, F2 draw) {  // DRAW must not draw
    const int was = g_commands ? g_commands() : 0;
    draw();
    is(what, (g_commands ? g_commands() : 0) - was, 0);
}

// One of each thing a call takes a handle of: a live one of ours, one that's gone, and the partner's.
struct Handles { uint32_t live, gone, theirs; };
Handles g_hud1, g_pic, g_key;
KeroItem g_rows[9], g_goneRow;
enum { R_ACTION, R_TOGGLE, R_INT, R_FLOAT, R_LIST, R_LINK, R_TEXT, R_INFO, R_HEADER };
int32_t g_goneSub;
KeroMarker g_goneMarker;
void* g_stopped = nullptr;  // the context of an addon that was stopped (undo_addons_test.cpp sets it)

const uint32_t kNoHandle = 0x7FFFFFFFu;
const float kNan = NAN, kInf = INFINITY, kMax = 3.4e38f;
const char* const kNotUtf8 = "\xFF\xC3\x80\xBF\xED\xA0\x80\xF8";
const Handles kNoApps = {0, ~0u, 0x80000001u};  // nobody has that many phone apps
const uint32_t kPixel = 0xFF;
const KeroTextStyleV1 kStyle = KEROSENE_TEXT_STYLE(20, 0xFFFFFFFF);
const KeroBoxStyleV1 kBox = [] { KeroBoxStyleV1 b; memset(&b, 0, sizeof b); b.size = sizeof b, b.fill = ~0u; return b; }();
std::string longText(size_t n = 100000) { return std::string(n, 'W'); }

void KEROSENE_CALL noAction(void*) {}
void KEROSENE_CALL noTick(void*, double) {}
void KEROSENE_CALL noDraw(void*, const KeroHudFrameV1*) {}
int32_t KEROSENE_CALL noService(void*, const KeroCallV1*) { return KEROSENE_OK; }
void KEROSENE_CALL onTick(void*, double dt);

// A handle that's no good for a call: none, one never given, one that's gone, the partner's.
template <class F2> void badHandles(const Handles& h, F2 call, int32_t want = KEROSENE_BAD_HANDLE) {
    is("handle 0", call(0u), want), is("a handle never given", call(kNoHandle), want);
    is("a handle that's gone", call(h.gone), want), is("the partner's handle", call(h.theirs), want);
}
// The same for a row, and the rows of a kind the call isn't for (KINDS: the ones it is for, as 1 << R_...). Not the partner's:
// pages and rows are numbered for each addon, so its handle can be one of ours too.
template <class F2> void badRows(F2 call, int kinds = 0x1FF) {
    badHandles({0, g_goneRow, kNoHandle}, call);
    is("a row past the page's last", call(g_rows[0] | 0x1FFF), KEROSENE_BAD_HANDLE), is("row 0 of our page", call(g_rows[0] & ~0x1FFFu), KEROSENE_BAD_HANDLE);
    for (int i = 0; i < 9; ++i) if (!(kinds >> i & 1)) is(F("a row of kind %d", i).c_str(), call(g_rows[i]), KEROSENE_BAD_HANDLE);
}
template <class F2> void badPages(F2 call) {
    is("page 0", call(0u), 0), is("a page never given", call(kNoHandle), 0), is("page 65", call(65u), 0);
}
// A folder call: no buffer, no room, too little room, one byte too little; and exactly enough works.
template <class F2> void badBuffers(F2 call) {
    char b[1024] = "x";
    is("no buffer", call(nullptr, 1024u), KEROSENE_BAD_ARG), is("no room", call(b, 0u), KEROSENE_BAD_ARG);
    const int32_t r = call(b, uint32_t(sizeof b));
    if (r != KEROSENE_OK) return;  // get_game_dir while it looks
    const uint32_t n = uint32_t(strlen(b));
    is("1 byte", call(b, 1u), KEROSENE_LIMIT), is("and it's empty", int(*b), 0);
    is("one byte too little", call(b, n), KEROSENE_LIMIT), is("exactly enough", call(b, n + 1), KEROSENE_OK);
}
// A struct Kerosene fills in (never one that describes something to make: see hud_create), with its size in front: none, size 0, one byte too small, and a bigger one from a later header.
template <class S, class F2> void badStruct(F2 call) {
    struct { S s; uint32_t after; } big;
    memset(&big, 0, sizeof big);
    is("no struct", call(static_cast<S*>(nullptr)), KEROSENE_BAD_ARG);
    is("size 0", call(&big.s), KEROSENE_BAD_ARG);
    big.s.size = sizeof(S) - 1;
    is("a size too small", call(&big.s), KEROSENE_BAD_ARG);
    big.s.size = 4096, big.after = 0x5AFE5AFEu;
    call(&big.s);
    is("nothing past the struct is written", big.after, 0x5AFE5AFEu), is("a bigger size stays", big.s.size, 4096u);
}
template <class F2> void badSpawn(F2 call) {
    uint64_t e[2] = {1, 1};
    is("model 0", call(0, 0, 0, e), KEROSENE_BAD_ARG), is("the handle is zeroed", e[0] | e[1], 0);
    is("nowhere to put the handle", call(1, 0, 0, nullptr), KEROSENE_BAD_ARG);
    for (float v : {kNan, kInf, -kMax, 100001.f}) is("a place that isn't one", call(1, v, 0, e), KEROSENE_BAD_ARG);
    for (float v : {kNan, kInf, 10001.f}) is("a heading that isn't one", call(1, 0, v, e), KEROSENE_BAD_ARG);
}

template <class F2> void something(F2 draw) {  // a good one does draw, or refusing would prove nothing
    const int was = g_commands ? g_commands() : 0;
    draw();
    if (g_commands) is("a good one draws", g_commands() > was, true);
}
// draw(v) with each of its N numbers not one in turn, and then all of them far too big.
template <int N, class F2> void badNumbers(F2 draw) {
    float v[N];
    for (float& x : v) x = 9;
    something([&] { draw(v); });
    for (int at = 0; at < N; ++at)
        for (float bad : {kNan, kInf, -kInf}) {
            for (float& x : v) x = 9;
            v[at] = bad;
            nothing(F("number %d is %f", at + 1, bad).c_str(), [&] { draw(v); });
        }
    for (float& x : v) x = -kMax;
    draw(v), sent();
}
std::vector<float> circleOf(int n) {
    std::vector<float> xy;
    for (int i = 0; i < n; ++i) xy.push_back(50 + 40 * cosf(6.2831853f * float(i) / float(n))), xy.push_back(50 + 40 * sinf(6.2831853f * float(i) / float(n)));
    return xy;
}

// Sound, the whole world and the picture (1.4).
const char* const kBadFiles[] = {nullptr, "", "..", "../x.wav", "a/../../x.wav", "a\\..\\..\\x.wav", "C:\\Windows\\Media\\ding.wav", "C:x.wav", "\\\\server\\share\\x.wav", "/x.wav", "x.wav:y", "*", "a\nb", kNotUtf8};
void badSoundOptions() {
    auto with = [](float volume, float range, uint64_t e, uint32_t size = sizeof(KeroSoundOptionsV1)) {
        KeroSoundOptionsV1 o;
        memset(&o, 0, sizeof o);
        o.size = size, o.volume = volume, o.range = range, o.entity[0] = o.entity[1] = e;
        return A->sound_play_at(C, "apitest_no_such.wav", 0, 0, 0, &o, nullptr);
    };
    is("options of size 0", with(1, 0, 0, 0), KEROSENE_BAD_ARG), is("one byte too small", with(1, 0, 0, sizeof(KeroSoundOptionsV1) - 1), KEROSENE_BAD_ARG);
    for (float v : {kNan, kInf, -0.1f, 1.1f}) is(F("volume %g", v).c_str(), with(v, 0, 0), KEROSENE_BAD_ARG);
    for (float v : {kNan, kInf, -2.f, 0.5f, 1001.f}) is(F("range %g", v).c_str(), with(1, v, 0), KEROSENE_BAD_ARG);
    is("a car and everywhere", with(1, KEROSENE_SOUND_EVERYWHERE, 1), KEROSENE_BAD_ARG), is("a car that's gone", with(1, 0, 1), KEROSENE_BAD_HANDLE);
}
template <class F2> void badValueNames(F2 call) {
    for (const char* n : {static_cast<const char*>(nullptr), "", " ", "weather snow", "weather.snow\n", kNotUtf8}) is(n ? n : "no name", call(n), KEROSENE_BAD_ARG);
    is("100,000 letters", call(longText().c_str()), KEROSENE_BAD_ARG), is("64 letters", call(longText(64).c_str()), KEROSENE_BAD_ARG);
    is("63 letters", call(longText(63).c_str()), KEROSENE_NOT_FOUND), is("a typing mistake", call("weather.snoww"), KEROSENE_NOT_FOUND);
}
void badWorldLists() {
    uint64_t e[2][2];
    uint32_t n = 5;
    for (int32_t kind : {-1, 4, 1 << 30}) is(F("kind %d", kind).c_str(), A->world_list(C, kind, nullptr, e, 2, &n), KEROSENE_BAD_ARG), is("the count is zeroed", n, 0);
    is("room for some, but nowhere", A->world_list(C, 0, nullptr, nullptr, 2, &n), KEROSENE_BAD_ARG), is("nothing wanted", A->world_list(C, 0, nullptr, nullptr, 0, nullptr), KEROSENE_BAD_ARG);
    auto with = [&](float radius, const float* at, const char* owner, uint32_t size = sizeof(KeroWorldOptionsV1)) {
        KeroWorldOptionsV1 o;
        memset(&o, 0, sizeof o);
        o.size = size, o.radius = radius, o.at = at, o.owner = owner;
        return A->world_list(C, 0, &o, e, 2, &n);
    };
    const float nowhere[3] = {0, kNan, 0}, farOff[3] = {0, 0, 200000};
    is("options of size 0", with(1, nullptr, nullptr, 0), KEROSENE_BAD_ARG);
    for (float v : {kNan, kInf, -1.f}) is(F("radius %g", v).c_str(), with(v, nullptr, nullptr), KEROSENE_BAD_ARG);
    is("a place that isn't one", with(1, nowhere, nullptr), KEROSENE_BAD_ARG), is("one off the map", with(1, farOff, nullptr), KEROSENE_BAD_ARG);
    is("an owner without a name", with(0, nullptr, ""), KEROSENE_BAD_ARG), is("an owner of 65 bytes", with(0, nullptr, longText(65).c_str()), KEROSENE_BAD_ARG);
}
template <class F2> void badPictureNames(F2 call) {
    is("no name", call(static_cast<const char*>(nullptr)), KEROSENE_BAD_ARG), is("65 characters", call(longText(65).c_str()), KEROSENE_BAD_ARG);
    for (const char* n : {"", "a b", "a/b", "%s", kNotUtf8}) is(n, call(n), KEROSENE_BAD_ARG);
}

// Vehicles and map markers (1.4). Kerosene checks numbers and pointers before the car, so bad ones are tried with a car that
// isn't there, and nothing can change. The other way round a good number and that car give KEROSENE_BAD_HANDLE.
const uint64_t kNothing[2] = {0, 0}, kGoneCar[2] = {1, 1};
template <class F2> void badGone(F2 call) {  // a ped of zeros is the player's NULL written wrong: never taken for the player
    static const uint64_t other[2] = {~0ull, 77};
    is("a ped that's gone", call(kGoneCar), KEROSENE_BAD_HANDLE), is("a ped that never was", call(other), KEROSENE_BAD_HANDLE);
}
template <class F2> void badVehicles(F2 call, bool pedToo = true) {  // PEDTOO: a ped is no good either
    is("no vehicle", call(static_cast<const uint64_t*>(nullptr)), KEROSENE_BAD_ARG), is("a vehicle of zeros", call(kNothing), KEROSENE_BAD_ARG);
    is("one that's gone", call(kGoneCar), KEROSENE_BAD_HANDLE);
    uint64_t me[2] = {0, 0};
    if (pedToo && U && U->player(C, me) == KEROSENE_OK) is("your own ped", call(me), KEROSENE_BAD_HANDLE);
}
template <class F2> void badBodyNames(F2 call) {  // a part of a body, or a bone
    is("no name", call(static_cast<const char*>(nullptr)), KEROSENE_BAD_ARG);
    for (const char* n : {"", "a b", "a/b", "%s", "0x", "0x0", "0x123456789", "0xhead", kNotUtf8}) is(n, call(n), KEROSENE_BAD_ARG);
    for (int n : {64, 5000}) is(F("%d characters", n).c_str(), call(longText(size_t(n)).c_str()), KEROSENE_BAD_ARG);
}
template <class F2> void badBones(F2 call, float low, float high) {  // CALL(ped, bone, x, y, z)
    badVehicles([&](const uint64_t* p) { return call(p, "head", 1.f, 1.f, 1.f); }, false);
    badBodyNames([&](const char* n) { return call(kGoneCar, n, 1.f, 1.f, 1.f); });
    is("a bone's number that's too big", call(kGoneCar, "0x10000", 1.f, 1.f, 1.f), KEROSENE_BAD_ARG);
    for (float v : {kNan, kInf, -kInf, kMax, -kMax, nextafterf(low, -INFINITY), nextafterf(high, INFINITY)})
        for (int at = 0; at < 3; ++at) is(F("%g", v).c_str(), call(kGoneCar, "head", at == 0 ? v : 1.f, at == 1 ? v : 1.f, at == 2 ? v : 1.f), KEROSENE_BAD_ARG);
    for (float v : {low, high}) is(F("%g on a ped that's gone", v).c_str(), call(kGoneCar, "head", v, v, v), KEROSENE_BAD_HANDLE);
}
void badHandlingValues() {
    std::vector<HandlingRange> all(std::begin(kRanges), std::end(kRanges));
    for (int gear : {0, 1, 15}) all.push_back(rangeOf(KEROSENE_HANDLING_GEAR(gear)));
    for (const HandlingRange& r : all) {
        auto set = [&r](float v) { return A->vehicle_handling_set(C, kGoneCar, r.field, v); };
        for (float v : {kNan, kInf, -kInf, kMax, -kMax, tooLow(r), tooHigh(r)}) is(F("field %d at %g", r.field, v).c_str(), set(v), KEROSENE_BAD_ARG);
        for (float v : {r.least, r.most}) is(F("field %d at %g, the end of its range", r.field, v).c_str(), set(v), KEROSENE_BAD_HANDLE);
    }
}
template <class F2> void badPlaces(F2 call) {
    for (int at = 0; at < 3; ++at)
        for (float bad : {kNan, kInf, -kMax, 100001.f}) {
            float v[3] = {0, 0, 0};
            v[at] = bad;
            is("a place that isn't one", call(v[0], v[1], v[2]), KEROSENE_BAD_ARG);
        }
}
template <class F2> void badMarkers(F2 call) {
    badHandles({0, g_goneMarker, kNoHandle}, call);
    is("handle 0xFFFFFFFF", call(~0u), KEROSENE_BAD_HANDLE);
    std::string r;  // the partner makes one for this, and takes it off again in the same frame
    if (callFor("apitest.partner.handles", "{\"marker\":true}", &r) != KEROSENE_OK) return;
    const uint32_t theirs = uint32_t(strtoul(jget(r.c_str(), "marker").c_str(), nullptr, 10));
    if (!theirs) return;  // no map markers here, or an older partner
    is("the partner's marker", call(theirs), KEROSENE_BAD_HANDLE);
    callFor("apitest.partner.handles", "{\"marker\":false}", &r);
    is("and the partner still had it", atoi(jget(r.c_str(), "removed").c_str()), KEROSENE_OK);
}

// The game's own messages (1.4). All of it is refused before the game is asked, so nothing may be up after it.
struct MessageMost { int32_t kind; size_t text; float seconds; int32_t place; };  // the most each takes
const MessageMost kMost[] = {
    {KEROSENE_GAME_OBJECTIVE, KEROSENE_GAME_TEXT_MAX, 3600, 1}, {KEROSENE_GAME_HINT, KEROSENE_GAME_TEXT_MAX, 60, 1}, {KEROSENE_GAME_SUBTITLE, KEROSENE_GAME_SUBTITLE_MAX, 30, 1},
    {KEROSENE_GAME_NOTICE, KEROSENE_GAME_TEXT_MAX, 60, 3}, {KEROSENE_GAME_PROMPT, KEROSENE_GAME_TEXT_MAX, 3600, 4}, {KEROSENE_GAME_ALERT, KEROSENE_GAME_ALERT_MAX, 3600, 1}};
// Not UTF-8, "/" in two and in three bytes, half a surrogate, past the last character, a letter cut off at the end (2, 3 and 4 bytes); control characters.
const char* const kBadTexts[] = {kNotUtf8, "a\xC0\xAF", "a\xE0\x80\xAF", "a\xED\xA0\x80", "a\xF4\x90\x80\x80", "a\xC3", "a\xE6\x97", "a\xF0\x9F\x98", "\x80", "a\rb", "a\tb", "a\x7F", "\x01"};
// Apps on the phone (1.4): one good description with one thing wrong at a time, so none is ever added.
void badPhoneApp() {
    KeroPhoneApp app = 5;
    const std::string id33 = longText(33), name64 = longText(64), endless = longText();
    const auto with = [&](const char* what, auto change) {
        KeroPhoneAppDescV1 d;
        memset(&d, 0, sizeof d);
        d.size = sizeof d, d.id = "bad", d.name = "Bad", d.draw = noDraw;
        change(d), app = 5;
        is(what, A->phone_app_add(C, &d, &app), KEROSENE_BAD_ARG), is("the app is zeroed", app, 0);
    };
    is("no description", A->phone_app_add(C, nullptr, &app), KEROSENE_BAD_ARG), is("and the app is zeroed", app, 0);
    with("size 0", [](auto& d) { d.size = 0; }), with("a size too small", [](auto& d) { d.size = sizeof d - 1; });
    with("flags nobody knows", [](auto& d) { d.flags = 1; }), with("no draw function", [](auto& d) { d.draw = nullptr; });
    for (const char* id : {static_cast<const char*>(nullptr), "", "a b", "a/b", "a,b", "\xC3\xA4", kNotUtf8, id33.c_str(), endless.c_str()}) with("a bad id", [&](auto& d) { d.id = id; });
    for (const char* n : {static_cast<const char*>(nullptr), "", "two\nlines", name64.c_str(), endless.c_str()}) with("a bad name", [&](auto& d) { d.name = n; });
    for (const char* n : kBadTexts) with("a name that isn't UTF-8", [&](auto& d) { d.name = n; });
    for (float hz : {kNan, kInf, -1.f, 1001.f}) with(F("%g draws a second", hz).c_str(), [&](auto& d) { d.redraw_hz = hz; });
}
void badMessages() {
    const int was = U ? messagesUp() : 0;
    const auto show = [](const char* what, int32_t kind, const char* text, const KeroGameOptionsV1* o = nullptr) {
        is(F("kind %d, %s", kind, what).c_str(), A->game_show(C, kind, text, o), KEROSENE_BAD_ARG);
    };
    for (int32_t kind : {0, 7, -1}) show("which there isn't", kind, "x");
    for (const MessageMost& m : kMost) {
        show("no text", m.kind, nullptr), show("an empty text", m.kind, "");
        show("one byte too long", m.kind, longText(m.text + 1).c_str()), show("100,000 letters", m.kind, longText().c_str());
        for (const char* t : kBadTexts) show(F("the text %s", oneLine(t).c_str()).c_str(), m.kind, t);
        if (m.kind != KEROSENE_GAME_ALERT) show("two lines", m.kind, "a\nb");
        KeroGameOptionsV1 o = messageOptions();
        for (uint32_t size : {0u, uint32_t(sizeof o) - 1}) o.size = size, show(F("options of size %u", size).c_str(), m.kind, "x", &o);
        for (float s : {kNan, kInf, -kInf, -1.f, 0.5f, m.seconds + 1}) o = messageOptions(s), show(F("%g seconds", s).c_str(), m.kind, "x", &o);
        if (m.place == 1) continue;
        for (int32_t p : {-1, m.place + 1, INT32_MAX}) o = messageOptions(), o.place = p, show(F("place %d", p).c_str(), m.kind, "x", &o);
    }
    KeroGameOptionsV1 o = messageOptions();
    for (int32_t look : {-1, 2}) o.look = look, show(F("look %d", look).c_str(), KEROSENE_GAME_NOTICE, "x", &o);
    for (int32_t kind : {KEROSENE_GAME_HINT, KEROSENE_GAME_ALERT}) {
        o = messageOptions();
        const std::string tooLong = longText(size_t(kind == KEROSENE_GAME_HINT ? KEROSENE_GAME_TEXT_MAX : KEROSENE_GAME_ALERT_TITLE_MAX) + 1);
        for (const char* t : kBadTexts) o.title = t, show(F("the title %s", oneLine(t).c_str()).c_str(), kind, "x", &o);
        o.title = "a\nb", show("a title of two lines", kind, "x", &o);
        o.title = tooLong.c_str(), show("a title one byte too long", kind, "x", &o);
    }
    o = messageOptions();
    const std::string wide = longText(size_t(KEROSENE_GAME_ALERT_BUTTON_MAX) + 1), second = "a\n" + wide;
    for (const char* b : {"1\n2\n3\n4\n5", "a\n\nb", "\na", "a\n", "\n", wide.c_str(), second.c_str()}) o.buttons = b, show(F("the buttons %s", oneLine(b).c_str()).c_str(), KEROSENE_GAME_ALERT, "x", &o);
    for (const char* b : kBadTexts) o.buttons = b, show(F("the button %s", oneLine(b).c_str()).c_str(), KEROSENE_GAME_ALERT, "x", &o);
    if (U) is("none of it is up", messagesUp(), was);
}
template <class F2> void badMessagePlaces(F2 call, int32_t want, bool all) {  // ALL: kind 0 is everything there
    for (int32_t kind : {7, -1}) is(F("kind %d", kind).c_str(), call(kind, 0), want);
    if (!all) is("kind 0", call(KEROSENE_GAME_ALL, 0), want);
    for (const MessageMost& m : kMost) for (int32_t p : {-1, m.place + 1, INT32_MAX}) is(F("kind %d, place %d", m.kind, p).c_str(), call(m.kind, p), want);
}

enum Where { TICK, DRAWING, JOB };
struct CallTest {
    const char* name;
    size_t at;  // its place in the table
    Where where;
    void (*context)(void* x);
    void (*rest)();
};
#define CALL_TEST(where, name, call, want, ...) \
    {#name, offsetof(KeroseneApiV1, name), where, [](void* x) { is("a context that isn't one", A->call, want); }, []() { __VA_ARGS__; }},
#define ANY(name, call, want, ...) CALL_TEST(TICK, name, call, want, __VA_ARGS__)
#define IN_JOB(name, call, want, ...) CALL_TEST(JOB, name, call, want, __VA_ARGS__)
// The calls that answer nothing.
#define SILENT(where, name, call, ...) {#name, offsetof(KeroseneApiV1, name), where, [](void* x) { nothing("a context that isn't one", [x] { A->call; }); }, []() { __VA_ARGS__; }},
#define IN_DRAW(name, call, ...) SILENT(DRAWING, name, call, __VA_ARGS__)

constexpr CallTest kCalls[] = {
    // ---- 1.0 and 1.1
    ANY(register_tick, register_tick(x, noTick, nullptr), KEROSENE_NOT_ACTIVE,
        is("no function: none", A->register_tick(C, nullptr, nullptr), KEROSENE_OK); is("ours again", A->register_tick(C, onTick, nullptr), KEROSENE_OK))
    ANY(unregister_addon, unregister_addon(x), KEROSENE_NOT_ACTIVE)
    ANY(post_job, post_job(x, "x", noAction, nullptr), KEROSENE_NOT_ACTIVE,
        is("no function", A->post_job(C, "x", nullptr, nullptr), KEROSENE_BAD_ARG); const int32_t r = A->post_job(C, nullptr, noAction, nullptr); is("no name is fine", r == KEROSENE_OK || r == KEROSENE_QUEUE_FULL, true))
    ANY(menu_create, menu_create(x, "x"), 0, is("no title", A->menu_create(C, nullptr), 0))
    ANY(menu_set_visible, menu_set_visible(x, g_scratch, 1), KEROSENE_BAD_HANDLE, badHandles({0, 65, kNoHandle}, [](uint32_t h) { return A->menu_set_visible(C, h, 1); }))
    ANY(add_action, add_action(x, g_scratch, "x", "", noAction, nullptr), 0,
        badPages([](uint32_t p) { return A->add_action(C, p, "x", "", noAction, nullptr); }); is("no label", A->add_action(C, g_scratch, nullptr, "", noAction, nullptr), 0))
    ANY(add_toggle, add_toggle(x, g_scratch, "x", "", 0, nullptr, nullptr), 0,
        badPages([](uint32_t p) { return A->add_toggle(C, p, "x", "", 0, nullptr, nullptr); }); is("no label", A->add_toggle(C, g_scratch, nullptr, "", 0, nullptr, nullptr), 0))
    ANY(add_int, add_int(x, g_scratch, "x", "", 0, 0, 1, 1, "%d", nullptr, nullptr), 0,
        badPages([](uint32_t p) { return A->add_int(C, p, "x", "", 0, 0, 1, 1, "%d", nullptr, nullptr); });
        is("least above most", A->add_int(C, g_scratch, "x", "", 0, 2, 1, 1, "%d", nullptr, nullptr), 0);
        is("no label", A->add_int(C, g_scratch, nullptr, "", 0, 0, 1, 1, "%d", nullptr, nullptr), 0))
    ANY(add_float, add_float(x, g_scratch, "x", "", 0, 0, 1, 1, "%f", nullptr, nullptr), 0,
        badPages([](uint32_t p) { return A->add_float(C, p, "x", "", 0, 0, 1, 1, "%f", nullptr, nullptr); });
        is("least above most", A->add_float(C, g_scratch, "x", "", 0, 2, 1, 1, "%f", nullptr, nullptr), 0);
        is("least not a number", A->add_float(C, g_scratch, "x", "", 0, kNan, 1, 1, "%f", nullptr, nullptr), 0);
        is("most not a number", A->add_float(C, g_scratch, "x", "", 0, 0, kNan, 1, "%f", nullptr, nullptr), 0))
    ANY(add_list, add_list(x, g_scratch, "x", "", &kNotUtf8, 1, 0, nullptr, nullptr), 0,
        badPages([](uint32_t p) { return A->add_list(C, p, "x", "", &kNotUtf8, 1, 0, nullptr, nullptr); });
        is("no options", A->add_list(C, g_scratch, "x", "", nullptr, 1, 0, nullptr, nullptr), 0); is("0 options", A->add_list(C, g_scratch, "x", "", &kNotUtf8, 0, 0, nullptr, nullptr), 0);
        is("129 options (not read)", A->add_list(C, g_scratch, "x", "", &kNotUtf8, 129, 0, nullptr, nullptr), 0))
    ANY(add_link, add_link(x, g_scratch, "x", "", g_scratch), 0,
        badPages([](uint32_t p) { return A->add_link(C, p, "x", "", g_scratch); }); badPages([](uint32_t p) { return A->add_link(C, g_scratch, "x", "", p); }))
    ANY(add_info, add_info(x, g_scratch, "x", "", nullptr, nullptr), 0,
        badPages([](uint32_t p) { return A->add_info(C, p, "x", "", nullptr, nullptr); }); is("no label", A->add_info(C, g_scratch, nullptr, "", nullptr, nullptr), 0))
    ANY(item_set_label, item_set_label(x, g_rows[0], "x"), KEROSENE_BAD_HANDLE,
        badRows([](uint32_t h) { return A->item_set_label(C, h, "x"); }); is("no text", A->item_set_label(C, g_rows[0], nullptr), KEROSENE_BAD_HANDLE);
        is("100,000 letters: cut", A->item_set_label(C, g_rows[0], longText().c_str()), KEROSENE_OK); is("not UTF-8", A->item_set_label(C, g_rows[0], kNotUtf8), KEROSENE_OK))
    ANY(item_set_badge, item_set_badge(x, g_rows[0], 0), KEROSENE_BAD_HANDLE, badRows([](uint32_t h) { return A->item_set_badge(C, h, 0); });
        is("badge -1", A->item_set_badge(C, g_rows[0], -1), KEROSENE_BAD_HANDLE); is("badge 3", A->item_set_badge(C, g_rows[0], 3), KEROSENE_BAD_HANDLE))
    ANY(item_set_toggle, item_set_toggle(x, g_rows[R_TOGGLE], 1), KEROSENE_BAD_HANDLE, badRows([](uint32_t h) { return A->item_set_toggle(C, h, 1); }, 1 << R_TOGGLE))
    ANY(item_set_int, item_set_int(x, g_rows[R_INT], 1), KEROSENE_BAD_HANDLE, badRows([](uint32_t h) { return A->item_set_int(C, h, 1); }, 1 << R_INT);
        is("past the most: the most", A->item_set_int(C, g_rows[R_INT], INT32_MAX), KEROSENE_OK); is("below the least: the least", A->item_set_int(C, g_rows[R_INT], INT32_MIN), KEROSENE_OK))
    ANY(item_set_float, item_set_float(x, g_rows[R_FLOAT], 1), KEROSENE_BAD_HANDLE, badRows([](uint32_t h) { return A->item_set_float(C, h, 1); }, 1 << R_FLOAT);
        is("not a number", A->item_set_float(C, g_rows[R_FLOAT], kNan), A->abi_minor >= 4 ? KEROSENE_BAD_ARG : KEROSENE_OK); is("past the most: the most", A->item_set_float(C, g_rows[R_FLOAT], kInf), KEROSENE_OK))
    ANY(item_set_list, item_set_list(x, g_rows[R_LIST], 0), KEROSENE_BAD_HANDLE, badRows([](uint32_t h) { return A->item_set_list(C, h, 0); }, 1 << R_LIST);
        is("option -1: the first", A->item_set_list(C, g_rows[R_LIST], -1), KEROSENE_OK); is("past the last: the last", A->item_set_list(C, g_rows[R_LIST], INT32_MAX), KEROSENE_OK))
    ANY(item_remove, item_remove(x, g_rows[0]), KEROSENE_BAD_HANDLE, badRows([](uint32_t h) { return A->item_remove(C, h); }))
    SILENT(TICK, notify, notify(x, "a context that isn't one"), A->notify(C, nullptr); sent())
    SILENT(TICK, log, log(x, 0, "a context that isn't one"), A->log(C, 0, nullptr); sent(); A->log(C, -5, "level -5"); sent(); A->log(C, 99, longText().c_str()); sent(); A->log(C, 0, "%s%n%s"); sent())
    ANY(subscribe, subscribe(x, KEROSENE_EVENT_MENU_OPENED, nothingEvent, nullptr), 0,
        is("event 0", A->subscribe(C, 0, nothingEvent, nullptr), 0); is("event 0xFFFFFFFF", A->subscribe(C, 0xFFFFFFFFu, nothingEvent, nullptr), 0);
        is("no function", A->subscribe(C, KEROSENE_EVENT_MENU_OPENED, nullptr, nullptr), 0))
    ANY(unsubscribe, unsubscribe(x, 1), KEROSENE_NOT_ACTIVE, is("0", A->unsubscribe(C, 0), KEROSENE_BAD_HANDLE); is("-1", A->unsubscribe(C, -1), KEROSENE_BAD_HANDLE);
        is("one that's gone", A->unsubscribe(C, g_goneSub), KEROSENE_BAD_HANDLE))
    ANY(menu_clear, menu_clear(x, g_scratch), KEROSENE_BAD_HANDLE, badHandles({0, 65, kNoHandle}, [](uint32_t h) { return A->menu_clear(C, h); }))
    ANY(item_set_visible, item_set_visible(x, g_rows[0], 1), KEROSENE_BAD_HANDLE, badRows([](uint32_t h) { return A->item_set_visible(C, h, 1); }))
    ANY(item_set_description, item_set_description(x, g_rows[0], "x"), KEROSENE_BAD_HANDLE, badRows([](uint32_t h) { return A->item_set_description(C, h, "x"); });
        is("no text", A->item_set_description(C, g_rows[0], nullptr), KEROSENE_BAD_HANDLE); is("100,000 letters: cut", A->item_set_description(C, g_rows[0], longText().c_str()), KEROSENE_OK))
    ANY(get_data_dir, get_data_dir(x, nullptr, 0), KEROSENE_NOT_ACTIVE, badBuffers([](char* b, uint32_t n) { return A->get_data_dir(C, b, n); }))
    ANY(get_state, get_state(x), 0)
    ANY(add_data, add_data(x, KEROSENE_DATA_VEHICLE, "x", "x", 0), KEROSENE_NOT_ACTIVE,
        is("kind -1", A->add_data(C, -1, "x", "x", 0), KEROSENE_BAD_ARG); is("kind 3", A->add_data(C, 3, "x", "x", 0), KEROSENE_BAD_ARG);
        is("no name", A->add_data(C, 0, "x", nullptr, 0), KEROSENE_BAD_ARG); is("an empty name", A->add_data(C, 0, "x", "", 0), KEROSENE_BAD_ARG);
        is("a name of 65 letters", A->add_data(C, 0, "x", longText(65).c_str(), 0), KEROSENE_BAD_ARG); is("| in a name", A->add_data(C, 0, "x", "a|b", 0), KEROSENE_BAD_ARG);
        is("a DEL in a name", A->add_data(C, 0, "x", "a\x7F", 0), KEROSENE_BAD_ARG); is("two lines", A->add_data(C, 0, "x", "a\nb", 0), KEROSENE_BAD_ARG); is("a group of 49 letters", A->add_data(C, 0, longText(49).c_str(), "x", 0), KEROSENE_BAD_ARG))
    ANY(add_location, add_location(x, "x", 0, 0, 0, "", "", ""), KEROSENE_NOT_ACTIVE,
        is("no name", A->add_location(C, nullptr, 0, 0, 0, "", "", ""), KEROSENE_BAD_ARG); is("| in a name", A->add_location(C, "a|b", 0, 0, 0, "", "", ""), KEROSENE_BAD_ARG);
        is("not a number", A->add_location(C, "x", kNan, 0, 0, "", "", ""), KEROSENE_BAD_ARG); is("infinity", A->add_location(C, "x", 0, 0, kInf, "", "", ""), KEROSENE_BAD_ARG);
        is("y not a number", A->add_location(C, "x", 0, kNan, 0, "", "", ""), KEROSENE_BAD_ARG); is("a region of 49 letters", A->add_location(C, "x", 0, 0, 0, longText(49).c_str(), "", ""), KEROSENE_BAD_ARG);
        is("a district of 49 letters", A->add_location(C, "x", 0, 0, 0, "", longText(49).c_str(), ""), KEROSENE_BAD_ARG); is("| in a category", A->add_location(C, "x", 0, 0, 0, "", "", "a|b"), KEROSENE_BAD_ARG))
    ANY(add_header, add_header(x, g_scratch, "x"), 0, badPages([](uint32_t p) { return A->add_header(C, p, "x"); }))
    ANY(add_text_input, add_text_input(x, g_scratch, "x", "", "", "", nullptr, nullptr), 0,
        badPages([](uint32_t p) { return A->add_text_input(C, p, "x", "", "", "", nullptr, nullptr); }); is("no label", A->add_text_input(C, g_scratch, nullptr, "", "", "", nullptr, nullptr), 0))
    ANY(item_set_text, item_set_text(x, g_rows[R_TEXT], "x"), KEROSENE_BAD_HANDLE, badRows([](uint32_t h) { return A->item_set_text(C, h, "x"); }, 1 << R_TEXT);
        is("no text", A->item_set_text(C, g_rows[R_TEXT], nullptr), KEROSENE_BAD_HANDLE); is("100,000 letters: cut", A->item_set_text(C, g_rows[R_TEXT], longText().c_str()), KEROSENE_OK))
    ANY(item_set_saved, item_set_saved(x, g_rows[R_INT], 0), KEROSENE_BAD_HANDLE,
        badRows([](uint32_t h) { return A->item_set_saved(C, h, 0); }, 1 << R_TOGGLE | 1 << R_INT | 1 << R_FLOAT | 1 << R_LIST | 1 << R_TEXT))
    // ---- 1.2
    IN_JOB(spawn_vehicle, spawn_vehicle(x, 1, 0, 0, 0, 0, nullptr), KEROSENE_NOT_ACTIVE, badSpawn([](uint64_t k, float v, float h, uint64_t* e) { return A->spawn_vehicle(C, k, v, 0, 0, h, e); }))
    IN_JOB(spawn_ped, spawn_ped(x, 1, 0, 0, 0, 0, nullptr), KEROSENE_NOT_ACTIVE, badSpawn([](uint64_t k, float v, float h, uint64_t* e) { return A->spawn_ped(C, k, 0, v, 0, h, e); }))
    IN_JOB(spawn_object, spawn_object(x, 1, 0, 0, 0, 0, nullptr), KEROSENE_NOT_ACTIVE, badSpawn([](uint64_t k, float v, float h, uint64_t* e) { return A->spawn_object(C, k, 0, 0, v, h, e); }))
    ANY(delete_spawned, delete_spawned(x, nullptr), KEROSENE_NOT_ACTIVE, const uint64_t none[2] = {0, 0}, wild[2] = {~0ull, ~0ull};
        is("no handle", A->delete_spawned(C, nullptr), KEROSENE_BAD_ARG); is("0", A->delete_spawned(C, none), KEROSENE_BAD_ARG); is("one never given", A->delete_spawned(C, wild), KEROSENE_BAD_HANDLE))
    ANY(model_key, model_key(x, "buffalo"), 0, is("no name", A->model_key(C, nullptr), 0); is("spaces", A->model_key(C, "  "), 0); is("65 letters", A->model_key(C, longText(65).c_str()), 0))
    ANY(model_kind, model_kind(x, A->model_key(C, "buffalo")), -1, is("0", A->model_kind(C, 0), -1))
    ANY(get_player_position, get_player_position(x, nullptr), KEROSENE_NOT_ACTIVE, is("nowhere to put it", A->get_player_position(C, nullptr), KEROSENE_BAD_ARG))
    // ---- 1.3
    ANY(get_workshop_info, get_workshop_info(x, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroWorkshopInfoV1>([](KeroWorkshopInfoV1* s) { return A->get_workshop_info(C, s); }))
    ANY(open_workshop_page, open_workshop_page(x, "x"), KEROSENE_NOT_ACTIVE)  // with ours it opens a page
    ANY(hud_create, hud_create(x, nullptr), 0, is("no description", A->hud_create(C, nullptr), 0))
    ANY(hud_remove, hud_remove(x, g_hud1.live), KEROSENE_NOT_ACTIVE, badHandles(g_hud1, [](uint32_t h) { return A->hud_remove(C, h); }))
    ANY(hud_set_visible, hud_set_visible(x, g_hud1.live, 1), KEROSENE_NOT_ACTIVE, badHandles(g_hud1, [](uint32_t h) { return A->hud_set_visible(C, h, 1); }))
    ANY(hud_set_size, hud_set_size(x, g_hud1.live, 9, 9), KEROSENE_NOT_ACTIVE, badHandles(g_hud1, [](uint32_t h) { return A->hud_set_size(C, h, 9, 9); });
        for (float v : {kNan, kInf, 0.f, -1.f, 8001.f}) is("a height that isn't one", A->hud_set_size(C, g_hud1.live, 9, v), KEROSENE_BAD_ARG);
        for (float v : {kNan, kInf, 0.f, -1.f, 8001.f}) is("a size that isn't one", A->hud_set_size(C, g_hud1.live, v, 9), KEROSENE_BAD_ARG))
    ANY(hud_redraw, hud_redraw(x, g_hud1.live), KEROSENE_NOT_ACTIVE, badHandles(g_hud1, [](uint32_t h) { return A->hud_redraw(C, h); }))
    ANY(hud_get_info, hud_get_info(x, g_hud1.live, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroHudInfoV1>([](KeroHudInfoV1* s) { return A->hud_get_info(C, g_hud1.live, s); });
        badHandles(g_hud1, [](uint32_t h) { KeroHudInfoV1 i; i.size = sizeof i; return A->hud_get_info(C, h, &i); }))
    IN_DRAW(draw_rect, draw_rect(x, 0, 0, 9, 9, ~0u), badNumbers<4>([](const float* v) { A->draw_rect(C, v[0], v[1], v[2], v[3], ~0u); }))
    IN_DRAW(draw_box, draw_box(x, 0, 0, 9, 9, &kBox), badNumbers<4>([](const float* v) { A->draw_box(C, v[0], v[1], v[2], v[3], &kBox); });
        nothing("no style", [] { A->draw_box(C, 0, 0, 9, 9, nullptr); }); KeroBoxStyleV1 s = kBox; s.size = 0; nothing("a style of size 0", [&s] { A->draw_box(C, 0, 0, 9, 9, &s); });
        s.size = sizeof s, s.radius = kNan, s.border_width = -kMax, s.shadow_size = kInf, s.border = s.shadow = ~0u; A->draw_box(C, 0, 0, 9, 9, &s); sent())
    IN_DRAW(draw_line, draw_line(x, 0, 0, 9, 9, 1, ~0u), badNumbers<5>([](const float* v) { A->draw_line(C, v[0], v[1], v[2], v[3] + 1, v[4], ~0u); }))
    IN_DRAW(draw_lines, draw_lines(x, circleOf(9).data(), 9, 1, ~0u, 0), nothing("no points", [] { A->draw_lines(C, nullptr, 2, 1, ~0u, 0); }); std::vector<float> p = circleOf(4097);
        something([&] { A->draw_lines(C, p.data(), 4096, 1, ~0u, 0); });
        for (uint32_t n : {0u, 1u, 4097u}) nothing(F("%u points", n).c_str(), [&] { A->draw_lines(C, p.data(), n, 1, ~0u, 1); });
        for (float v : {kNan, kInf}) nothing("a width that isn't one", [&] { A->draw_lines(C, p.data(), 9, v, ~0u, 1); }); p[7] = kNan; nothing("a point that isn't one", [&] { A->draw_lines(C, p.data(), 9, 1, ~0u, 1); }))
    IN_DRAW(draw_poly, draw_poly(x, circleOf(9).data(), 9, ~0u), nothing("no points", [] { A->draw_poly(C, nullptr, 3, ~0u); }); std::vector<float> p = circleOf(65);
        something([&] { A->draw_poly(C, circleOf(64).data(), 64, ~0u); });
        for (uint32_t n : {0u, 2u, 65u}) nothing(F("%u points", n).c_str(), [&] { A->draw_poly(C, p.data(), n, ~0u); }); p[7] = kInf; nothing("a point that isn't one", [&] { A->draw_poly(C, p.data(), 9, ~0u); }))
    IN_DRAW(draw_circle, draw_circle(x, 0, 0, 9, 0, ~0u), badNumbers<4>([](const float* v) { A->draw_circle(C, v[0], v[1], v[2], v[3], ~0u); });
        for (float r : {0.f, -1.f}) nothing("a radius that isn't one", [r] { A->draw_circle(C, 9, 9, r, 0, ~0u); }))
    IN_DRAW(draw_arc, draw_arc(x, 0, 0, 9, 1, 0, 90, ~0u), badNumbers<6>([](const float* v) { A->draw_arc(C, v[0], v[1], v[2], v[3] / 9, v[4], v[5] * 9, ~0u); });
        nothing("a radius that isn't one", [] { A->draw_arc(C, 9, 9, -1, 1, 0, 90, ~0u); }); A->draw_arc(C, 9, 9, 9, 1, -999999, 999999, ~0u); sent())
    IN_DRAW(draw_text, draw_text(x, 0, 0, "x", 9, ~0u, 0), badNumbers<3>([](const float* v) { A->draw_text(C, v[0], v[1], "x", v[2], ~0u, 0); });
        nothing("no text", [] { A->draw_text(C, 0, 0, nullptr, 9, ~0u, 0); }); nothing("size 0", [] { A->draw_text(C, 0, 0, "x", 0, ~0u, 0); }); A->draw_text(C, 0, 0, kNotUtf8, 9, ~0u, ~0u); sent())
    IN_DRAW(draw_text_ex, draw_text_ex(x, 0, 0, "x", &kStyle), badNumbers<2>([](const float* v) { A->draw_text_ex(C, v[0], v[1], "x", &kStyle); });
        nothing("no text", [] { A->draw_text_ex(C, 0, 0, nullptr, &kStyle); }); nothing("no style", [] { A->draw_text_ex(C, 0, 0, "x", nullptr); });
        KeroTextStyleV1 s; memset(&s, 0, sizeof s); A->draw_text_ex(C, 0, 0, "x", &s); sent();
        s.size = sizeof s, s.font = ~0u, s.font_size = kNan, s.max_width = -kMax, s.max_lines = ~0u, s.flags = ~0u; A->draw_text_ex(C, 0, 0, longText().c_str(), &s); sent())
    ANY(measure_text, measure_text(x, "x", &kStyle, nullptr), 0, is("no text", A->measure_text(C, nullptr, &kStyle, nullptr), 0); is("no style", A->measure_text(C, "x", nullptr, nullptr), 0); KeroTextStyleV1 s; memset(&s, 0, sizeof s);
        s.size = sizeof s, s.font = ~0u, s.font_size = kNan, s.max_width = kNan, s.flags = ~0u; float h = 0; is("no number is not a number", A->measure_text(C, "x", &s, &h) >= 0 && h >= 0, true))
    IN_DRAW(draw_image, draw_image(x, g_pic.live, 0, 0, 9, 9, 1), badNumbers<5>([](const float* v) { A->draw_image(C, g_pic.live, v[0], v[1], v[2], v[3], v[4]); });
        for (uint32_t h : {0u, kNoHandle, g_pic.gone, g_pic.theirs}) nothing("a picture that isn't ours", [h] { A->draw_image(C, h, 0, 0, 9, 9, 1); }))
    IN_DRAW(draw_image_glow, draw_image_glow(x, g_pic.live, 0, 0, 9, 9, ~0u), badNumbers<4>([](const float* v) { A->draw_image_glow(C, g_pic.live, v[0], v[1], v[2], v[3], ~0u); });
        for (uint32_t h : {0u, kNoHandle, g_pic.gone, g_pic.theirs}) nothing("a picture that isn't ours", [h] { A->draw_image_glow(C, h, 0, 0, 9, 9, ~0u); }))
    IN_DRAW(clip_begin, clip_begin(x, 0, 0, 9, 9, 0), badNumbers<5>([](const float* v) { A->clip_begin(C, v[0], v[1], v[2], v[3], v[4]); }); A->clip_end(C), A->clip_end(C))
    IN_DRAW(clip_end, clip_end(x), A->clip_end(C); sent(); A->clip_end(C); sent())
    CALL_TEST(DRAWING, world_to_screen, world_to_screen(x, &kBox.radius, nullptr), KEROSENE_NOT_ACTIVE, const float at[3] = {0, 0, 0}; float xy[2];
        is("no place", A->world_to_screen(C, nullptr, xy), KEROSENE_BAD_ARG); is("nowhere to put it", A->world_to_screen(C, at, nullptr), KEROSENE_BAD_ARG);
        for (int i = 0; i < 3; ++i) { float no[3] = {0, 0, 0}; no[i] = kNan; is("a place that isn't one", A->world_to_screen(C, no, xy), KEROSENE_ERROR); })
    ANY(texture_load, texture_load(x, "x.png"), 0, is("no path", A->texture_load(C, nullptr), 0); is("a path of 100,000 letters", A->texture_load(C, longText().c_str()), 0);
        is("not UTF-8", A->texture_load(C, kNotUtf8), 0); is("a folder", A->texture_load(C, "."), 0))
    ANY(texture_create, texture_create(x, 1, 1, &kPixel), 0, const uint32_t px = 0; is("no pixels", A->texture_create(C, 1, 1, nullptr), 0); is("0 wide", A->texture_create(C, 0, 1, &px), 0);
        is("4,097 wide (not read)", A->texture_create(C, 4097, 1, &px), 0); is("0xFFFFFFFF both ways (not read)", A->texture_create(C, ~0u, ~0u, &px), 0))
    ANY(texture_update, texture_update(x, g_pic.live, 1, 1, nullptr), KEROSENE_NOT_ACTIVE, static const uint32_t px = 0;
        badHandles(g_pic, [](uint32_t h) { return A->texture_update(C, h, 1, 1, &px); }); is("no pixels", A->texture_update(C, g_pic.live, 1, 1, nullptr), KEROSENE_BAD_ARG);
        is("0 wide", A->texture_update(C, g_pic.live, 0, 1, &px), KEROSENE_BAD_ARG); is("0xFFFFFFFF both ways (not read)", A->texture_update(C, g_pic.live, ~0u, ~0u, &px), KEROSENE_BAD_ARG))
    ANY(texture_size, texture_size(x, g_pic.live, nullptr), KEROSENE_NOT_ACTIVE, badHandles(g_pic, [](uint32_t h) { uint32_t s[2]; return A->texture_size(C, h, s); });
        is("nowhere to put it", A->texture_size(C, g_pic.live, nullptr), KEROSENE_BAD_ARG))
    ANY(texture_release, texture_release(x, g_pic.live), KEROSENE_NOT_ACTIVE, badHandles(g_pic, [](uint32_t h) { return A->texture_release(C, h); }))
    ANY(font_load, font_load(x, "x"), 0, is("no path", A->font_load(C, nullptr), 0); is("\"\"", A->font_load(C, ""), 0); is("a path of 100,000 letters", A->font_load(C, longText().c_str()), 0))
    ANY(register_hotkey, register_hotkey(x, nullptr), 0, is("no description", A->register_hotkey(C, nullptr), 0))
    ANY(hotkey_remove, hotkey_remove(x, g_key.live), KEROSENE_NOT_ACTIVE, badHandles(g_key, [](uint32_t h) { return A->hotkey_remove(C, h); }))
    ANY(hotkey_state, hotkey_state(x, g_key.live), 0, badHandles(g_key, [](uint32_t h) { return int32_t(A->hotkey_state(C, h)); }, 0))
    ANY(hotkey_set_enabled, hotkey_set_enabled(x, g_key.live, 1), KEROSENE_NOT_ACTIVE, badHandles(g_key, [](uint32_t h) { return A->hotkey_set_enabled(C, h, 1); }))
    ANY(hotkey_get_info, hotkey_get_info(x, g_key.live, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroHotkeyInfoV1>([](KeroHotkeyInfoV1* s) { return A->hotkey_get_info(C, g_key.live, s); });
        badHandles(g_key, [](uint32_t h) { KeroHotkeyInfoV1 i; i.size = sizeof i; return A->hotkey_get_info(C, h, &i); }))
    ANY(add_hotkey_row, add_hotkey_row(x, g_scratch, g_key.live), 0, badPages([](uint32_t p) { return A->add_hotkey_row(C, p, g_key.live); });
        badHandles(g_key, [](uint32_t h) { return int32_t(A->add_hotkey_row(C, g_scratch, h)); }, 0))
    ANY(key_state, key_state(x, 'W'), 0, is("key 0", A->key_state(C, 0), 0); is("key 256", A->key_state(C, 256), 0); is("key 0xFFFFFFFF", A->key_state(C, ~0u), 0))
    ANY(key_modifiers, key_modifiers(x), 0)
    ANY(text_typed, text_typed(x, nullptr, 0), 0, const uint32_t n = A->text_typed(C, nullptr, 9); char b[2] = "x"; is("no room: the length, as without a buffer", A->text_typed(C, b, 0), n); is("left alone", int(*b), 'x'))
    ANY(pad_state, pad_state(x, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroPadStateV1>([](KeroPadStateV1* s) { return A->pad_state(C, s); }))
    ANY(mouse_state, mouse_state(x, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroMouseStateV1>([](KeroMouseStateV1* s) { return A->mouse_state(C, s); }))
    ANY(mouse_in_hud, mouse_in_hud(x, g_hud1.live, nullptr), -1, badHandles(g_hud1, [](uint32_t h) { return A->mouse_in_hud(C, h, nullptr); }, -1))
    ANY(input_name, input_name(x, 'W', 0, 0, nullptr, 0), 0, is("no buffer: its length", A->input_name(C, 'W', 0, 0, nullptr, 9), 1); char b[4]; A->input_name(C, ~0u, ~0u, ~0u, b, sizeof b); sent())
    ANY(input_capture, input_capture(x, ~0u), 0, is("nothing we know", A->input_capture(C, 0x80000000u), 0))
    ANY(block_key, block_key(x, 'W'), KEROSENE_NOT_ACTIVE, is("key 0", A->block_key(C, 0), KEROSENE_BAD_ARG); is("key 256", A->block_key(C, 256), KEROSENE_BAD_ARG); is("key 0xFFFFFFFF", A->block_key(C, ~0u), KEROSENE_BAD_ARG))
    ANY(emit_event, emit_event(x, "apitest.x", "{}"), KEROSENE_NOT_ACTIVE, is("no name", A->emit_event(C, nullptr, "{}"), KEROSENE_BAD_ARG); is("not JSON", A->emit_event(C, "apitest.x", kNotUtf8), KEROSENE_BAD_ARG))
    ANY(subscribe_named, subscribe_named(x, "apitest.x", nothingEvent, nullptr), 0, is("no name", A->subscribe_named(C, nullptr, nothingEvent, nullptr), 0); is("no function", A->subscribe_named(C, "apitest.x", nullptr, nullptr), 0))
    ANY(json_get, json_get(x, "{}", "", nullptr, 0), KEROSENE_JSON_NONE, is("no text", A->json_get(C, nullptr, nullptr, nullptr, 0), KEROSENE_JSON_NONE); is("not JSON", A->json_get(C, kNotUtf8, "a", nullptr, 0), KEROSENE_JSON_NONE);
        is("a path of 100,000 letters", A->json_get(C, "{}", longText().c_str(), nullptr, 0), KEROSENE_JSON_NONE))
    ANY(json_quote, json_quote(x, "x", nullptr, 0), 0, char b[2]; is("no text", A->json_quote(C, nullptr, b, 1), 2); is("and it's empty", int(*b), 0))
    ANY(publish, publish(x, "apitest.x", noService, nullptr), KEROSENE_NOT_ACTIVE, is("no name", A->publish(C, nullptr, noService, nullptr), KEROSENE_BAD_ARG); is("no function", A->publish(C, "apitest.x", nullptr, nullptr), KEROSENE_BAD_ARG))
    ANY(unpublish, unpublish(x, "apitest.x"), KEROSENE_NOT_ACTIVE, is("no name", A->unpublish(C, nullptr), KEROSENE_NOT_FOUND); is("the partner's", A->unpublish(C, "apitest.partner.add"), KEROSENE_NOT_FOUND))
    ANY(call, call(x, "apitest.main.square", "{}", nullptr), KEROSENE_NOT_ACTIVE, const char* r = nullptr; is("no name", A->call(C, nullptr, "{}", &r), KEROSENE_BAD_ARG); is("a reply all the same", r && !strcmp(r, "null"), true);
        is("not JSON", A->call(C, "apitest.main.square", kNotUtf8, nullptr), KEROSENE_BAD_ARG))
    ANY(call_reply, call_reply(x, nullptr, "{}"), KEROSENE_NOT_ACTIVE, KeroCallV1 c; memset(&c, 0, sizeof c); is("no call", A->call_reply(C, nullptr, "{}"), KEROSENE_BAD_HANDLE); is("a call of our own making", A->call_reply(C, &c, "{}"), KEROSENE_BAD_HANDLE))
    ANY(publish_interface, publish_interface(x, "apitest.x", &kNan), KEROSENE_NOT_ACTIVE, is("no name", A->publish_interface(C, nullptr, &kNan), KEROSENE_BAD_ARG); is("no table", A->publish_interface(C, "apitest.x", nullptr), KEROSENE_BAD_ARG))
    ANY(get_interface, get_interface(x, "apitest.partner.math") != nullptr, false, is("no name", A->get_interface(C, nullptr) != nullptr, false); is("a function's name", A->get_interface(C, "apitest.partner.add") != nullptr, false))
    ANY(service_info, service_info(x, "kerosene.info", nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroServiceInfoV1>([](KeroServiceInfoV1* s) { return A->service_info(C, "kerosene.info", s); });
        KeroServiceInfoV1 i; i.size = sizeof i; is("no name", A->service_info(C, nullptr, &i), KEROSENE_BAD_ARG))
    ANY(has_addon, has_addon(x, AT_ID), 0, is("no id", A->has_addon(C, nullptr), 0); is("100,000 letters", A->has_addon(C, longText().c_str()), 0))
    ANY(addon_info, addon_info(x, AT_ID, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroAddonStatusV1>([](KeroAddonStatusV1* s) { return A->addon_info(C, AT_ID, s); });
        KeroAddonStatusV1 i; i.size = sizeof i; is("no id", A->addon_info(C, nullptr, &i), KEROSENE_BAD_ARG))
    // ---- 1.4
    ANY(get_game_dir, get_game_dir(x, nullptr, 0), KEROSENE_NOT_ACTIVE, badBuffers([](char* b, uint32_t n) { return A->get_game_dir(C, b, n); }))
    ANY(get_tools_dir, get_tools_dir(x, nullptr, 0), KEROSENE_NOT_ACTIVE, badBuffers([](char* b, uint32_t n) { return A->get_tools_dir(C, b, n); }))
    ANY(has_feature, has_feature(x, "marker", nullptr, 0), KEROSENE_FEATURE_NO, is("no name", A->has_feature(C, nullptr, nullptr, 0), KEROSENE_FEATURE_NO); is("100,000 letters", A->has_feature(C, longText().c_str(), nullptr, 9), KEROSENE_FEATURE_NO))
    ANY(vehicle_handling_get, vehicle_handling_get(x, kGoneCar, KEROSENE_HANDLING_MASS, nullptr, nullptr), KEROSENE_NOT_ACTIVE, float v = 5, own = 5;
        auto get = [&v, &own](const uint64_t* car, int32_t f) { v = own = 5; const int32_t r = A->vehicle_handling_get(C, car, f, &v, &own); is("the numbers are zeroed", v == 0 && own == 0, 1); return r; };
        badVehicles([&get](const uint64_t* car) { return get(car, KEROSENE_HANDLING_MASS); });
        for (int32_t f : {0, 9, 99, 116, -1}) is(F("field %d", f).c_str(), get(kGoneCar, f), KEROSENE_BAD_ARG);
        v = own = 5; is("only what it has now", A->vehicle_handling_get(C, kGoneCar, KEROSENE_HANDLING_MASS, &v, nullptr), KEROSENE_BAD_HANDLE); is("only its own", A->vehicle_handling_get(C, kGoneCar, KEROSENE_HANDLING_MASS, nullptr, &own), KEROSENE_BAD_HANDLE);
        is("the numbers are zeroed", v == 0 && own == 0, 1); is("nowhere to put either", A->vehicle_handling_get(C, kGoneCar, KEROSENE_HANDLING_MASS, nullptr, nullptr), KEROSENE_BAD_ARG))
    ANY(vehicle_handling_set, vehicle_handling_set(x, kGoneCar, KEROSENE_HANDLING_MASS, 1500), KEROSENE_NOT_ACTIVE,
        badVehicles([](const uint64_t* car) { return A->vehicle_handling_set(C, car, KEROSENE_HANDLING_MASS, 1500); });
        for (int32_t f : {0, 8, 9, 99, 116, -1}) is(F("field %d", f).c_str(), A->vehicle_handling_set(C, kGoneCar, f, 1), KEROSENE_BAD_ARG); badHandlingValues())
    ANY(vehicle_handling_reset, vehicle_handling_reset(x, kGoneCar, KEROSENE_HANDLING_ALL), KEROSENE_NOT_ACTIVE,
        for (int32_t f : {0, 1}) badVehicles([f](const uint64_t* car) { return A->vehicle_handling_reset(C, car, f); });
        for (int32_t f : {8, 9, 99, 116, -1}) is(F("field %d", f).c_str(), A->vehicle_handling_reset(C, kGoneCar, f), KEROSENE_BAD_ARG))
    ANY(vehicle_plate_get, vehicle_plate_get(x, kGoneCar, nullptr, 0), KEROSENE_NOT_ACTIVE, char b[16];
        badVehicles([&b](const uint64_t* car) { b[0] = 'x'; const int32_t r = A->vehicle_plate_get(C, car, b, sizeof b); is("the text is emptied", int(*b), 0); return r; });
        is("no buffer", A->vehicle_plate_get(C, kGoneCar, nullptr, 16), KEROSENE_BAD_ARG); b[0] = 'x'; is("no room", A->vehicle_plate_get(C, kGoneCar, b, 0), KEROSENE_LIMIT);
        is("left alone", int(*b), 'x'); is("8 bytes", A->vehicle_plate_get(C, kGoneCar, b, 8), KEROSENE_LIMIT); is("and it's empty", int(*b), 0))
    ANY(vehicle_plate_set, vehicle_plate_set(x, kGoneCar, "API  001"), KEROSENE_NOT_ACTIVE,
        badVehicles([](const uint64_t* car) { return A->vehicle_plate_set(C, car, "API  001"); }); is("no text", A->vehicle_plate_set(C, kGoneCar, nullptr), KEROSENE_BAD_ARG);
        for (const char* t : {"", "ABCDEFGHI", " ", "        ", "A-1", "A\n1", kNotUtf8}) is(F("the text \"%s\"", t).c_str(), A->vehicle_plate_set(C, kGoneCar, t), KEROSENE_BAD_ARG);
        is("100,000 letters", A->vehicle_plate_set(C, kGoneCar, longText().c_str()), KEROSENE_BAD_ARG))
    ANY(vehicle_siren_traffic, vehicle_siren_traffic(x, kGoneCar, 1), KEROSENE_NOT_ACTIVE,
        for (int32_t on : {1, 0}) badVehicles([on](const uint64_t* car) { return A->vehicle_siren_traffic(C, car, on); }))
    ANY(marker_add, marker_add(x, 0, 0, 0, KEROSENE_MARKER_KIND_PIN, nullptr), KEROSENE_NOT_ACTIVE, KeroMarker m = 5;
        badPlaces([&m](float px, float py, float pz) { m = 5; const int32_t r = A->marker_add(C, px, py, pz, KEROSENE_MARKER_KIND_PIN, &m); is("the handle is zeroed", m, 0); return r; });
        for (uint32_t kind : {4u, ~0u}) { m = 5; is(F("kind %u", kind).c_str(), A->marker_add(C, 0, 0, 0, kind, &m), KEROSENE_BAD_ARG); is("the handle is zeroed", m, 0); }
        is("nowhere to put the handle", A->marker_add(C, 0, 0, 0, KEROSENE_MARKER_KIND_PIN, nullptr), KEROSENE_BAD_ARG))
    ANY(marker_add_entity, marker_add_entity(x, kGoneCar, KEROSENE_MARKER_KIND_PIN, nullptr), KEROSENE_NOT_ACTIVE, KeroMarker m = 5;
        badVehicles([&m](const uint64_t* on) { m = 5; const int32_t r = A->marker_add_entity(C, on, KEROSENE_MARKER_KIND_PIN, &m); is("the handle is zeroed", m, 0); return r; }, false);
        for (uint32_t kind : {4u, ~0u}) is(F("kind %u", kind).c_str(), A->marker_add_entity(C, kGoneCar, kind, &m), KEROSENE_BAD_ARG);
        is("nowhere to put the handle", A->marker_add_entity(C, kGoneCar, KEROSENE_MARKER_KIND_PIN, nullptr), KEROSENE_BAD_ARG))
    ANY(marker_move, marker_move(x, kNoHandle, 0, 0, 0), KEROSENE_NOT_ACTIVE, badMarkers([](uint32_t h) { return A->marker_move(C, h, 0, 0, 0); });
        badPlaces([](float px, float py, float pz) { return A->marker_move(C, kNoHandle, px, py, pz); }))
    ANY(marker_look, marker_look(x, kNoHandle, 0, 0, 0), KEROSENE_NOT_ACTIVE, badMarkers([](uint32_t h) { return A->marker_look(C, h, KEROSENE_MARKER_ICON_BANK, KEROSENE_MARKER_COLOR_GOLD, 1); });
        for (uint32_t c : {12u, ~0u}) is(F("color %u", c).c_str(), A->marker_look(C, kNoHandle, 0, c, 0), KEROSENE_BAD_ARG);
        for (float v : {kNan, kInf, -1.f, 10.1f}) is(F("size %g", v).c_str(), A->marker_look(C, kNoHandle, 0, 0, v), KEROSENE_BAD_ARG))
    ANY(marker_remove, marker_remove(x, kNoHandle), KEROSENE_NOT_ACTIVE, badMarkers([](uint32_t h) { return A->marker_remove(C, h); }))
    ANY(game_show, game_show(x, KEROSENE_GAME_NOTICE, "API Test", nullptr), KEROSENE_NOT_ACTIVE, badMessages())
    ANY(game_hide, game_hide(x, KEROSENE_GAME_ALL, 0), KEROSENE_NOT_ACTIVE, badMessagePlaces([](int32_t k, int32_t p) { return A->game_hide(C, k, p); }, KEROSENE_BAD_ARG, true))
    ANY(game_poll, game_poll(x, KEROSENE_GAME_PROMPT, 0), -1, badMessagePlaces([](int32_t k, int32_t p) { return A->game_poll(C, k, p); }, -1, false))
    ANY(game_info, game_info(x, KEROSENE_GAME_OBJECTIVE, 0, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroGameInfoV1>([](KeroGameInfoV1* s) { return A->game_info(C, KEROSENE_GAME_OBJECTIVE, 0, s); });
        badMessagePlaces([](int32_t k, int32_t p) { KeroGameInfoV1 i; i.size = sizeof i; return A->game_info(C, k, p, &i); }, KEROSENE_BAD_ARG, false))
    ANY(sound_play_at, sound_play_at(x, "apitest_no_such.wav", 0, 0, 0, nullptr, nullptr), KEROSENE_NOT_ACTIVE, KeroSound s = 5;
        for (const char* file : kBadFiles) { s = 5; is(file ? file : "no file", A->sound_play_at(C, file, 0, 0, 0, nullptr, &s), KEROSENE_BAD_ARG); is("the handle is zeroed", s, 0); }
        is("a file that isn't there", A->sound_play_at(C, "apitest_no_such.wav", 0, 0, 0, nullptr, &s), KEROSENE_NOT_FOUND);
        badPlaces([](float px, float py, float pz) { return A->sound_play_at(C, "apitest_no_such.wav", px, py, pz, nullptr, nullptr); }); badSoundOptions())
    ANY(sound_move, sound_move(x, kNoHandle, 0, 0, 0), KEROSENE_NOT_ACTIVE, badMarkers([](uint32_t h) { return A->sound_move(C, h, 0, 0, 0); });
        badPlaces([](float px, float py, float pz) { return A->sound_move(C, kNoHandle, px, py, pz); }))
    ANY(sound_volume, sound_volume(x, kNoHandle, 1), KEROSENE_NOT_ACTIVE, badMarkers([](uint32_t h) { return A->sound_volume(C, h, 1); });
        for (float v : {kNan, kInf, -0.1f, 1.1f}) is(F("volume %g", v).c_str(), A->sound_volume(C, kNoHandle, v), KEROSENE_BAD_ARG))
    ANY(sound_stop, sound_stop(x, kNoHandle), KEROSENE_NOT_ACTIVE, badMarkers([](uint32_t h) { return A->sound_stop(C, h); }))
    ANY(sound_is_playing, sound_is_playing(x, kNoHandle), 0, for (uint32_t h : {0u, kNoHandle, ~0u}) is("nobody's sound", A->sound_is_playing(C, h), 0))
    ANY(radio_station_add, radio_station_add(x, "bad", "Bad", ".", 0, nullptr), KEROSENE_NOT_ACTIVE, KeroStation s = 5;
        for (const char* id : {static_cast<const char*>(nullptr), "", "Capital", "a b", "a.b", kNotUtf8}) { s = 5; is(id ? id : "no id", A->radio_station_add(C, id, "Bad", "apitest_no_such", 0, &s), KEROSENE_BAD_ARG); is("the station is zeroed", s, 0); }
        is("33 characters", A->radio_station_add(C, longText(33).c_str(), "Bad", "apitest_no_such", 0, &s), KEROSENE_BAD_ARG);
        for (const char* name : {static_cast<const char*>(nullptr), "", "two\nlines", kNotUtf8}) is(name ? name : "no name", A->radio_station_add(C, "bad", name, "apitest_no_such", 0, &s), KEROSENE_BAD_ARG);
        is("a name of 64 bytes", A->radio_station_add(C, "bad", longText(64).c_str(), "apitest_no_such", 0, &s), KEROSENE_BAD_ARG);
        for (const char* folder : kBadFiles) is(folder ? folder : "no folder", A->radio_station_add(C, "bad", "Bad", folder, 0, &s), KEROSENE_BAD_ARG);
        is("a folder that isn't there", A->radio_station_add(C, "bad", "Bad", "apitest_no_such", 0, &s), KEROSENE_NOT_FOUND))
    ANY(radio_station_tune, radio_station_tune(x, 1), KEROSENE_NOT_ACTIVE, is("a station nobody has", A->radio_station_tune(C, 1), KEROSENE_ERROR))
    ANY(radio_station_now, radio_station_now(x), 0, )
    ANY(radio_station_remove, radio_station_remove(x, 1), KEROSENE_NOT_ACTIVE, for (KeroStation s : {0u, 1u, KEROSENE_STATION_SYMPHONY, ~0u}) is(F("station %08X", s).c_str(), A->radio_station_remove(C, s), KEROSENE_BAD_HANDLE))
    ANY(world_list, world_list(x, KEROSENE_ENTITY_PED, nullptr, nullptr, 0, nullptr), KEROSENE_NOT_ACTIVE, badWorldLists())
    ANY(entity_owner_set, entity_owner_set(x, kGoneCar, 1), KEROSENE_NOT_ACTIVE, for (int32_t on : {1, 0}) badVehicles([on](const uint64_t* e) { return A->entity_owner_set(C, e, on); }, false))
    ANY(entity_owner_get, entity_owner_get(x, kGoneCar, nullptr, 0), KEROSENE_NOT_ACTIVE, char b[65] = "x";
        badVehicles([&b](const uint64_t* e) { b[0] = 'x'; const int32_t r = A->entity_owner_get(C, e, b, sizeof b); is("the text is emptied", int(*b), 0); return r; }, false);
        is("no buffer", A->entity_owner_get(C, kGoneCar, nullptr, 65), KEROSENE_BAD_ARG); is("no room", A->entity_owner_get(C, kGoneCar, b, 0), KEROSENE_BAD_ARG))
    ANY(spawn_budget, spawn_budget(x, KEROSENE_ENTITY_PED, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroSpawnBudgetV1>([](KeroSpawnBudgetV1* s) { return A->spawn_budget(C, KEROSENE_ENTITY_PED, s); });
        KeroSpawnBudgetV1 b; b.size = sizeof b; for (int32_t kind : {-1, 3, 4, 1 << 30}) is(F("kind %d", kind).c_str(), A->spawn_budget(C, kind, &b), KEROSENE_BAD_ARG))
    ANY(picture_preset_set, picture_preset_set(x, "rain", 1, 0), KEROSENE_NOT_ACTIVE, badPictureNames([](const char* n) { return A->picture_preset_set(C, n, 1, 0); });
        for (float v : {kNan, kInf, -0.1f, 1.1f}) is(F("strength %g", v).c_str(), A->picture_preset_set(C, "rain", v, 0), KEROSENE_BAD_ARG);
        for (float v : {kNan, kInf, -1.f, 61.f}) is(F("%g seconds", v).c_str(), A->picture_preset_set(C, "rain", 1, v), KEROSENE_BAD_ARG))
    ANY(picture_preset_clear, picture_preset_clear(x), KEROSENE_NOT_ACTIVE, )
    ANY(picture_preset_state, picture_preset_state(x), KEROSENE_PRESET_NONE, )
    ANY(picture_value_get, picture_value_get(x, KEROSENE_PICTURE_EXPOSURE, nullptr), KEROSENE_NOT_ACTIVE, float v = 5;
        badPictureNames([&v](const char* n) { v = 5; const int32_t r = A->picture_value_get(C, n, &v); is("the number is zeroed", v == 0, 1); return r; });
        is("nowhere to put it", A->picture_value_get(C, KEROSENE_PICTURE_EXPOSURE, nullptr), KEROSENE_BAD_ARG))
    ANY(picture_value_set, picture_value_set(x, KEROSENE_PICTURE_EXPOSURE, 0), KEROSENE_NOT_ACTIVE, badPictureNames([](const char* n) { return A->picture_value_set(C, n, 0); });
        for (float v : {kNan, kInf, -kMax, 1000001.f}) is(F("%g", v).c_str(), A->picture_value_set(C, KEROSENE_PICTURE_EXPOSURE, v), KEROSENE_BAD_ARG))
    ANY(picture_value_clear, picture_value_clear(x, nullptr), KEROSENE_NOT_ACTIVE, for (const char* n : {"", "a b", kNotUtf8}) is(n, A->picture_value_clear(C, n), KEROSENE_BAD_ARG))
    // Bodies and looks
    ANY(ped_body_get, ped_body_get(x, kGoneCar, "belly_fat", nullptr, nullptr), KEROSENE_NOT_ACTIVE, float v = 5; float own = 5;
        badVehicles([&](const uint64_t* p) { v = own = 5; const int32_t r = A->ped_body_get(C, p, "belly_fat", &v, &own); is("both numbers are zeroed", v == 0 && own == 0, 1); return r; }, false);
        badBodyNames([&](const char* n) { return A->ped_body_get(C, kGoneCar, n, &v, &own); });
        is("nowhere to put it", A->ped_body_get(C, kGoneCar, "belly_fat", nullptr, nullptr), KEROSENE_BAD_ARG))
    ANY(ped_body_set, ped_body_set(x, kGoneCar, "belly_fat", 0), KEROSENE_NOT_ACTIVE, badVehicles([](const uint64_t* p) { return A->ped_body_set(C, p, "belly_fat", 1); }, false);
        badBodyNames([](const char* n) { return A->ped_body_set(C, kGoneCar, n, 1); });
        for (float v : {kNan, kInf, -kInf, kMax, -1.01f, 1.51f}) is(F("belly_fat at %g", v).c_str(), A->ped_body_set(C, kGoneCar, "belly_fat", v), KEROSENE_BAD_ARG);
        for (float v : {-0.51f, 1.51f}) is(F("biceps at %g", v).c_str(), A->ped_body_set(C, kGoneCar, "biceps", v), KEROSENE_BAD_ARG);
        for (float v : {kNan, -10.1f, 10.1f}) is(F("a control of the game at %g", v).c_str(), A->ped_body_set(C, kGoneCar, "0x1234ABCD", v), KEROSENE_BAD_ARG))
    ANY(ped_body_clear, ped_body_clear(x, kGoneCar, nullptr), KEROSENE_NOT_ACTIVE, badVehicles([](const uint64_t* p) { return A->ped_body_clear(C, p, nullptr); }, false);
        for (const char* n : {"", "a b", "0x", kNotUtf8}) is(n, A->ped_body_clear(C, kGoneCar, n), KEROSENE_BAD_ARG))
    ANY(ped_body_info, ped_body_info(x, 0, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroBodyPartV1>([](KeroBodyPartV1* s) { return A->ped_body_info(C, 0, s); });
        KeroBodyPartV1 b; b.size = sizeof b; for (uint32_t i : {1000u, 0x7FFFFFFFu, ~0u}) is(F("part %u", i).c_str(), A->ped_body_info(C, i, &b), KEROSENE_NOT_FOUND))
    ANY(ped_bone_turn, ped_bone_turn(x, kGoneCar, "head", 0, 0, 0), KEROSENE_NOT_ACTIVE, badBones([](const uint64_t* p, const char* n, float a, float b, float c) { return A->ped_bone_turn(C, p, n, a, b, c); }, -1e6f, 1e6f))
    ANY(ped_bone_move, ped_bone_move(x, kGoneCar, "head", 0, 0, 0), KEROSENE_NOT_ACTIVE, badBones([](const uint64_t* p, const char* n, float a, float b, float c) { return A->ped_bone_move(C, p, n, a, b, c); }, -1, 1))
    ANY(ped_bone_scale, ped_bone_scale(x, kGoneCar, "head", 1, 1, 1), KEROSENE_NOT_ACTIVE, badBones([](const uint64_t* p, const char* n, float a, float b, float c) { return A->ped_bone_scale(C, p, n, a, b, c); }, 0.1f, 4))
    ANY(ped_bone_clear, ped_bone_clear(x, kGoneCar, nullptr), KEROSENE_NOT_ACTIVE, badVehicles([](const uint64_t* p) { return A->ped_bone_clear(C, p, nullptr); }, false);
        for (const char* n : {"", "a b", "0x10000", kNotUtf8}) is(n, A->ped_bone_clear(C, kGoneCar, n), KEROSENE_BAD_ARG))
    ANY(ped_worn_list, ped_worn_list(x, kGoneCar, nullptr, 0, nullptr), KEROSENE_NOT_ACTIVE, KeroWornV1 w[1]; uint32_t n = 5;
        badVehicles([&](const uint64_t* e) { n = 5; const int32_t r = A->ped_worn_list(C, e, w, 1, &n); is("the count is zeroed", n, 0u); return r; }, false);
        is("nowhere to put them", A->ped_worn_list(C, kGoneCar, nullptr, 0, nullptr), KEROSENE_BAD_ARG); is("room, but no list", A->ped_worn_list(C, kGoneCar, nullptr, 4, &n), KEROSENE_BAD_ARG))
    ANY(ped_worn_equip, ped_worn_equip(x, kGoneCar, 1), KEROSENE_NOT_ACTIVE, badVehicles([](const uint64_t* e) { return A->ped_worn_equip(C, e, 1); }, false);
        is("item 0", A->ped_worn_equip(C, kGoneCar, 0), KEROSENE_BAD_ARG))
    ANY(ped_worn_remove, ped_worn_remove(x, kGoneCar, 1, nullptr), KEROSENE_NOT_ACTIVE, badVehicles([](const uint64_t* e) { return A->ped_worn_remove(C, e, 1, nullptr); }, false);
        badVehicles([](const uint64_t* e) { return A->ped_worn_remove(C, e, 0, "hats"); }, false);
        is("neither", A->ped_worn_remove(C, kGoneCar, 0, nullptr), KEROSENE_BAD_ARG); is("both", A->ped_worn_remove(C, kGoneCar, 1, "hats"), KEROSENE_BAD_ARG);
        for (const std::string& s : {std::string(), std::string("no such slot"), std::string("9925C067"), std::string(kNotUtf8), longText()}) is("a slot that isn't one", A->ped_worn_remove(C, kGoneCar, 0, s.c_str()), KEROSENE_BAD_ARG))
    ANY(ped_worn_clear, ped_worn_clear(x, kGoneCar), KEROSENE_NOT_ACTIVE, is("a ped of zeros", A->ped_worn_clear(C, kNothing), KEROSENE_BAD_ARG); is("one that's gone", A->ped_worn_clear(C, kGoneCar), KEROSENE_BAD_HANDLE))
    // Live game values
    ANY(game_value_get, game_value_get(x, "weather.snow", nullptr, nullptr, nullptr), KEROSENE_NOT_ACTIVE, double v = 5; double own = 5;
        badValueNames([&](const char* n) { v = own = 5; const int32_t r = A->game_value_get(C, n, nullptr, &v, &own); is("both are zeroed", v == 0 && own == 0, 1); return r; });
        badVehicles([&v](const uint64_t* car) { return A->game_value_get(C, "vehicle.rpm", car, &v, nullptr); }, false); badVehicles([&v](const uint64_t* ped) { return A->game_value_get(C, "ped.move_speed", ped, &v, nullptr); }, false);
        uint64_t me[2] = {}; if (U && U->player(C, me) == KEROSENE_OK) is("your own ped for a car's", A->game_value_get(C, "vehicle.rpm", me, &v, nullptr), KEROSENE_BAD_ARG);
        is("a car for the world's", A->game_value_get(C, "weather.snow", kGoneCar, &v, nullptr), KEROSENE_BAD_ARG); is("nowhere to put it", A->game_value_get(C, "weather.snow", nullptr, nullptr, nullptr), KEROSENE_BAD_ARG))
    ANY(game_value_set, game_value_set(x, "weather.frozen", nullptr, 0), KEROSENE_NOT_ACTIVE, badValueNames([](const char* n) { return A->game_value_set(C, n, nullptr, 0); });
        badVehicles([](const uint64_t* car) { return A->game_value_set(C, "vehicle.top_speed_boost", car, 50); }, false); badVehicles([](const uint64_t* ped) { return A->game_value_set(C, "ped.move_speed", ped, 1); }, false);
        uint64_t me[2] = {}; if (U && U->player(C, me) == KEROSENE_OK) is("your own ped for a car's", A->game_value_set(C, "vehicle.top_speed_boost", me, 50), KEROSENE_BAD_ARG);
        for (double v : {double(NAN), double(INFINITY), -double(INFINITY), -1e300, 1e300, -0.001, 1.001}) is(F("frozen %g", v).c_str(), A->game_value_set(C, "weather.frozen", nullptr, v), KEROSENE_BAD_ARG);
        for (double v : {0.5, 0.999999, 2.0, -1.0}) is(F("frozen, %g", v).c_str(), A->game_value_set(C, "weather.frozen", nullptr, v), KEROSENE_BAD_ARG);
        for (double v : {0.0, 0.24, 2.51}) is(F("speed %g", v).c_str(), A->game_value_set(C, "ped.move_speed", kGoneCar, v), KEROSENE_BAD_ARG);
        is("a car for the world's", A->game_value_set(C, "weather.frozen", kGoneCar, 0), KEROSENE_BAD_ARG); is("one that's only read", A->game_value_set(C, "police.heat", nullptr, 0), KEROSENE_BAD_ARG))
    ANY(game_value_clear, game_value_clear(x, nullptr, nullptr), KEROSENE_NOT_ACTIVE,
        for (const char* n : {"", "a b", kNotUtf8}) is(n, A->game_value_clear(C, n, nullptr), KEROSENE_BAD_ARG); is("no such name", A->game_value_clear(C, "weather.snoww", nullptr), KEROSENE_NOT_FOUND);
        is("one that's only read", A->game_value_clear(C, "vehicle.rpm", nullptr), KEROSENE_BAD_ARG); is("a car for the world's", A->game_value_clear(C, "weather.frozen", kGoneCar), KEROSENE_BAD_ARG);
        for (const char* n : {static_cast<const char*>(nullptr), "ped.move_speed"}) is("a ped that's gone", A->game_value_clear(C, n, kGoneCar), KEROSENE_BAD_HANDLE))
    ANY(game_value_info, game_value_info(x, 0, nullptr), KEROSENE_NOT_ACTIVE, badStruct<KeroGameValueV1>([](KeroGameValueV1* s) { return A->game_value_info(C, 0, s); });
        KeroGameValueV1 i; for (uint32_t n : {1000u, ~0u}) { memset(&i, 5, sizeof i); i.size = sizeof i; is("past the last", A->game_value_info(C, n, &i), KEROSENE_NOT_FOUND); is("the name is emptied", int(*i.name), 0); })
    // Apps on the phone
    ANY(phone_app_add, phone_app_add(x, nullptr, nullptr), KEROSENE_NOT_ACTIVE, badPhoneApp())
    ANY(phone_app_remove, phone_app_remove(x, 0), KEROSENE_NOT_ACTIVE, badHandles(kNoApps, [](KeroPhoneApp a) { return A->phone_app_remove(C, a); }))
    ANY(phone_app_open, phone_app_open(x, 0), KEROSENE_NOT_ACTIVE, badHandles(kNoApps, [](KeroPhoneApp a) { return A->phone_app_open(C, a); }))
    ANY(phone_app_close, phone_app_close(x, 0), KEROSENE_NOT_ACTIVE, badHandles(kNoApps, [](KeroPhoneApp a) { return A->phone_app_close(C, a); }))
    ANY(phone_app_redraw, phone_app_redraw(x, 0), KEROSENE_NOT_ACTIVE, badHandles(kNoApps, [](KeroPhoneApp a) { return A->phone_app_redraw(C, a); }))
    ANY(phone_is_open, phone_is_open(x), 0, )
    // Weapons
    ANY(weapon_find, weapon_find(x, "Duke 1922"), 0u, for (const char* n : {static_cast<const char*>(nullptr), "", "apitest no such weapon", kNotUtf8}) is("a name nobody has", A->weapon_find(C, n), 0u); is("no end", A->weapon_find(C, longText().c_str()), 0u))
    IN_JOB(weapon_give, weapon_give(x, nullptr, 0x63701876, 0), KEROSENE_NOT_ACTIVE, badGone([](const uint64_t* p) { return A->weapon_give(C, p, 0x63701876, 0); });
        is("weapon 0", A->weapon_give(C, kGoneCar, 0, 0), KEROSENE_BAD_ARG); is("bare hands", A->weapon_give(C, kGoneCar, 0x5595784F, 0), KEROSENE_BAD_ARG);
        for (uint32_t f : {4u, 0x80000000u, ~0u}) is("a flag nobody knows", A->weapon_give(C, kGoneCar, 0x63701876, f), KEROSENE_BAD_ARG))
    ANY(weapon_list, weapon_list(x, kGoneCar, nullptr, 0, nullptr), KEROSENE_NOT_ACTIVE, KeroWeaponV1 w[1]; uint32_t n = 5;
        badGone([&](const uint64_t* p) { n = 5; const int32_t r = A->weapon_list(C, p, w, 1, &n); is("the count is zeroed", n, 0u); return r; });
        is("nowhere to put them", A->weapon_list(C, kGoneCar, nullptr, 0, nullptr), KEROSENE_BAD_ARG); is("room, but no list", A->weapon_list(C, kGoneCar, nullptr, 4, &n), KEROSENE_BAD_ARG))
    ANY(weapon_ammo_get, weapon_ammo_get(x, kGoneCar, 0, nullptr), KEROSENE_NOT_ACTIVE, KeroWeaponV1 w;
        badGone([&](const uint64_t* p) { memset(&w, 5, sizeof w); const int32_t r = A->weapon_ammo_get(C, p, 0, &w); is("it's zeroed", w.weapon, 0u); return r; });
        is("nowhere to put it", A->weapon_ammo_get(C, kGoneCar, 0, nullptr), KEROSENE_BAD_ARG))
    ANY(weapon_ammo_set, weapon_ammo_set(x, kGoneCar, 0, 1, 1), KEROSENE_NOT_ACTIVE, badGone([](const uint64_t* p) { return A->weapon_ammo_set(C, p, 0, 1, 1); });
        for (int32_t v : {-2, INT32_MIN, 100001, INT32_MAX}) is(F("%d rounds", v).c_str(), A->weapon_ammo_set(C, nullptr, 0, v, 1), KEROSENE_BAD_ARG), is(F("%d in all", v).c_str(), A->weapon_ammo_set(C, nullptr, 0, 1, v), KEROSENE_BAD_ARG))
    ANY(weapon_stat_get, weapon_stat_get(x, 0x63701876, 1, nullptr, nullptr), KEROSENE_NOT_ACTIVE, float v = 5; float own = 5;
        for (int32_t s : {0, 5, -1, INT32_MAX}) { v = own = 5; is(F("stat %d", s).c_str(), A->weapon_stat_get(C, 0x63701876, s, &v, &own), KEROSENE_BAD_ARG); is("both are zeroed", v == 0 && own == 0, 1); }
        is("weapon 0", A->weapon_stat_get(C, 0, 1, &v, nullptr), KEROSENE_BAD_ARG); is("nowhere to put it", A->weapon_stat_get(C, 0x63701876, 1, nullptr, nullptr), KEROSENE_BAD_ARG))
    ANY(weapon_stat_set, weapon_stat_set(x, 0x63701876, 1, 1), KEROSENE_NOT_ACTIVE, for (float v : {kNan, kInf, -kInf, -0.01f, 100.5f}) is(F("%g", v).c_str(), A->weapon_stat_set(C, 0x63701876, 1, v), KEROSENE_BAD_ARG);
        for (int32_t s : {0, 5, -1, INT32_MAX}) is(F("stat %d", s).c_str(), A->weapon_stat_set(C, 0x63701876, s, 1), KEROSENE_BAD_ARG); for (uint32_t w : {0u, 0x5595784Fu}) is("no weapon", A->weapon_stat_set(C, w, 1, 1), KEROSENE_BAD_ARG))
    ANY(weapon_stat_clear, weapon_stat_clear(x, 1, 1), KEROSENE_NOT_ACTIVE, for (int32_t s : {5, -1, INT32_MAX}) is(F("stat %d", s).c_str(), A->weapon_stat_clear(C, 1, s), KEROSENE_BAD_ARG))
    IN_JOB(wheel_item_add, wheel_item_add(x, 0x63701876), KEROSENE_NOT_ACTIVE, for (uint32_t w : {0u, 0x5595784Fu}) is("no weapon", A->wheel_item_add(C, w), KEROSENE_BAD_ARG))
    ANY(wheel_item_remove, wheel_item_remove(x, 1), KEROSENE_NOT_ACTIVE, for (uint32_t w : {1u, 0x5595784Fu, ~0u}) is("not one of ours", A->wheel_item_remove(C, w), KEROSENE_BAD_HANDLE))
    // Screenshots
    ANY(screenshot, screenshot(x, "x.png", 0, nullptr), KEROSENE_NOT_ACTIVE, int32_t id = 5; const std::string endless = longText() + ".png";
        for (const char* p : {"", ".png", "x.jpg", "../x.png", "a/../x.png", "C:x.png", "a?.png", "a\n.png", "/x.png", "a//b.png", kNotUtf8, endless.c_str()}) { id = 5; is("a path that can't be", A->screenshot(C, p, 0, &id), KEROSENE_BAD_ARG); is("the number is zeroed", id, 0); }
        is("nowhere for its number", A->screenshot(C, "x.png", 0, nullptr), KEROSENE_BAD_ARG))
    ANY(screenshot_state, screenshot_state(x, 1, nullptr, 0), KEROSENE_SHOT_FAILED, char p[8] = "x"; for (int32_t s : {0, -1, INT32_MIN, INT32_MAX}) is(F("shot %d", s).c_str(), A->screenshot_state(C, s, p, sizeof p), KEROSENE_SHOT_FAILED); is("the path is emptied", int(*p), 0))
    // Better drawing
    IN_DRAW(draw_gradient, draw_gradient(x, 0, 0, 9, 9, ~0u, 0xFF, 0, 0, 0), badNumbers<6>([](const float* v) { A->draw_gradient(C, v[0], v[1], v[2], v[3], ~0u, 0xFF, 1, v[4], v[5]); }))
    IN_DRAW(draw_image_part, draw_image_part(x, g_pic.live, 0, 0, 9, 9, 0, 0, 9, 9, 1), badNumbers<9>([](const float* v) { A->draw_image_part(C, g_pic.live, v[0] / 1000, v[1] / 1000, v[2], v[3], v[4], v[5], v[6], v[7], v[8]); });
        nothing("a picture that isn't one", [] { A->draw_image_part(C, 0, 0, 0, 9, 9, 0, 0, 9, 9, 1); }))
};
#undef CALL_TEST
#undef ANY
#undef IN_JOB
#undef SILENT
#undef IN_DRAW
constexpr bool everyCallHasALine() {
    size_t at = offsetof(KeroseneApiV1, register_tick);
    for (const CallTest& t : kCalls) {
        if (t.at != at) return false;
        at += sizeof(void (*)());
    }
    return at == sizeof(KeroseneApiV1);
}
static_assert(everyCallHasALine(), "bad_calls.h: a call in kerosene_addon.h has no line in kCalls, or the lines aren't in the header's order");

// ---- running them ------------------------------------------------------------------------------------------------------
void makeHandles() {
    static const char* const two[] = {"a", "b"};
    A->menu_clear(C, g_scratch);
    const KeroItem r[] = {A->add_action(C, g_scratch, "action", "", noAction, nullptr), A->add_toggle(C, g_scratch, "toggle", "", 0, nullptr, nullptr),
                          A->add_int(C, g_scratch, "int", "", 1, 0, 9, 1, "%d", nullptr, nullptr), A->add_float(C, g_scratch, "float", "", 1, 0, 9, 1, "%.1f", nullptr, nullptr),
                          A->add_list(C, g_scratch, "list", "", two, 2, 0, nullptr, nullptr), A->add_link(C, g_scratch, "link", "", g_scratch),
                          A->add_text_input(C, g_scratch, "text", "", "", "", nullptr, nullptr), A->add_info(C, g_scratch, "info", "", nullptr, nullptr), A->add_header(C, g_scratch, "header")};
    memcpy(g_rows, r, sizeof g_rows);
    g_goneRow = A->add_action(C, g_scratch, "gone", "", noAction, nullptr), A->item_remove(C, g_goneRow);
    KeroHudDescV1 d = hudDesc("bad-calls", noDraw);
    KeroHotkeyDescV1 k = hkDesc("bad-calls", 0, 0, 0, 0, nullptr);
    const uint32_t px = 0xFF;
    g_hud1 = {0, A->hud_create(C, &d), kNoHandle}, A->hud_remove(C, g_hud1.gone), g_hud1.live = A->hud_create(C, &d);
    g_key = {0, A->register_hotkey(C, &k), kNoHandle}, A->hotkey_remove(C, g_key.gone), g_key.live = A->register_hotkey(C, &k);
    g_pic = {0, A->texture_create(C, 1, 1, &px), kNoHandle}, A->texture_release(C, g_pic.gone), g_pic.live = A->texture_create(C, 1, 1, &px);
    g_goneSub = A->subscribe(C, KEROSENE_EVENT_MENU_OPENED, nothingEvent, nullptr), A->unsubscribe(C, g_goneSub);
    float at[4];  // a marker that's gone: on the map for no frame
    g_goneMarker = 0;
    if (KEROSENE_API_HAS(A, marker_remove) && A->get_player_position(C, at) == KEROSENE_OK) A->marker_add(C, at[0], at[1], at[2], KEROSENE_MARKER_KIND_PIN, &g_goneMarker), A->marker_remove(C, g_goneMarker);
    if (!g_goneMarker) g_goneMarker = kNoHandle;
    std::string r2;  // the partner's own, if it's there
    const bool there = callFor("apitest.partner.handles", nullptr, &r2) == KEROSENE_OK;
    auto theirs = [&](const char* what) { return there ? uint32_t(strtoul(jget(r2.c_str(), what).c_str(), nullptr, 10)) : kNoHandle; };
    g_hud1.theirs = theirs("hud"), g_key.theirs = theirs("hotkey"), g_pic.theirs = theirs("picture");
}
void dropHandles() {
    A->menu_clear(C, g_scratch), A->hud_remove(C, g_hud1.live), A->hotkey_remove(C, g_key.live), A->texture_release(C, g_pic.live);
}
bool g_fault;
void guardedCall(void (*fn)(void*), void* x, void (*rest)()) {  // a crash fails its call, and the run goes on
#if defined(_MSC_VER)
    __try {
#endif
        fn ? fn(x) : rest();
#if defined(_MSC_VER)
    } __except (1) { g_fault = true; }
#endif
}
// The calls from i on that belong in WHERE, for up to so many ms. Where to go on, or the table's size when they're done.
size_t runBadCalls(size_t i, Where where, double ms) {
    static uint64_t notOne[64];  // an address Kerosene never gave as a context
    const auto t0 = std::chrono::steady_clock::now();
    section("Every call with bad input");
    if (!i && where == TICK && A->size < sizeof(KeroseneApiV1)) note("calls this older Kerosene doesn't have", F("%u", unsigned((sizeof(KeroseneApiV1) - A->size) / sizeof(void (*)()))));
    for (; i < sizeof kCalls / sizeof *kCalls; ++i) {
        const CallTest& t = kCalls[i];
        if (t.where != where) continue;
        if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() > ms) return i;
        if (t.at + sizeof(void (*)()) > A->size) continue;  // an older Kerosene hasn't got it
        if (!*reinterpret_cast<void* const*>(reinterpret_cast<const char*>(A) + t.at)) {
            ok(false, t.name, "empty in Kerosene's table: src/addons.cpp's fillApi doesn't set it");
            continue;
        }
        g_wrong.clear(), g_inputs = 0, g_fault = false;
        guardedCall(t.context, nullptr, nullptr), guardedCall(t.context, notOne, nullptr);
        if (g_stopped) guardedCall(t.context, g_stopped, nullptr);
        guardedCall(nullptr, nullptr, t.rest);
        ok(g_wrong.empty() && !g_fault, t.name, g_fault ? F("CRASHED after %d bad inputs. ", g_inputs) + g_wrong : g_wrong.empty() ? F("%d refused", g_inputs) : g_wrong);
    }
    return i;
}
