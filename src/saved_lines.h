// Kerosene - saved loadouts written by 0.13.0 to 0.14.5, read back right. No game here: tests/saved_loadouts_test.cpp.
//
// 0.15.0 (#413): those versions cut a loadout's line at 1,023 bytes, line break and all (text_format.h), so the next
// loadout's "slot.N=" follows on the same line. The cut is always at that byte, so the two are told apart for certain:
// the next loadout is read again, and the cut one keeps every part written whole (the last one can be half a number).
// The parts past the cut were never written: only saving that loadout again brings them back.
#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace savedlines {
constexpr size_t kCut = 1023;

// Whether s ends in a whole number of the file: "=" or "," or "|" and its 8 hex digits.
inline bool wholeEnd(const std::string& s) {
    if (s.size() < 9) return false;
    const char before = s[s.size() - 9];
    return (before == '=' || before == ',' || before == '|') &&
           s.find_first_not_of("0123456789ABCDEF", s.size() - 8) == std::string::npos;
}
// A cut line back to the last part written whole.
inline std::string trimCut(std::string s) {
    if (wholeEnd(s)) return s;
    const size_t end = s.find_last_of(",;|");
    if (end != std::string::npos) s.erase(s[end] == '|' ? end + 1 : end);
    return s;
}
// One line of the file ("slot.N=..."): the loadouts on it. *cut (if given) goes up by those that ended at the cut.
inline std::vector<std::string> split(std::string line, int* cut = nullptr) {
    std::vector<std::string> out;
    while (line.size() > kCut && line.compare(0, 5, "slot.") == 0 && line.compare(kCut, 5, "slot.") == 0) {
        out.push_back(trimCut(line.substr(0, kCut)));
        line.erase(0, kCut);
        if (cut) ++*cut;
    }
    if (line.size() == kCut && line.compare(0, 5, "slot.") == 0 && !wholeEnd(line)) {  // the last one of the file
        line = trimCut(line);
        if (cut) ++*cut;
    }
    out.push_back(line);
    return out;
}
}  // namespace savedlines
