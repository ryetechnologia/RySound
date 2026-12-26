# Legacy Android AudioEffect integration

## Current implementation boundary

The repository contains a portable DSP core and a source-level legacy AudioEffect adapter. The generic root ZIP does **not** include a compiled legacy adapter and does not claim to process live playback.

The Rust control daemon reports platform diagnostics:
- Android SDK level and product ABI from Android system properties.
- Presence of common audio policy configuration files under vendor, ODM, and system partitions.
- An explicit `not_integrated` state while no verified playback route is installed.

Finding an audio policy file is only an inventory signal. It does not prove that the file uses a compatible schema, that the adapter ABI matches the ROM, that the library can be loaded, or that a playback session attaches the effect.

## Legacy adapter build and registration

Build `native_effect/android/legacy_effect.cpp` only inside an initialized source tree matching the exact target ROM and Android release. Use `native_effect/build_aosp_adapter.sh` after sourcing `build/envsetup.sh` and selecting the target product.

Do not replace an existing `audio_effects.xml`. Review the target ROM's schema, library path, UUID declarations, linker namespace, SELinux policy, and effect attachment mechanism. A configuration fragment is not a drop-in replacement. Never copy a library built against another ROM into a device's vendor partition.

The adapter still requires a verified control channel from the Rust settings service to the audio-server effect instance. No shared-state file bridge is used: a daemon's process memory is not shared with AudioFlinger, and generic access to audio-server-owned paths cannot be assumed.

## Compatibility policy

- Platform property and configuration-file detection is informational, not a capability guarantee.
- A legacy adapter is eligible only after exact-platform compilation and registration validation.
- AIDL effect-provider integration is a separate future route and remains the final integration phase.
- Unsupported or unverified routes must remain visibly inactive in the WebUI.
- Do not edit vendor/system audio policy or SELinux rules automatically from the generic root module.

## Verification gates

1. Compile the adapter against exact target ROM headers.
2. Validate descriptor UUIDs, library loading, policy registration, and attachment.
3. Establish a supported settings/control path without real-time file I/O or callback locks.
4. Test real playback, routing changes, formats, latency, stability, and SELinux behavior.
5. Implement AIDL provider/control support only after legacy-route work is complete.
