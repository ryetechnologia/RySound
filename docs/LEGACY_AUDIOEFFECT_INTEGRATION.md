# Legacy Android AudioEffect integration

## What was added
- `android/legacy_effect.cpp` implements the legacy AudioEffect library ABI.
- It exposes a stable implementation UUID and supports PCM_FLOAT and PCM_16_BIT buffers.
- The real-time process callback performs no file I/O or mutex locking. Scratch capacity is reserved during SET_CONFIG.
- `Android.bp` describes a vendor-side Soong build target using the platform's own audio and hardware headers.
- `config/audio_effects.xml.fragment` is a registration fragment, not a replacement configuration.

## Important platform boundary
This adapter is source-complete for the legacy effect ABI but has not been compiled against a device's exact Android platform headers or loaded by its audio effects factory. The NDK CI build only compiles the portable DSP core; it does not compile this platform adapter.

The library will not run merely because the .so exists. The device audio effects configuration must register its library and UUID, and its audio framework/vendor HAL must support loading legacy effect libraries. Do not overwrite `/vendor/etc/audio_effects.xml`; merge only after examining the device's existing configuration and backup/rollback plan.

## AIDL
AIDL effect providers use a different interface and service registration model. This adapter intentionally does not claim AIDL support. AIDL remains the final integration phase after legacy ABI validation.

## Realtime and format limits
- Supports PCM_FLOAT and PCM_16_BIT.
- Maximum 8 channels and 8192 frames per callback.
- Rejects unsupported format/channel/rate configurations.
- Gain/limiter parameters currently use the portable core's process-wide settings; per-profile IPC is not connected yet.
