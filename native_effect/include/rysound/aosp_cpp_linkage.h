#pragma once
// Load libc declarations with their required C linkage before parsing AOSP's
// audio.h C++ overloads. Then parse only system/audio.h with C++ linkage and
// restore normal C linkage for hardware/audio_effect.h and its ABI callbacks.
#include <sys/cdefs.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#ifdef __cplusplus
#undef __BEGIN_DECLS
#undef __END_DECLS
#define __BEGIN_DECLS extern "C++" {
#define __END_DECLS }
#include <system/audio.h>
#undef __BEGIN_DECLS
#undef __END_DECLS
#define __BEGIN_DECLS extern "C" {
#define __END_DECLS }
#endif
