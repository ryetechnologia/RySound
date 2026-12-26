#pragma once
// AOSP system/audio.h contains C++ overloads inside its own __BEGIN_DECLS
// region. Include that header with C++ linkage first, then restore the normal
// C linkage macros for hardware/audio_effect.h's exported ABI declarations.
#include <sys/cdefs.h>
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
