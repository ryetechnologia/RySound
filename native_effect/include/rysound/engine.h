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

// Per-effect DSP state. Values are stored as IEEE-754 bit patterns so control
// updates can be published atomically without locks on the audio callback.
typedef struct rysound_state {
    uint32_t gain_bits;
    uint32_t ceiling_bits;
} rysound_state_t;

RYS_EXPORT uint32_t rysound_abi_version(void);
RYS_EXPORT void rysound_state_init(rysound_state_t *state);
RYS_EXPORT int rysound_state_set_gain(rysound_state_t *state, float gain_db);
RYS_EXPORT int rysound_state_set_limiter(rysound_state_t *state, float ceiling);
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
