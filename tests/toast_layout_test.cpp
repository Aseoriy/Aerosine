#include "../src/toast_layout.h"

#include <cmath>
#include <cstdio>

int main() {
    int failures = 0;
    auto check = [&](const char* name, float actual, float expected) {
        if (std::fabs(actual - expected) > 0.01f) {
            std::printf("%s: got %.2f, expected %.2f\n", name, actual, expected);
            ++failures;
        }
    };

    check("16:9 default width", ui::defaultToastWidth(0.25f, 16.f / 9.f, false) * 1920.f, 576.f);
    check("21:9 default width", ui::defaultToastWidth(0.25f, 64.f / 27.f, false) * 2560.f, 576.f);
    check("32:9 default width", ui::defaultToastWidth(0.25f, 32.f / 9.f, false) * 3840.f, 576.f);
    check("32:9 pixel-sized menu", ui::defaultToastWidth(400.f / 3840.f, 32.f / 9.f, true) * 3840.f, 480.f);
    check("32:9 horizontal padding", ui::defaultToastPadding(0.012f, 32.f / 9.f) * 3840.f, 23.04f);
    return failures ? 1 : 0;
}
