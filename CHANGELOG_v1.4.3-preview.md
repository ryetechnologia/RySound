# RySound Universal v1.4.3-preview

## Changes

- Compile the legacy AudioEffect adapter against current AOSP platform headers.
- Link `libeffect_rysound.so` as Android shared libraries for ARM64 and ARMv7 with unresolved-symbol checks.
- Verify the exported AudioEffect factory symbol `AELI`, ELF architecture, and ARM64 16 KB LOAD alignment.
- Package adapter libraries into systemless vendor soundfx search paths for 64-bit and 32-bit vendor layouts.
- Add a read-only on-device collector for AudioFlinger mappings, effect-chain visibility, audio policy registration, process SELinux contexts, and AVC logs.
- Document a fail-closed daemon–DSP IPC design with peer-context validation, bounded messages, and strict SELinux gates.

## Verification

- CI: AOSP-header compilation and Android shared linking for ARM64/ARMv7.
- CI: adapter factory export, ELF architecture, and package verifier checks.
- CI: Rust, DSP, ThreadSanitizer, shell, lifecycle, and package regression tests.

## Known limitations

- The module does not rewrite or replace the ROM's active audio-effects policy XML.
- AudioFlinger registration, library loading on a real device, active effect-chain attachment, SELinux IPC permission, and audible playback remain unverified until tested on target hardware.
- No cross-vendor compatibility claim is made from host CI alone.
- AIDL remains the final integration task.
