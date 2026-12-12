# N3 (fw 0900) range: fixed noise floor and an RF gain control that does nothing

Status 2026-12-12: measured from existing captures (`logs/rf/*`, analysed with `tools/iq_floor.py`).
The next live step is `tools/device/adc_tap.sh` (raw ADC tap against the post-filter tap).

## Findings

1. **The noise floor is fixed.** With no VTX the post-filter tap (cfg `0x00103100`, 30.72 MSPS) reads about
   1.6 counts RMS per antenna, whatever the RFIC CH1 settings (r25 `0x02..0x3f`, r21, bank B, enables).
2. **The CH1 gain register does not change the signal either.** Whoop at 1 m on R1, r25 swept
   `0x00..0x3f` (each write read back correctly): ANT3 stays at 8..20 counts RMS with no trend (the scatter is
   the whoop, not the setting). The G3 gain table (`g_g3_gain_r25`, "~44 dB span") does not apply to the N3:
   AUTO gain climbs to idx 13 because nothing changes, and each step only costs a stutter.
3. **Signal above the floor sets the range.** R5 (5806 MHz, in DJI's band), ANT2, 1 m: 113 counts =
   37 dB above the floor; R1 (5658 MHz) ANT3: about 19..23 dB. An FM picture needs about 12 dB, so R5 leaves
   about 25 dB of margin, about 18x the distance: roughly 18 m, which matches the observed loss of picture at
   about 15 m. A normal analog receiver has 55 dB or more at 1 m.
4. **The in-band / out-of-band PSD ratio is not an SNR measure with a signal on air**: it stays at about
   24 dB from 10 to 113 counts, because the out-of-band level rises with the signal.

## What it means

Because the floor does not move with any front-end setting, it is set after the gain stages (ADC noise or
the digital chain), and the working gain ahead of it is too low. Finding the gain that actually acts on the
N3's ANT2/ANT3 path (another register page, the CH0 chip, an external LNA, or a digital scale in RXDFE)
could add up to about 20 dB, roughly 10x the range, before antenna noise becomes the limit.

## Next live test

`adc_tap.sh on` with the whoop at 1 m, then `adc_tap.sh off` with it off. Compare with
`python tools/iq_floor.py --fs 61.44e6 logs/rf/adc/*_raw*.iq` and the 30.72 MSPS `*_post*.iq`:
- raw ADC also near its floor: the analog gain is too low, so look for the real gain stage;
- raw ADC well above its floor: the digital chain loses it, so look at the RXDFE register dumps.

## Results 2026-12-12 (whoop at 1 m, R5)

- ADC tap: raw ADC floor 2.3 counts, whoop ~35 counts (ANT2): ~24 dB. Post-filter 1.7 vs 22-43: 22-28 dB. The
  digital chain does not lose the signal; the margin is already small at the ADC.
- CH0 (0x52008800) is readable on N3 (128 non-zero registers, same 8-register-per-path layout as CH1; r21=0x7c,
  r25=0x48, r2d=0x47; r26/27 and r2e/2f drift, likely DC calibration). The "CH0 unused" assumption is wrong.
- CH0 r25 (ANT2) and r2d (ANT3), bits 4:3, are a real gain field: floor 2.9 (stock 0x48) -> 22 (0x50) -> 88
  (0x58), broadband, not a spur. Writes persist (not undone by the stock refresh).
- With the whoop on, signal and floor rise together: SNR stock 18-29 dB, 0x50 16-20 dB, 0x58 24-25 dB (the
  whoop itself varies ~10 dB). So this is a gain after the noise-setting stage: no range benefit.
- Link budget: 25 mW at 1 m should arrive at ~-35 dBm, ~60 dB above a typical receiver noise floor; we see
  20-30 dB. About 30-40 dB is lost at the very front (antenna switch, external LNA/FEM not enabled, or T/R
  switch on the TX side). Next: diff Sparrow2 control/GPIO registers between stock digital and analog mode.
- The seize fix must be applied after the first tune: applied at setup it blocks tune lock
  (status 0xe0000003, cur_nf stuck at 0x0a00).
- Caveat: the whoop was armed (25 -> 400 mW, +12 dB) for part of the CH0 SNR test, which explains the second
  stock run (23 -> 84 counts). Either way 0x58 shows no SNR gain, and ~29 dB SNR at 1 m with 400 mW makes the
  front-end loss closer to 40 dB. The range walk was at 25 mW (not armed).

## rf_nvram gain table and the coarse step (2026-12-12, evening)

`fw/rf_nvram.bin` (plain, "SDRH" container) holds the RX gain table, highest gain first, repeated per
band/path from 0x3a4: `16 15 .. 06 | 28 27 26 | 48 47 .. 43 | 6b .. 66 | 8b .. 80`. So r25/r2d are
coarse (bits 7:5, 0 = most gain) + fine (bits 4:0). CH0 read 0x48/0x47 (coarse 2) this afternoon while CH1
runs 0x16/0x17 (coarse 0). The afternoon sweep only moved the fine part (0x50/0x58/0x7f keep coarse >= 2),
which is why signal and floor rose together.

Floor test with fine fixed at 0x08 and coarse 0..4: floor unchanged (2.4-2.5) for every value, as a
front-end attenuator would behave, but in this radio session CH0 reads all zero (after the daemon's
revert + setup) and CH1 reads r25/r2d = 0x05, so the writes may not have reached a live chip. The CH0 read
from the afternoon matches CH1 almost register for register; the readback path is not fully trusted.

Decisive test (needs the whoop): `tools/coarse_test.py` sets r25/r2d = 0x16 on CH1, CH0 and both and
reports whoop signal RMS per antenna with readbacks. Signal up ~25 dB with the floor unchanged = the
missing front-end gain.

Coarse test result (whoop steady at 1 m, 25 mW, -68..-72 dB): CH1 r25/r2d 0x05 -> 0x16 gives +0.6..+1 dB
(within drift), twice; CH0 reads 0x00 and ignores writes in this radio session. A first run gave +9.5 dB
but the whoop's signal moved ~20 dB during it (not steady), so it is discarded. Conclusion: neither
reachable gain register controls the N3 ANT2/ANT3 front end. CH1 sits at r25 = 0x05 (below the table) in
this session although the daemon assumes 0x17. The real front-end control is still to be found (L1C code,
needs a live LK dump), or a third RF chip / control lines.
