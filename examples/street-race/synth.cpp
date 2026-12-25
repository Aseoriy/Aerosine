// Teaches: sounds and a song made by code.
// What each function is for is in the .h file of the same name.
#include "synth.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace synth {
namespace {
// ---- building blocks -------------------------------------------------------------------------------------------------
float hz(float midi) { return 440.f * std::pow(2.f, (midi - 69.f) / 12.f); }  // 69 is A4, 12 steps an octave
size_t smp(float s) { return size_t(s * kRate + 0.5f); }

// The same "random" numbers each time, so everyone gets the same sounds.
struct Noise {
    uint32_t s;
    explicit Noise(uint32_t seed = 1) : s(seed * 2654435761u | 1u) {}
    float next() { s ^= s << 13, s ^= s >> 17, s ^= s << 5; return float(int32_t(s)) / 2147483648.f; }  // -1..1
    float in(float a, float b) { return a + (b - a) * (next() * 0.5f + 0.5f); }
};

// Attack in a straight line, then a fall that halves every `half` seconds, and a fade over the last 5 ms so nothing clicks.
float env(float t, float attack, float half, float length) {
    const float a = t < attack ? t / attack : std::pow(0.5f, (t - attack) / half);
    return a * std::clamp((length - t) / 0.005f, 0.f, 1.f);
}

// A saw wave jumps once a cycle; a hard jump sounds harsh and "digital", so the jump is rounded off (polyBLEP).
struct Saw {
    float p = 0;
    float next(float f) {
        const float d = f / kRate;
        p += d;
        if (p >= 1) p -= 1;
        float v = 2 * p - 1;
        if (p < d) { const float x = p / d; v -= x + x - x * x - 1; }
        else if (p > 1 - d) { const float x = (p - 1) / d; v -= x * x + x + x + 1; }
        return v;
    }
};
struct Sine {
    float p = 0;
    float next(float f, float bend = 0) {
        p += f / kRate;
        if (p >= 1) p -= 1;
        return std::sin(kTau * p + bend);
    }
};
// One filter, three answers: low (dull), band (only around f), high (thin). q: 0.7 is plain, 5 whistles.
struct Filter {
    float a = 0, b = 0, low = 0, band = 0, high = 0, g = 0, k = 1, h = 1;
    void set(float f, float q) { g = std::tan(3.14159265f * std::min(f, 18000.f) / kRate), k = 1 / q, h = 1 / (1 + g * (g + k)); }
    void in(float x) {
        const float v1 = h * (a + g * (x - b)), v2 = b + g * v1;
        a = 2 * v1 - a, b = 2 * v2 - b;
        low = v2, band = v1 * k, high = x - k * v1 - v2;
    }
};

using C = std::shared_ptr<Clip>;

// A bell: one sine bends another (FM). The bend dies faster than the tone, as in a real bell.
void bell(Clip& c, float at, float midi, float vol, float half, float length, float bend = 2.2f, float ratio = 3.5f) {
    Sine tone, mod;
    const float f = hz(midi);
    const size_t o = smp(at), n = smp(length);
    for (size_t i = 0; i < n; ++i) {
        const float t = float(i) / kRate;
        const float v = vol * env(t, 0.002f, half, length) * tone.next(f, bend * std::pow(0.5f, t / (half * 0.4f)) * mod.next(f * ratio));
        c.add(o + i, v, v);
    }
}
// Brass: two saws a hair apart, through a filter that opens as the note swells.
void brass(Clip& c, float at, float midi, float vol, float length) {
    Saw a, b;
    Filter lp;
    const float f = hz(midi);
    const size_t o = smp(at), n = smp(length);
    for (size_t i = 0; i < n; ++i) {
        const float t = float(i) / kRate;
        if (i % 16 == 0) lp.set(500 + 3800 * std::min(1.f, t / 0.05f) * std::pow(0.5f, t / 0.5f), 0.9f);
        lp.in(a.next(f * 1.003f) + b.next(f * 0.997f));
        const float v = vol * 0.5f * lp.low * std::min(1.f, t / 0.015f) * std::clamp((length - t) / 0.08f, 0.f, 1.f);
        c.add(o + i, v, v);
    }
}
// Noise through a filter that slides from f0 to f1: wind, whoosh, swish.
template <class Shape> void whoosh(Clip& c, float at, float length, float f0, float f1, float q, float vol, uint32_t seed, Shape shape) {
    Noise z(seed);
    Filter bp;
    const size_t o = smp(at), n = smp(length);
    for (size_t i = 0; i < n; ++i) {
        const float x = float(i) / n;
        if (i % 16 == 0) bp.set(f0 * std::pow(f1 / f0, x), q);
        bp.in(z.next());
        const float v = vol * bp.band * shape(x);
        c.add(o + i, v, v);
    }
}
}  // namespace

