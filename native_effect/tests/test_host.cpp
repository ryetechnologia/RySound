#include "rysound/engine.h"
#include <cassert>
#include <cmath>
#include <limits>
int main() {
    assert(rysound_abi_version() == 0x00010000u);
    rysound_reset();

    float x[] = {0.5f, -0.5f, 2.0f, -2.0f};
    assert(rysound_set_gain(0.0f) == 0);
    assert(rysound_set_limiter(0.8f) == 0);
    assert(rysound_process(x, 2, 2) == 0);
    assert(std::fabs(x[0] - 0.5f) < 0.0001f);
    assert(std::fabs(x[2] - 0.8f) < 0.0001f);
    assert(std::fabs(x[3] + 0.8f) < 0.0001f);

    assert(rysound_set_gain(-24.0f) == 0);
    assert(rysound_set_gain(12.0f) == 0);
    assert(rysound_set_gain(12.01f) == -1);
    assert(rysound_set_gain(-24.01f) == -1);
    assert(rysound_set_gain(std::numeric_limits<float>::quiet_NaN()) == -1);
    assert(rysound_set_limiter(0.05f) == -1);
    assert(rysound_set_limiter(1.01f) == -1);
    assert(rysound_set_limiter(std::numeric_limits<float>::infinity()) == -1);

    float bad[] = {
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        0.25f
    };
    assert(rysound_set_gain(0.0f) == 0);
    assert(rysound_set_limiter(0.98f) == 0);
    assert(rysound_process(bad, 2, 2) == 0);
    assert(bad[0] == 0.0f && bad[1] == 0.0f && bad[2] == 0.0f);
    assert(std::fabs(bad[3] - 0.25f) < 0.0001f);

    assert(rysound_process(nullptr, 1, 2) == -1);
    assert(rysound_process(x, 0, 2) == -1);
    assert(rysound_process(x, 1, 0) == -1);
    assert(rysound_process(x, 1, 9) == -1);
    rysound_reset();
}
