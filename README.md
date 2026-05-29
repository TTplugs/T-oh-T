WIP - T-oh-T LV2 drum instrument plugin (no GUI) inspired by classic 808/909 style behaviors with original DSP.

## Overview
- URI: `urn:asier:lv2:t-oht`
- Bundle: `T-oh-T.lv2`
- Type: `lv2:InstrumentPlugin`
- Brand: `TTLab`
- Ports: MIDI in + stereo out + shared control surface
- Machine selector: control port index `3` (`0=808`, `1=909`)

## Build on VM (aarch64)
```bash
cd /home/asier/T-oh-T
make clean
make
make check
```

## ABI / binary checks
```bash
file T-oh-T.lv2/T-oh-T.so
readelf -d T-oh-T.lv2/T-oh-T.so | grep NEEDED
strings -a T-oh-T.lv2/T-oh-T.so | grep -E 'GLIBC_|GLIBCXX_|GCC_' | sort -V | uniq
nm -D T-oh-T.lv2/T-oh-T.so | grep lv2_descriptor
```

## Deploy to S2400 host
```bash
# VM -> target
scp -r T-oh-T.lv2 asier@[IP]:~/.lv2/

# On target
lv2ls | grep urn:asier:lv2:t-oht
```

## Parameters (strict port order)
- `0` midi_in
- `1` out_l
- `2` out_r
- `3` machine_mode (`0=808`, `1=909`)
- `4` master_gain
- `5` glide_ms
- `6` tuning
- `7` kick_decay
- `8` kick_drive
- `9` snappy
- `10` snare_decay
- `11` clap_decay
- `12` hat_decay
- `13` hat_tone
- `14` tom_decay
- `15` tom_tune
- `16` cymbal_decay
- `17` rim_decay
- `18` cow_decay
- `19` accent_amount
- `20` velocity_sensitivity
- `21` filter_tone
- `22` noise_color
- `23` transient_click
- `24` stereo_width
- `25` limiter_amount
- `26` output_trim

## Initial presets (starting points)
- `808 Rooted`: machine_mode=0, kick_decay=0.68, snappy=0.40, filter_tone=0.48, limiter_amount=0.44
- `909 Punch`: machine_mode=1, kick_drive=0.60, snappy=0.62, transient_click=0.56, limiter_amount=0.58
