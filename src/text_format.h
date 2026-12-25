// Kerosene - printf into a std::string of any length (util::fmt), without the game, so tests/saved_loadouts_test.cpp runs it.
//
// 0.15.0 (#413): util::fmt wrote into 1,024 bytes and cut the rest without a word. A saved loadout is one line with every
// part and finish of every gun (three guns are about 1,350 bytes), so the last guns came back without theirs, and the
// line break went with the cut: the next saved loadout ended up on the same line and was lost too.
#pragma once
#include <cstdarg>
#include <cstdio>
#include <string>

namespace textfmt {
inline std::string vformat(const char* f, va_list ap) {
    char buf[1024];
    va_list again;
    va_copy(again, ap);
    const int n = vsnprintf(buf, sizeof(buf), f, ap);
    std::string out;
    if (n >= 0 && size_t(n) < sizeof(buf)) {
        out.assign(buf, size_t(n));
    } else if (n > 0) {  // longer: once more, into room for all of it
        out.resize(size_t(n) + 1);
        vsnprintf(&out[0], out.size(), f, again);
        out.resize(size_t(n));
    }
    va_end(again);
    return out;
}

// The first CHARS characters of UTF-8 text. What isn't UTF-8 is cut too, at the 4 bytes a character can have.
inline std::string utf8Prefix(const std::string& s, size_t chars) {
    size_t n = 0, i = 0;
    for (; i < s.size() && i < chars * 4; ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80 && n++ == chars) break;
    return s.substr(0, i);
}
}  // namespace textfmt
