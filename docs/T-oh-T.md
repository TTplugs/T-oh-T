# T-oh-T · R1 for S2400

This drum machine features closed-hat choke, six oscillators for the 808 cymbals and sample-accurate MIDI triggering within each block.

[Build and installation](../README.md) · [Measurements R1](T-oh-T-resultados.txt)

## Listening test

1. **Hi-hat.** Play 42 and 46 at equal velocity, then 46 followed by 42. The closed hat cuts the open tail with a short decay. Compare both Model settings and sweep HatDec and HatTon.
2. **Kick.** Play 36 at alternating velocities of 32 and 127. Listen for the impulse-driven resonator in 808 mode and the pitch sweep in 909 mode. Compare KikDec and KikDrv at matched volume. Accent reinforces hard attacks according to Vel.
3. **Cymbals.** Alternate 42, 46 and 49. In 808 mode they share six filtered, free-running pulse oscillators. In 909 mode the first 96 ms at normal speed use original synthetic transients at 24 kHz, quantised to six bits, fading into a synthesised tail. Tune changes playback speed.
4. **Clap.** Play 39 and adjust ClpDec. Listen for three bursts and a tail. Compare burst spacing between models.
5. **Full pattern.** Add 38 (snare), 45 (tom), 37 (rim) and 56 (cowbell). Save and reopen the project to check the settings.

### Starting points

- **808 Rooted** — Model 0, KikDec 0.68, Snappy 0.40, Tone 0.48 and Limit 0.44.
- **909 Punch** — Model 1, KikDrv 0.60, Snappy 0.62, Click 0.56 and Limit 0.58.

## Expected panel layout

| Page | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| 1 | Model | Master | Smooth | Tune |
| 2 | KikDec | KikDrv | Snappy | SnrDec |
| 3 | ClpDec | HatDec | HatTon | TomDec |
| 4 | TomTun | CymDec | RimDec | CowDec |
| 5 | Accent | Vel | Tone | NColor |
| 6 | Click | Width | Limit | Trim |

## Design and verification

Two Linux ARM64 builds were identical. QEMU runs at 44.1 and 48 kHz started audio at sample 63 as scheduled in all 56 cases. Triggering 42 after 2560 samples of note 46 reduced stereo energy over samples 8192–11263 at 48 kHz by 26.38 dB in 808 mode and 28.71 dB in 909 mode versus the open hat alone. An instrumented copy passed allocation failure and retry checks.

All sounds use original synthesis. Comparisons with the original machines and checks of panel layout, sound and CPU usage on the physical card remain open. The attack table uses 6912 bytes per instance. The compiler reported parentheses warnings in the LV2 headers.

Base revision [TTplugs/T-oh-T](https://github.com/TTplugs/T-oh-T/tree/42c11f947fba0f7f077bcd4389dd96c3fd43756c).
