// Delete This Theme's files (0.15.0): the Theme Studio deletes a theme's folder with these. No game and no menu in here,
// so tests/theme_delete_test.cpp runs it on real folders.
//
// std::filesystem::remove_all wasn't enough: the theme's own pictures are still in use while the game runs (seen in game:
// a sharing violation on banner.png), and remove_all gives up at the first file, or at a folder, it can't have. So the
// files go one by one, theme.ini first: without it the folder is no theme. If theme.ini can't go, nothing is deleted. What's
// still in use after that is written down in a note in the folder and removed at the next start.
#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace themedelete {
namespace fs = std::filesystem;

inline constexpr const char* kNote = "kerosene-deleted.txt";
inline constexpr const char* kNoteHead = "# Aerosine deleted this theme. These files were in use: they go at the next start.";

struct Result {
    bool deleted = false;           // the theme is gone (its theme.ini is); false: nothing was touched
    int left = 0;                   // files still in use
    bool folderLeft = false;        // the folder is still there (someone has it, or a file in it, open)
    std::error_code why;            // the first error
    std::string whyFile;            // and the file it was about ("." the folder itself)
};

inline std::string utf8(const fs::path& p) {
    const auto s = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}
inline fs::path fromUtf8(const std::string& s) {
#ifdef __cpp_char8_t
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
#else
    return fs::u8path(s);
#endif
}
inline bool isRealDir(const fs::path& p) {  // a folder itself, never a link or a junction
    std::error_code ec;
    return fs::symlink_status(p, ec).type() == fs::file_type::directory;
}
// Everything in `folder`, by its path in there. Links are listed as files and never followed.
inline bool list(const fs::path& folder, std::vector<fs::path>* files, std::vector<fs::path>* dirs) {
    std::error_code ec;
    fs::recursive_directory_iterator it(folder, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const fs::path rel = it->path().lexically_relative(folder);
        if (isRealDir(it->path())) {
            dirs->push_back(rel);
        } else {
            files->push_back(rel);
            it.disable_recursion_pending();
        }
    }
    return !ec;
}
inline void writeNote(const fs::path& folder, const std::vector<std::string>& left) {
    std::ofstream f(folder / kNote, std::ios::binary | std::ios::trunc);
    f << kNoteHead << "\n";
    for (const std::string& s : left) f << s << "\n";
}

inline Result removeTheme(const fs::path& folder) {
    Result r;
    std::error_code ec;
    if (!isRealDir(folder)) {
        r.why = std::make_error_code(std::errc::not_a_directory), r.whyFile = ".";
        return r;
    }
    std::vector<fs::path> files, dirs;
    if (!list(folder, &files, &dirs)) {
        r.why = std::make_error_code(std::errc::io_error), r.whyFile = ".";
        return r;
    }
    if (!fs::remove(folder / "theme.ini", ec) && ec) {
        r.why = ec, r.whyFile = "theme.ini";
        return r;
    }
    r.deleted = true;
    std::vector<std::string> left;
    for (const fs::path& f : files) {
        if (f == fs::path("theme.ini")) continue;
        ec.clear();
        fs::remove(folder / f, ec);
        if (!ec) continue;
        if (!r.why) r.why = ec, r.whyFile = utf8(f);
        left.push_back(utf8(f));
    }
    for (auto d = dirs.rbegin(); d != dirs.rend(); ++d) fs::remove(folder / *d, ec);  // the deepest first; only empty ones go
    ec.clear();
    fs::remove(folder, ec);
    if (ec && !r.why) r.why = ec, r.whyFile = ".";
    std::error_code gone;
    r.left = int(left.size());
    r.folderLeft = fs::exists(folder, gone);
    if (r.folderLeft) writeNote(folder, left);
    return r;
}

// At start: finishes the deletes above. Only in folders with the note, only the files it names, and nothing at all when
// there's a theme in the folder again. Returns how many folders are done.
inline int sweep(const fs::path& themes) {
    int done = 0;
    std::error_code ec;
    std::vector<fs::path> noted;
    for (fs::directory_iterator it(themes, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        if (isRealDir(it->path()) && fs::is_regular_file(fs::symlink_status(it->path() / kNote, e))) noted.push_back(it->path());
    }
    for (const fs::path& folder : noted) {
        std::vector<std::string> names;
        {
            std::ifstream f(folder / kNote, std::ios::binary);
            std::string line;
            if (!std::getline(f, line) || line != kNoteHead) continue;  // not ours
            while (std::getline(f, line)) if (!line.empty()) names.push_back(line);
        }
        std::error_code e;
        if (fs::exists(folder / "theme.ini", e)) {  // a theme lives here again: it's kept, with all its files
            fs::remove(folder / kNote, e);
            continue;
        }
        std::vector<std::string> left;
        for (const std::string& n : names) {
            const fs::path rel = fromUtf8(n);
            bool ok = !rel.empty() && rel.is_relative() && !rel.has_root_path() && n.find(':') == std::string::npos;
            for (const fs::path& part : rel) ok = ok && part != ".." && part != ".";
            for (fs::path up = rel.parent_path(); ok && !up.empty(); up = up.parent_path()) ok = isRealDir(folder / up);
            if (!ok || isRealDir(folder / rel)) continue;
            e.clear();
            fs::remove(folder / rel, e);
            if (e) left.push_back(n);
        }
        std::vector<fs::path> files, dirs;
        list(folder, &files, &dirs);
        for (auto d = dirs.rbegin(); d != dirs.rend(); ++d) fs::remove(folder / *d, e);
        if (!left.empty()) {
            writeNote(folder, left);
            continue;
        }
        fs::remove(folder / kNote, e);
        fs::remove(folder, e);
        if (!fs::exists(folder, e)) ++done;
        else if (fs::is_empty(folder, e)) writeNote(folder, left);  // still open somewhere: the next start
    }
    return done;
}

}  // namespace themedelete
