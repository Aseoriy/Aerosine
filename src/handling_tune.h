// Kerosene - the Handling Tuner's numbers (tuner.cpp) and a license plate's text, without the game: tests/handling_tune_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace tune {
enum Part { Weight, Grip, Brakes, Steering, Handbrake, Gears, Parts };
// Percent of what the car has by itself. 100 is stock, and then nothing is set on the car.
struct Tune {
    int v[Parts] = {100, 100, 100, 100, 100, 100};
    bool operator==(const Tune& o) const { return std::equal(v, v + Parts, o.v); }
    bool stock() const { return *this == Tune{}; }
};
struct Range { int low, high, step; };
constexpr Range kRange[Parts] = {{50, 300, 10}, {30, 500, 10}, {25, 400, 25}, {50, 150, 5}, {25, 400, 25}, {60, 160, 5}};

struct Setup { const char* name; Tune tune; };
inline const Setup kSetups[] = {
    {"Stock", {}},
    {"Drift", {{100, 50, 100, 130, 250, 115}}},  // the tires let go, and the wheels turn far enough to catch it
    {"Grip", {{100, 300, 150, 110, 100, 100}}},
    {"Heavy", {{250, 100, 75, 80, 100, 80}}},
};
constexpr int kSetupCount = int(std::size(kSetups)), kCustom = kSetupCount;
inline int setupOf(const Tune& t) {
    for (int i = 0; i < kSetupCount; ++i) if (kSetups[i].tune == t) return i;
    return kCustom;
}
// The Setup list also shows "Custom", which nobody can pick: from FROM the next one is taken, the way they went.
inline int pickSetup(int from, int picked) {
    if (picked != kCustom) return std::clamp(picked, 0, kSetupCount - 1);
    return from == 0 ? kSetupCount - 1 : 0;
}

inline std::string write(const Tune& t) {
    std::string s;
    for (int v : t.v) s += (s.empty() ? "" : ",") + std::to_string(v);
    return s;
}
// A part that's missing or isn't a number is stock; one out of range goes to its end.
inline Tune read(const std::string& s) {
    Tune t;
    const char* p = s.c_str();
    for (int i = 0; i < Parts; ++i) {
        char* end = nullptr;
        const long v = strtol(p, &end, 10);
        if (end != p) t.v[i] = int(std::clamp<long>(v, kRange[i].low, kRange[i].high));
        while (*end && *end != ',') ++end;
        if (!*end) break;
        p = end + 1;
    }
    return t;
}
// What to set for a car that has OWN by itself, kept to what ViceHook takes.
inline float value(float own, int percent, float low, float high) { return std::clamp(own * float(percent) / 100.f, low, high); }

// A plate's text: A-Z, 0-9 and spaces, up to 8. False: it has another character, or too many. "" is fine: no plate.
inline bool plate(const std::string& typed, std::string* out) {
    const size_t a = typed.find_first_not_of(' '), b = typed.find_last_not_of(' ');
    std::string s = a == std::string::npos ? std::string() : typed.substr(a, b - a + 1);
    if (s.size() > 8) return false;
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')) return false;
    }
    *out = s;
    return true;
}
}  // namespace tune