Clip::Clip(float s, bool stereo, bool loops) : l(smp(s)), r(stereo ? smp(s) : 0), loop(loops) {}

bool Studio::work(double ms) {
    using clock = std::chrono::steady_clock;
    const auto since = [](clock::time_point a) { return std::chrono::duration<double, std::milli>(clock::now() - a).count(); };
    const auto t0 = clock::now();
    while (!tasks_.empty() && since(t0) < ms) {
        const auto t1 = clock::now();
        const Task t = std::move(tasks_.front());
        tasks_.pop_front();
        t();
        longestTask = std::max(longestTask, since(t1));
    }
    return !tasks_.empty();
}

// Measure, then write block by block. It's written under another name and renamed at the end: a game that's closed halfway
// never leaves half a sound behind.
void Studio::save(C c, const char* name, float peak) {
    struct Job { FILE* f = nullptr; float top = 0, gain = 1; };
    auto j = std::make_shared<Job>();
    const std::filesystem::path path = dir_ / (std::string(name) + ".wav"), part = dir_ / (std::string(name) + ".part");
    constexpr size_t kBlock = 32768;
    const size_t n = c->l.size();
    const int ch = c->r.empty() ? 1 : 2;
    for (size_t a = 0; a < n; a += kBlock * 4)
        tasks_.push_back([=] {
            for (size_t i = a; i < std::min(n, a + kBlock * 4); ++i) j->top = std::max({j->top, std::fabs(c->l[i]), ch == 2 ? std::fabs(c->r[i]) : 0.f});
        });
    tasks_.push_back([=] {
        j->gain = j->top > 0 ? peak / j->top : 1;
        std::error_code ignore;
        std::filesystem::create_directories(part.parent_path(), ignore);
        j->f = _wfopen(part.c_str(), L"wb");  // not fopen: that can't open a folder with an accent in its name
        if (!j->f) { failed_ = true; return; }
        uint8_t h[44];
        const uint32_t bytes = uint32_t(n * ch * 2);
        const auto u32 = [&](int at, uint32_t v) { std::memcpy(h + at, &v, 4); };
        const auto u16 = [&](int at, uint16_t v) { std::memcpy(h + at, &v, 2); };
        std::memcpy(h, "RIFF", 4), u32(4, 36 + bytes), std::memcpy(h + 8, "WAVEfmt ", 8), u32(16, 16);
        u16(20, 1), u16(22, uint16_t(ch)), u32(24, kRate), u32(28, uint32_t(kRate * ch * 2)), u16(32, uint16_t(ch * 2)), u16(34, 16);
        std::memcpy(h + 36, "data", 4), u32(40, bytes);
        if (std::fwrite(h, 1, 44, j->f) != 44) failed_ = true;
    });
    for (size_t a = 0; a < n; a += kBlock)
        tasks_.push_back([=] {
            if (!j->f) return;
            std::vector<int16_t> s;
            s.reserve(kBlock * ch);
            for (size_t i = a; i < std::min(n, a + kBlock); ++i) {
                s.push_back(int16_t(std::lround(std::clamp(c->l[i] * j->gain, -1.f, 1.f) * 32767)));
                if (ch == 2) s.push_back(int16_t(std::lround(std::clamp(c->r[i] * j->gain, -1.f, 1.f) * 32767)));
            }
            if (std::fwrite(s.data(), 2, s.size(), j->f) != s.size()) failed_ = true;
        });
    tasks_.push_back([=] {
        if (!j->f) return;
        if (std::fclose(j->f)) failed_ = true;
        std::error_code e;
        if (!failed_) std::filesystem::rename(part, path, e);  // replaces an old one
        if (failed_ || e) failed_ = true, std::filesystem::remove(part, e);
    });
}

