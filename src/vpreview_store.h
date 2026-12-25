// Kerosene - vehicle pictures: which ttdb_ui.ttpf under a folder is the game's own (vpreview.cpp).
//
// A game folder can hold that store more than once: the game's own in data\ttdb\ui, and a patch layer with the same
// name and inner path under each pack\<name> (GTA VI 1.0.2.1: 845 MB, then 4.7 MB and 38 KB). The vehicle pictures are
// in the game's own. A file the game has open under pack\<name>\data\ names that pack's folder, so the first store
// found going up from there was a layer with no vehicle picture in it, and every card stayed empty (#308). So every
// level is looked at, and the largest store wins.
#pragma once

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace vpreview {

// The largest data\ttdb\ui\ttdb_ui.ttpf under dir or one of the 4 folders above it, "" when there is none.
// sizeOf(path) gives a file's size in bytes, below 0 when there is no such file.
template <class SizeOf>
std::wstring largestStoreUnder(std::wstring dir, SizeOf sizeOf) {
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/' || dir.back() == L'"')) dir.pop_back();
    std::wstring best;
    long long bestSize = -1;
    for (int up = 0; up < 5 && !dir.empty(); ++up) {
        const std::wstring p = dir + L"\\data\\ttdb\\ui\\ttdb_ui.ttpf";
        if (const long long size = sizeOf(p); size > bestSize) best = p, bestSize = size;
        const size_t cut = dir.find_last_of(L"\\/");
        if (cut == std::wstring::npos) break;
        dir.resize(cut);
    }
    return best;
}

// 0.14.2: the largest store any of dirs leads to (largestStoreUnder of each), "" when none. The files the game has open
// are in its own folder and in its packs' folders in no particular order, so the first folder that leads to a store
// isn't always the one that leads to the game's own.
template <class SizeOf>
std::wstring largestStoreOf(const std::vector<std::wstring>& dirs, SizeOf sizeOf) {
    std::wstring best;
    long long bestSize = -1;
    std::vector<std::wstring> seen;  // each store's size asked once
    for (const std::wstring& d : dirs) {
        std::wstring p = largestStoreUnder(d, sizeOf);
        if (p.empty() || std::find(seen.begin(), seen.end(), p) != seen.end()) continue;
        if (const long long size = sizeOf(p); size > bestSize) best = p, bestSize = size;
        seen.push_back(std::move(p));
    }
    return best;
}

// 0.15.0 (Yannam-Builds' #381): the game's root folder, with a closing backslash, from its store's path; "" when the path
// isn't <root>\data\ttdb\ui\ttdb_ui.ttpf.
inline std::wstring gameDirFromStore(const std::wstring& store) {
    const std::wstring suffix = L"\\data\\ttdb\\ui\\ttdb_ui.ttpf";
    if (store.size() <= suffix.size()) return {};
    const size_t root = store.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        const wchar_t c = store[root + i];
        if ((c >= L'A' && c <= L'Z' ? wchar_t(c + 32) : c) != suffix[i]) return {};
    }
    return store.substr(0, root + 1);
}

}  // namespace vpreview
