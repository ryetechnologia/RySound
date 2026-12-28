#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#if defined(__GNUC__)
#define RYS_EXPORT __attribute__((visibility("default")))
#else
#define RYS_EXPORT
#endif

// One 32-bit atomic snapshot: gain is quantized to 0.01 dB and limiter
// ceiling to unsigned Q0.16. This keeps paired updates coherent on ARMv7
// without 64-bit atomics or locks in the real-time callback.
typedef struct rysound_state {
    uint32_t params_bits;
} rysound_state_t;

RYS_EXPORT uint32_t rysound_abi_version(void);
RYS_EXPORT void rysound_state_init(rysound_state_t *state);
RYS_EXPORT int rysound_state_set_gain(rysound_state_t *state, float gain_db);
RYS_EXPORT int rysound_state_set_limiter(rysound_state_t *state, float ceiling);
RYS_EXPORT int rysound_state_set_params(rysound_state_t *state, float gain_db,
                                        float ceiling);
RYS_EXPORT int rysound_state_get_params(const rysound_state_t *state,
                                        float *gain_db, float *ceiling);
RYS_EXPORT int rysound_state_process(rysound_state_t *state, float *interleaved,
                                     uint32_t frames, uint32_t channels);
RYS_EXPORT void rysound_state_reset(rysound_state_t *state);

// Backwards-compatible process-global API retained for existing host clients.
RYS_EXPORT int rysound_set_gain(float gain_db);
RYS_EXPORT int rysound_set_limiter(float ceiling);
RYS_EXPORT int rysound_process(float *interleaved, uint32_t frames, uint32_t channels);
RYS_EXPORT void rysound_reset(void);
#ifdef __cplusplus
}
#endif
