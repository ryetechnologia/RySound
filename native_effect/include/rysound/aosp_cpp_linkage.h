#pragma once
// system/audio.h exposes C++ overloads inside its __BEGIN_DECLS region.
// Parse the platform audio headers with C++ linkage so those overloads and
// the effect callback function-pointer types are well-formed. Restore the
// normal C macros afterward; AELI itself is explicitly exported with C linkage.
#include <sys/cdefs.h>
#ifdef __cplusplus
#undef __BEGIN_DECLS
#undef __END_DECLS
#define __BEGIN_DECLS extern "C++" {
#define __END_DECLS }
#include <system/audio.h>
#include <hardware/audio_effect.h>
#undef __BEGIN_DECLS
#undef __END_DECLS
#define __BEGIN_DECLS extern "C" {
#define __END_DECLS }
#endif
