// What a search takes for the same text (src/search_text.h, #542, #610): the four Turkish forms of I, accented and Cyrillic capitals,
// and that every search box folds both what's typed and the names it looks through.
// MSVC: cl /nologo /std:c++17 /EHsc /utf-8 /W3 /WX tests\search_text_test.cpp src\utf8.cpp /Fe:build\search_text_test.exe
// g++:  g++ -std=c++17 -Itests/sim/shim tests/search_text_test.cpp -o build/search_text_test   (no Windows: A to Z and the I's only)
#include "../src/search_text.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

static std::string readFile(const char* file) {
    for (const char* up : {"", "../", "../../"}) {
        std::ifstream f(std::string(up) + file, std::ios::binary);
        if (f) return std::string(std::istreambuf_iterator<char>(f), {});
    }
    return "";
}
static std::string bodyOf(const std::string& text, const std::string& head) {  // of a function that starts in column 0
    const size_t at = text.find("\n" + head), end = text.find("\n}", at);
    return at == std::string::npos ? "" : text.substr(at, end - at);
}
static int count(const std::string& text, const std::string& part) {
    int n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++n;
    return n;
}
static bool finds(const std::string& name, const std::string& typed) {  // as the boxes do: every word typed is in the name
    const std::string n = searchtext::fold(name);
    for (const std::string& w : searchtext::terms(searchtext::fold(typed)))
        if (n.find(w) == std::string::npos) return false;
    return true;
}
#ifdef _WIN32
static std::string capitals(const std::string& s, const wchar_t* locale) {  // as a keyboard of that language writes them
    const std::wstring w = util::toWide(s);
    std::wstring up(w.size(), L'\0');
    LCMapStringEx(locale, LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, w.data(), int(w.size()), &up[0], int(up.size()), nullptr, nullptr, 0);
    return util::toUtf8(up);
}
#endif

