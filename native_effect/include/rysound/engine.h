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
RYS_EXPORT uint32_t rysound_abi_version(void);
RYS_EXPORT int rysound_set_gain(float gain_db);
RYS_EXPORT int rysound_set_limiter(float ceiling);
RYS_EXPORT int rysound_process(float *interleaved, uint32_t frames, uint32_t channels);
RYS_EXPORT void rysound_reset(void);
#ifdef __cplusplus
}
#endif