// ---- the effects -------------------------------------------------------------------------------------------------------
// All of them are in D minor, like the song, so a chime over the radio never sounds wrong.
void Studio::queueEffects() {
    // A sound made in one go, and one made of several parts, each a task of its own (one part must stay under about 3 ms).
    const auto parts = [this](const char* name, float seconds, float peak, std::vector<std::function<void(Clip&)>> makes, bool loop = false) {
        auto c = std::make_shared<Clip>(seconds, false, loop);
        for (auto& make : makes) tasks_.push_back([c, make] { make(*c); });
        save(c, name, peak);
    };
    const auto one = [&](const char* name, float seconds, float peak, std::function<void(Clip&)> make, bool loop = false) { parts(name, seconds, peak, {make}, loop); };
    // 3, 2, 1: short and plain, so GO stands out
    one("count", 0.22f, 0.6f, [](Clip& c) {
        Sine a, b;
        for (size_t i = 0; i < c.l.size(); ++i) {
            const float t = float(i) / kRate;
            const float v = env(t, 0.003f, 0.05f, 0.22f) * (a.next(hz(74)) + 0.3f * b.next(hz(86)));
            c.add(i, v, v);
        }
    });
    // GO: an octave higher, a full chord, and a breath of noise
    parts("go", 0.9f, 0.8f, {
        [](Clip& c) { bell(c, 0, 74, 0.4f, 0.16f, 0.9f, 1.2f, 2.f); }, [](Clip& c) { bell(c, 0, 81, 0.4f, 0.16f, 0.9f, 1.2f, 2.f); },
        [](Clip& c) { bell(c, 0, 86, 0.4f, 0.16f, 0.9f, 1.2f, 2.f); }, [](Clip& c) { bell(c, 0, 93, 0.3f, 0.16f, 0.9f, 1.2f, 2.f); },
        [](Clip& c) { whoosh(c, 0, 0.35f, 1500, 7000, 1.2f, 0.5f, 7, [](float x) { return (1 - x) * (1 - x); }); }});
    // gate_1 .. gate_8: each gate plays the next one, and after gate_8 it starts again. No file can change its pitch while it plays, so
    // there are eight.
    static const float kScale[8] = {69, 72, 74, 77, 79, 81, 84, 86};  // A C D F G A C D: five notes that always fit
    for (int g = 0; g < 8; ++g) {
        char name[16];
        std::snprintf(name, sizeof name, "gate_%d", g + 1);
        one(name, 0.7f, 0.65f, [g](Clip& c) {
            bell(c, 0.f, kScale[g], 0.7f, 0.10f, 0.6f);
            bell(c, 0.07f, kScale[g] + 12, 0.45f, 0.12f, 0.6f, 1.2f);
        });
    }
    {
        static const float kLast[5] = {74, 77, 81, 86, 93};
        std::vector<std::function<void(Clip&)>> notes;
        for (int i = 0; i < 5; ++i) notes.push_back([i](Clip& c) { bell(c, 0.075f * i, kLast[i], i == 4 ? 0.35f : 0.5f, 0.28f, 1.2f, 1.6f, 2.f); });
        parts("gate_last", 1.6f, 0.8f, notes);
    }
    // split_good, split_bad: up is faster than the ghost, down is slower
    one("split_good", 0.35f, 0.5f, [](Clip& c) { bell(c, 0, 81, 0.5f, 0.05f, 0.2f, 0.8f, 2.f), bell(c, 0.09f, 86, 0.5f, 0.07f, 0.25f, 0.8f, 2.f); });
    one("split_bad", 0.35f, 0.5f, [](Clip& c) { bell(c, 0, 77, 0.5f, 0.05f, 0.2f, 0.8f, 2.f), bell(c, 0.09f, 72, 0.5f, 0.07f, 0.25f, 0.8f, 2.f); });
    // The next gate hums, so you can hear where it is. Every wave fits the one second a whole number of times: no seam.
    one("beacon", 1.f, 0.5f, [](Clip& c) {
        for (size_t i = 0; i < c.l.size(); ++i) {
            const float t = float(i) / kRate;
            const float swell = 0.5f - 0.5f * std::cos(kTau * t);                          // once a second
            const float hum = std::sin(kTau * 147 * t) + 0.5f * std::sin(kTau * 220 * t) + 0.25f * std::sin(kTau * 441 * t);
            const float ping = std::sin(kTau * 880 * t) * std::min(1.f, t / 0.004f) * std::pow(0.5f, t / 0.06f);
            const float v = 0.35f * hum * (0.4f + 0.6f * swell) + 0.4f * ping;
            c.add(i, v, v);
        }
    }, true);
    {
        auto c = std::make_shared<Clip>(1.8f);
        tasks_.push_back([=] { whoosh(*c, 0, 1.8f, 350, 5200, 1.1f, 1.f, 11, [](float x) { return std::min(1.f, x / 0.04f) * (1 - x); }); });
        tasks_.push_back([=] {
            Sine sub;
            for (size_t i = 0; i < c->l.size(); ++i) {
                const float x = float(i) / c->l.size();
                const float v = 0.22f * std::min(1.f, x / 0.01f) * (1 - x) * (1 - x) * std::tanh(2 * sub.next(48 + 60 * x));
                c->add(i, v, v);
            }
        });
        save(c, "nitro", 0.8f);
    }
    // A car that just misses you: it falls in pitch as it passes
    one("near_miss", 0.4f, 0.6f, [](Clip& c) {
        whoosh(c, 0, 0.4f, 2400, 450, 2.2f, 1.f, 23, [](float x) { return std::exp(-std::pow((x - 0.35f) / 0.17f, 2.f)) * std::min(1.f, (1 - x) / 0.05f); });
        bell(c, 0.05f, 93, 0.10f, 0.04f, 0.3f, 0.5f, 2.f);
    });
    one("wrong_way", 0.5f, 0.55f, [](Clip& c) { brass(c, 0, 53, 0.6f, 0.2f), brass(c, 0.25f, 52, 0.6f, 0.24f); });
    one("shutter", 0.16f, 0.6f, [](Clip& c) {
        const auto snap = [](float x) { return std::pow(1 - x, 6.f); };
        whoosh(c, 0, 0.05f, 4500, 2500, 1, 1, 31, snap), whoosh(c, 0.08f, 0.07f, 3000, 1500, 1, 0.8f, 32, snap);
    });
    one("ui_move", 0.05f, 0.25f, [](Clip& c) { bell(c, 0, 86, 0.5f, 0.008f, 0.05f, 0.5f, 2.f); });
    one("ui_ok", 0.14f, 0.35f, [](Clip& c) { bell(c, 0, 81, 0.5f, 0.02f, 0.08f, 0.5f, 2.f), bell(c, 0.05f, 86, 0.5f, 0.025f, 0.09f, 0.5f, 2.f); });

    // Win: short short short LONG, over a chord that turns from minor to major at the end
    {
        auto c = std::make_shared<Clip>(3.f);
        struct N { float at, len; float m[4]; };
        static const N kWin[] = {{0, .13f, {69, 74, 77, 0}}, {.17f, .13f, {69, 74, 77, 0}}, {.34f, .13f, {70, 74, 79, 0}},
                                 {.51f, .4f, {72, 77, 81, 0}}, {.95f, .22f, {72, 76, 79, 0}}, {1.2f, 1.5f, {74, 78, 81, 86}}};
        for (const N& n : kWin) for (float m : n.m) if (m > 0) tasks_.push_back([=] { brass(*c, n.at, m, 0.4f, n.len); });
        for (int i = 0; i < 6; ++i) tasks_.push_back([=] { bell(*c, 1.2f + 0.08f * i, 86.f + (i % 3 == 0 ? 0 : i % 3 == 1 ? 4 : 7) + 12 * (i / 3), 0.10f, 0.2f, 1.1f); });
        save(c, "win", 0.8f);
    }
    {
        struct N { float at, midi, len; };
        static const N kLose[] = {{0, 69, .28f}, {.32f, 67, .28f}, {.64f, 65, .28f}, {.96f, 62, .85f}, {.96f, 57, .85f}};
        std::vector<std::function<void(Clip&)>> notes;
        for (const N& n : kLose) notes.push_back([n](Clip& c) { brass(c, n.at, n.midi, 0.5f, n.len); });
        parts("lose", 1.9f, 0.6f, notes);
    }

    // The crowd: 26 people who each call "woo" at their own time, 90 claps, and a bed of breath. What rings past the end goes on at the start
    {
        auto c = std::make_shared<Clip>(5.f, false, true);
        for (int p = 0; p < 26; ++p)
            tasks_.push_back([=] {
                Noise z(100 + p);
                Saw s;
                Filter mouth, mouth2;
                const float len = z.in(0.7f, 1.8f), base = z.in(190, 420), rise = z.in(1.15f, 1.6f), wob = z.in(4.5f, 6.5f), vol = z.in(0.25f, 0.6f);
                const size_t o = smp(z.in(0, 5)), n = smp(len);
                mouth.set(z.in(550, 900), 4), mouth2.set(z.in(1100, 1900), 5);
                for (size_t i = 0; i < n; ++i) {
                    const float t = float(i) / kRate, x = float(i) / n;
                    const float v0 = s.next(base * (1 + (rise - 1) * std::sin(3.14159f * std::min(1.f, x * 1.3f))) * (1 + 0.02f * std::sin(kTau * wob * t))) + 0.5f * z.next();
                    mouth.in(v0), mouth2.in(v0);
                    const float v = vol * std::sin(3.14159f * x) * (mouth.band + 0.5f * mouth2.band);
                    c->add(o + i, v, v);
                }
            });
        for (int p = 0; p < 6; ++p)
            tasks_.push_back([=] {
                Noise z(200 + p);
                for (int k = 0; k < 15; ++k) whoosh(*c, z.in(0, 5), 0.03f, z.in(900, 1500), 900, 1.5f, z.in(0.3f, 0.9f), uint32_t(300 + p * 15 + k), [](float x) { return std::pow(1 - x, 4.f); });
            });
        for (int p = 0; p < 5; ++p)  // the bed: five pieces that fade into each other in a circle
            tasks_.push_back([=] {
                Noise z(9 + p);
                Filter f;
                f.set(1000, 0.7f);
                const size_t o = smp(float(p)), n = smp(1.5f), x = smp(0.5f);
                for (size_t i = 0; i < n; ++i) {
                    f.in(z.next());
                    const float fade = i < x ? std::sqrt(float(i) / x) : i >= n - x ? std::sqrt(float(n - i) / x) : 1;
                    c->add(o + i, 0.22f * f.band * fade, 0.22f * f.band * fade);
                }
            });
        save(c, "crowd", 0.6f);
    }
    // The ghost's engine at three speeds. The addon plays all three and turns them up and down with the speed: that sounds
    // like one engine that revs. Whole waves in one second again: no seam.
    static const int kRevs[3] = {55, 92, 150};
    for (int e = 0; e < 3; ++e) {
        char name[16];
        std::snprintf(name, sizeof name, "engine_%d", e + 1);
        auto c = std::make_shared<Clip>(1.f, false, true);
        for (int h = 1; h <= 10; ++h)
            tasks_.push_back([=] {
                Sine s;
                s.p = std::fmod(h * h * 0.11f, 1.f);
                const float vol = (h % 2 ? 0.6f : 1.f) / (h * 0.8f + 0.6f);
                for (size_t i = 0; i < c->l.size(); ++i) c->l[i] += vol * s.next(float(kRevs[e] * h));
            });
        tasks_.push_back([=] {
            for (size_t i = 0; i < c->l.size(); ++i) {
                const float t = float(i) / kRate;
                const float v = c->l[i] * (1 + 0.25f * std::sin(kTau * 11 * t));                            // the lumps of an engine
                c->l[i] = std::tanh(v * 1.1f) + 0.10f * std::sin(kTau * float(kRevs[e] * 12) * t) * (1 + std::sin(kTau * 3 * t));  // the ghost's shimmer
            }
        });
        save(c, name, 0.6f);
    }
}

