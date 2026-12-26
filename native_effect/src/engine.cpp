#include "rysound/engine.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

static_assert(__atomic_always_lock_free(sizeof(uint32_t), nullptr),
              "RySound DSP requires lock-free 32-bit atomics on audio callbacks");
static_assert(alignof(rysound_state_t) >= alignof(uint32_t),
              "RySound DSP state must be naturally aligned for 32-bit atomics");

namespace {
constexpr float kDefaultGain = 1.0f;
constexpr float kDefaultCeiling = 0.98f;

uint32_t float_bits(float value) {
    uint32_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value), "float must be 32-bit");
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}
float bits_float(uint32_t bits) {
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}
uint32_t atomic_load_bits(const uint32_t* value) {
    return __atomic_load_n(value, __ATOMIC_RELAXED);
}
void atomic_store_bits(uint32_t* target, uint32_t value) {
    __atomic_store_n(target, value, __ATOMIC_RELAXED);
}

rysound_state_t g_legacy_state{float_bits(kDefaultGain), float_bits(kDefaultCeiling)};
}

extern "C" {
uint32_t rysound_abi_version(void) { return 0x00010000u; }

void rysound_state_init(rysound_state_t* state) {
    if (!state) return;
    atomic_store_bits(&state->gain_bits, float_bits(kDefaultGain));
    atomic_store_bits(&state->ceiling_bits, float_bits(kDefaultCeiling));
}

int rysound_state_set_gain(rysound_state_t* state, float db) {
    if (!state || !std::isfinite(db) || db < -24.0f || db > 12.0f) return -1;
    atomic_store_bits(&state->gain_bits, float_bits(std::pow(10.0f, db / 20.0f)));
    return 0;
}

int rysound_state_set_limiter(rysound_state_t* state, float ceiling) {
    if (!state || !std::isfinite(ceiling) || ceiling <= 0.05f || ceiling > 1.0f)
        return -1;
    atomic_store_bits(&state->ceiling_bits, float_bits(ceiling));
    return 0;
}

int rysound_state_process(rysound_state_t* state, float* samples,
                          uint32_t frames, uint32_t channels) {
    if (!state || !samples || !frames || !channels || channels > 8) return -1;
    const float gain = bits_float(atomic_load_bits(&state->gain_bits));
    const float ceiling = bits_float(atomic_load_bits(&state->ceiling_bits));
    if (!std::isfinite(gain) || !std::isfinite(ceiling) ||
        gain <= 0.0f || ceiling <= 0.05f || ceiling > 1.0f) return -1;

    const float knee_start = ceiling * 0.90f;
    const float knee_width = ceiling - knee_start;
    const uint64_t count = uint64_t(frames) * channels;
    for (uint64_t i = 0; i < count; ++i) {
        if (!std::isfinite(samples[i])) {
            samples[i] = 0.0f;
            continue;
        }
        const float value = samples[i] * gain;
        const float magnitude = std::fabs(value);
        if (magnitude <= knee_start) {
            samples[i] = value;
        } else {
            const float over = magnitude - knee_start;
            const float limited = knee_start + (over / (1.0f + over / knee_width));
            samples[i] = std::copysign(std::min(limited, ceiling), value);
        }
    }
    return 0;
}

void rysound_state_reset(rysound_state_t* state) {
    rysound_state_init(state);
}

int rysound_set_gain(float db) {
    return rysound_state_set_gain(&g_legacy_state, db);
}
int rysound_set_limiter(float ceiling) {
    return rysound_state_set_limiter(&g_legacy_state, ceiling);
}
int rysound_process(float* samples, uint32_t frames, uint32_t channels) {
    return rysound_state_process(&g_legacy_state, samples, frames, channels);
}
void rysound_reset(void) {
    rysound_state_reset(&g_legacy_state);
}
}
