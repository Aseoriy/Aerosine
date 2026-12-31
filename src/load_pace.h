// Kerosene - how much of a shop's lists the game may build in one frame while an Anywhere menu opens. No game here: tests/load_pace_test.cpp.
//
// The game's shop scripts count their work in points and go on in the next frame when a frame's points are used up: slow enough that nobody
// sees it, but behind a garage door it closes first. Here the menu comes where you stand, so 0.15.5 gave each frame 20 times the points
// (10 times for the lists of the other menus), whatever that cost: the mod shop came after a second, and the game stood still for most of it
// (single frames of 100 to 330 ms on a PC with 24 ms a frame). The pace now follows the frames themselves: more points while they stay near
// what they were before the menu was asked for, fewer as soon as they get longer, and never so few that the wait gets long.
#pragma once
#include <algorithm>

namespace loadPace {
// What a frame took before the menu was asked for: the middle one of the last 31, so one hitch says nothing.
class Usual {
public:
    void add(double ms) {
        if (ms <= 0) return;
        at_[next_] = ms;
        next_ = (next_ + 1) % kKept;
        count_ = (std::min)(count_ + 1, int(kKept));
    }
    double ms() const {
        if (count_ < 5) return 33.0;  // not known yet
        double sorted[kKept];
        std::copy(at_, at_ + count_, sorted);
        std::nth_element(sorted, sorted + count_ / 2, sorted + count_);
        return (std::min)((std::max)(sorted[count_ / 2], 4.0), 50.0);
    }

private:
    static constexpr int kKept = 31;
    double at_[kKept] = {};
    int next_ = 0, count_ = 0;
};

struct Limits {
    int least, most;     // points a frame, whatever the frames do
    // The first frame's, and the fewest, for each ms a usual frame takes: with it the wait is about the same at 30 and at 144 frames a second
    double startPerMs, leastPerMs;
};

class Pace {
public:
    // The points of the first frame.
    int start(const Limits& l, double usualMs) {
        l_ = l;
        usual_ = usualMs;
        floor_ = clamp(l.leastPerMs * usualMs);
        points_ = clamp(l.startPerMs * usualMs);
        frames_ = 0;
        sum_ = 0;
        return int(points_);
    }
    // After each frame: how long it took, and how long the menu has been loading. The points of the next one.
    int next(double ms, double seconds) {
        if (ms <= 0) return int(points_);
        // Frames come unevenly (15, 40, 15 ...), so three together are looked at. One that is far too long is answered at once.
        const double top = (std::max)(usual_ * 1.1 + 1.0, usual_ + 3.0);
        if (ms > top * 2.0) {
            points_ *= 0.5;
            frames_ = 0;
            sum_ = 0;
        } else {
            sum_ += ms;
            if (++frames_ == 3) {
                points_ *= sum_ / 3 > top ? 0.8 : 1.25;
                frames_ = 0;
                sum_ = 0;
            }
        }
        // Taking longer than it should (a car with far more parts, frames that were short by chance before): the fewest go up slowly
        const double fewest = seconds > 4.0 ? clamp(floor_ * (1.0 + (seconds - 4.0) * 0.5)) : floor_;
        points_ = (std::min)((std::max)(points_, fewest), double(l_.most));
        return int(points_);
    }
    int points() const { return int(points_); }
    // The menu is there. What it still loads later goes at the pace found so far: while nothing loads every frame is short, and says nothing.
    void settle() { l_.most = int(points_); }

private:
    double clamp(double p) const { return (std::min)((std::max)(p, double(l_.least)), double(l_.most)); }
    Limits l_{1, 1, 0, 0};
    double usual_ = 33.0, floor_ = 1, points_ = 1, sum_ = 0;
    int frames_ = 0;
};
}  // namespace loadPace
