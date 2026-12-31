// Kerosene - test for pads.cpp, without the game: tests\pads\run-pads-test.cmd builds and runs it.
//   run-pads-test.cmd          the GameInput filter (on a fake layer), the HID reader thread's start and stop, and the
//                              Xbox-pad emulation for a layer that doesn't read the pad (fake_layer.dll: a module that
//                              imports XInput, as VIctory does), with its decision against the layer's GameInput
//   run-pads-test.cmd live     shows what Kerosene reads from your controllers for 20 s: press buttons and move the
//                              sticks (PlayStation and Switch Pro pads through Kerosene's own HID reader, Xbox pads
//                              through XInput)
// Nothing here touches the game, ViceHook or your settings.
#define VICEHOOK_BUILDING  // getGameBase is defined below, not imported from ViceHook.dll
#include "../../src/pads.cpp"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <thread>
#include <xinput.h>

// ---- what pads.cpp needs from the rest of Kerosene and ViceHook ------------------------------------------------
static int g_iniPadInput = 1;  // settings.ini pad_input, as the test sets it
namespace util {
void log(const char* f, ...) { va_list ap; va_start(ap, f); printf("  log: "); vprintf(f, ap); printf("\n"); va_end(ap); }
std::string fmt(const char* f, ...) { char b[1024]; va_list ap; va_start(ap, f); vsnprintf(b, sizeof b, f, ap); va_end(ap); return b; }
std::wstring dataDir() { return L".\\"; }
bool Ini::load(const std::wstring&) { return false; }
int Ini::geti(const std::string& k, int def) const { return k == "pad_input" ? g_iniPadInput : def; }
bool Ini::save(const std::wstring&, const char*) const { return true; }  // sdlNoteTick's sdl3_note=1 (0.11.1)
void Ini::seti(const std::string&, int) {}
void notify(const char* f, ...) { va_list ap; va_start(ap, f); printf("  notify: "); vprintf(f, ap); printf("\n"); va_end(ap); }
}
namespace i18n { std::string tr(std::string_view s) { return std::string(s); } }
// wine.cpp (0.12.1): on Windows, the text as it is (under Wine it names update.sh and install.sh).
namespace wine { std::string scripts(std::string s) { return s; } }
static void* g_gameBase = nullptr;  // null: this program
extern "C" void* getGameBase() { return g_gameBase ? g_gameBase : GetModuleHandleW(nullptr); }
static uint32_t g_vhBlock = 0;  // what was asked of ViceHook
extern "C" void blockGameInput(uint32_t what) { g_vhBlock |= what; }
static bool g_darner = false;  // the test runs "under darner"
namespace ui {
bool underDarner() { return g_darner; }
bool onDarnersEngine() { return g_darner; }
const char* layerName() { return g_darner ? "darner" : "larp"; }
Layer layer() { return g_darner ? Layer::Darner : Layer::Larp; }
int hotkey(Hotkey) { return VK_F5; }
std::string keyName(int) { return "F5"; }
bool keyDown(int) { return false; }
}
namespace util {
std::string toUtf8(const std::wstring& w) { std::string s; for (wchar_t c : w) s += char(c); return s; }
}
static bool g_otherOwns = false;  // another copy of Kerosene runs the game
namespace instance { bool otherCopyOwns() { return g_otherOwns; } }
static bool g_inDriverSeat = false;
namespace game { bool driverSeat() { return g_inDriverSeat; } }

// ---- a layer's GameInput: IGameInput (slot 2 Release, 4 GetCurrentReading) and a reading (slot 2, 22) ------------
static int g_releases = 0, g_creates = 0;
static ULONG WINAPI fRelease(void*) { ++g_releases; return 0; }
static uint32_t g_layerButtons = 0xFFFF;  // what the fake layer hands the game
static float g_layerLT = 0, g_layerRT = 0, g_layerLY = 0;
static bool WINAPI fGamepadState(void*, uint32_t* out) {
    if (!out) return true;
    out[0] = g_layerButtons;
    const float f[6] = {g_layerLT, g_layerRT, 0, g_layerLY, 0, 0};
    memcpy(out + 1, f, sizeof f);
    return true;
}
static void* g_readingVtbl[25];
static void* g_reading[1] = {g_readingVtbl};
// The keyboard reading: W, Up and Enter held (GameInputKeyState: scan code, code point, virtual key, dead key).
struct GiKey { uint32_t sc, cp; uint8_t vk, dead, p0, p1; };
static const uint8_t kHeldKeys[] = {'W', VK_UP, VK_RETURN};
static uint32_t WINAPI fKeyCount(void*) { return sizeof(kHeldKeys); }
static uint32_t WINAPI fKeyState(void*, uint32_t count, GiKey* out) {
    uint32_t n = 0;
    for (uint8_t v : kHeldKeys) { if (!out || n >= count) break; out[n] = GiKey{uint32_t(v) + 0x100, v, v, 0, 0, 0}; ++n; }
    return n;
}
static void* g_kbVtbl[25];
static void* g_kbReading[1] = {g_kbVtbl};
static void (*g_onPadRead)() = nullptr;  // each time Kerosene asks for the gamepad reading
static HRESULT WINAPI fCurrent(void*, uint32_t kind, void*, void** out) {
    if (kind == 0x40000 && g_onPadRead) g_onPadRead();
    *out = kind == 0x40000 ? (void*)g_reading : kind == 0x10 ? (void*)g_kbReading : nullptr;
    return *out ? S_OK : E_FAIL;
}
static void* g_inputVtbl[8];
static void* g_input[1] = {g_inputVtbl};
static HRESULT WINAPI fCreate(void** out) { ++g_creates; *out = g_input; return S_OK; }

// The game's import record for GameInput.dll, as a layer leaves it (import directory no longer pointing at it).
static char g_name[] = "GameInput.dll";
static IMAGE_THUNK_DATA64 g_iat[2];
alignas(4) static IMAGE_IMPORT_DESCRIPTOR g_desc[2];

static int fails = 0;
#define CHECK(c, m) do { if (c) printf("PASS %s\n", m); else { printf("FAIL %s\n", m); ++fails; } } while (0)
typedef bool(WINAPI* PadFn)(void*, uint32_t*);
static uint32_t g_padOut[7];  // GameInputGamepadState as the game last got it
static uint32_t padNow() { memset(g_padOut, 0, sizeof g_padOut); reinterpret_cast<PadFn>(g_readingVtbl[22])(g_reading, g_padOut); return g_padOut[0]; }
static float padFloat(int i) { float f; memcpy(&f, &g_padOut[i], 4); return f; }