// ---- the song: "Causeway" --------------------------------------------------------------------------------------------
// 112 beats a minute, 24 bars, 51.4 seconds, D minor. A bar is exactly 94,500 samples, so bar 25 is bar 1 again.
namespace {
constexpr int kBars = 24;
constexpr size_t kBar = 94500;
size_t stepAt(int bar, float step) { return size_t(bar) * kBar + size_t(step * kBar / 16 + 0.5f); }  // 16 steps a bar

struct Chord { float bass; float pad[4]; };
const Chord kDm = {38, {60, 64, 65, 69}}, kBb = {34, {58, 62, 65, 69}}, kGm = {31, {58, 62, 65, 69}}, kA = {33, {57, 61, 64, 67}},
            kF = {29, {57, 60, 65, 67}}, kC = {28, {55, 60, 64, 67}};
const Chord* const kSong[kBars] = {&kDm, &kBb, &kGm, &kA, &kDm, &kBb, &kGm, &kA,   // the ride
                                   &kF,  &kC,  &kDm, &kBb, &kF, &kC, &kGm, &kA,    // the tune
                                   &kDm, &kBb, &kGm, &kA,  &kDm, &kBb, &kGm, &kA}; // a breath, then back up
bool kickIn(int bar) { return bar < 16 || bar >= 20; }

struct Tune { int bar; float step, len, midi; };
const Tune kTune[] = {
    {8, 0, 3, 69},  {8, 3, 3, 72},  {8, 6, 6, 77},  {8, 12, 4, 76},  {9, 0, 6, 79},  {9, 6, 2, 76},   {9, 8, 6, 72},   {9, 14, 2, 74},
    {10, 0, 3, 77}, {10, 3, 3, 76}, {10, 6, 6, 74}, {10, 12, 4, 69}, {11, 0, 10, 74}, {11, 10, 2, 72}, {11, 12, 4, 70},
    {12, 0, 3, 69}, {12, 3, 3, 72}, {12, 6, 6, 77}, {12, 12, 4, 79}, {13, 0, 6, 81}, {13, 6, 2, 79},  {13, 8, 8, 76},
    {14, 0, 3, 82}, {14, 3, 3, 81}, {14, 6, 4, 79}, {14, 10, 2, 77}, {14, 12, 4, 74}, {15, 0, 8, 76},  {15, 8, 8, 73},
    {16, 0, 12, 74}, {17, 0, 8, 77}, {17, 8, 8, 74}, {18, 0, 12, 79}, {19, 0, 14, 76}};

// The kick pushes everything else down for a moment. That pumping is most of what makes it drive.
float duck(size_t at) {
    at %= kBar * kBars;
    if (!kickIn(int(at / kBar))) return 1;
    const float t = float(at % (kBar / 4)) / kRate;
    return 1 - 0.65f * std::exp(-t / 0.11f) * std::min(1.f, t / 0.002f);
}
// Echoes: the same note again three steps later, softer, left and right in turn
void put(Clip& c, size_t at, const std::vector<float>& v, float left, float right, float echo) {
    for (size_t i = 0; i < v.size(); ++i) {
        const float d = v[i] * duck(at + i);
        c.add(at + i, d * left, d * right);
    }
    float g = echo;
    for (int k = 1; k <= 4 && echo > 0; ++k, g *= 0.5f) {
        const size_t o = at + size_t(k * 3) * kBar / 16;
        for (size_t i = 0; i < v.size(); ++i) {
            const float d = v[i] * g * duck(o + i);
            c.add(o + i, k % 2 ? d : d * 0.25f, k % 2 ? d * 0.25f : d);
        }
    }
}
}  // namespace

