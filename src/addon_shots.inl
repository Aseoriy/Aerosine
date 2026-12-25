// Kerosene - addon API 1.4: screenshots. A part of addons.cpp, inside its unnamed namespace. ViceHook writes the file.
constexpr int kShotsEach = 2, kShotsAll = 6;  // being saved at once. ViceHook has room for 8 of everybody's
constexpr size_t kShotsKept = 16;             // of one addon

int shotsWaiting(Addon& a) {
    int n = 0;
    for (Shot& s : a.shots) {
        if (s.state == KEROSENE_SHOT_WAITING) {  // a file that's done stays done: ViceHook forgets old ones
            const int is = vhx::calls().captureScreenState(s.vh);
            s.state = is > 0 ? KEROSENE_SHOT_SAVED : is < 0 ? KEROSENE_SHOT_FAILED : KEROSENE_SHOT_WAITING;
        }
        n += s.state == KEROSENE_SHOT_WAITING;
    }
    return n;
}
// Older Windows takes these for a device, whatever comes after the dot.
bool deviceName(std::wstring part) {
    part.resize(std::min(part.find(L'.'), part.size()));
    while (!part.empty() && part.back() == L' ') part.pop_back();
    for (const wchar_t* d : {L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$"}) if (!_wcsicmp(part.c_str(), d)) return true;
    return part.size() == 4 && (!_wcsnicmp(part.c_str(), L"COM", 3) || !_wcsnicmp(part.c_str(), L"LPT", 3)) && wcschr(L"0123456789\u00B9\u00B2\u00B3", part[3]);
}
// Where the file goes. "" for a path that can't be one. IN_DATA: it's in the addon's data folder.
std::wstring shotPath(const Addon& a, const std::string& p, bool* inData) {
    std::wstring w = util::toWide(p);
    for (wchar_t& c : w) if (c == L'/') c = L'\\';
    const bool drive = w.size() > 3 && iswalpha(w[0]) && w[1] == L':' && w[2] == L'\\', share = w.size() > 2 && w[0] == L'\\' && w[1] == L'\\';
    const size_t from = drive ? 3 : share ? 2 : 0;
    if (w.size() < 5 || _wcsicmp(w.c_str() + w.size() - 4, L".png") || w.find_first_of(L"<>:\"|?*", from) != std::wstring::npos) return L"";
    for (size_t at = from; at <= w.size();) {  // each part has a name, and none leads up
        const size_t end = std::min(w.find(L'\\', at), w.size());
        const std::wstring part = w.substr(at, end - at);
        if (part.empty() || part.back() == L'.' || part.back() == L' ' || part == L".png" || deviceName(part)) return L"";
        at = end + 1;
    }
    *inData = !drive && !share;
    return *inData ? addonDirW(a) + w : w;
}
bool makeFolders(const std::wstring& dir, const std::wstring& file) {
    for (size_t at = dir.size();; ++at) {
        CreateDirectoryW(file.substr(0, at).c_str(), nullptr);
        if ((at = file.find(L'\\', at)) == std::wstring::npos) break;
    }
    const DWORD is = GetFileAttributesW(file.substr(0, file.rfind(L'\\')).c_str());
    return is != INVALID_FILE_ATTRIBUTES && (is & FILE_ATTRIBUTE_DIRECTORY);
}
std::string shotName(const Addon& a) {  // the date and time, and a number when there's one of that second
    SYSTEMTIME t;
    GetLocalTime(&t);
    const std::string base = util::fmt("screenshots/%04d-%02d-%02d %02d-%02d-%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    for (int i = 1;; ++i) {
        const std::string n = i == 1 ? base + ".png" : util::fmt("%s (%d).png", base.c_str(), i);
        bool in = false;
        const std::wstring w = shotPath(a, n, &in);
        const bool coming = std::any_of(a.shots.begin(), a.shots.end(), [&w](const Shot& s) { return s.path == w; });
        if (i == 100 || (!coming && GetFileAttributesW(w.c_str()) == INVALID_FILE_ATTRIBUTES)) return n;
    }
}
int32_t KEROSENE_CALL api_screenshot(void* ctx, const char* path, int32_t overlay, int32_t* out) {
    if (out) *out = 0;
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    std::string p;
    bool inData = true;
    if (!out || (path && !gameText(path, 1024, false, &p))) return KEROSENE_BAD_ARG;
    const std::wstring file = shotPath(*a, path ? p : shotName(*a), &inData);
    if (file.empty()) return KEROSENE_BAD_ARG;
    if (!vhx::ready(VF::Screenshots)) return KEROSENE_ERROR;
    int all = 0;
    for (const auto& x : g_addons) all += shotsWaiting(*x);
    if (all >= kShotsAll || shotsWaiting(*a) >= kShotsEach) return KEROSENE_LIMIT;
    if (inData && !makeFolders(addonDirW(*a), file)) return KEROSENE_ERROR;
    const int id = vhx::calls().captureScreen(util::toUtf8(file).c_str(), overlay ? TRUE : FALSE);
    if (id <= 0) return KEROSENE_ERROR;
    if (a->shots.size() >= kShotsKept) a->shots.erase(a->shots.begin());  // the oldest. At most 2 wait, and those are the newest
    static int32_t next = 0;
    a->shots.push_back({++next, id, KEROSENE_SHOT_WAITING, file});
    *out = next;
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_screenshot_state(void* ctx, int32_t shot, char* path, uint32_t capacity) {
    if (path && capacity) *path = 0;
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_SHOT_FAILED;
    shotsWaiting(*a);
    for (const Shot& s : a->shots)
        if (s.id == shot) {
            if (path && capacity) copyText(path, capacity, util::toUtf8(s.path));
            return s.state;
        }
    return KEROSENE_SHOT_FAILED;
}
