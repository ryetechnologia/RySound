# AOSP legacy AudioEffect integration

The legacy adapter is a ROM-integrator build target, not a universal root-side installer.

## Build

Use an initialized AOSP/ROM source tree matching the target device and Android release. After placing this repository inside the source tree, sourcing `build/envsetup.sh`, and running `lunch`:

```sh
sh path/to/RySound/native_effect/build_aosp_adapter.sh
```

The target builds `libeffect_rysound.so` using the matching `hardware/libhardware` and `system/media/audio` headers. Android 10–17 forks can differ in effect ABI and policy schema; never treat a build for one ROM as portable to another.

## Registration

Do not replace the device's existing `audio_effects.xml`. Merge the declarations in `config/audio_effects.xml.fragment` only after confirming the schema version, library path, effect UUID, and attachment mechanism used by the target ROM.

The effect is not automatically attached to every playback session. Audio policy must explicitly expose/attach it.

## Runtime boundary

The generic root ZIP ships the portable DSP core and Rust control/WebUI daemon. It does not ship a prebuilt legacy adapter because compiling it requires private/platform headers from the exact ROM. It does not edit vendor/system partitions, audio policy, or SELinux policy.

The old shared-state file bridge was removed. A root daemon's copy of a shared library has independent process memory from the audio server's loaded copy, and a generic root module cannot assume permission to create/read a shared file under `/data/misc/audio`. The current WebUI persists profile settings but does not claim to change live playback.

The legacy adapter accepts parameters through the legacy effect command interface, but a separate supported control channel is still required to connect WebUI settings to the audio-server instance. AIDL provider/control integration remains the final planned stage after the legacy adapter has been platform-built and validated.

## Safety

- Do not copy a library built against a different ROM into `/vendor/lib/soundfx`.
- Do not force-load the effect by replacing vendor libraries or editing system files blindly.
- Do not disable SELinux or add broad file permissions.
- Test on a userdebug/engineering build with a recoverable backup.
- A successful host/NDK build does not prove AudioFlinger integration or audible processing.
