// Kerosene - the newer ViceHook calls, looked up once at the start (0.15.0): what vhx.h promises. The calls, their
// features and the ViceHook each came with are in vhx_calls.inc.
#include "kerosene.h"
#include "vhx.h"

#include <iterator>

namespace vhx {
namespace {
// vhx_calls.inc as a list: a feature's line, then its calls' lines, up to the next feature.
struct Line {
    const char* text;  // the feature's English name, or the call's
    uint32_t since;    // a call: the first ViceHook with it, 0xMMmmpp
    bool call;
};
constexpr Line kLines[] = {
#define VHX_FEATURE(id, name) {name, 0, false},
#define VHX_CALL(name, a, b, c) {#name, (a) << 16 | (b) << 8 | (c), true},
#include "vhx_calls.inc"
#undef VHX_FEATURE
#undef VHX_CALL
};
constexpr int kLineCount = int(std::size(kLines));
constexpr int kFeatures = int(Feature::Count);

enum class Answer : uint8_t {
    Missing,  // not in this ViceHook.dll
    Unsure,
    Works,
    Cannot,   // there, but getHookFeature says 0
};

// util::log cuts at 1,023 bytes.
constexpr size_t kLogMost = 1000;

Calls g_calls;
Answer g_answer[kLineCount] = {};  // by line; a feature's own line isn't used
State g_state[kFeatures] = {};
bool g_sure[kFeatures] = {};
decltype(&::getHookFeature) g_ask = nullptr;  // since ViceHook 0.12.0
bool g_dll = false;  // ViceHook.dll was found
bool g_vise = false;
uint32_t g_version = 0;

template <class F>
F lookUp(HMODULE vh, const char* name) {
    return vh ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(vh, name))) : nullptr;
}

// Nobody can say for a call that's there when ViceHook has no getHookFeature, nor for a sound call: asking about one makes
// ViceHook start Windows' sound (about 50 ms, and for good), and its no would be about the PC, not the game. And ViceHook's yes
// for the game lists, their pictures and texture swaps leaves out that they need vicerpf on the PC, and it says yes to
// the pop-ups (alert) without a look. A marker's colour changed
// nothing before 0.17.0 (main.h). All count as working.
Answer ask(const char* name) {
    if (!g_ask || !strncmp(name, "audio", 5)) return Answer::Unsure;
    if (g_ask(name) <= 0) return Answer::Cannot;
    if (!strcmp(name, "mapMarkerColour") && g_version < 0x001100) return Answer::Unsure;
    for (const char* need : {"catalog", "thumb", "texture", "alert"})
        if (!strncmp(name, need, strlen(need))) return Answer::Unsure;
    return Answer::Works;
}

// Every feature's state from its calls' answers.
void sumUp() {
    for (int i = 0, f = -1; i < kLineCount;) {
        ++f, ++i;  // the feature's own line
        bool missing = false, cannot = false, unsure = false;
        for (; i < kLineCount && kLines[i].call; ++i) {
            missing |= g_answer[i] == Answer::Missing;
            cannot |= g_answer[i] == Answer::Cannot;
            unsure |= g_answer[i] == Answer::Unsure;
        }
        g_sure[f] = !unsure;
        g_state[f] = missing ? State::OldViceHook : cannot ? State::NotThisGame : State::Ready;
    }
}

std::string version(uint32_t v) { return util::fmt("%u.%u.%u", v >> 16 & 0xFF, v >> 8 & 0xFF, v & 0xFF); }

// The calls with this answer: one feature's only, or all with f -1.
std::vector<const Line*> withAnswer(Answer a, int f = -1) {
    std::vector<const Line*> out;
    for (int i = 0, at = -1; i < kLineCount; ++i) {
        if (!kLines[i].call) ++at;
        else if (g_answer[i] == a && (f < 0 || f == at)) out.push_back(&kLines[i]);
    }
    return out;
}

// "a, b, c", or "a, b and 12 more" when that's all that fits in `room` bytes.
std::string names(const std::vector<const Line*>& calls, size_t room = std::string::npos) {
    constexpr size_t kMore = 16;  // " and 9999 more"
    std::string out;
    for (size_t i = 0; i < calls.size(); ++i) {
        const std::string next = (i ? ", " : "") + std::string(calls[i]->text);
        if (out.size() + next.size() + (i + 1 < calls.size() ? kMore : 0) > room)
            return out + " and " + std::to_string(calls.size() - i) + " more";  // not util::fmt, which would translate it
        out += next;
    }
    return out;
}

