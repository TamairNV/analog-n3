# N3 (fw 0900) 6 ms seize: candidate fix in L1C2 (not yet tested live)

Status 2026-12-12: found by static analysis of the live L1C2 dump (`re/n3_0900/l1c2_73018000.bin`, base
`0x73018000`). Not applied by default. Test with `tools/seize_ab.py` before enabling it in setup.

## Background

On Goggles 3 the seize is suppressed by `s2_rf_switch.sh` writing `nop; nop` over
`0x730572e4: bl 0x73062822` ("L1C2 -> Eagle DSP preamble-search IPC"), found by the signature
`<bl> 17b0 bde8f08f ...` (`add sp, #0x5c; pop.w {r4-r11, pc}`). None of the G3 L1C2 signatures
(`rxst_*`, `dsp_ipc_bl`) match the N3 image, so the site had to be found by behaviour.

## What the N3 code does

- L1C2 runs on the L1C core: its `0x2000xxxx` literals are L1C DTCM (`0x712xxxxx` globally) and its
  540 veneers (`movw/movt ip; bx ip`, `0x7305a7a8..0x7305bcb6`) call into L1C code at `0x0001xxxx..0x0004xxxx`
  (`0x7100xxxx` globally). All modem images in `/vendor/modem_firmware/sparrow2` are encrypted, so only
  L1C2 is readable offline.
- `0x730528ba` is the DSP decode-request builder. It fills a 0x60 byte message at `0x200866fc + slot*0x120`
  (ids `0xc44a..0xc44d`, chosen by a type switch: PBCH / CCH / SCH style requests) with DSP sample buffer
  addresses (`0x73200000`, `0x7321e000`, `0x7323c000`, `0x7325a000`, `0x73280000`), then sends it:
  ```
  73052e1c: mov  r0, r4
  73052e1e: bl   0x7305bbf8          ; veneer -> L1C 0x45201 (the only veneer to it: IPC send)
  73052e22: add  sp, #0x54
  73052e24: pop.w {r4-r11, pc}
  ```
  This is the same function shape as the G3 site (G3 frame `add sp, #0x5c`, call into its veneer area).
- 14 callers, all in the receive state machines at `0x73026f52..0x7302b0e2`, six of them in the per-slot
  search machine `0x73029b22` (state byte at `[r4]`, 11 states), which is also where the existing N3
  search-hold patch lives (`0x73029db0`). No caller uses the return value.

## The patch (one aligned word, atomic)

The `bl` is not word aligned, so "nop; nop" would need two writes with a torn branch in between.
Instead the word holding `mov r0, r4` and the first half of the `bl` is changed so the `mov` becomes
`b.n 0x73052e22` (straight to the epilogue):

| address      | stock      | patched    |
|--------------|------------|------------|
| `0x73052e1c` | `f0084620` | `f008e001` |

Revert: write `f0084620` back (or `set-mode digital` then analog, or a radio reset).

## How to test

1. Analog running on an in-band channel (R5), whoop on at about 1 m, then
   `python tools/seize_ab.py --secs 20 --rounds 2`. It checks the live word first, alternates stock and
   patched, reads the hook's stall counter (`stalllog`) around each segment and always restores the stock
   word.
2. Run an `odji_lab.py` session at the same time to see the decoder's holes/min per segment.
3. If the stall rate drops and the picture holds, enable it at setup with
   `touch /data/local/tmp/odji/n3_seize_fix` (the guarded step in `s2_rf_switch.sh`).

## If it does not help

The stall may be driven by L1C itself (the G3 notes also describe a per-slot enable test in L1C at
`0x710419e8`). L1C code is only readable live through the LK console, which `s2_rf_switch.sh` already uses:
`sdr/sparrow2_lk_dump.py --region l1c_itcm:0x71000000:0xa0000`. Never read `0x71000000` through the daemon
(`readmem` refuses it: the radio dies).
