# RySound 1.3.1 Foundation

- Added recovery/root-manager package metadata and archive validation.
- Added a legacy Android AudioEffect adapter source for PCM_FLOAT and PCM_16_BIT.
- Added proprietary parameter commands for gain and limiter ceiling.
- Added a Soong build recipe and a non-destructive audio_effects.xml registration fragment.
- Replaced hard clipping with a soft-knee output ceiling.
- Expanded host tests for invalid inputs, NaN/Infinity handling, and limiter ceiling/monotonic behavior.
- The adapter is not yet platform-compiled or registered; native app, Rust control backend, device validation, and AIDL remain outstanding.