// ---- a layer that hands the game its pads itself: a made-up game image with two pad objects and their table, where the
// layer's update is a jump over the game's, as darner's native mode puts it.
constexpr uint32_t kTable = 0x6310000, kUpdateCode = 0x7A5000;
static uint32_t g_natHeld[2];  // what the layer reads for each pad object: a mask of the game's button numbers
static BYTE* g_natBase = nullptr;
static BYTE* natPad(int which) { return g_natBase + pads::kNatPad + which * 0x500; }
static uint32_t natWord(int which, uint32_t at) { uint32_t v; memcpy(&v, natPad(which) + at, 4); return v; }
static float natFloat(int which, uint32_t at) { float v; memcpy(&v, natPad(which) + at, 4); return v; }
static void WINAPI layerUpdate(BYTE* pad) {
    const uint32_t held = g_natHeld[pad == natPad(1)];
    memcpy(pad + 0x34, pad + 0x30, 4);
    memcpy(pad + 0x4A8, &held, 4);
    memcpy(pad + 0x30, &held, 4);
    float* v = (float*)(pad + 0x48);
    v[0] = 0.75f, v[1] = 0.5f;
    for (int n = 2; n < 16; ++n) v[n] = held >> n & 1 ? 1.0f : 0.0f;
    float* st = (float*)(pad + 0x38);
    st[0] = 0.5f, st[1] = -0.5f, st[2] = 0.25f, st[3] = -0.25f;
}
static BYTE* natImage(bool gameInput = false) {
    const size_t size = 0x0B06D000;
    BYTE* b = (BYTE*)VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_NOACCESS);
    if (!b) { printf("FAIL no room for a made-up image\n"); exit(1); }
    VirtualAlloc(b, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    auto* dos = (IMAGE_DOS_HEADER*)b;
    dos->e_magic = IMAGE_DOS_SIGNATURE, dos->e_lfanew = 0x100;
    auto* nt = (IMAGE_NT_HEADERS64*)(b + 0x100);
    nt->Signature = IMAGE_NT_SIGNATURE, nt->FileHeader.TimeDateStamp = KEROSENE_GAME_BUILD;
    if (gameInput) {
        nt->OptionalHeader.SizeOfImage = DWORD(size);
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT] = {0x400, 40};
        auto* gi = (IMAGE_IMPORT_DESCRIPTOR*)(b + 0x400);
        gi->Name = 0x480, gi->FirstThunk = 0x4C0;
        strcpy((char*)b + 0x480, "GameInput.dll");
        ((IMAGE_THUNK_DATA64*)(b + 0x4C0))->u1.Function = (ULONGLONG)&fCreate;
    }
    VirtualAlloc(b + 0x7A4000, 0x2000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    memset(b + pads::kNatPadUpdate, 0xCC, 64);
    const int rel = int(kUpdateCode - (pads::kNatPadUpdate + 5));
    b[pads::kNatPadUpdate] = 0xE9, memcpy(b + pads::kNatPadUpdate + 1, &rel, 4);
    const BYTE jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
    void* fn = (void*)&layerUpdate;
    memcpy(b + kUpdateCode, jmp, 6), memcpy(b + kUpdateCode + 6, &fn, 8);
    VirtualAlloc(b + kTable, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    void* update = b + pads::kNatPadUpdate;
    memcpy(b + kTable + 8 * pads::kNatSlot, &update, 8);
    DWORD old;
    VirtualProtect(b + kTable, 0x1000, PAGE_READONLY, &old);  // as in the game
    VirtualAlloc(b + pads::kNatPad, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    void* table = b + kTable;
    for (int i = 0; i < 2; ++i) {
        memcpy(b + pads::kNatPad + i * 0x500, &table, 8);
        b[pads::kNatPad + i * 0x500 + 0x45C] = 1;  // there's a pad
    }
    g_natHeld[0] = g_natHeld[1] = 0;
    g_gameBase = b;
    return g_natBase = b;
}
static void* natSlot() { return (*(void***)natPad(0))[pads::kNatSlot]; }
// One frame of the game's: it updates a pad object through its table.
static uint32_t natFrame(uint32_t held, int which = 0) {
    g_natHeld[which] = held;
    ((void(WINAPI*)(BYTE*))natSlot())(natPad(which));
    const uint32_t got = natWord(which, 0x30);
    if (got != natWord(which, 0x4A8)) return ~0u;  // the two have to agree, and each button's own value with them
    for (int n = 2; n < 16; ++n)
        if (natFloat(which, 0x48 + 4 * n) != (got >> n & 1 ? 1.0f : 0.0f)) return ~0u;
    return got;
}
static bool natTriggers(float l, float r) { return natFloat(0, 0x48) == l && natFloat(0, 0x4C) == r; }
static bool natSticks(float lx, float ly, float rx, float ry) {
    return natFloat(0, 0x38) == lx && natFloat(0, 0x3C) == ly && natFloat(0, 0x40) == rx && natFloat(0, 0x44) == ry;
}

static int nativePads() {
    printf("-- a layer that hands the game its pads itself\n");
    enum : uint32_t { LB = 1u << 2, RB = 1u << 3, Y = 1u << 4, B = 1u << 5, A = 1u << 6, X = 1u << 7, Up = 1u << 12, Right = 1u << 13,
                      Down = 1u << 14, Left = 1u << 15, All = 0xFFFC, Nav = Up | Down | Left | Right | A | B };
    // Another copy of Kerosene (a hot reload, or one that takes over), or a fresh start.
    const auto another = [] {
        pads::g_native = pads::g_nativeLooked = pads::g_nativeWait = pads::g_giUnreachable = false;
        pads::g_natData = nullptr, pads::g_giNext = 0, pads::g_camKeepAt = 0, pads::g_nativeNext = 0, pads::g_lastKeep = 0;
        pads::g_hid = nullptr, pads::g_hidDone = false, pads::g_hidNext = 0, pads::g_hidTries = 0;
        pads::g_giInput = nullptr, pads::g_giPadDone = pads::g_giKeysDone = false, pads::g_giKeyTables = 0;
        pads::g_stubs.clear(), pads::g_addStubs.clear();
        for (auto& v : g_readingVtbl) v = (void*)&fRelease;
        g_readingVtbl[22] = (void*)&fGamepadState;
        for (auto& v : g_inputVtbl) v = (void*)&fRelease;
        g_inputVtbl[4] = (void*)&fCurrent;
        for (auto& v : g_kbVtbl) v = (void*)&fRelease;
        g_kbVtbl[14] = (void*)&fKeyCount, g_kbVtbl[15] = (void*)&fKeyState;
    };
    another();
    BYTE* b = natImage();
    CHECK(pads::nativeLayer(b), "the pad update replaced: the layer reads the pads itself");
    b[pads::kNatPadUpdate + 9] = 0x41;
    CHECK(!pads::nativeLayer(b), "a jump alone (some mod's hook) isn't such a layer");
    b[pads::kNatPadUpdate + 9] = 0xCC;
    ((IMAGE_NT_HEADERS64*)(b + 0x100))->FileHeader.TimeDateStamp ^= 1;
    CHECK(!pads::nativeLayer(b), "another build of the game: left alone");
    ((IMAGE_NT_HEADERS64*)(b + 0x100))->FileHeader.TimeDateStamp ^= 1;
    CHECK(natFrame(X | Up) == (X | Up), "the made-up layer writes the pad object");
    g_darner = true;
    BYTE code[64];
    memcpy(code, b + pads::kNatPadUpdate, 64);
    pads::padSeen();
    pads::tick();
    MEMORY_BASIC_INFORMATION mi{};
    VirtualQuery(natSlot(), &mi, sizeof mi);
    CHECK(pads::g_native && pads::g_giUnreachable && pads::g_stubs.size() == 1 && mi.Type == MEM_PRIVATE && mi.Protect == PAGE_EXECUTE_READ,
          "the filter is in the table, in memory of its own");
    CHECK(!memcmp(code, b + pads::kNatPadUpdate, 64), "no code of the game's or the layer's is changed");
    VirtualQuery(b + kTable, &mi, sizeof mi);
    CHECK(mi.Protect == PAGE_READONLY, "and the table is protected as it was");
    void* const inTable = natSlot();
    CHECK(!pads::writeSlot(&(*(void***)natPad(0))[pads::kNatSlot], b, b + pads::kNatPadUpdate) && natSlot() == inTable,
          "a copy that comes second at the same moment doesn't put its own over it");
    CHECK(pads::cameraPadKept(), "a camera mode or an addon can have the whole pad");
    CHECK(!pads::g_hid && pads::g_hidTries == 0, "darner's own reader is left alone");
    CHECK(natFrame(All) == All && natTriggers(0.75f, 0.5f) && natSticks(0.5f, -0.5f, 0.25f, -0.25f), "menu closed: the game gets all of it");
    pads::keepFromGame();
    CHECK(natFrame(All) == (All & ~Nav) && natTriggers(0.75f, 0.5f) && natSticks(0.5f, -0.5f, 0.25f, -0.25f), "menu open: d-pad, A and B kept from the game, the rest not");
    uint32_t got = 0;
    CHECK(pads::layerButtons(&got) && got == 0xF3FF, "the layer's own buttons are still known, before the filter");
    Sleep(450);
    CHECK(natFrame(All) == All, "0.4 s after the last frame: every button again");
    // R1 + Triangle as a pad combo (XInput: RB 0x200, Y 0x8000)
    CHECK(pads::guardPad(0x8200, 0, 0), "a combo's buttons can be guarded");
    CHECK(natFrame(RB | Y | X | LB) == (X | LB), "RB + Y held: the game gets neither, and still gets the others");
    CHECK(natFrame(RB | Y) == 0 && natWord(0, 0x34) == (X | LB), "and what it had the frame before never has them either");
    pads::guardPad(0x8200, 0x8000, 150);
    CHECK(natFrame(Y) == Y, "Y on its own, once it turns out not to be the combo: handed on");
    pads::guardPad(0x8200, 0x8000, 150);
    CHECK(natFrame(0) == Y, "a short tap of Y is handed on after it was let go");
    CHECK(natFrame(0, 1) == 0, "but not to another pad object: the tap was the first one's");
    pads::guardPad(0x8200, 0, 0);
    CHECK(natFrame(0) == 0 && natFrame(RB | Y | X, 1) == X, "what is kept is kept on every pad object");
    natFrame(0, 1);
    pads::guardPad(0x8200, 0x8000, 150);
    CHECK(natFrame(0) == 0 && natFrame(0, 1) == Y, "pressed on the second last: handed on to the second only");
    natFrame(0, 1);
    pads::guardPad(0x8200, 0, 0);
    natFrame(Y), natFrame(X, 1), natFrame(0);
    pads::guardPad(0x8200, 0x8000, 150);
    CHECK(natFrame(X, 1) == X && natFrame(0) == Y, "another button held on the second meanwhile: the first one's tap is still its own");
    natFrame(0, 1), natFrame(Y), natFrame(0);
    natPad(0)[0x45C] = 0;
    CHECK(natFrame(0) == 0, "no pad there any more: nothing is pressed on it");
    natPad(0)[0x45C] = 1;
    pads::guardPad(0x8200, 0, 0);
    Sleep(300);
    CHECK(natFrame(RB | Y) == (RB | Y), "Kerosene's frames stopped (the pause menu): the guard lets go by itself");
    pads::guardPad(0, 0, 0);
    CHECK(natFrame(RB | Y) == (RB | Y), "no combos: every button straight through");
    pads::guardPad(0x8200, 0x8000, 150);  // Y is being handed on when a camera mode or an addon takes the pad
    pads::keepCameraPad(false);
    CHECK(natFrame(All) == 0 && natTriggers(0, 0) && natSticks(0, 0, 0.25f, -0.25f), "a camera mode: buttons, triggers and left stick rest, the right stick doesn't");
    pads::keepCameraPad(true);
    CHECK(natFrame(All) == 0 && natSticks(0, 0, 0, 0), "and the right stick when it's asked for");
    pads::guardPad(0, 0, 0);
    pads::tick();
    Sleep(80);
    pads::tick();   // a whole frame without an ask
    CHECK(natFrame(All) == (All & ~Nav) && natTriggers(0.75f, 0.5f) && natSticks(0.5f, -0.5f, 0.25f, -0.25f), "nobody asks any more: it all comes back (the menu's buttons after the 0.4 s)");
    pads::keepTriggers();
    CHECK(natFrame(All) == (All & ~Nav) && natTriggers(0, 0) && natSticks(0.5f, -0.5f, 0.25f, -0.25f), "a shop menu opened here: the triggers rest, and only they do");
    Sleep(260);
    natFrame(All);
    CHECK(natTriggers(0.75f, 0.5f), "0.2 s after the last ask they're the game's again");
    Sleep(450);

    printf("-- what the combo guard hands on is a press that was kept back, on the pad it was on\n");
    const auto guard = [](bool pass) { pads::guardPad(0x8200, pass ? 0x0200 : 0, 150); };  // RB of RB + Y
    const auto rest = [&] { guard(false), natFrame(0), natFrame(0, 1); Sleep(350); guard(false), natFrame(0), natFrame(0, 1); };
    rest();
    natFrame(RB), natFrame(0);  // RB was once pressed on the first
    Sleep(350);
    guard(true);
    CHECK(natFrame(0) == 0 && natFrame(0, 1) == 0, "a tap only Kerosene's own reading saw (another controller): no pad gets it");
    rest();
    CHECK(natFrame(RB) == 0 && natFrame(0) == 0, "RB tapped: kept back");
    guard(true);
    CHECK(natFrame(0) == RB && natFrame(RB, 1) == RB && natFrame(0) == RB, "handed on; the second pad presses RB meanwhile: it gets its own, and the first keeps its tap");
    guard(false);
    CHECK(natFrame(0) == 0 && natFrame(RB, 1) == RB, "the tap is over; the second's stays down while it's held");
    CHECK(natFrame(0, 1) == 0, "and is let go with it");
    guard(true);
    CHECK(natFrame(0) == 0 && natFrame(0, 1) == 0, "neither press comes twice");
    rest();
    natFrame(RB), natFrame(0), guard(true), natFrame(0);
    CHECK(natFrame(RB) == RB, "tapped again while the first tap is handed on");
    guard(false);
    CHECK(natFrame(RB) == 0 && natFrame(0) == 0, "that one waits its turn");
    guard(true);
    CHECK(natFrame(0) == RB, "and comes as a press of its own");
    rest();
    natFrame(RB), natFrame(0), guard(true), natFrame(0), natFrame(RB), natFrame(0);
    Sleep(80);
    CHECK(natFrame(0) == 0 && natFrame(0) == RB, "two taps handed on in one go: let go between them");
    Sleep(80);
    CHECK(natFrame(0) == 0 && natFrame(0) == 0, "and over by themselves");
    rest();
    natFrame(RB), guard(true);
    CHECK(natFrame(RB) == RB && natFrame(0) == RB, "handed on just before the layer has it let go: still a whole tap");
    guard(false);
    CHECK(natFrame(0) == 0, "then let go");
    rest();
    natFrame(RB), natFrame(0), guard(true), natFrame(0);
    pads::guardPad(0x8200, 0x0200, 150, 0x8200);  // ui.cpp: the tap is still handed on, and RB + Y is the combo now
    CHECK(natFrame(RB | Y) == RB && natFrame(RB | Y) == RB, "RB + Y pressed while an RB tap is handed on: the tap isn't cut short");
    Sleep(80);
    CHECK(natFrame(RB | Y) == 0, "and the combo's own presses never come");
    rest();
    natFrame(RB);
    natPad(0)[0x45C] = 0, natFrame(0), natPad(0)[0x45C] = 1;
    guard(true);
    CHECK(natFrame(0) == 0, "the pad went and came back meanwhile: its press is gone");
    rest();
    natFrame(RB), guard(true), natFrame(RB), guard(false);
    CHECK(natFrame(RB) == RB, "held and once the game's: it stays the game's until it's let go");
    pads::keepFromGame(), pads::keepCameraPad(true), guard(false);
    CHECK(natFrame(RB) == 0, "but a camera mode still takes it");
    pads::guardPad(0, 0, 0);
    Sleep(80);
    pads::tick(), pads::tick();
    Sleep(450);

    printf("-- a combo's presses are used up\n");
    const auto combo = [] { pads::guardPad(0x8200, 0, 0, 0x8200); };  // ui.cpp: RB + Y turned out to be the combo
    rest();
    natFrame(RB | Y), combo();
    CHECK(natFrame(RB | Y) == 0, "RB + Y, the combo: the game gets neither");
    guard(false), natFrame(0), natFrame(RB, 1), natFrame(0, 1), guard(true);
    CHECK(natFrame(0) == 0 && natFrame(0, 1) == RB, "RB tapped on the second pad right after: only the second gets it");
    rest();
    natFrame(RB, 1), natFrame(0, 1), natFrame(RB | Y), combo(), natFrame(RB | Y), natFrame(0, 1), guard(false), natFrame(0), guard(true);
    CHECK(natFrame(0) == 0 && natFrame(0, 1) == RB, "a tap that waited on the second pad since before the combo is still its own");
    rest();
    natFrame(RB | Y), natFrame(RB, 1), combo(), natFrame(RB | Y), natFrame(RB, 1), guard(false), natFrame(0), natFrame(0, 1), guard(true);
    CHECK(natFrame(0) == 0 && natFrame(0, 1) == RB, "and so is RB held there during it: the combo was the first pad's");
    rest();
    natFrame(RB), natFrame(Y, 1), combo(), natFrame(RB), natFrame(Y, 1), guard(false), natFrame(0), natFrame(0, 1), guard(true);
    CHECK(natFrame(0) == 0 && natFrame(0, 1) == 0, "a combo pressed across two pads is used up on both");
    rest();
    natFrame(RB | Y), combo(), natFrame(RB | Y), guard(true);
    CHECK(natFrame(RB | Y) == 0, "still held when the other pad's RB is handed on: not let through either");
    guard(false), natFrame(0), natFrame(RB), natFrame(0), guard(true);
    CHECK(natFrame(0) == RB, "let go and tapped again: a press of its own");
    rest();
    natFrame(RB), guard(true), natFrame(RB), guard(false);
    CHECK(natFrame(RB) == RB, "RB held, and the game's");
    pads::shutdown();
    another();
    pads::tick();
    combo();
    CHECK(pads::g_native && natFrame(RB | Y) == 0, "the next copy finds RB + Y held and takes it for the combo: kept, whatever the one before let through");
    guard(false);
    CHECK(natFrame(RB | Y) == 0, "for as long as it's held");
    rest();
    pads::guardPad(0, 0, 0);
    Sleep(80);
    pads::tick(), pads::tick();
    Sleep(450);
    natFrame(0);
    pads::keepCameraPad(true);
    pads::shutdown();
    CHECK(natFrame(All) == All && natSticks(0.5f, -0.5f, 0.25f, -0.25f), "Kerosene goes away: all of it is the game's at once");

    void* const first = natSlot();
    pads::NatData* const data = pads::g_natData;
    another();
    pads::tick();
    CHECK(pads::g_native && pads::g_natData == data && natSlot() == first, "the next copy carries on the filter that is there: no second one in front of it");
    pads::keepFromGame();
    CHECK(natFrame(All) == (All & ~Nav), "and the menu's buttons are kept from the game through it");
    g_otherOwns = true;  // the old copy goes only now
    pads::keepCameraPad(true);
    pads::shutdown();
    CHECK(natFrame(All) == 0, "an old copy unloaded after another took over: the other's filter goes on as it was");
    g_otherOwns = false;
    pads::shutdown();
    CHECK(natFrame(All) == All, "and let go again");

    another();
    b = natImage();
    DWORD old;
    VirtualProtect(b + kTable, 0x1000, PAGE_READWRITE, &old);
    void* theirs = (void*)&layerUpdate;
    memcpy(b + kTable + 8 * pads::kNatSlot, &theirs, 8);
    pads::g_hidTries = 0;
    pads::tick();
    CHECK(!pads::g_native && pads::g_stubs.empty() && natSlot() == theirs, "something else in the table (some mod's): left alone");
    CHECK(pads::g_nativeLooked, "for good");
    CHECK(pads::g_hidTries == 1 || pads::g_hid, "and darner's own reader is looked for instead");
    for (const bool gameInput : {false, true}) {
        printf("-- the pad objects made late, %s GameInput\n", gameInput ? "with" : "without");
        another();
        b = natImage(gameInput);
        void* table = b + kTable;
        memset(b + pads::kNatPad, 0, 8);
        pads::tick();
        CHECK(!pads::g_native && !pads::g_nativeLooked && pads::g_giUnreachable == !gameInput && pads::g_giKeyTables == int(gameInput),
              "no table yet: GameInput is settled (the keyboard's filter is in), the native pads aren't");
        CHECK(pads::g_stubs.empty() && pads::g_addStubs.empty() && !pads::g_hid && !pads::g_hidDone && pads::g_hidTries == 0, "and no other pad filter goes in meanwhile, so none has to be taken over");
        for (const bool camera : {true, false}) {
            if (camera) pads::keepCameraPad(true);
            else pads::keepFromGame();  // the menu's last frame
            memcpy(b + pads::kNatPad, &table, 8);
            pads::g_giNext = 0;
            pads::tick();
            if (!camera) break;
            CHECK(pads::g_native && natFrame(All) == 0 && natTriggers(0, 0) && natSticks(0, 0, 0, 0), "the table is there while a camera mode has the pad: all of it is kept from the first frame");
            pads::shutdown();
            another();
            b = natImage(gameInput);
            table = b + kTable;
            memset(b + pads::kNatPad, 0, 8);
            pads::tick();
        }
        CHECK(pads::g_native && pads::g_nativeLooked && pads::g_stubs.size() == 1 && pads::g_stubs[0] == &pads::g_natData->d &&
                  pads::g_addStubs.size() == size_t(gameInput) && pads::g_hidTries == 0, "the table is there: the filter goes in the next frame, and it's the only one");
        CHECK(natFrame(All) == (All & ~Nav), "the menu just closed: its buttons are still kept from the game");
        pads::guardPad(0x8200, 0, 0);
        g_layerButtons = 0x800 | 0x20 | 0x10;
        CHECK(natFrame(RB | Y | X) == X && (!gameInput || padNow() == (0x800u | 0x20 | 0x10)), "RB + Y held: the game gets neither, and GameInput is left alone");
        pads::shutdown();
    }

    // An earlier copy's GameInput filter, still on when this copy filters the native pads.
    for (const bool drive : {true, false}) {
        another();
        pads::g_driveEnabled = drive;
        void* const layers = g_readingVtbl[22];
        natImage(true);
        void* code = nullptr;
        pads::StubData* const left = pads::makeStub(layers, &code);
        g_readingVtbl[22] = code;
        left->keep = 0, left->until = left->zeroUntil = left->zeroRUntil = GetTickCount64() + 400;
        g_layerButtons = 0x800;
        CHECK(padNow() == 0, "an earlier copy's GameInput filter keeps the whole pad");
        static void* before;
        static int order;  // 1: that filter was reached while the game's own update was still in the table
        before = natSlot(), order = 0;
        g_onPadRead = [] { if (!order) order = natSlot() == before ? 1 : 2; };
        CHECK(pads::nativeInstall() && pads::g_native && padNow() == 0x800 && order == 1, "it lets go before the native filter goes in");
        g_onPadRead = nullptr;
        pads::g_nativeLooked = true;
        pads::tick();
        CHECK(pads::g_native && g_readingVtbl[22] == code && padNow() == 0x800, "the native filter is in: that one lets go at once");
        pads::keepFromGame();
        pads::keepCameraPad(true);
        CHECK(padNow() == 0x800, "and isn't turned on again");
        pads::shutdown();
        another();
        natImage(true);
        pads::tick();
        CHECK(pads::g_native && (g_readingVtbl[22] != layers) == drive, "none there: one is put in only for the throttle and brake");
        pads::shutdown();
    }
    pads::g_driveEnabled = true;

    // Such a layer that has GameInput for mods, whether or not what comes out of it goes to the game.
    another();
    natImage(true);
    g_creates = 0;
    pads::tick();
    CHECK(pads::g_native && !pads::g_giUnreachable && g_creates == 1 && pads::g_stubs.size() == 1 && pads::g_stubs[0] == &pads::g_natData->d,
          "GameInput and the native pads together: the pad is kept from the game in its pad objects");
    CHECK(pads::g_addStubs.size() == 1 && pads::g_giKeyTables == 1, "GameInput has the keyboard's filter, and a stub for the throttle and brake");
    pads::guardPad(0x8200, 0, 0);
    g_layerButtons = 0;  // GameInput doesn't have the pad the game gets
    CHECK(natFrame(RB | Y | X) == X && pads::layerButtons(&got) && got == (0x8200u | 0x4000), "RB + Y held, the game's pad not from GameInput: it gets neither, and they are still known");
    pads::g_natData->seenAt = GetTickCount64() + 50;
    CHECK(pads::layerButtons(&got), "written by the game's thread just after the clock was read: still fresh");
    natPad(0)[0x45C] = 0;  // the game has no pad, GameInput (for mods only) has one
    g_layerButtons = 0x800;
    Sleep(600);
    natFrame(0);
    CHECK(!pads::layerButtons(&got) && got == 0, "a pad only GameInput has is not taken for the game's");
    natPad(0)[0x45C] = 1;
    g_layerButtons = 0x800 | 0x20 | 0x10;  // the game's pad from GameInput: RB, Y, X
    pads::keepCameraPad(true);
    CHECK(padNow() == (0x800u | 0x20 | 0x10), "nothing is kept in GameInput: the pad isn't filtered twice");
    const ULONGLONG t = GetTickCount64();  // W and S in the driver's seat, where the layer leaves them out of its pad
    g_layerButtons = 0, g_layerRT = 0, g_layerLT = 0;
    g_inDriverSeat = true;
    pads::driveStep(true, true, t);
    padNow();
    CHECK(padFloat(1) == 1.0f && padFloat(2) == 1.0f, "W and S: throttle and brake are added in GameInput");
    pads::driveStep(true, false, t + 150);
    pads::shutdown();
    padNow();
    CHECK(padFloat(1) == 0.0f && padFloat(2) == 0.0f && natFrame(All) == All, "Kerosene goes away: nothing is added or kept any more");
    g_inDriverSeat = false;
    printf(fails ? "%d failed\n" : "all passed\n", fails);
    return fails;
}

static int live() {
    printf("Reading your controllers for 20 s: press buttons, move the sticks. Ctrl+C stops.\n");
    typedef DWORD(WINAPI* XGetFn)(DWORD, XINPUT_STATE*);
    HMODULE x = LoadLibraryW(L"xinput1_4.dll");
    XGetFn xget = x ? reinterpret_cast<XGetFn>(reinterpret_cast<void*>(GetProcAddress(x, "XInputGetState"))) : nullptr;
    static const char* const kNames[16] = {"Up", "Down", "Left", "Right", "Start", "Back", "LS", "RS", "LB", "RB", "", "", "A", "B", "X", "Y"};
    WORD lastHid = 0xFFFF, lastX = 0xFFFF;
    const ULONGLONG end = GetTickCount64() + 20000;
    while (GetTickCount64() < end) {
        util::Pad p{};
        int fam = -1;
        const bool hid = pads::readHid(&p, &fam);
        WORD xb = 0;
        bool xin = false;
        for (DWORD i = 0; xget && i < 4; ++i) {
            XINPUT_STATE st{};
            if (xget(i, &st) == ERROR_SUCCESS) xin = true, xb |= st.Gamepad.wButtons;
        }
        pads::tick();  // prints the reader's lines (which pads it opened)
        if ((hid ? p.buttons : 0xFFFE) != lastHid || (xin ? xb : 0xFFFE) != lastX) {
            lastHid = hid ? p.buttons : 0xFFFE, lastX = xin ? xb : 0xFFFE;
            printf("  HID reader: %s", hid ? "" : "no PlayStation / Switch Pro pad");
            for (int b = 0; hid && b < 16; ++b) if (p.buttons & (1 << b)) printf("%s ", kNames[b]);
            if (hid) printf(" (sticks %d,%d %d,%d  triggers %d %d  labels %s)", p.lx, p.ly, p.rx, p.ry, p.leftTrigger,
                            p.rightTrigger, fam == 1 ? "PlayStation" : fam == 2 ? "Nintendo" : "-");
            printf("   |  XInput: %s", xin ? "" : "no Xbox pad");
            for (int b = 0; xin && b < 16; ++b) if (xb & (1 << b)) printf("%s ", kNames[b]);
            printf("\n");
        }
        Sleep(15);
    }
    return 0;
}

// ---- darner's own pad reader (hidTick): this program's own ReadFile, GetOverlappedResult and GetOverlappedResultEx
// stand in for darner.exe's. Real reads: a pipe (a read that finishes later) and one that waits.
typedef std::vector<BYTE> Rep;
struct Pipe {
    HANDLE in, out;  // in: read, overlapped or not
    explicit Pipe(bool overlapped) {
        static LONG n = 0;
        wchar_t name[80];
        swprintf(name, 80, L"\\\\.\\pipe\\kerosene-pads-%lu-%ld", GetCurrentProcessId(), InterlockedIncrement(&n));
        in = CreateNamedPipeW(name, PIPE_ACCESS_INBOUND | (overlapped ? FILE_FLAG_OVERLAPPED : 0), PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE,
                              1, 4096, 4096, 0, nullptr);
        out = CreateFileW(name, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    }
    ~Pipe() { CloseHandle(out); CloseHandle(in); }
    void put(const Rep& r) { DWORD n; WriteFile(out, r.data(), DWORD(r.size()), &n, nullptr); }
};
// As darner's PlayStation reader: ReadFile, then GetOverlappedResultEx with a time limit until it's done.
static Rep later(Pipe& p, const Rep& send, size_t size, bool ex = true, int* timeouts = nullptr) {
    Rep buf(size, 0xEE);
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DWORD got = 0;
    ReadFile(p.in, buf.data(), DWORD(size), nullptr, &ov);
    if (timeouts && !GetOverlappedResultEx(p.in, &ov, &got, 20, FALSE) && GetLastError() == WAIT_TIMEOUT) ++*timeouts;
    if (timeouts && !GetOverlappedResult(p.in, &ov, &got, FALSE) && GetLastError() == ERROR_IO_INCOMPLETE) ++*timeouts;
    p.put(send);
    const BOOL ok = ex ? GetOverlappedResultEx(p.in, &ov, &got, 2000, FALSE) : GetOverlappedResult(p.in, &ov, &got, TRUE);
    CloseHandle(ov.hEvent);
    buf.resize(ok ? got : 0);
    return buf;
}
static Rep waits(Pipe& p, const Rep& send, size_t size) {  // as its reader for other pads
    Rep buf(size, 0xEE);
    DWORD got = 0;
    p.put(send);
    if (!ReadFile(p.in, buf.data(), DWORD(size), &got, nullptr)) got = 0;
    buf.resize(got);
    return buf;
}
static Rep report(size_t size, BYTE id) { Rep r(size); for (size_t i = 0; i < size; ++i) r[i] = BYTE(i * 7 + 3); r[0] = id; return r; }
static Rep with(Rep r, size_t i, BYTE v, size_t j = 0, BYTE w = 0) { r[i] = v; if (j) r[j] = w; return r; }
static WORD buttonsOf(pads::Kind k, const Rep& r, size_t size) {
    pads::State s;
    const bool ok = k == pads::kSwitchPro ? pads::parseSwitch(r.data(), DWORD(r.size()), s) : pads::parseSony(k, size, r.data(), DWORD(r.size()), s);
    return ok ? s.buttons : WORD(0xFFFF);
}
static void padsThere(std::vector<std::pair<pads::Kind, DWORD>> v) {
    { std::lock_guard<std::mutex> lk(pads::g_mutex); pads::g_openPads = std::move(v); }
    pads::hidTick();
}
static void darnerTests() {
    printf("-- darner's own pad reader\n");
    const WORD nav = 0x300F;  // d-pad, A, B
    pads::g_stop = true;      // Kerosene's own reader shares this program's imports here (in the game it has its own)
    for (int i = 0; i < 300 && pads::g_running.load(); ++i) Sleep(10);
    pads::g_stop = false;
    const bool wasUnreachable = pads::g_giUnreachable;

    // Only under darner, and only where the game's GameInput can't be had.
    pads::g_giUnreachable = true, g_darner = false;
    pads::hidTick();
    CHECK(!pads::g_hid && !pads::g_hidDone, "another launcher whose GameInput can't be reached: nothing is touched");
    pads::g_giUnreachable = false, g_darner = true;
    pads::hidTick();
    CHECK(!pads::g_hid && !pads::g_hidDone, "an older darner, where the GameInput filter works: nothing is touched");
    pads::g_giUnreachable = true, pads::g_filterEnabled = false;
    pads::hidTick();
    CHECK(!pads::g_hid && !pads::g_hidDone, "pad_game_filter=0: nothing is touched");
    pads::g_filterEnabled = true, pads::g_padInput = false;
    pads::hidTick();
    CHECK(!pads::g_hid && !pads::g_hidDone, "pad_input=0: nothing is touched");
    pads::g_padInput = true;
    void** slots[3];
    CHECK(!pads::hidImports(LoadLibraryW(L"xinput1_4.dll"), slots) && !pads::hidImports(GetModuleHandleW(L"kernel32.dll"), slots),
          "a file that reads no pads: not one of them");
    pads::hidTick();
    CHECK(pads::g_hid && pads::hidPatch(GetModuleHandleW(nullptr)) == 3, "darner's own reader: its three imports have the filter, once");

    Pipe a(true), sync(false);
    // DualSense over Bluetooth, up + cross + circle + square + triangle held.
    padsThere({{pads::kDualSense, 78}});
    const Rep ds = with(report(78, 0x31), 9, 0xF0);
    CHECK(later(a, ds, 78) == ds, "menu closed: a DualSense's report comes through as it is");
    pads::keepFromGame();
    int timeouts = 0;
    const Rep cut = later(a, ds, 78, true, &timeouts);
    CHECK(timeouts == 2, "a read not done yet says so, with its error code whole");
    CHECK(cut == with(ds, 9, 0x98), "menu open: d-pad, cross and circle let go, every other byte as it was");
    CHECK((buttonsOf(pads::kDualSense, ds, 78) & nav) == 0x3001 && (buttonsOf(pads::kDualSense, cut, 78) & nav) == 0 &&
          (buttonsOf(pads::kDualSense, cut, 78) & 0xC000) == 0xC000, "as buttons: square and triangle still there");
    CHECK(later(a, ds, 78, false) == cut, "the same through GetOverlappedResult");
    bool all = true;
    for (int hat = 0; hat < 16; ++hat) all = all && (buttonsOf(pads::kDualSense, later(a, with(ds, 9, BYTE(0x60 | hat)), 78), 78) & nav) == 0;
    CHECK(all, "every direction, diagonals too");
    // Anything that isn't a pad's report.
    const Rep other = with(report(78, 0x32), 9, 0x60);
    CHECK(later(a, other, 78) == other, "another report number of that size: untouched");
    const Rep file = with(report(64, 0x31), 9, 0x60), big = with(report(4096, 0x31), 9, 0x60);
    CHECK(later(a, file, 64) == file && later(a, big, 4096) == big && waits(sync, big, 4096) == big, "reads of any other size: untouched");
    CHECK(later(a, file, 78) == with(file, 9, 0x08), "(a short report asked for at the pad's size is still the pad's)");
    // A read given up, then its OVERLAPPED used for something else.
    {
        Rep buf(78, 0xEE), buf2(200, 0xEE);
        OVERLAPPED ov{};
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        DWORD got = 0;
        ReadFile(a.in, buf.data(), 78, nullptr, &ov);
        CancelIoEx(a.in, &ov);
        const BOOL ok = GetOverlappedResult(a.in, &ov, &got, TRUE);
        CHECK(!ok && GetLastError() == ERROR_OPERATION_ABORTED && !pads::g_hid->pend[0].ov, "a cancelled read is forgotten, its error code whole");
        ReadFile(a.in, buf.data(), 78, nullptr, &ov);
        CancelIoEx(a.in, &ov);
        WaitForSingleObject(ov.hEvent, 1000);  // left without asking how it ended
        ReadFile(a.in, buf2.data(), 200, nullptr, &ov);
        const Rep plain200 = with(report(200, 0x31), 9, 0x60);
        a.put(plain200);
        GetOverlappedResult(a.in, &ov, &got, TRUE);
        CHECK(got == 200 && buf2 == plain200 && buf == Rep(78, 0xEE), "its OVERLAPPED used again for another read: neither buffer touched");
        CloseHandle(ov.hEvent);
    }
    // The other pads.
    pads::keepFromGame();
    padsThere({{pads::kDualSense, 64}});
    const Rep usb = with(report(64, 0x01), 8, 0x62);
    CHECK(later(a, usb, 64) == with(usb, 8, 0x08), "DualSense on USB");
    padsThere({{pads::kDs4, 64}});
    const Rep d4 = with(report(64, 0x01), 5, 0x62);
    CHECK(later(a, d4, 64) == with(d4, 5, 0x08), "DualShock 4 on USB");
    padsThere({{pads::kDs4, 547}});
    const Rep d4b = with(report(547, 0x11), 7, 0x62);
    CHECK(later(a, d4b, 547) == with(d4b, 7, 0x08), "DualShock 4 over Bluetooth");
    padsThere({{pads::kDs4, 64}, {pads::kDualSense, 64}});
    CHECK(later(a, usb, 64) == usb && later(a, d4, 64) == d4, "both kinds on USB at once (told apart by nothing in the report): left alone, never garbled");
    padsThere({{pads::kSwitchPro, 64}, {pads::kDualSense, 78}});
    const Rep sw = with(report(64, 0x30), 3, 0xFF, 5, 0xFF);
    CHECK(waits(sync, sw, 64) == with(sw, 3, 0xF3, 5, 0xF0) && later(a, ds, 78) == cut, "a Switch Pro pad (a read that waits) beside a DualSense");
    // Many readers at once: each with a buffer of its own.
    {
        std::atomic<int> bad{0}, done{0};
        std::vector<std::thread> t;
        for (int k = 0; k < 6; ++k)
            t.emplace_back([&, k] {
                Pipe p(true);
                for (int i = 0; i < 400; ++i) {
                    if (k == 0) pads::keepFromGame();
                    const Rep mine = with(with(report(78, 0x31), 9, 0x60), 20, BYTE(k * 40 + i % 40));
                    if (later(p, mine, 78) != with(mine, 9, 0x08)) ++bad;
                    ++done;
                }
            });
        for (auto& x : t) x.join();
        CHECK(done == 2400 && bad == 0, "six pads read at once, 2400 reports: each cut in its own buffer");
    }
    int left = 0;
    for (auto& p : pads::g_hid->pend) left += p.ov != 0;
    CHECK(left == 0, "no read left remembered");
    // A hot reload: the next copy carries the filter on.
    pads::HidShared* const before = pads::g_hid;
    pads::g_hid = nullptr, pads::g_hidDone = false, pads::g_hidNext = 0;
    pads::hidTick();
    CHECK(pads::g_hid == before && later(a, ds, 78) == cut, "a second copy shares the filter already there");
    Sleep(450);
    CHECK(later(a, ds, 78) == ds, "0.4 s after the last frame: every button again (Kerosene stopped, the pause menu)");
    pads::keepFromGame();
    pads::shutdown();
    CHECK(later(a, ds, 78) == ds, "shutdown: every button at once");
    // The next copy filters the native pads: this filter lets go at once, and the menu no longer turns it on.
    pads::keepFromGame();
    CHECK(later(a, ds, 78) == cut, "(it's on)");
    pads::g_hid = nullptr, pads::g_hidDone = false, pads::g_hidNext = 0;
    pads::g_native = true;
    pads::hidTick();
    CHECK(!pads::g_hid && later(a, ds, 78) == ds, "the next copy filters the native pads: every button at once");
    pads::keepFromGame();
    pads::hidTick();
    CHECK(!pads::g_hid && later(a, ds, 78) == ds, "and its menu doesn't turn this one on again");
    pads::g_native = false, pads::g_hid = before;
    pads::g_giUnreachable = wasUnreachable, g_darner = false;
}

// run-pads-test.cmd imports FILE...   which of a launcher's files read pads themselves, as Kerosene tells (the files are
// only mapped: nothing in them runs)
static int importsOf(int n, char** files) {
    for (int i = 0; i < n; ++i) {
        HMODULE m = LoadLibraryExA(files[i], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        void** slots[3];
        const bool reads = m && pads::hidImports(m, slots);
        printf("%s: %s", files[i], !m ? "can't be mapped" : reads ? "reads pads itself; imports at rva" : "reads no pads");
        for (int k = 0; reads && k < 3; ++k) printf(" %llX", slots[k] ? (unsigned long long)((BYTE*)slots[k] - (BYTE*)m) : 0ull);
        printf("\n");
    }
    return 0;
}

// Another mod that hooks the same imports after Kerosene and looks at them again from time to time (0.15.5, #564: VI Emotes): when
// its own function isn't in the import any more, it calls whatever is there now.
typedef SHORT(WINAPI* AsyncFn)(int);
typedef DWORD(WINAPI* XGetFn)(DWORD, XINPUT_STATE*);
static AsyncFn g_otherKeyNext;
static XGetFn g_otherPadNext;
static int g_otherDepth = 0;
static bool g_otherLoop = false;  // it and Kerosene call each other without end (cut off here; in the game the stack runs out)
static SHORT WINAPI otherKey(int vk) {
    if (++g_otherDepth > 40) { g_otherLoop = true; --g_otherDepth; return 0; }
    const SHORT v = g_otherKeyNext(vk);
    --g_otherDepth;
    return v;
}
static DWORD WINAPI otherPad(DWORD i, XINPUT_STATE* st) {
    if (++g_otherDepth > 40) { g_otherLoop = true; --g_otherDepth; return ERROR_DEVICE_NOT_CONNECTED; }
    const DWORD v = g_otherPadNext(i, st);
    --g_otherDepth;
    return v;
}
static void otherModLooks(void** key, void** pad) {
    if (*key != reinterpret_cast<void*>(&otherKey)) g_otherKeyNext = reinterpret_cast<AsyncFn>(*key);
    if (*pad != reinterpret_cast<void*>(&otherPad)) g_otherPadNext = reinterpret_cast<XGetFn>(*pad);
}
template <class F> static void** importWhere(HMODULE mod, F is) {
    auto* base = reinterpret_cast<BYTE*>(mod);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; d->Name; ++d)
        for (auto* t = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk); t->u1.Function; ++t)
            if (is(reinterpret_cast<void*>(t->u1.Function))) return reinterpret_cast<void**>(&t->u1.Function);
    return nullptr;
}
static void lookAgain() { pads::g_xiNextScan = 0, pads::g_xiScans = 0; pads::scanTick(); }

int main(int argc, char** argv) {
    if (argc > 2 && std::strcmp(argv[1], "imports") == 0) return importsOf(argc - 2, argv + 2);
    if (argc > 1 && std::strcmp(argv[1], "live") == 0) return live();
    if (argc > 1 && std::strcmp(argv[1], "native") == 0) return nativePads();  // a run of its own: the layer is found once
    for (auto& v : g_readingVtbl) v = (void*)&fRelease;
    g_readingVtbl[22] = (void*)&fGamepadState;
    for (auto& v : g_inputVtbl) v = (void*)&fRelease;
    for (auto& v : g_kbVtbl) v = (void*)&fRelease;
    g_kbVtbl[14] = (void*)&fKeyCount;
    g_kbVtbl[15] = (void*)&fKeyState;
    g_inputVtbl[4] = (void*)&fCurrent;
    // GameInputCreate as the layer binds it: an address outside the game image (a jump in memory of its own).
    BYTE* jmp = (BYTE*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    jmp[0] = 0xFF; jmp[1] = 0x25; memset(jmp + 2, 0, 4); void* target = (void*)&fCreate; memcpy(jmp + 6, &target, 8);
    BYTE* base = (BYTE*)GetModuleHandleW(nullptr);
    g_iat[0].u1.Function = (ULONGLONG)jmp;
    g_desc[0].Name = DWORD((BYTE*)g_name - base);
    g_desc[0].FirstThunk = DWORD((BYTE*)g_iat - base);
    g_desc[0].OriginalFirstThunk = 0;

    CHECK(padNow() == 0xFFFF, "before: the game reads every button");
    pads::tick();  // no pad yet: the keyboard filter and the gamepad reading's stub (W and S when driving) both go in
    CHECK(g_creates == 1 && pads::g_stubs.size() == 1 && pads::g_giKeyTables == 1,
          "GameInputCreate found by name in the image; the keyboard reading filtered and the pad reading hooked before any pad");
    pads::padSeen();
    pads::g_giNext = 0;
    pads::tick();
    CHECK(g_creates == 1 && pads::g_stubs.size() == 1, "once a pad is seen: the same stub, no second one, no second input object");
    CHECK(g_releases == 2, "both readings released (the input object is kept: the emulation asks it what the game gets)");
    CHECK(g_readingVtbl[22] != (void*)&fGamepadState, "slot 22 now points at the stub");
    CHECK(padNow() == 0xFFFF, "menu closed: the game still reads every button");
    pads::keepFromGame();
    CHECK(padNow() == (0xFFFFu & ~0x3CCu), "menu open: d-pad, A and B left out, the rest kept");
    Sleep(450);
    CHECK(padNow() == 0xFFFF, "0.4 s after the last frame: every button again (Kerosene stopped)");

    // ---- settings.ini pad_input=0: no pad is read, and the game keeps every button ------------------------------
    printf("-- pad_input=0\n");
    {
        g_iniPadInput = 0;
        pads::g_settingsRead = false;
        CHECK(!pads::enabled(), "pad_input=0: read from settings.ini");
        CHECK(!pads::g_emuEnabled, "pad_input=0: no Xbox pad emulation either (0.14.5, as pad_emulation=0)");
        util::Pad p{};
        int fam = -1;
        CHECK(!pads::readHid(&p, &fam) && !pads::g_running.load(), "pad_input=0: nothing read from HID, the reader thread isn't started");
        g_vhBlock = 0;
        pads::block(VH_BLOCK_PAD_NAV);
        CHECK(g_vhBlock == 0 && padNow() == 0xFFFF, "pad_input=0, menu open: ViceHook isn't asked for the pad and the game reads every button");
        pads::keepCameraPad(true);
        CHECK(padNow() == 0xFFFF && !pads::cameraPadKept(), "pad_input=0, a camera mode: the pad stays the game's");
        CHECK(!pads::guardPad(0x1000, 0, 0) && padNow() == 0xFFFF, "pad_input=0: no combo guard");
        CHECK(!pads::drivingMask(0x800) && padNow() == 0xFFFF, "pad_input=0: the drivetrain keeps no button");
        uint32_t got = 1;
        CHECK(!pads::layerButtons(&got) && got == 0, "pad_input=0: the layer isn't asked for its pad");
        g_iniPadInput = 1;
        pads::g_settingsRead = false;
        CHECK(pads::enabled(), "pad_input back on (the default)");
        CHECK(pads::g_emuEnabled, "pad_input back on: the Xbox pad emulation is back too");
    }

    // ---- Drivetrain & Sound's buttons (#211): pads::drivingMask beside the menu and the camera modes ------------
    printf("-- drivetrain buttons\n");
    {
        const uint32_t rb = 0x800, lb = 0x400, nav = 0x3CC;  // GameInput's RB, LB; the menu's d-pad, A and B
        CHECK(pads::drivingMask(rb) && padNow() == (0xFFFFu & ~rb), "drivetrain: RB kept from the game while it holds it");
        Sleep(130);
        CHECK(padNow() == 0xFFFF, "drivetrain: RB back by itself 95 ms after it stops asking (pause menu, Kerosene gone)");
        CHECK(pads::drivingMask(rb) && pads::drivingMask(0) && padNow() == 0xFFFF, "drivetrain: let go at once when it asks for nothing");
        pads::drivingMask(rb);
        pads::keepFromGame();
        CHECK(!pads::drivingMask(rb) && padNow() == (0xFFFFu & ~nav),
              "menu open: the menu's buttons only, the drivetrain gets none (it doesn't shift from the pad)");
        Sleep(150);  // the menu closed 0.15 s ago: its keep lasts 0.4 s
        CHECK(pads::drivingMask(lb) && padNow() == (0xFFFFu & ~(nav | lb)),
              "0.15 s after the menu closed: its d-pad, A and B still kept, beside the drivetrain's LB");
        Sleep(300);
        pads::drivingMask(lb);
        CHECK(padNow() == (0xFFFFu & ~lb), "past the menu's 0.4 s: only the drivetrain's LB");
        pads::drivingMask(0);
        CHECK(padNow() == 0xFFFF, "drivetrain lets go: every button");
        pads::keepCameraPad(false);
        CHECK(!pads::drivingMask(rb) && padNow() == 0, "a camera mode keeps the whole pad: the drivetrain keeps nothing of its own");
        pads::guardPad(0x8200, 0x8000, 150);
        CHECK(padNow() == 0, "and the combo guard hands no button on meanwhile");
        pads::guardPad(0, 0, 0);
        Sleep(450);
        pads::g_camKeepAt = 0;  // as tick() does once no camera mode asks
        for (pads::StubData* d : pads::g_stubs) d->keep = ~pads::kGiNav;
        CHECK(padNow() == 0xFFFF, "camera mode over: every button");
    }
    // A second Kerosene (hot reload) finds the stub and shares it instead of stacking another.
    void* before = g_readingVtbl[22];
    pads::g_stubs.clear();
    CHECK(pads::hookReadingTable((void**)g_readingVtbl) && g_readingVtbl[22] == before && pads::g_stubs.size() == 1,
          "a second copy takes over the stub already there (no second layer)");
    pads::keepFromGame();
    CHECK(padNow() == (0xFFFFu & ~0x3CCu), "and blocks through it");
    pads::shutdown();
    CHECK(padNow() == 0xFFFF, "shutdown: every button at once, the stub passing through");

    // ---- W and S in the driver's seat ------------------------------------------------------------------------------
    printf("-- keyboard driving\n");
    {
        const ULONGLONG t = GetTickCount64();
        g_layerButtons = 0;
        g_layerLY = 1.0f;  // the layer made W the stick (its seat check failed)
        g_inDriverSeat = false;
        pads::driveStep(true, false, t);
        padNow();
        CHECK(padFloat(2) == 0.0f, "on foot: W left alone (the layer's stick)");
        g_inDriverSeat = true;
        pads::driveStep(true, false, t + 300);
        padNow();
        CHECK(padFloat(2) == 1.0f && padFloat(1) == 0.0f, "driver's seat, the layer leaving W out: full throttle added, no brake");
        pads::driveStep(true, true, t + 420);
        padNow();
        CHECK(padFloat(1) == 1.0f && padFloat(2) == 1.0f, "W and S: throttle and brake");
        pads::driveStep(false, false, t + 450);
        padNow();
        CHECK(padFloat(1) == 0.0f && padFloat(2) == 0.0f, "keys let go: the triggers are the layer's again at once");
        g_layerRT = 1.0f;  // a layer that gets it right
        pads::driveStep(true, false, t + 600);
        padNow();
        CHECK(!pads::g_driveNeedRT && padFloat(2) == 1.0f, "a layer that makes W the throttle itself: nothing added");
        g_layerRT = 0.6f;  // the pad's own trigger, half pressed, with W held on a layer that has W right
        padNow();
        CHECK(padFloat(2) > 0.59f && padFloat(2) < 0.61f, "and its own value kept (never raised or replaced)");
        pads::driveStep(false, false, t + 700);
        g_layerRT = 0.3f;
        pads::driveStep(true, false, t + 800);
        padNow();
        CHECK(padFloat(2) == 1.0f, "a trigger below half with W held: raised to full");
        pads::shutdown();
        padNow();
        CHECK(padFloat(2) > 0.29f && padFloat(2) < 0.31f, "shutdown: the layer's own trigger at once");
        pads::driveStop();
        g_layerRT = 0, g_layerLY = 0, g_inDriverSeat = false;
        g_layerButtons = 0xFFFF;
    }

    // ---- the keyboard ----------------------------------------------------------------------------------------------
    printf("-- keyboard\n");
    typedef uint32_t(WINAPI* GiCountFn)(void*);
    typedef uint32_t(WINAPI* GiStateFn)(void*, uint32_t, GiKey*);
    auto kCount = [] { return reinterpret_cast<GiCountFn>(g_kbVtbl[14])(g_kbReading); };
    auto kState = [](GiKey* out, uint32_t n) { return reinterpret_cast<GiStateFn>(g_kbVtbl[15])(g_kbReading, n, out); };
    GiKey keys[8];
    CHECK(kCount() == 3 && kState(keys, 8) == 3, "menu closed: the game reads W, Up and Enter");
    pads::g_xiNextScan = 0;
    pads::scanTick();  // no layer module with keyboard imports yet; the GameInput keyboard filter is in
    CHECK(pads::keyFilterOn(), "the keyboard filter is in (GameInput)");
    g_vhBlock = 0;
    pads::block(pads::kBlockMenuKeys | VH_BLOCK_PAD_NAV);
    CHECK(g_vhBlock == VH_BLOCK_PAD_NAV, "menu open: ViceHook asked for the pad only, not the whole keyboard");
    pads::tick();  // publishes the frame's request
    CHECK(kCount() == 1 && kState(keys, 8) == 1 && keys[0].vk == 'W', "menu open: the game still reads W, not Up or Enter");
    CHECK(pads::g_kb->bits[VK_F5 >> 3] & (1 << (VK_F5 & 7)), "the menu key is kept too");
    g_vhBlock = 0;
    // 0.15.5 (#574): this program is its own game, as a native build: the menu's presses are kept from its window too.
    CHECK(pads::keepsPresses(), "a native build: the menu's presses are kept from the window");
    CHECK(pads::pressWanted(VK_UP) && pads::pressWanted(VK_RETURN) && !pads::pressWanted('W') && !pads::pressWanted(0) && !pads::pressWanted(256),
          "the arrows and Enter are, W isn't");
    pads::block(pads::kBlockMenuKeys | VH_BLOCK_KEYBOARD);
    pads::tick();
    CHECK(pads::pressWanted('W') && pads::pressWanted(VK_UP), "every key while a hotkey is being set");
    pads::block(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
    pads::tick();
    CHECK(!pads::pressWanted('W') && !pads::pressWanted(VK_UP), "none for Noclip or Freecam alone: the layer's own panel hears them");
    pads::g_pressesEnabled = false;
    CHECK(!pads::keepsPresses(), "menu_key_messages=0: not");
    pads::g_pressesEnabled = true;
    CHECK(g_vhBlock == (VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV) && kCount() == 0 && kState(keys, 8) == 0, "typing: every key kept, ViceHook's block too");
    pads::block(pads::kBlockMenuKeys);
    pads::tick();
    CHECK(kCount() == 1, "back in the menu: only its keys again");
    Sleep(450);
    pads::tick();
    CHECK(kCount() == 3 && kState(keys, 8) == 3, "0.4 s after the menu closed: every key again");

    // The HID reader thread: starts on the first read, ends by itself 3 s after the last.
    pads::g_stop = false;
    util::Pad p{}; int fam = -1;
    pads::readHid(&p, &fam);
    Sleep(200);
    CHECK(pads::g_running.load(), "a read starts the reader thread");
    Sleep(3600);
    CHECK(!pads::g_running.load(), "it ends by itself once Kerosene stops asking");
    pads::readHid(&p, &fam);
    Sleep(200);
    CHECK(pads::g_running.load(), "and starts again on the next read");
    pads::tick();

    // ---- Xbox-pad emulation ------------------------------------------------------------------------------------
    printf("-- Xbox-pad emulation\n");
    pads::g_stop = true;  // the reader thread isn't wanted for this part: the pad's state is set by hand
    Sleep(300);
    wchar_t dll[MAX_PATH];
    GetModuleFileNameW(nullptr, dll, MAX_PATH);
    wcscpy(wcsrchr(dll, L'\\') + 1, L"fake_layer.dll");
    HMODULE layer = LoadLibraryW(dll);
    CHECK(layer != nullptr, "fake_layer.dll (imports XInput like VIctory) loaded");
    if (layer) {
        typedef DWORD(*GetFn)(DWORD, XINPUT_STATE*);
        typedef DWORD(*CapsFn)(DWORD, XINPUT_CAPABILITIES*);
        typedef DWORD(*SetFn)(DWORD);
        auto lGet = reinterpret_cast<GetFn>(reinterpret_cast<void*>(GetProcAddress(layer, "fakeGetState")));
        auto lCaps = reinterpret_cast<CapsFn>(reinterpret_cast<void*>(GetProcAddress(layer, "fakeGetCaps")));
        auto lSet = reinterpret_cast<SetFn>(reinterpret_cast<void*>(GetProcAddress(layer, "fakeSetState")));
        // Its keyboard imports (GetAsyncKeyState, GetKeyboardState, GetRawInputData) get the key stubs.
        pads::g_xiNextScan = 0;
        pads::g_xiScans = 0;
        pads::scanTick();
        CHECK(pads::g_keyImports >= 3, "the layer's keyboard imports have key stubs (GetAsyncKeyState, GetKeyboardState, GetRawInputData)");
        typedef SHORT(*KeyFn)(int);
        typedef BOOL(*KbFn)(BYTE*);
        auto lKey = reinterpret_cast<KeyFn>(reinterpret_cast<void*>(GetProcAddress(layer, "fakeKey")));
        auto lKb = reinterpret_cast<KbFn>(reinterpret_cast<void*>(GetProcAddress(layer, "fakeKeyboard")));
        BYTE kb1[256], kb2[256];
        // Compared on the held bit only, a few times: GetAsyncKeyState's low bit ("pressed since the last call") is
        // used up by whichever call comes first, and a key you press while the test runs changes between two calls.
        bool same = false;
        for (int i = 0; i < 5 && !same; ++i) {
            same = (lKey('W') & 0x8000) == (GetAsyncKeyState('W') & 0x8000) && (lKey(VK_SHIFT) & 0x8000) == (GetAsyncKeyState(VK_SHIFT) & 0x8000);
            if (!same) Sleep(50);
        }
        CHECK(same && lKb(kb1) && GetKeyboardState(kb2), "they pass through while nothing is kept");

        printf("-- another mod hooks the same imports (#564)\n");
        void* const userKey = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState"));
        void** const keySlot = importWhere(layer, [&](void* f) { auto* k = pads::keyStubAt(f); return k && k->orig == userKey; });
        void** const padSlot = importWhere(layer, [&](void* f) { auto* x = pads::xiStubAt(f); return x && x->kind == 0; });
        CHECK(keySlot && padSlot, "Kerosene's stubs are in the fake layer's key and pad imports");
        if (keySlot && padSlot) {
            void *const ourKey = *keySlot, *const ourPad = *padSlot;
            XINPUT_STATE st{};
            const auto calls = [&] { g_otherLoop = false; lKey('W'); lGet(3, &st); return !g_otherLoop; };
            otherModLooks(keySlot, padSlot);
            pads::writeSlot(keySlot, reinterpret_cast<void*>(&otherKey));
            pads::writeSlot(padSlot, reinterpret_cast<void*>(&otherPad));
            CHECK(calls(), "the other mod over Kerosene's: both are called, no loop");
            for (int i = 0; i < 3; ++i) lookAgain(), otherModLooks(keySlot, padSlot);
            CHECK(calls(), "both look again, three times: still no loop");
            CHECK(*keySlot == reinterpret_cast<void*>(&otherKey) && *padSlot == reinterpret_cast<void*>(&otherPad), "the other mod's hooks are left where they are");
            pads::block(VH_BLOCK_KEYBOARD);
            pads::tick();
            CHECK(lKey(VK_NUMLOCK) == 0 && pads::keyFilterOn(), "and Kerosene's still keeps keys from the layer under it");
            Sleep(450);
            pads::tick();
            // A hot reload: the next copy knows which imports the one before hooked.
            pads::KeyBlock* const kb = pads::g_kb;
            pads::EmuState* const emu = pads::g_emu;
            pads::g_kb = nullptr, pads::g_emu = nullptr, pads::g_book = nullptr, pads::g_keyImports = 0, pads::g_xiPatched = 0;
            lookAgain(), otherModLooks(keySlot, padSlot);
            CHECK(calls() && *keySlot == reinterpret_cast<void*>(&otherKey), "after a hot reload: no loop either");
            CHECK(pads::g_kb == kb && pads::g_emu == emu && pads::keyFilterOn(), "and the new copy works the same filter");
            // The import put back to Windows' own function (the other mod unloaded): hooked again.
            pads::writeSlot(keySlot, userKey);
            lookAgain();
            CHECK(pads::keyStubAt(*keySlot) && calls(), "an import put back to Windows' function gets its stub again");
            pads::writeSlot(keySlot, ourKey);
            pads::writeSlot(padSlot, ourPad);
        }
        pads::block(VH_BLOCK_KEYBOARD);
        pads::tick();
        CHECK(lKey(VK_NUMLOCK) == 0 && lKb(kb1) && !(kb1['W'] & 0x80), "typing: the layer reads no key (toggle bits aside)");
        Sleep(450);
        pads::tick();
        XINPUT_STATE xs{};
        const bool realPad = lGet(0, &xs) == ERROR_SUCCESS;  // a real Xbox pad (or DS4Windows / Steam) in slot 1
        if (realPad) printf("   (an XInput pad is connected in slot 1: the checks that need it empty are skipped)\n");
        pads::g_lastKeep = 0;
        pads::g_assumeInFront = true;  // the console running the test may not be in front

        // What the layer reads itself, from its program (0.11.0). This test program has pads.cpp's table of readers in
        // it, so as a layer it would "read" PlayStation pads: each case sets what was found by hand.
        printf("-- what the layer reads itself\n");
        CHECK(pads::programHas("PlayStation pad connected"), "the program's text is read: a reader's log line is found");
        char absent[] = "rekram tnesba enesoreK";  // reversed, so the text itself is in no section of the program
        std::reverse(absent, absent + std::strlen(absent));
        CHECK(!pads::programHas(absent), "and a text that isn't there isn't found");
        pads::g_darnerSettingsRead = true;  // never the tester's own darner settings: each case sets the text by hand
        auto look = [](int readers) {
            pads::g_readersFound = readers;
            pads::g_lookNext = 0;
            pads::layerLook(GetTickCount64());
        };
        look(1 << 0);  // larp's PlayStation reader: LarpCity, larp-amd, MiniXS, Vodka, larp-dilih, darner
        CHECK(pads::g_layerOwn == pads::kSonyBits && !pads::emulable(pads::kDualSense) && !pads::emulable(pads::kDs4) &&
                  pads::emulable(pads::kSwitchPro),
              "larp's PlayStation reader in the layer: DualShock 4 and DualSense never emulated, a Switch Pro pad may be");
        SetEnvironmentVariableA("LARP_DUALSENSE", " Off ");
        look(1 << 0);
        CHECK(pads::g_layerOwn == 0 && pads::emulable(pads::kDualSense), "LARP_DUALSENSE=off: the layer's reader is off, so they may be");
        SetEnvironmentVariableA("LARP_DUALSENSE", nullptr);
        pads::g_darnerSettings = "DARNER_MODS=1\r\nDARNER_DUALSENSE = 0\r\n";
        look(1 << 0);
        CHECK(pads::g_layerOwn == 0, "darner with DARNER_DUALSENSE=0 in darner-settings.txt: the same");
        SetEnvironmentVariableA("DARNER_DUALSENSE", "1");
        look(1 << 0);
        CHECK(pads::g_layerOwn == pads::kSonyBits, "the environment comes before the settings file (DARNER_DUALSENSE=1: on)");
        SetEnvironmentVariableA("DARNER_DUALSENSE", nullptr);
        pads::g_darnerSettings.clear();
        look((1 << 0) | (1 << 2));  // darner: larp's PlayStation reader and its generic one
        CHECK(pads::g_layerOwn == pads::kPadBits && !pads::emulable(pads::kSwitchPro),
              "darner's generic reader too: Switch Pro pads never emulated either");
        pads::g_darnerSettings = "DARNER_GENERIC_PADS=0\n";
        look((1 << 0) | (1 << 2));
        CHECK(pads::g_layerOwn == pads::kSonyBits && pads::emulable(pads::kSwitchPro), "DARNER_GENERIC_PADS=0: a Switch Pro pad may be");
        pads::g_darnerSettings.clear();
        look(1 << 1);  // foxhound's reader
        CHECK(pads::g_layerOwn == pads::kSonyBits, "foxhound's own reader: DualShock 4 and DualSense never emulated");
        SetEnvironmentVariableA("VICTORY_HID_PADS", "0");
        look(1 << 1);
        CHECK(pads::g_layerOwn == 0, "foxhound with VICTORY_HID_PADS=0: they may be");
        SetEnvironmentVariableA("VICTORY_HID_PADS", nullptr);
        {
            // SDL3.dll in the process (a copy of fake_layer.dll by that name stands in for it): SDL reads every kind.
            wchar_t sdl[MAX_PATH];
            wcscpy(sdl, dll);
            wcscpy(wcsrchr(sdl, L'\\') + 1, L"SDL3.dll");
            HMODULE sdlMod = CopyFileW(dll, sdl, FALSE) ? LoadLibraryW(sdl) : nullptr;
            look(0);
            CHECK(sdlMod && pads::g_layerOwn == pads::kPadBits && !pads::emulable(pads::kSwitchPro),
                  "SDL3.dll in the layer: no kind emulated (SDL reads DualShock 4, DualSense and Switch Pro pads)");
            pads::g_emuForce = true;
            CHECK(pads::emulable(pads::kSwitchPro) && pads::emulable(pads::kDualSense), "pad_emulation=2: every kind may be");
            pads::g_emuForce = false;
            if (sdlMod) FreeLibrary(sdlMod);
            DeleteFileW(sdl);
        }
        look(0);
        CHECK(pads::g_layerOwn == 0 && pads::emulable(pads::kDualSense) && pads::emulable(pads::kSwitchPro),
              "a layer with none of them (VIctory, larp or GIMZZY's build without SDL3.dll): every kind may be");
        pads::g_lookNext = ~0ULL;  // the rest decides from what the game gets

        pads::g_hidKind = pads::kDualSense;
        // The layer reads the pad itself: GameInput shows the presses.
        pads::g_hidButtons = 0x1000;  // A held
        g_layerButtons = 0x4;         // GameInput's A
        for (int i = 0; i < 5; ++i) pads::emuTick();
        CHECK(pads::g_xiPatched >= 3, "the layer's XInputGetState, GetCapabilities and SetState imports have stubs");
        CHECK(pads::g_emuMode == pads::kEmuUndecided && !pads::emulable(pads::kDualSense),
              "a pad the layer reads itself (the game gets its presses): that kind is the layer's, no emulation");
        CHECK(lGet(0, &xs) == (realPad ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED), "and the layer's XInput passes through");
        // The layer doesn't: GameInput shows nothing. One long press isn't enough (a layer holding its input back, as
        // LarpCity does while it prewarms its pipelines, looks the same): three presses over two seconds.
        pads::g_layerSeen = 0;
        pads::emuResetCounts();
        g_layerButtons = 0;
        pads::g_xinputPad = realPad;
        for (int i = 0; i < 60; ++i) pads::emuTick();
        CHECK(pads::g_emuMode != pads::kEmuOn, "one long press: not emulated yet");
        for (int i = 0; i < 90 && pads::g_emuMode != pads::kEmuOn; ++i) {
            pads::g_hidButtons = (i % 8 < 6) ? 0x1000 : 0;
            pads::emuTick();
            Sleep(35);
        }
        pads::g_hidButtons = 0x1000;
        if (!realPad) {
            CHECK(pads::g_emuMode == pads::kEmuOn && pads::g_emu && pads::g_emu->slot == 0,
                  "a pad the layer doesn't read: shown to it as an Xbox pad in slot 1");
            // The reader thread's write, by hand: A and d-pad up held, left stick pushed.
            pads::g_latest.clear();
            pads::State st;
            st.buttons = 0x1000 | 0x0001;
            st.lx = 12345;
            pads::g_latest.push_back(pads::Latest{1, pads::kDualSense, st, GetTickCount64()});
            pads::emuWrite(GetTickCount64());
            XINPUT_STATE got{};
            CHECK(lGet(0, &got) == ERROR_SUCCESS && got.Gamepad.wButtons == (0x1000 | 0x0001) && got.Gamepad.sThumbLX == 12345,
                  "the layer's XInputGetState(slot 1) gets the pad: buttons and stick");
            const DWORD packet = got.dwPacketNumber;
            pads::emuWrite(GetTickCount64());
            CHECK(lGet(0, &got) == ERROR_SUCCESS && got.dwPacketNumber == packet, "no change, same packet number");
            pads::g_latest[0].state.buttons = 0x2000;
            pads::emuWrite(GetTickCount64());
            CHECK(lGet(0, &got) == ERROR_SUCCESS && got.dwPacketNumber != packet && got.Gamepad.wButtons == 0x2000,
                  "a change, a new packet number");
            CHECK(lGet(1, &got) == ERROR_DEVICE_NOT_CONNECTED, "slots 2-4 stay empty");
            XINPUT_CAPABILITIES caps{};
            CHECK(lCaps(0, &caps) == ERROR_SUCCESS && caps.Type == XINPUT_DEVTYPE_GAMEPAD && caps.SubType == XINPUT_DEVSUBTYPE_GAMEPAD,
                  "XInputGetCapabilities: an Xbox gamepad");
            CHECK(lSet(0) == ERROR_SUCCESS && lSet(1) == ERROR_DEVICE_NOT_CONNECTED, "XInputSetState (rumble) accepted for slot 1");
            pads::g_latest[0].state.buttons = 0x2000 | 0x0002 | 0x4000;
            pads::emuWrite(GetTickCount64());
            pads::keepFromGame();
            CHECK(lGet(0, &got) == ERROR_SUCCESS && got.Gamepad.wButtons == 0x4000, "menu open: d-pad, A and B left out, X kept");
            Sleep(450);
            CHECK(lGet(0, &got) == ERROR_SUCCESS && got.Gamepad.wButtons == (0x2000 | 0x0002 | 0x4000), "menu closed: every button");
            // A layer that reads the pad itself too (larp-dilih reads PlayStation pads beside an XInput pad): with the
            // menu open the emulated pad holds A back, so an A that still reaches the game came from the layer's own
            // reading. Two such presses: emulation off, and that kind is the layer's for the run.
            g_layerButtons = 0x4;
            for (int press = 0; press < 2; ++press) {
                pads::keepFromGame();
                pads::g_hidButtons = 0;
                pads::emuTick();
                pads::keepFromGame();
                pads::g_hidButtons = 0x1000;
                pads::emuTick();
                Sleep(320);
            }
            CHECK(pads::g_emuMode == pads::kEmuUndecided && pads::g_emu->slot == 0xFFFFFFFFu && !pads::emulable(pads::kDualSense),
                  "the layer hands the game an A the emulated pad held back (menu open): emulation off, the kind is the layer's");
            pads::g_layerSeen = 0;
            g_layerButtons = 0;
            Sleep(450);
            // A pad the layer reads itself beside one it doesn't: no Xbox pad (larp's forks and foxhound would drop their
            // own reading of the first for it).
            pads::emuStart("test");
            pads::g_latest.push_back(pads::Latest{2, pads::kSwitchPro, st, GetTickCount64()});
            pads::g_layerOwn = pads::kSonyBits;
            pads::emuWrite(GetTickCount64());
            CHECK(lGet(0, &got) == ERROR_DEVICE_NOT_CONNECTED,
                  "a Switch Pro pad beside a DualSense the layer reads itself: no Xbox pad while both are connected");
            pads::g_latest.erase(pads::g_latest.begin());
            pads::emuWrite(GetTickCount64());
            CHECK(lGet(0, &got) == ERROR_SUCCESS, "the Switch Pro pad alone: shown as an Xbox pad");
            pads::g_layerOwn = 0;
            // A real XInput pad turns up: the emulation stops at once.
            pads::g_xinputPad = true;
            pads::emuTick();
            pads::emuWrite(GetTickCount64());
            CHECK(pads::g_emuMode == pads::kEmuUndecided && pads::g_emu->slot == 0xFFFFFFFFu && lGet(0, &got) == ERROR_DEVICE_NOT_CONNECTED,
                  "an XInput pad connected: emulation off, slot 1 empty again");
            // Kerosene goes (no reader): the pad lapses by itself.
            pads::g_xinputPad = false;
            pads::emuStart("test");
            pads::emuWrite(GetTickCount64());
            CHECK(lGet(0, &got) == ERROR_SUCCESS, "on again");
            pads::g_emuOn = false;  // as when the reader is gone: nothing renews it
            Sleep(1100);
            CHECK(lGet(0, &got) == ERROR_DEVICE_NOT_CONNECTED, "a second after the reader stops: disconnected");
            // A second copy (hot reload) finds the stubs and the pad block, and shares them.
            pads::EmuState* before = pads::g_emu;
            pads::g_emu = nullptr;
            pads::g_xiPatched = 0;
            pads::g_xiNextScan = 0;
            pads::g_xiScans = 0;
            pads::g_emuMode = pads::kEmuUndecided;
            before->slot = 0;
            pads::scanTick();
            CHECK(pads::g_emu == before && pads::g_emuMode == pads::kEmuOn, "a second copy shares the stubs and carries the pad on");
        } else {
            CHECK(pads::g_emuMode != pads::kEmuOn, "with an XInput pad connected nothing is emulated");
        }
    }
    darnerTests();  // last: the filter stays in this program's imports
    printf("%d failed\n", fails);
    return fails;
}
