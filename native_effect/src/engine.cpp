#include "rysound/engine.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
namespace { std::atomic<float> gain{1.0f}; std::atomic<float> ceiling{0.98f}; }
extern "C" {
uint32_t rysound_abi_version(void) { return 0x00010000u; }
int rysound_set_gain(float db) { if (!std::isfinite(db) || db < -24.0f || db > 12.0f) return -1; gain.store(std::pow(10.0f, db / 20.0f), std::memory_order_relaxed); return 0; }
int rysound_set_limiter(float c) { if (!std::isfinite(c) || c <= 0.05f || c > 1.0f) return -1; ceiling.store(c, std::memory_order_relaxed); return 0; }
int rysound_process(float *p, uint32_t frames, uint32_t channels) {
    if (!p || !frames || !channels || channels > 8) return -1;
    const float g = gain.load(std::memory_order_relaxed);
    const float c = ceiling.load(std::memory_order_relaxed);
    const float knee_start = c * 0.90f;
    const float knee_width = c - knee_start;
    const uint64_t n = uint64_t(frames) * channels;
    for (uint64_t i = 0; i < n; ++i) {
        if (!std::isfinite(p[i])) {
            p[i] = 0.0f;
            continue;
        }
        const float x = p[i] * g;
        const float magnitude = std::fabs(x);
        if (magnitude <= knee_start) {
            p[i] = x;
        } else {
            const float over = magnitude - knee_start;
            const float limited = knee_start + (over / (1.0f + over / knee_width));
            p[i] = std::copysign(std::min(limited, c), x);
        }
    }
    return 0;
}
void rysound_reset(void) { gain.store(1.0f,std::memory_order_relaxed); ceiling.store(0.98f,std::memory_order_relaxed); }
}