// "ViceHook 0.27.0, 80 of 103 calls found", and what makes that less sure.
std::string summary(size_t missing) {
    const size_t all = size_t(kLineCount - kFeatures);
    std::string s = util::fmt("ViceHook %s, %d of %d calls found", version(g_version).c_str(), int(all - missing), int(all));
    if (!g_dll) s += " (ViceHook.dll itself wasn't found)";
    else if (!g_ask) s += " (no getHookFeature, so any call it has counts as working)";
    return s;
}

void writeLog() {
    const std::vector<const Line*> missing = withAnswer(Answer::Missing), cannot = withAnswer(Answer::Cannot);
    std::string line = summary(missing.size());
    if (missing.empty() && cannot.empty()) return util::log("vicehook: %s, every feature is ready", line.c_str());

    uint32_t get = 0;
    for (const Line* l : missing) get = std::max(get, l->since);
    const std::string missingHead = missing.empty() ? "" : get > g_version
        ? "; missing (get ViceHook " + version(get) + " or newer): " : "; missing, though this version should have them: ";
    const std::string cannotHead = cannot.empty() ? "" : "; can't work in this game version: ";
    const size_t room = kLogMost - line.size() - missingHead.size() - cannotHead.size();
    const std::string cannotNames = names(cannot, missing.empty() ? room : room / 2);
    line += missingHead + names(missing, room - cannotNames.size()) + cannotHead + cannotNames;
    util::log("vicehook: %s", line.c_str());
}
}  // namespace

void start() {
    const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    g_dll = vh != nullptr;
    g_version = getHookVersion();
    g_ask = lookUp<decltype(g_ask)>(vh, "getHookFeature");
    g_vise = lookUp<void (*)()>(vh, "vise_compat_vicehook_init") != nullptr;  // only VISE's has it. vise_core.dll can be there beside the real one
    int i = 0;
#define VHX_FEATURE(id, name) ++i;
#define VHX_CALL(name, a, b, c) \
    g_calls.name = lookUp<decltype(g_calls.name)>(vh, #name); \
    g_answer[i++] = g_calls.name ? ask(#name) : Answer::Missing;
#include "vhx_calls.inc"
#undef VHX_FEATURE
#undef VHX_CALL
    sumUp();
    writeLog();
}

const Calls& calls() { return g_calls; }
bool viseBridge() { return g_vise; }
State state(Feature f) { return g_state[int(f)]; }
bool sure(Feature f) { return g_sure[int(f)]; }

std::string why(Feature f) {
    switch (state(f)) {
        case State::OldViceHook:
            // New enough by its number and still without the call: "needs 0.29.0, you have 0.29.2" would help nobody.
            if (needs(f) <= g_version) return wine::scripts(i18n::tr("Your ViceHook.dll is missing a part this needs: "
                                                "close the game and run install.bat from the newest Aerosine zip."));
            return wine::scripts(util::fmt(i18n::tr("Needs ViceHook %s or newer. You have %s: "
                                                          "close the game and run install.bat from the newest Aerosine zip.").c_str(),
                                           version(needs(f)).c_str(), version(g_version).c_str()));
        case State::NotThisGame: return i18n::tr("ViceHook can't do this in this game version yet.");
        default: return {};
    }
}

const char* name(Feature f) {
    static constexpr const char* kNames[] = {
#define VHX_FEATURE(id, name) name,
#define VHX_CALL(name, a, b, c)
#include "vhx_calls.inc"
#undef VHX_FEATURE
#undef VHX_CALL
    };
    return kNames[int(f)];
}

uint32_t needs(Feature f) {
    uint32_t most = 0;
    for (int i = 0, at = -1; i < kLineCount; ++i) {
        if (!kLines[i].call) ++at;
        else if (at == int(f)) most = std::max(most, kLines[i].since);
    }
    return most;
}

int readyCount() { return int(std::count(std::begin(g_state), std::end(g_state), State::Ready)); }

std::string report() {
    std::string out = summary(withAnswer(Answer::Missing).size()) + util::fmt("; %d of %d features ready\n", readyCount(), kFeatures);
    for (int f = 0; f < kFeatures; ++f) {
        const State s = g_state[f];
        if (s == State::Ready) continue;
        out += std::string(name(Feature(f))) + ": ";
        if (s == State::OldViceHook) {
            const uint32_t need = needs(Feature(f));
            out += need > g_version ? "needs ViceHook " + version(need) : std::string("this ViceHook.dll should have it, but doesn't");
            out += "; missing " + names(withAnswer(Answer::Missing, f));
        } else {
            out += "can't work in this game version; ViceHook says no to " + names(withAnswer(Answer::Cannot, f));
        }
        out += "\n";
    }
    return out;
}
}  // namespace vhx
