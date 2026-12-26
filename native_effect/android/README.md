# Legacy AudioEffect adapter

`legacy_effect.cpp` implements the legacy effect-library entry points. It must be built against the exact target ROM's platform headers via `Android.mk`. It is not part of the standalone NDK core build because the NDK does not ship the private/platform audio-effect headers.

The adapter supports PCM float and PCM 16-bit input, up to 8 channels, with a bounded 8192-frame processing block. It does not register itself with audio policy. See `docs/AOSP_LEGACY_AUDIOEFFECT.md` before integrating it into a ROM.

Do not copy this shared library into an arbitrary device's `/vendor/lib/soundfx`: ABI, linker namespace, SELinux, audio policy, and vendor implementation must match.
