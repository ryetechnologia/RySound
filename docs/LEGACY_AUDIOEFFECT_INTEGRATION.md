# Legacy Android AudioEffect integration

## What was added
- `android/legacy_effect.cpp` implements the legacy AudioEffect library ABI.
- It exposes a stable implementation UUID and supports PCM_FLOAT and PCM_16_BIT buffers.
- The real-time process callback performs no file I/O or mutex locking. Scratch capacity is reserved during SET_CONFIG.
- A shared-state record at `/data/misc/audio/rysound_state.bin` carries the active gain and limiter values from the Rust service. The adapter maps it read-only during effect creation and reads the sequence-protected values from the process callback.
- `Android.bp` and `Android.mk` describe vendor-side builds using platform audio and hardware headers.
- `config/audio_effects.xml.fragment` is a registration fragment, not a replacement configuration.

## Important platform boundary
The adapter has not been compiled against a device's exact Android platform headers or loaded by its audio effects factory. The NDK CI build compiles the portable DSP core, not this platform adapter.

The shared-state bridge depends on the target ROM allowing the audio server to map the file under the existing SELinux policy. The module attempts `restorecon` and does not inject policy rules. If the audio server cannot map the file, the adapter safely retains its default DSP settings.

The library will not run merely because the .so exists. The device audio effects configuration must register its library and UUID, and its audio framework/vendor HAL must support loading legacy effect libraries. Do not overwrite `/vendor/etc/audio_effects.xml`; merge only after examining the device's existing configuration and backup/rollback plan.

## AIDL
AIDL effect providers use a different interface and service registration model. This adapter does not claim AIDL support. AIDL remains the final integration phase after legacy ABI validation.

## Realtime and format limits
- Supports PCM_FLOAT and PCM_16_BIT.
- Maximum 8 channels and 8192 frames per callback.
- Rejects unsupported format/channel/rate configurations.
- Gain/limiter values are validated before applying them to the portable core.
