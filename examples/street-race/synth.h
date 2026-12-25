// A tiny synthesizer: it makes every sound of the race, so the addon ships no files.
// Plain C++17 (only _wfopen is Windows' own), no Kerosene: you can copy this file into anything.
//
// Everything is cut into small TASKS (one note, one drum hit, one block of the file). A game waits while your code runs, and
// the whole job takes over half a second: do it at once and the game freezes. Call work(2.0) in your tick instead: 2 ms a frame.
#pragma once
#include <functional>
#include <deque>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace synth {
constexpr int kRate = 44100;          // samples a second
constexpr float kTau = 6.2831853f;

// A sound being made. Mono: r stays empty. loop: what rings past the end comes back at the start, so the loop has no seam.
struct Clip {
    std::vector<float> l, r;
    bool loop = false;
    Clip(float seconds, bool stereo = false, bool loops = false);
    void add(size_t at, float left, float right) {
        const size_t n = l.size();
        if (at >= n) { if (!loop) return; at %= n; }
        if (r.empty()) l[at] += (left + right) * 0.5f;
        else l[at] += left, r[at] += right;
    }
};

class Studio {
public:
    explicit Studio(const char* utf8Folder) : dir_(std::filesystem::u8path(utf8Folder)) {}  // get_data_dir's answer
    void queueEffects();                 // the short ones, 2.3 MB
    void queueSong();                    // the 51-second track, 9 MB
    bool work(double milliseconds);      // false when all is done
    int left() const { return int(tasks_.size()); }
    bool failed() const { return failed_; }  // a file couldn't be written (disk full, no rights)
    double longestTask = 0;              // ms, to check that no task is too big
private:
    using Task = std::function<void()>;
    void save(std::shared_ptr<Clip> c, const char* name, float peak);
    std::deque<Task> tasks_;
    std::filesystem::path dir_;
    bool failed_ = false;
};
}  // namespace synth
