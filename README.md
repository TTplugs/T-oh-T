# T-oh-T · LV2 for S2400

Drum machine with 808 and 909 sounds. The closed hi-hat chokes the open one. Six oscillators drive the 808 cymbals, and MIDI hits start at the requested sample.

[Panel and listening guide](docs/T-oh-T.md) · [R1 measurements](docs/T-oh-T-resultados.txt)

> Cymbal synthesis has changed. Try saved patterns on a copy of your project.

## S2400 CPU1

**[Download T-oh-T for ARM64](https://github.com/TTplugs/T-oh-T/releases/download/s2400-cpu1/T-oh-T-S2400-CPU1-ARM64.zip)**

The metallic oscillators keep their phase while the engine skips unnecessary mixing for inactive voices.

The ARM64 builds matched the previous release bit for bit in the audio tests at 44.1 and 48 kHz under QEMU. Actual CPU savings depend on the project and have not been measured on the S2400 DSP card.

## Build and install

On ARM64 Linux, install GNU Make, GCC, G++, pkg-config and the LV2 development headers. Run the following command from a clean checkout.

```sh
make -j1 all
```

The `.lv2` folders are in the project root. Copy each complete plugin folder to the card’s plugin directory, including the `.so` library, `manifest.ttl` and the other `.ttl` file. Move previous versions outside the scan path to avoid duplicate URIs. Rescan the plugins and start at low volume.

## Verification

The R1 ARM64 builds were tested under QEMU at 44.1 and 48 kHz. See the listening guides for settings and measurements. The panel, sound and CPU load still need checking on a physical S2400.

[Previous README](https://github.com/TTplugs/T-oh-T/blob/42c11f947fba0f7f077bcd4389dd96c3fd43756c/README.md)
