#include "../src/vpreview_store.h"

#include <cstdio>
#include <map>
#include <vector>

int main() {
    int failures = 0;
    auto check = [&](const char* name, const std::wstring& actual, const std::wstring& expected) {
        if (actual != expected) {
            std::printf("%s: got \"%ls\", expected \"%ls\"\n", name, actual.c_str(), expected.c_str());
            ++failures;
        }
    };
    // GTA VI 1.0.2.1 as it is on disk: the game's own store and a patch layer in two packs (#308)
    const std::wstring own = L"G:\\Game\\data\\ttdb\\ui\\ttdb_ui.ttpf";
    const std::map<std::wstring, long long> files = {
        {own, 845115648},
        {L"G:\\Game\\pack\\core_restofworld\\data\\ttdb\\ui\\ttdb_ui.ttpf", 4729600},
        {L"G:\\Game\\pack\\core_restofworld001\\data\\ttdb\\ui\\ttdb_ui.ttpf", 38656},
        {L"E:\\Empty\\data\\ttdb\\ui\\ttdb_ui.ttpf", 0},
    };
    auto sizeOf = [&](const std::wstring& p) -> long long {
        const auto it = files.find(p);
        return it == files.end() ? -1 : it->second;
    };
    auto under = [&](const wchar_t* dir) { return vpreview::largestStoreUnder(dir, sizeOf); };

    check("the game's folder", under(L"G:\\Game"), own);
    check("a pack's folder", under(L"G:\\Game\\pack\\core_restofworld"), own);
    check("the other pack's folder", under(L"G:\\Game\\pack\\core_restofworld001"), own);
    check("a folder inside the game's", under(L"G:\\Game\\data\\ttdb\\ui"), own);
    check("a trailing separator and quote", under(L"G:\\Game\\pack\\core_restofworld\\\""), own);
    check("more than 4 folders above", under(L"G:\\Game\\a\\b\\c\\d\\e"), L"");
    check("no store", under(L"C:\\Other\\Folder"), L"");
    check("an empty store is still a store", under(L"E:\\Empty"), L"E:\\Empty\\data\\ttdb\\ui\\ttdb_ui.ttpf");
    check("nothing asked", under(L""), L"");

    // 0.14.2: across folders, the largest store any of them leads to (the game's open files come in no set order)
    auto of = [&](std::vector<std::wstring> dirs) { return vpreview::largestStoreOf(dirs, sizeOf); };
    const std::map<std::wstring, long long> split = {  // the game's own store in a pack, its patch layer in another
        {L"H:\\G\\pack\\core\\data\\ttdb\\ui\\ttdb_ui.ttpf", 845115648},
        {L"H:\\G\\pack\\core_restofworld\\data\\ttdb\\ui\\ttdb_ui.ttpf", 4729600},
    };
    auto splitSize = [&](const std::wstring& p) -> long long {
        const auto it = split.find(p);
        return it == split.end() ? -1 : it->second;
    };
    check("a layer's folder first, then the game's", of({L"G:\\Game\\pack\\core_restofworld001", L"G:\\Game"}), own);
    check("the game's folder first", of({L"G:\\Game", L"G:\\Game\\pack\\core_restofworld"}), own);
    check("folders with no store are passed over", of({L"C:\\Other", L"G:\\Game\\pack\\core_restofworld", L"D:\\x"}), own);
    check("none of them leads to a store", of({L"C:\\Other", L"D:\\x"}), L"");
    check("no folders", of({}), L"");
    check("the own store beside the layer, not above it",
          vpreview::largestStoreOf(std::vector<std::wstring>{L"H:\\G\\pack\\core_restofworld", L"H:\\G\\pack\\core"}, splitSize),
          L"H:\\G\\pack\\core\\data\\ttdb\\ui\\ttdb_ui.ttpf");
    check("climbing alone finds only the layer there",
          vpreview::largestStoreUnder(L"H:\\G\\pack\\core_restofworld", splitSize), L"H:\\G\\pack\\core_restofworld\\data\\ttdb\\ui\\ttdb_ui.ttpf");
    // 0.15.0 (#381): the game's root folder from its store's path (get_game_dir)
    check("the game's root folder", vpreview::gameDirFromStore(own), L"G:\\Game\\");
    check("upper case", vpreview::gameDirFromStore(L"G:\\GAME\\DATA\\TTDB\\UI\\TTDB_UI.TTPF"), L"G:\\GAME\\");
    check("another file is no root", vpreview::gameDirFromStore(L"C:\\Temp\\test.ttpf"), L"");
    check("no store, no root", vpreview::gameDirFromStore(L""), L"");
    check("a folder that only ends alike", vpreview::gameDirFromStore(L"G:\\Game\\olddata\\ttdb\\ui\\ttdb_ui.ttpf"), L"");
    if (!failures) std::printf("vpreview_store_test: all passed\n");
    return failures ? 1 : 0;
}