int main() {
    using namespace searchtext;
    CHECK(fold("").empty(), "nothing stays nothing");
    CHECK(fold("Search ALL") == "search all", "A to Z");
    CHECK(fold(u8"IıİiI\u0307") == "iiiii", "every I is an i, a pasted combining dot too");
    CHECK(fold(u8"İNFERNUS") == "infernus" && fold(u8"rıot") == "riot", "an English name typed on a Turkish keyboard");
    CHECK(finds(u8"Korumaları İyileştir", u8"iyileştir"), "a word inside a name");
    CHECK(finds(u8"İç Mekânda Depar", u8"iç") && finds(u8"İsyan Modu", "isyan") && finds(u8"İkincil Mavi", "ikincil"), "a name that starts with a dotted capital I");
    CHECK(finds(u8"İngiliz Anahtarı", "ingiliz") && finds(u8"İngiliz Anahtarı", "ANAHTARI") && finds(u8"İngiliz Anahtarı", u8"anahtarı ingiliz"), "Ingiliz Anahtari");
    CHECK(finds(u8"İtfaiye Aracı", "itfaiye araci") && finds(u8"İtfaiye Aracı", u8"İTFAİYE ARACI"), "Itfaiye Araci");
    CHECK(!finds(u8"İtfaiye Aracı", "ingiliz"), "and not what isn't in it");
    CHECK(fold(u8"露西娅（Lucia）") == u8"露西娅（lucia）", "Chinese stays, the letters in it don't matter");
    CHECK(fold(u8"霰弹枪 警用巡逻车") == u8"霰弹枪 警用巡逻车" && fold(u8"소방차 산탄총") == u8"소방차 산탄총", "Chinese and Korean unchanged");
    CHECK(fold(u8"Cafe\u0301") == u8"cafe\u0301", "a combining accent on another letter is kept");
    CHECK(terms("").empty() && terms("  \t ").empty(), "no words");
    const auto words = terms(fold(u8" \tİkincil   MAVİ\t"));
    CHECK(words.size() == 2 && words[0] == "ikincil" && words[1] == "mavi", "words between spaces and tabs");
    // cut off in the middle of a letter
    for (const char* cut : {"\xC4", "a\xC4", "\xCC", "i\xCC", "\xE9t", "i\xCC\x87\xCC\x87", "\xF0\x9F", "\xC4\xC4\xB0"}) {
        const std::string once = fold(cut);
        CHECK(!once.empty() && fold(once) == once, "text cut off inside a letter");
    }

#ifdef _WIN32
    CHECK(fold(u8"ışık") == fold(u8"IŞIK"), "isik");
    CHECK(fold(u8"ÉCOLE БРИАН ŞÜKRÜ") == u8"école бриан şükrü", "capitals of three languages");
    CHECK(finds(u8"Überfallkommando Ärmellos Öl", u8"ÜBERFALLKOMMANDO ärmellos ÖL"), "German");
    CHECK(finds(u8"Écharpe À Rayures Œillet Ça", u8"écharpe à œillet ça") && finds(u8"écharpe à rayures", u8"ÉCHARPE À"), "French");
    CHECK(finds(u8"Łódź Śnieg Żółty Ćma", u8"ŁÓDŹ śnieg ŻÓŁTY ćma"), "Polish");
    CHECK(finds(u8"Пожарная Машина Ёлка", u8"пожарная МАШИНА ёлка"), "Russian");

    int moving = 0;
    for (unsigned u = 0x80; u <= 0xFFFF; ++u) {
        if (u >= 0xD800 && u <= 0xDFFF) continue;
        const std::string once = fold(util::toUtf8(std::wstring(1, wchar_t(u))));
        if (fold(once) != once) ++moving, std::printf("U+%04X isn't stable\n", u);
    }
    CHECK(moving == 0, "folding twice is folding once, U+0080 to U+FFFF");
#endif

    // every text of a language is found by its own fold, and in capitals as its keyboard writes them
    struct { const char* file; const wchar_t* locale; } langs[] = {{"data/locales/tr-TR.ini", L"tr-TR"}, {"data/locales/de-DE.ini", L"de-DE"},
                                                                    {"data/locales/fr-FR.ini", L"fr-FR"}, {"data/locales/pl-PL.ini", L"pl-PL"},
                                                                    {"data/locales/ru-RU.ini", L"ru-RU"}};
    for (const auto& l : langs) {
        const std::string text = readFile(l.file);
        int values = 0, lost = 0, lostCapitals = 0;
        for (size_t at = 0; at < text.size();) {
            const size_t end = (std::min)(text.find('\n', at), text.size());
            std::string line = text.substr(at, end - at);
            at = end + 1;
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            const size_t eq = line.find('=');
            if (line.empty() || line[0] == '#' || eq == std::string::npos || eq + 1 == line.size()) continue;
            const std::string value = line.substr(eq + 1), f = fold(value);
            ++values;
            lost += fold(f) != f || !finds(value, f) || !finds(f, value);
#ifdef _WIN32
            const std::string up = capitals(value, l.locale);
            if (!finds(value, up) && ++lostCapitals <= 5) std::printf("%s: not found in capitals: %s\n", l.file, value.c_str());
#endif
        }
        std::printf("%s: %d texts, %d not found by their own fold, %d not in capitals\n", l.file, values, lost, lostCapitals);
        CHECK(values > 10000 && lost == 0 && lostCapitals == 0, l.file);
    }

    // the search boxes: what's typed and the names are both folded (one of the two alone finds less than before)
    const struct { const char* file; const char* head; int folds; } boxes[] = {
        {"src/search.cpp", "void buildIndex() {", 4},
        {"src/search.cpp", "void buildPage(ui::Menu& m) {", 1},
        {"src/vehicles.cpp", "void addModelItems(", 4},
        {"src/peds.cpp", "void addModelItems(", 4},
        {"src/animations.cpp", "bool matches(", 1},
        {"src/animations.cpp", "void addItems(", 1},
        {"src/animations.cpp", "int testSearchCount(", 1},
        {"src/items.cpp", "bool matches(", 4},
        {"src/items.cpp", "std::vector<std::string> wordsOf(", 1},
        {"src/weapons.cpp", "int buildMenu() {", 5},
        {"src/weapons.cpp", "std::vector<std::pair<uint32_t, std::string>> findWeapons(", 3},
        {"src/weaponmods.cpp", "int buildMenu() {", 2},
        {"src/vehshop.cpp", "void buildEveryPart(", 2},
        {"src/vehshop.cpp", "std::vector<std::pair<uint32_t, std::string>> findParts(", 2},
        {"src/wardrobe.cpp", "const std::string& xname(", 1},
        {"src/wardrobe.cpp", "void themeRows(", 2},
        {"src/wardrobe.cpp", "void buildLiveMenus() {", 3},
        {"src/wardrobe.cpp", "int buildMenu() {", 3},
        {"src/wardrobe.cpp", "std::vector<std::pair<uint32_t, std::string>> findItems(", 3},
        {"src/hashspawn.cpp", "std::vector<Result> search(", 3},
        {"src/workshop.cpp", "std::vector<const Item*> listed(", 3},
        {"src/locations.cpp", "void rebuildList(", 1},
        {"src/locations.cpp", "void load() {", 1},
        {"src/locations.cpp", "std::vector<Place> find(", 1},
        {"src/locations.cpp", "int buildMenu() {", 1},
    };
    for (const auto& b : boxes) {
        const std::string text = readFile(b.file), body = bodyOf(text, b.head), what = std::string(b.file) + ": " + b.head;
        CHECK(count(body, "searchtext::fold(") == b.folds, (what + " folds what's typed and the names").c_str());
        bool mixed = false;
        for (size_t at = body.find("util::lower("); at != std::string::npos; at = body.find("util::lower(", at + 1)) {
            const std::string rest = body.substr(at, body.find('\n', at) - at);
            for (const char* old : {"util::lower(filter)", "util::lower(m.filter)", "util::lower(g_search)", "util::lower(q)", "util::lower(util::trim("})
                mixed = mixed || rest.rfind(old, 0) == 0;
            mixed = mixed || rest.find(").find(") != std::string::npos;
        }
        CHECK(!mixed, (what + " still searches with util::lower").c_str());
    }

    std::printf("search_text_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
