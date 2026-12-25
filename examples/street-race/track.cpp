// Teaches: gates you can't miss at 300 km/h, ghosts, and safe text files.
// What each function is for is in the .h file of the same name.
#include "track.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

int hundredths(double s) { return int(s * 100 + 0.01); }
void timeText(double s, char* out, size_t size) {
    const int h = hundredths(s);
    snprintf(out, size, "%d:%02d.%02d", h / 6000, h / 100 % 60, h % 100);
}
std::string cleanName(const std::string& name) {
    std::string out;
    for (size_t i = 0; i < name.size();) {
        const unsigned char c = (unsigned char)name[i];
        const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;  // UTF-8: a letter is 1 to 4 bytes long
        bool whole = n && i + n <= name.size() && c >= 32 && c != 127 && c != '|';
        for (size_t k = 1; whole && k < n; ++k) whole = ((unsigned char)name[i + k] & 0xC0) == 0x80;
        if (whole && out.size() + n > 40) break;
        if (whole) out.append(name, i, n);
        i += whole ? n : 1;
    }
    out.erase(0, out.find_first_not_of(' '));
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}
float distance(P3 a, P3 b) { return std::hypot(b.x - a.x, b.y - a.y); }
P3 forward(float h) { return {-std::sin(h), std::cos(h), 0}; }

float turnTo(P3 from, float heading, P3 to) {
    const P3 f = forward(heading);
    const float dx = to.x - from.x, dy = to.y - from.y;
    return std::atan2(dx * f.y - dy * f.x, dx * f.x + dy * f.y) * 57.29578f;  // to the right is above 0
}

float crossed(const Gate& g, float radius, P3 a, P3 b) {
    const P3 f = forward(g.h);
    const float before = (a.x - g.x) * f.x + (a.y - g.y) * f.y, after = (b.x - g.x) * f.x + (b.y - g.y) * f.y;  // metres past the line
    if (!(before < 0 && after >= 0)) return -1;  // only from behind to in front
    const float t = before / (before - after);
    const float side = (a.x + (b.x - a.x) * t - g.x) * f.y - (a.y + (b.y - a.y) * t - g.y) * f.x;
    const float up = a.z + (b.z - a.z) * t - g.z;  // a bridge over the gate doesn't count
    return std::fabs(side) <= radius && up > -4 && up < 8 ? t : -1;
}
bool jumped(P3 a, P3 b, double seconds) { return distance(a, b) > 120 * std::max(seconds, 0.001) + 5; }  // 120 m/s is 432 km/h

// ---- Path ---------------------------------------------------------------------------------------------------------------
void Path::add(P3 p, float time) {
    metres.push_back(points.empty() ? 0 : metres.back() + distance(points.back(), p));
    points.push_back(p), seconds.push_back(time);
}
float Path::along(P3 q, float last, float back, float ahead) const {
    float best = 1e18f, at = last;
    size_t i = size_t(std::lower_bound(metres.begin(), metres.end(), last - back) - metres.begin());
    for (i = i ? i - 1 : 0; i + 1 < points.size() && metres[i] <= last + ahead; ++i) {
        const P3 a = points[i], b = points[i + 1];
        const float ux = b.x - a.x, uy = b.y - a.y, n = ux * ux + uy * uy;
        const float k = n > 0 ? std::clamp(((q.x - a.x) * ux + (q.y - a.y) * uy) / n, 0.f, 1.f) : 0;
        const float dx = a.x + ux * k - q.x, dy = a.y + uy * k - q.y, dz = (a.z - q.z) * 3;  // height counts three times: the road under a bridge is another road
        const float d = dx * dx + dy * dy + dz * dz;
        if (d < best) best = d, at = metres[i] + (metres[i + 1] - metres[i]) * k;
    }
    return at;
}
float Path::metresAt(float time) const {
    if (seconds.empty()) return 0;
    const size_t i = size_t(std::upper_bound(seconds.begin(), seconds.end(), time) - seconds.begin());
    if (!i) return metres.front();
    if (i == seconds.size()) return metres.back();
    const float w = seconds[i] - seconds[i - 1];
    return metres[i - 1] + (metres[i] - metres[i - 1]) * (w > 0 ? (time - seconds[i - 1]) / w : 0);
}
P3 Path::pointAt(float at) const {
    if (points.empty()) return {};
    const size_t i = size_t(std::upper_bound(metres.begin(), metres.end(), at) - metres.begin());
    if (!i) return points.front();
    if (i == points.size()) return points.back();
    const float w = metres[i] - metres[i - 1], k = w > 0 ? (at - metres[i - 1]) / w : 0;
    const P3 a = points[i - 1], b = points[i];
    return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k};
}

