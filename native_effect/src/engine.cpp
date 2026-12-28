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
constexpr float kDefaultGainDb = 0.0f;
constexpr float kDefaultCeiling = 0.98f;
constexpr int32_t kGainOffsetCentiDb = 2400;

uint32_t atomic_load(const uint32_t* value) {
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}
void atomic_store(uint32_t* target, uint32_t value) {
    __atomic_store_n(target, value, __ATOMIC_RELEASE);
}
bool valid_gain(float db) {
    return std::isfinite(db) && db >= -24.0f && db <= 12.0f;
}
bool valid_ceiling(float ceiling) {
    return std::isfinite(ceiling) && ceiling > 0.05f && ceiling <= 1.0f;
}
uint32_t pack_params(float gain_db, float ceiling) {
    const auto gain_code = static_cast<uint16_t>(
        static_cast<int32_t>(std::lround(gain_db * 100.0f)) + kGainOffsetCentiDb);
    const auto ceiling_code = static_cast<uint16_t>(
        std::lround(ceiling * 65535.0f));
    return (static_cast<uint32_t>(ceiling_code) << 16) | gain_code;
}
void unpack_params(uint32_t packed, float* gain_db, float* ceiling) {
    const uint16_t gain_code = static_cast<uint16_t>(packed & 0xffffu);
    const uint16_t ceiling_code = static_cast<uint16_t>(packed >> 16);
    if (gain_db) {
        *gain_db = (static_cast<int32_t>(gain_code) - kGainOffsetCentiDb) / 100.0f;
    }
    if (ceiling) {
        *ceiling = static_cast<float>(ceiling_code) / 65535.0f;
    }
}
float gain_linear(float db) {
    return std::pow(10.0f, db / 20.0f);
}
rysound_state_t g_legacy_state{pack_params(kDefaultGainDb, kDefaultCeiling)};
}

extern "C" {
uint32_t rysound_abi_version(void) { return 0x00020000u; }

void rysound_state_init(rysound_state_t* state) {
    if (!state) return;
    atomic_store(&state->params_bits, pack_params(kDefaultGainDb, kDefaultCeiling));
}

int rysound_state_set_params(rysound_state_t* state, float gain_db, float ceiling) {
    if (!state || !valid_gain(gain_db) || !valid_ceiling(ceiling)) return -1;
    __atomic_store_n(&state->params_bits, pack_params(gain_db, ceiling), __ATOMIC_RELEASE);
    return 0;
}

int rysound_state_set_gain(rysound_state_t* state, float db) {
    if (!state || !valid_gain(db)) return -1;
    uint32_t current = atomic_load(&state->params_bits);
    for (;;) {
        float ceiling = kDefaultCeiling;
        unpack_params(current, nullptr, &ceiling);
        const uint32_t desired = pack_params(db, ceiling);
        if (__atomic_compare_exchange_n(&state->params_bits, &current, desired, true,
                                        __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 0;
    }
}

int rysound_state_set_limiter(rysound_state_t* state, float ceiling) {
    if (!state || !valid_ceiling(ceiling)) return -1;
    uint32_t current = atomic_load(&state->params_bits);
    for (;;) {
        float gain_db = kDefaultGainDb;
        unpack_params(current, &gain_db, nullptr);
        const uint32_t desired = pack_params(gain_db, ceiling);
        if (__atomic_compare_exchange_n(&state->params_bits, &current, desired, true,
                                        __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 0;
    }
}

int rysound_state_get_params(const rysound_state_t* state,
                             float* gain_db, float* ceiling) {
    if (!state || (!gain_db && !ceiling)) return -1;
    unpack_params(atomic_load(&state->params_bits), gain_db, ceiling);
    return 0;
}

int rysound_state_process(rysound_state_t* state, float* samples,
                          uint32_t frames, uint32_t channels) {
    if (!state || !samples || !frames || !channels || channels > 8) return -1;
    float gain_db = 0.0f;
    float ceiling = 0.0f;
    unpack_params(atomic_load(&state->params_bits), &gain_db, &ceiling);
    const float gain = gain_linear(gain_db);
    if (!std::isfinite(gain) || !valid_ceiling(ceiling) || gain <= 0.0f) return -1;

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
