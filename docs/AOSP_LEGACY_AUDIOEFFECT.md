# AOSP legacy AudioEffect integration

RySound now includes a legacy AudioEffect adapter and an AOSP make target. This is a **ROM-integrator build**, not a universal root-side installer.

## Build

From an initialized AOSP/ROM source tree, place this repository under a path visible to the build and include the module from the product/device make configuration. The target is:

```sh
mmm path/to/RySound/native_effect
```

The output module is `libeffect_rysound.so` in the vendor `soundfx` module directory. The target requires the matching platform's `hardware/libhardware` and `system/media/audio` headers. Android 10–17 platform forks may change effect ABI and policy schema; build against the exact target tree.

## Registration

Do not replace the device's existing `audio_effects.xml`. Merge the library/effect declarations from `config/audio_effects.xml.fragment` into the active device configuration only after checking its schema and vendor library search path. The UUID is:

`9e4d6b20-7c31-4a91-a4d8-5259534e4401`

The effect is not automatically attached to every playback session. The product's audio policy must explicitly expose/attach it using the schema supported by that Android release and device.

## Safety and compatibility

- The root ZIP intentionally stages the DSP core only. It does not copy libraries into vendor partitions, edit audio policy, restart audioserver, or change SELinux policy.
- Do not install a library built against a different ROM's effect ABI.
- Do not force-load the effect by replacing vendor libraries or editing system files blindly.
- Test on a userdebug/engineering build first, with recovery/boot backup available.
- A successful host/NDK build does not prove AudioFlinger integration or audible effect operation.

## Current limits

This target covers the legacy effect-library interface only. It does not implement the Android 14+ AIDL Effects HAL. AIDL remains a separate final integration task. No physical-device playback validation is claimed.
