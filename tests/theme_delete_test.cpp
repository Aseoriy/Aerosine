// Delete This Theme on real folders (src/theme_delete.h): a plain delete, one with the folder open in another program
// (remove_all left every file there), one with a file in use, and the clean-up at the next start.
#include "../src/theme_delete.h"

#include <cstdio>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;
static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) ++g_failed, std::printf("FAIL: %s\n", what);
}
static void put(const fs::path& p) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream(p, std::ios::binary) << "x";
}

int main() {
    std::error_code ec;
    const fs::path root = fs::temp_directory_path() / ("kerosene_theme_delete_test_" + std::to_string(reinterpret_cast<uintptr_t>(&ec) & 0xFFFFFF));
    fs::remove_all(root, ec);
    const fs::path themes = root / "themes", t = themes / "My Theme", other = themes / "Other";
    auto make = [&] {
        fs::remove_all(themes, ec);
        put(t / "banner.png"), put(t / "Font.otf"), put(t / "theme.ini"), put(t / "sub" / "deep" / "panel.png");
        put(other / "theme.ini"), put(themes / "neon.ini");
    };

    make();
    themedelete::Result r = themedelete::removeTheme(t);
    check(r.deleted && !r.left && !r.folderLeft && !fs::exists(t), "a theme goes with its folder and all files");
    check(fs::exists(other / "theme.ini") && fs::exists(themes / "neon.ini"), "other themes stay");
    r = themedelete::removeTheme(t);
    check(!r.deleted && r.why, "a folder that isn't there: an error, nothing done");
    check(themedelete::sweep(themes) == 0 && fs::exists(other / "theme.ini"), "nothing to sweep: nothing happens");

    // The note: only its files, never outside the folder, never a folder with a theme again.
    make();
    fs::remove(t / "theme.ini", ec);
    themedelete::writeNote(t, {"banner.png", "../Other/theme.ini", "../neon.ini", "sub/deep/panel.png"});
    check(themedelete::sweep(themes) == 0 && !fs::exists(t / "banner.png") && !fs::exists(t / "sub"), "the note's files go");
    check(fs::exists(t / "Font.otf") && !fs::exists(t / themedelete::kNote), "a file the note doesn't name stays");
    check(fs::exists(other / "theme.ini") && fs::exists(themes / "neon.ini"), "a name leading out of the folder does nothing");
    make();
    themedelete::writeNote(t, {"banner.png"});
    check(themedelete::sweep(themes) == 0 && fs::exists(t / "banner.png") && fs::exists(t / "theme.ini"), "a theme in the folder again is kept");
    check(!fs::exists(t / themedelete::kNote), "and its note goes");
    make();
    fs::remove(t / "theme.ini", ec);
    put(t / themedelete::kNote);
    check(themedelete::sweep(themes) == 0 && fs::exists(t / "banner.png"), "a note Kerosene didn't write is ignored");

#ifdef _WIN32
    auto open = [](const fs::path& p, DWORD access, DWORD flags) {
        return CreateFileW(p.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, flags, nullptr);
    };
    make();
    HANDLE h = open(t, FILE_LIST_DIRECTORY, FILE_FLAG_BACKUP_SEMANTICS);
    check(h != INVALID_HANDLE_VALUE, "the folder is open");
    fs::remove_all(t, ec);
    check(ec && fs::exists(t / "theme.ini") && fs::exists(t / "banner.png"), "remove_all leaves every file then");
    r = themedelete::removeTheme(t);
    check(r.deleted && !r.left && r.folderLeft, "folder open: the theme goes, only its empty folder is left");
    check(!fs::exists(t / "theme.ini") && !fs::exists(t / "banner.png") && !fs::exists(t / "sub"), "folder open: no file is left");
    check(themedelete::sweep(themes) == 0 && fs::exists(t / themedelete::kNote), "still open at the next start: kept for the one after");
    CloseHandle(h);
    check(themedelete::sweep(themes) == 1 && !fs::exists(t), "closed: the next start takes the folder");

    make();
    h = open(t / "Font.otf", GENERIC_READ, 0);
    r = themedelete::removeTheme(t);
    check(r.deleted && r.left == 1 && r.whyFile == "Font.otf" && r.why.value() == ERROR_SHARING_VIOLATION, "a font in use: the theme goes, the font is left");
    check(!fs::exists(t / "theme.ini") && !fs::exists(t / "banner.png"), "a font in use: the rest is gone");
    check(themedelete::sweep(themes) == 0 && fs::exists(t / "Font.otf"), "still in use at the next start: kept");
    CloseHandle(h);
    check(themedelete::sweep(themes) == 1 && !fs::exists(t), "free again: the next start takes it");

    make();
    h = open(t / "theme.ini", GENERIC_READ, 0);
    r = themedelete::removeTheme(t);
    check(!r.deleted && r.whyFile == "theme.ini" && fs::exists(t / "banner.png") && fs::exists(t / "Font.otf"), "theme.ini in use: nothing is deleted");
    CloseHandle(h);
#endif
    fs::remove_all(root, ec);
    std::printf("theme delete: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
