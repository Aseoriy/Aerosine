// Normalization for search only. Never change the text used as a row key or model ID.
#pragma once
#include "core.h"

namespace searchtext {

inline std::string fold(const std::string& text) {
    // Treat I, i, dotted capital I and dotless i alike even with a non-Turkish keyboard.
    // Handle a pasted combining dot too. Keep the common ASCII path free of OS calls.
    std::string out;
    out.reserve(text.size());
    bool nonAscii = false;
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned char c = text[i];
        if (c == 0xC4 && i + 1 < text.size() && (text[i+1] == '\xB0' || text[i+1] == '\xB1')) {
            c = 'i';
            ++i;
        } else if (c == 0xCC && i + 1 < text.size() && text[i+1] == '\x87' && !out.empty() && out.back() == 'i') {
            ++i;
            continue;
        }
        nonAscii |= c >= 0x80;
        out += char(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
    }
#ifdef _WIN32
    if (nonAscii) {
        const std::wstring w = util::toWide(out);
        const int n = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, w.data(), int(w.size()),
                                    nullptr, 0, nullptr, nullptr, 0);
        if (n > 0) {
            std::wstring lowered(size_t(n), L'\0');
            if (LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, w.data(), int(w.size()),
                              lowered.data(), n, nullptr, nullptr, 0) == n)
                return util::toUtf8(lowered);
        }
    }
#endif
    return out;
}

inline std::vector<std::string> terms(const std::string& folded) {
    std::vector<std::string> result;
    for (size_t start = folded.find_first_not_of(" \t"); start != std::string::npos;) {
        const size_t end = folded.find_first_of(" \t", start);
        result.push_back(folded.substr(start, end - start));
        start = folded.find_first_not_of(" \t", end);
    }
    return result;
}

}  // namespace searchtext
