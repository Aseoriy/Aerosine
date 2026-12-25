// Kerosene - a number row's Left, Right and Enter (src/row_step.h), as any range an addon can ask for.
//   cl /std:c++17 /EHsc tests\row_step_test.cpp
#include "../src/row_step.h"

#include <cfloat>
#include <climits>
#include <cstdio>

using namespace rowstep;
int g_fail = 0;
void check(bool ok, const char* what) { if (!ok) ++g_fail, std::printf("FAIL  %s\n", what); }

int main() {
    check(stepInt(5, 1, 2, 0, 10) == 7 && stepInt(5, -1, 10, 0, 10) == 0 && stepInt(9, 1, 2, 0, 10) == 10, "whole numbers step and stop at the ends");
    check(stepInt(INT_MAX, 1, 1, INT_MIN, INT_MAX) == INT_MAX && stepInt(INT_MIN, -1, INT_MAX, INT_MIN, INT_MAX) == INT_MIN, "the widest range doesn't wrap around");
    check(lastInt(INT_MAX, 1, INT_MAX) && lastInt(9, 2, 10) && !lastInt(8, 2, 10), "the last step is known, at the widest too");
    float f = 0;
    for (int i = 0; i < 10; ++i) f = stepFloat(f, 1, 0.1f, 0, 1);
    check(f == 1 && lastFloat(f, 0.1f, 1) && stepFloat(f, kToStart, 0.1f, 0, 1) == 0, "0.1 ten times is 1, and Enter goes back");
    check(stepFloat(0.5f, -1, 0.25f, 0, 1) == 0.25f && stepFloat(0, -1, 0.25f, 0, 1) == 0, "down, and stop");
    check(stepFloat(0, 1, 0.5f, -FLT_MAX, FLT_MAX) == 0.5f && stepFloat(0.5f, -1, 0.5f, -FLT_MAX, FLT_MAX) == 0, "the widest range counts from the value");
    check(stepFloat(100, 1, 1, -1e9f, 1e9f) == 101, "and a wide one");
    check(std::isfinite(stepFloat(FLT_MAX, 1, FLT_MAX, -FLT_MAX, FLT_MAX)), "never past the end");
    check(share(0, INT_MIN, INT_MAX) > 0.49f && share(0, INT_MIN, INT_MAX) < 0.51f && share(0, -FLT_MAX, FLT_MAX) == 0.5f && share(1, 1, 1) == 0, "the bar");
    if (!g_fail) std::printf("row_step_test: all passed\n");
    return g_fail != 0;
}