void Studio::queueSong() {
    auto c = std::make_shared<Clip>(float(kBar * kBars) / kRate, true, true);
    c->l.resize(kBar * kBars), c->r.resize(kBar * kBars);
    for (int bar = 0; bar < kBars; ++bar) {
        const Chord& ch = *kSong[bar];
        const bool kick = kickIn(bar), breath = bar >= 16 && bar < 20;
        // pads: each note a soft pair of saws, one a little to the left and one a little to the right
        for (int n = 0; n < 4; ++n)
            tasks_.push_back([=] {
                Saw a, b;
                Filter fa, fb;
                a.p = 0.13f * n, b.p = 0.5f + 0.11f * n;
                const float f = hz(ch.pad[n]), len = float(kBar) / kRate + 0.35f, open = breath ? 1500.f : bar >= 20 ? 700.f + 400.f * (bar - 20) : 900.f;
                fa.set(open, 0.7f), fb.set(open, 0.7f);
                const size_t o = stepAt(bar, 0), count = smp(len);
                for (size_t i = 0; i < count; ++i) {
                    const float t = float(i) / kRate, e = std::min(1.f, t / 0.25f) * std::clamp((len - t) / 0.35f, 0.f, 1.f) * (breath ? 0.095f : 0.055f) * duck(o + i);
                    fa.in(a.next(f * 0.9965f)), fb.in(b.next(f * 1.0035f));
                    c->add(o + i, e * (fa.low + 0.35f * fb.low), e * (fb.low + 0.35f * fa.low));
                }
            });
        // bass: eight notes a bar, every third one an octave up
        if (!breath)
            for (int s = 0; s < 16; s += 2)
                tasks_.push_back([=] {
                    Saw a;
                    Sine sub;
                    Filter lp;
                    const float f = hz(ch.bass + (s == 6 || s == 14 ? 12 : 0)), len = 0.24f;
                    std::vector<float> v(smp(len));
                    for (size_t i = 0; i < v.size(); ++i) {
                        const float t = float(i) / kRate;
                        if (i % 16 == 0) lp.set(180 + 1500 * std::pow(0.5f, t / 0.05f), 1.6f);
                        lp.in(a.next(f));
                        v[i] = env(t, 0.003f, 0.16f, len) * (0.30f * lp.low + 0.24f * sub.next(f));
                    }
                    put(*c, stepAt(bar, float(s)), v, 1, 1, 0);
                });
        // the little running notes, from bar 5 on
        if (bar >= 4)
            for (int s = 0; s < 16; s += (bar < 8 || breath) ? 2 : 1) {
                if (s % 8 == 5) continue;  // a hole now and then lets it breathe
                tasks_.push_back([=] {
                    static const int kOrder[8] = {0, 2, 1, 3, 2, 3, 1, 2};
                    Saw a, b;
                    Filter lp;
                    const float f = hz(ch.pad[kOrder[s % 8]] + (s % 4 == 2 ? 24.f : 12.f)), len = 0.16f;
                    std::vector<float> v(smp(len));
                    a.p = 0, b.p = 0.35f;
                    for (size_t i = 0; i < v.size(); ++i) {
                        const float t = float(i) / kRate;
                        if (i % 16 == 0) lp.set(700 + 2600 * std::pow(0.5f, t / 0.03f), 1.2f);
                        lp.in(a.next(f) - b.next(f));  // two saws, one upside down: a hollow, reedy tone
                        v[i] = 0.075f * env(t, 0.002f, 0.045f, len) * lp.low;
                    }
                    const float side = s % 2 ? 0.7f : 1.f;
                    put(*c, stepAt(bar, float(s)), v, side, 1.7f - side, 0.4f);
                });
            }
        // drums
        if (kick)
            for (int b = 0; b < 4; ++b)
                tasks_.push_back([=] {
                    float p = 0;
                    const size_t o = stepAt(bar, b * 4.f), n = smp(0.32f);
                    for (size_t i = 0; i < n; ++i) {
                        const float t = float(i) / kRate;
                        p += (46 + 130 * std::exp(-t / 0.028f)) / kRate;  // it falls from 176 to 46 Hz in a blink: that's a kick
                        const float v = 0.62f * env(t, 0.001f, 0.085f, 0.32f) * std::sin(kTau * p);
                        c->add(o + i, v, v);
                    }
                });
        const auto snare = [=](float step, float vol) {
            tasks_.push_back([=] {
                Noise z(uint32_t(bar * 16 + step + 40));
                Filter hp;
                Sine tone;
                hp.set(1700, 0.8f);
                const size_t o = stepAt(bar, step), n = smp(0.25f);
                for (size_t i = 0; i < n; ++i) {
                    const float t = float(i) / kRate;
                    hp.in(z.next());
                    const float v = vol * (0.26f * env(t, 0.001f, 0.05f, 0.25f) * hp.high + 0.3f * env(t, 0.001f, 0.025f, 0.25f) * tone.next(190));
                    c->add(o + i, v, v);
                }
            });
        };
        if (!breath) snare(4, 1), snare(12, 1);
        if (bar == 23) for (int s = 8; s < 16; ++s) if (s != 12) snare(float(s), 0.25f + 0.07f * (s - 8));  // the roll back into bar 1
        if (bar % 8 != 0 || bar == 0 || bar == 8)
            tasks_.push_back([=] {
                Noise z(uint32_t(bar + 900));
                Filter hp;
                hp.set(7500, 0.8f);
                for (int s = 0; s < 16; ++s) {
                    const bool open = s % 4 == 2;
                    if (breath && s % 4 != 2) continue;
                    const float len = open ? 0.13f : 0.045f, vol = (open ? 0.11f : s % 4 == 0 ? 0.035f : 0.055f) * (breath ? 0.5f : 1.f);
                    const size_t o = stepAt(bar, float(s)), n = smp(len);
                    for (size_t i = 0; i < n; ++i) {
                        hp.in(z.next());
                        const float v = vol * env(float(i) / kRate, 0.001f, len * 0.3f, len) * hp.high;
                        c->add(o + i, v * 0.85f, v * 1.15f);
                    }
                }
            });
        if (bar == 0 || bar == 8 || bar == 16)
            tasks_.push_back([=] {  // a crash at the top of each part: it also hides the join when the radio starts the song again
                Noise z(uint32_t(bar + 7));
                Filter hp;
                hp.set(4200, 0.7f);
                const size_t o = stepAt(bar, 0), n = smp(1.6f);
                for (size_t i = 0; i < n; ++i) {
                    hp.in(z.next());
                    const float v = 0.13f * env(float(i) / kRate, 0.002f, 0.3f, 1.6f) * hp.high;
                    c->add(o + i, v, v * 0.9f);
                }
            });
    }
    for (const Tune& t : kTune) {
        const float len = t.len * kBar / 16 / kRate + 0.08f;
        auto v = std::make_shared<std::vector<float>>(smp(len));
        tasks_.push_back([=] {  // play the note ...
            Saw a;
            Sine b, wob;
            Filter lp;
            lp.set(2400, 0.8f);
            const float f = hz(t.midi), vol = t.bar < 16 ? 0.13f : 0.11f;
            for (size_t i = 0; i < v->size(); ++i) {
                const float s = float(i) / kRate, bend = 1 + 0.004f * std::min(1.f, s / 0.3f) * wob.next(5.2f);
                lp.in(0.6f * a.next(f * bend) + 0.8f * b.next(f * bend));
                (*v)[i] = vol * lp.low * std::min(1.f, s / 0.012f) * std::clamp((len - s) / 0.08f, 0.f, 1.f) * (0.65f + 0.35f * std::pow(0.5f, s / 0.2f));
            }
        });
        tasks_.push_back([=] { put(*c, stepAt(t.bar, t.step), *v, 0.95f, 0.95f, 0.32f); });  // ... and mix it in, with its echoes
    }
    // Round off the few loudest peaks, so the whole can be louder without cracking
    for (size_t a = 0; a < kBar * kBars; a += kBar / 4)
        tasks_.push_back([=] {
            for (size_t i = a; i < a + kBar / 4; ++i) c->l[i] = std::tanh(1.5f * c->l[i]), c->r[i] = std::tanh(1.5f * c->r[i]);
        });
    save(c, "radio/01 Causeway", 0.8f);
}
}  // namespace synth