// ---- Track ---------------------------------------------------------------------------------------------------------------
void Track::measure() {
    if (road.empty()) {  // no road known: straight from gate to gate
        road.clear();
        road.add({start.x, start.y, start.z}, 0);
        for (const Gate& g : gates) road.add({g.x, g.y, g.z}, 0);
    }
    gateMetres.clear();
    float at = 0;
    for (const Gate& g : gates) {
        at = road.along({g.x, g.y, g.z}, at, 0, 2000);
        gateMetres.push_back(at);
    }
}
int Track::medal(double s) const { return s <= gold ? 0 : s <= silver ? 1 : s <= bronze ? 2 : 3; }

float Ghost::progress(float time) const {
    float before = 0;
    for (size_t i = 0; i < splits.size(); ++i) {
        if (time < splits[i]) return (float(i) + (splits[i] > before ? (time - before) / (splits[i] - before) : 0)) / float(splits.size());
        before = splits[i];
    }
    return 1;
}
Ghost pacer(const Track& t, float seconds) {
    Ghost g;
    const float length = std::max(t.gateMetres.empty() ? 0.f : t.gateMetres.back(), 1.f);
    // It takes 6 seconds to get up to speed, like a car. After that: the same speed all the way.
    const float speed = length / std::max(seconds - 3, 1.f);
    const auto timeAt = [&](float metres) { return metres < 3 * speed ? std::sqrt(metres * 12 / speed) : 3 + metres / speed; };
    const float step = std::max(10.f, length / 5000);
    for (float m = 0; m < length; m += step) g.drive.add(t.road.pointAt(m), timeAt(m));
    g.drive.add(t.road.pointAt(length), seconds);
    for (const float m : t.gateMetres) g.splits.push_back(timeAt(m));
    return g;
}

// ---- files ---------------------------------------------------------------------------------------------------------------
// u8path: a player's name can have an accent in it, and then plain fopen doesn't find their folder.
bool writeFile(const std::string& path, const std::string& text) {
    const fs::path to = fs::u8path(path), part = fs::u8path(path + ".part");
    std::error_code e;
    fs::create_directories(to.parent_path(), e);
    FILE* f = _wfopen(part.c_str(), L"wb");
    if (!f) return false;
    const bool all = fwrite(text.data(), 1, text.size(), f) == text.size();
    if (fclose(f) != 0 || !all) return false;
    fs::rename(part, to, e);
    return !e;
}
bool readFile(const std::string& path, std::string* out) {
    out->clear();
    FILE* f = _wfopen(fs::u8path(path).c_str(), L"rb");
    if (!f) return false;
    char block[4096];
    for (size_t n; (n = fread(block, 1, sizeof block, f)) > 0 && out->size() < 4000000;) out->append(block, n);
    fclose(f);
    return true;
}
std::vector<std::string> filesIn(const std::string& folder, const char* extension) {
    std::vector<std::string> out;
    std::error_code e;
    for (fs::directory_iterator it(fs::u8path(folder), e), end; !e && it != end; it.increment(e))
        if (it->path().extension() == extension) out.push_back(it->path().u8string());
    std::sort(out.begin(), out.end());
    return out;
}

