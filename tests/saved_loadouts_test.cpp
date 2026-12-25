// Saved loadouts and their weapon setups (0.15.0, #413): util::fmt's text of any length (src/text_format.h), and the lines
// 0.13.0 to 0.14.5 cut at 1,023 bytes read back (src/saved_lines.h).
#include "../src/saved_lines.h"
#include "../src/text_format.h"

#include <cstdint>
#include <cstdio>

static int g_failed = 0;
static void check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failed;
}
static std::string fmt(const char* f, ...) {
    va_list ap;
    va_start(ap, f);
    std::string s = textfmt::vformat(f, ap);
    va_end(ap);
    return s;
}
// What 0.14.5 wrote: the same text, cut at 1,023 bytes.
static std::string old(const std::string& s) { return s.substr(0, 1023); }
static size_t count(const std::string& s, char c) {
    size_t n = 0;
    for (char x : s) n += x == c;
    return n;
}
static std::string kit(uint32_t gun, int slots) {  // wmods::encodeKit's text
    std::string s = fmt("%08X:%08X:", gun, 0x6B9F99FBu);
    for (int i = 0; i < slots; ++i) s += fmt("%s%08X=%08X", i ? "," : "", 0xA0000000u + unsigned(i), 0xB0000000u + unsigned(i));
    return s;
}
static std::string loadout(int slot, const char* name, const std::vector<int>& guns) {  // weapons.cpp saveSaved's line
    std::string w, k;
    for (size_t i = 0; i < guns.size(); ++i) {
        const uint32_t gun = 0xD0000000u + uint32_t(i);
        w += fmt("%s%08X", i ? "," : "", gun);
        k += (i ? ";" : "") + kit(gun, guns[i]);
    }
    return fmt("slot.%d=%s|%08X|%s|%s\n", slot, name, 0xD0000000u, w.c_str(), k.c_str());
}
static std::string noBreak(std::string s) {
    if (!s.empty() && s.back() == '\n') s.pop_back();
    return s;
}

int main() {
    // The text itself: short, around the old limit, and far past it.
    check(fmt("%s %d", "a", 5) == "a 5" && fmt("%s", "").empty(), "short text as before");
    bool all = true;
    for (size_t n : {size_t(1022), size_t(1023), size_t(1024), size_t(1025), size_t(9000)}) {
        const std::string s(n, 'x');
        all = all && fmt("%s", s.c_str()) == s && fmt("<%s>\n", s.c_str()) == "<" + s + ">\n";
    }
    check(all, "text of 1,022 to 9,000 bytes comes out whole");

    // The reported case: three guns with everything saved.
    const std::string big = loadout(1, "Loadout 1", {25, 21, 22}), two = loadout(2, "Loadout 2", {4});
    check(big.size() > 1300 && big.back() == '\n' && count(big, '=') == 1 + 68, "three guns: every part and the line break are written");
    int cut = 0;
    std::vector<std::string> l = savedlines::split(noBreak(big), &cut);
    check(l.size() == 1 && l[0] == noBreak(big) && cut == 0, "a long line of 0.15.0 is read as it is");

    // What 0.14.5 left on disk: the first cut, the second stuck to it.
    l = savedlines::split(old(big) + noBreak(two), &cut);
    check(l.size() == 2 && cut == 1, "a cut loadout and the one stuck to it are two again");
    check(l.size() == 2 && l[1] == noBreak(two), "the second one is whole");
    check(l.size() == 2 && savedlines::wholeEnd(l[0]) && big.compare(0, l[0].size(), l[0]) == 0 && count(l[0], '=') > 40,
          "the first keeps every part written whole, and nothing half written");
    cut = 0;
    l = savedlines::split(old(big) + old(loadout(2, "B", {26, 26, 26})) + noBreak(loadout(3, "C", {3})), &cut);
    check(l.size() == 3 && cut == 2 && l[2] == noBreak(loadout(3, "C", {3})), "two cut ones in a row");
    cut = 0;
    l = savedlines::split(old(big), &cut);
    check(l.size() == 1 && cut == 1 && savedlines::wholeEnd(l[0]), "the last loadout of the file, cut");

    // Wherever the cut fell (names of any length move it), no half number is ever read as a part.
    bool sound = true;
    for (int n = 1; n <= 40; ++n) {
        const std::string name(size_t(n), 'n'), a = loadout(1, name.c_str(), {25, 21, 22});
        l = savedlines::split(old(a) + noBreak(two));
        sound = sound && l.size() == 2 && l[1] == noBreak(two) && a.compare(0, l[0].size(), l[0]) == 0 &&
                (savedlines::wholeEnd(l[0]) || l[0].back() == '|');
    }
    check(sound, "every place the cut can fall");

    // Good lines aren't touched, a whole one of exactly 1,023 bytes among them.
    cut = 0;
    bool same = true;
    for (const std::string& s : {std::string("count=20"), std::string("# a comment"), std::string(), noBreak(two),
                                 std::string("slot.9=Fists|00000000||")})
        same = same && savedlines::split(s, &cut) == std::vector<std::string>{s};
    std::string exact = noBreak(loadout(1, "", {25, 21, 5}));
    if (exact.size() < 1023) exact.insert(7, std::string(1023 - exact.size(), 'n'));
    same = same && exact.size() == 1023 && savedlines::split(exact, &cut) == std::vector<std::string>{exact};
    check(same && cut == 0, "ordinary lines are left as they are");

    printf("%s\n", g_failed ? "saved loadouts: FAILED" : "saved loadouts: all passed");
    return g_failed ? 1 : 0;
}
