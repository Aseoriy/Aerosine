// Pictures from pixels on any ViceHook (0.13.5). Vehicle Pictures and addons' texture_create hand Kerosene pixels in
// memory. ViceHook's createTextureFromPixels / setTexturePixels take them as they are, but those are Kerosene's own
// addition (offered upstream as a pull request): the official ViceHook has only createTexture, which loads a file.
// So where ViceHook lacks them, each picture is written as an uncompressed PNG into Kerosene\cache\pictures and loaded
// with createTexture. New pixels go to the picture's other file (two per picture, A and B, so the file ViceHook may be
// reading is never written), which gets its own id, and the old one is released. The folder is emptied at each start.
#include "kerosene.h"

#include <cstring>
#include <map>

namespace pixtex {
namespace {

using CreateFn = int (*)(const uint32_t*, int, int);
using SetFn = BOOL (*)(int, const uint32_t*, int, int);
using ReleaseFn = void (*)(int);
CreateFn g_create = nullptr;
SetFn g_set = nullptr;
ReleaseFn g_release = nullptr;
bool g_resolved = false;
bool g_cleaned = false;
uint32_t g_next = 1;           // picture numbers for file names
struct File { uint32_t picture; int side; };  // side 0: A, 1: B
std::map<int, File> g_files;   // ViceHook id -> the file it was made from

void resolve() {
    if (g_resolved) return;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (!vh) return;  // asked again next time
    g_resolved = true;
    g_create = reinterpret_cast<CreateFn>(reinterpret_cast<void*>(GetProcAddress(vh, "createTextureFromPixels")));
    g_set = reinterpret_cast<SetFn>(reinterpret_cast<void*>(GetProcAddress(vh, "setTexturePixels")));
    g_release = reinterpret_cast<ReleaseFn>(reinterpret_cast<void*>(GetProcAddress(vh, "releaseTexture")));
    if (!g_create || !g_set) g_create = nullptr, g_set = nullptr;
    util::log("pictures from pixels: %s", g_create ? "ViceHook's createTextureFromPixels"
                                                   : "PNG files in AeroMenu\\cache\\pictures (this ViceHook loads pictures from files only)");
}

std::wstring folder() {
    const std::wstring cache = util::dataDir() + L"cache\\";
    CreateDirectoryW(cache.c_str(), nullptr);
    const std::wstring dir = cache + L"pictures\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    if (!g_cleaned) {  // the last session's pictures
        g_cleaned = true;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((dir + L"*.png").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do DeleteFileW((dir + fd.cFileName).c_str());
            while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    return dir;
}
std::wstring pathOf(uint32_t picture, int side) {
    return folder() + util::toWide(util::fmt("p%u%c.png", picture, side ? 'b' : 'a'));
}

// ---- an uncompressed PNG (stored deflate blocks): quick to write, quick for ViceHook's WIC to read ---------------------
uint32_t crc32(const uint8_t* p, size_t n, uint32_t c = 0xFFFFFFFFu) {
    static uint32_t table[256];
    static bool made = false;
    if (!made) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int k = 0; k < 8; ++k) v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            table[i] = v;
        }
        made = true;
    }
    for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c;
}
void be32(std::vector<uint8_t>& o, uint32_t v) {
    o.push_back(uint8_t(v >> 24)), o.push_back(uint8_t(v >> 16)), o.push_back(uint8_t(v >> 8)), o.push_back(uint8_t(v));
}
void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    be32(out, uint32_t(data.size()));
    const size_t at = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    be32(out, crc32(out.data() + at, out.size() - at) ^ 0xFFFFFFFFu);
}
// Premultiplied BGRA (0xAARRGGBB) in, straight RGBA PNG out.
std::vector<uint8_t> png(const uint32_t* bgra, int w, int h) {
    std::vector<uint8_t> raw;
    raw.reserve(size_t(h) * (size_t(w) * 4 + 1));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);  // filter: none
        for (int x = 0; x < w; ++x) {
            const uint32_t p = bgra[size_t(y) * w + x];
            const uint32_t a = p >> 24;
            uint32_t r = (p >> 16) & 0xFF, g = (p >> 8) & 0xFF, b = p & 0xFF;
            if (a && a < 255) r = std::min(255u, (r * 255 + a / 2) / a), g = std::min(255u, (g * 255 + a / 2) / a), b = std::min(255u, (b * 255 + a / 2) / a);
            raw.push_back(uint8_t(r)), raw.push_back(uint8_t(g)), raw.push_back(uint8_t(b)), raw.push_back(uint8_t(a));
        }
    }
    std::vector<uint8_t> z{0x78, 0x01};
    uint32_t s1 = 1, s2 = 0;
    for (uint8_t c : raw) s1 = (s1 + c) % 65521, s2 = (s2 + s1) % 65521;
    size_t at = 0;
    do {
        const size_t n = std::min<size_t>(65535, raw.size() - at);
        z.push_back(at + n == raw.size() ? 1 : 0);
        z.push_back(uint8_t(n)), z.push_back(uint8_t(n >> 8)), z.push_back(uint8_t(~n)), z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), raw.begin() + long(at), raw.begin() + long(at + n));
        at += n;
    } while (at < raw.size());
    be32(z, (s2 << 16) | s1);
    std::vector<uint8_t> out{0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    std::vector<uint8_t> ihdr;
    be32(ihdr, uint32_t(w)), be32(ihdr, uint32_t(h));
    ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});  // 8 bits, RGBA, deflate, no filter method, no interlace
    chunk(out, "IHDR", ihdr);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", {});
    return out;
}
bool write(const std::wstring& path, const uint32_t* bgra, int w, int h) {
    const std::vector<uint8_t> data = png(bgra, w, h);
    const std::wstring part = path + L".part";
    FILE* f = _wfopen(part.c_str(), L"wb");
    if (!f) return false;
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    if (fclose(f) != 0 || !ok) {
        DeleteFileW(part.c_str());
        return false;
    }
    DeleteFileW(path.c_str());
    if (!MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(part.c_str());
        return false;
    }
    return true;
}
int load(uint32_t picture, int side, const uint32_t* bgra, int w, int h) {
    const std::wstring path = pathOf(picture, side);
    if (!write(path, bgra, w, h)) {
        util::log("pictures from pixels: couldn't write %s", util::toUtf8(path).c_str());
        return -1;
    }
    const int id = createTexture(util::toUtf8(path).c_str());
    if (id < 0) return -1;
    if (g_release) g_release(id);  // a file this id was made from before (ViceHook keeps one id per path): read again
    g_files[id] = File{picture, side};
    return id;
}

}  // namespace

bool fromMemory() {
    resolve();
    return g_create != nullptr;
}

int create(const uint32_t* bgra, int w, int h) {
    if (!bgra || w <= 0 || h <= 0 || w > 8192 || h > 8192) return -1;
    resolve();
    if (g_create) return g_create(bgra, w, h);
    return load(g_next++, 0, bgra, w, h);
}

int update(int id, const uint32_t* bgra, int w, int h) {
    if (!bgra || w <= 0 || h <= 0 || w > 8192 || h > 8192 || id < 0) return -1;
    resolve();
    if (g_create) return g_set(id, bgra, w, h) ? id : -1;
    const auto it = g_files.find(id);
    if (it == g_files.end()) return -1;
    const File was = it->second;
    const int now = load(was.picture, 1 - was.side, bgra, w, h);  // the other file: never the one being drawn
    if (now < 0) return -1;
    if (g_release) g_release(id);
    return now;
}

}  // namespace pixtex