namespace {
std::vector<std::string> linesOf(const std::string& text) {
    std::vector<std::string> out(1);
    for (const char c : text) {
        if (c == '\n') out.emplace_back();
        else if (c != '\r') out.back() += c;
    }
    return out;
}
// "gate 1715.2 392.3 2.3 -0.11": true and the numbers, if the line starts with that word and all of them are there. A file can come from anyone,
// so nothing in it is trusted: strtof gives "nan" too, and one of those in a sum spoils everything after it.
bool numbers(const std::string& line, const char* word, float* out, int count) {
    const size_t n = strlen(word);
    if (line.compare(0, n, word) != 0 || line.size() <= n || line[n] != ' ') return false;
    const char* p = line.c_str() + n;
    for (int i = 0; i < count; ++i) {
        char* end;
        out[i] = strtof(p, &end);
        if (end == p || !std::isfinite(out[i]) || std::fabs(out[i]) > 100000) return false;
        p = end;
    }
    return true;
}
template <class... A> void put(std::string* s, const char* format, A... a) {
    char line[200];
    snprintf(line, sizeof line, format, a...);
    *s += line;
}
constexpr size_t kMostGates = 200, kMostPoints = 20000;
}  // namespace

bool saveTrack(const Track& t, const std::string& path) {
    std::string s = "# A Street Race track. gate: x y z heading (radians), the last one is the finish. road: the way between them.\n";
    s += "name " + t.name + "\n";
    put(&s, "radius %.1f\nmedals %.2f %.2f %.2f\n", t.radius, t.gold, t.silver, t.bronze);
    put(&s, "start %.1f %.1f %.1f %.3f\n", t.start.x, t.start.y, t.start.z, t.start.h);
    for (const Gate& g : t.gates) put(&s, "gate %.1f %.1f %.1f %.3f\n", g.x, g.y, g.z, g.h);
    for (const P3& p : t.road.points) put(&s, "road %.1f %.1f %.1f\n", p.x, p.y, p.z);
    return writeFile(path, s);
}
bool loadTrack(const std::string& path, Track* out) {
    std::string text;
    if (!readFile(path, &text)) return false;
    Track t;
    t.mine = true;
    bool start = false;
    for (const std::string& line : linesOf(text)) {
        float v[4];
        if (line.compare(0, 5, "name ") == 0) t.name = cleanName(line.substr(5));
        else if (numbers(line, "radius", v, 1)) t.radius = std::clamp(v[0], 4.f, 40.f);
        else if (numbers(line, "medals", v, 3)) t.gold = v[0], t.silver = v[1], t.bronze = v[2];
        else if (numbers(line, "start", v, 4)) t.start = {v[0], v[1], v[2], v[3]}, start = true;
        else if (numbers(line, "gate", v, 4) && t.gates.size() < kMostGates) t.gates.push_back({v[0], v[1], v[2], v[3]});
        else if (numbers(line, "road", v, 3) && t.road.points.size() < kMostPoints) t.road.add({v[0], v[1], v[2]}, 0);
    }
    if (t.name.empty() || !start || t.gates.empty() || t.gold <= 0 || t.silver < t.gold || t.bronze < t.silver) return false;
    t.measure();
    *out = std::move(t);
    return true;
}
bool saveGhost(const Ghost& g, const std::string& path) {
    std::string s = "# Your best run. split: seconds at each gate. at: seconds x y z\n";
    for (const float v : g.splits) put(&s, "split %.3f\n", v);
    for (size_t i = 0; i < g.drive.points.size(); ++i) {
        const P3 p = g.drive.points[i];
        put(&s, "at %.2f %.1f %.1f %.1f\n", g.drive.seconds[i], p.x, p.y, p.z);
    }
    return writeFile(path, s);
}
bool loadGhost(const std::string& path, size_t gates, Ghost* out) {
    std::string text;
    if (!readFile(path, &text)) return false;
    Ghost g;
    g.mine = true;
    for (const std::string& line : linesOf(text)) {
        float v[4];
        if (numbers(line, "split", v, 1)) g.splits.push_back(v[0]);
        else if (numbers(line, "at", v, 4) && g.drive.points.size() < kMostPoints) g.drive.add({v[1], v[2], v[3]}, v[0]);
    }
    if (g.splits.size() != gates || g.drive.empty() || !std::is_sorted(g.splits.begin(), g.splits.end()) || !std::is_sorted(g.drive.seconds.begin(), g.drive.seconds.end())) return false;
    *out = std::move(g);
    return true;
}
