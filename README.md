<div align="center">

# AnalG3N — N3 Port

### Analog 5.8 GHz FPV on the DJI Goggles N3, using the goggles' own radio

No analog bay. No AV-in dongle. No soldering. No external VRX.
Your N3 boots 100% stock DJI O4 digital, and an in-goggles menu switches it to live
5.8 GHz analog video decoded on the goggles' built-in **Sparrow2** radio — then back again.

<p>
  <a href="https://n3analog.tamairnv.co.uk"><img src="https://img.shields.io/badge/Guide%20%26%20Downloads-n3analog.tamairnv.co.uk-0284C7?style=flat-square&labelColor=1B2430" alt="Guide and downloads"></a>
  <img src="https://img.shields.io/badge/Goggles-DJI%20N3%20(e3t__zv300)-0284C7?style=flat-square&labelColor=1B2430" alt="DJI Goggles N3">
  <img src="https://img.shields.io/badge/Firmware-01.00.0900%20only-D97706?style=flat-square&labelColor=1B2430" alt="Firmware 01.00.0900">
  <img src="https://img.shields.io/badge/RF%20Mode-100%25%20RX--Only-16A34A?style=flat-square&labelColor=1B2430" alt="100% RX-Only">
  <img src="https://img.shields.io/badge/License-GPL--3.0-D97706?style=flat-square&labelColor=1B2430" alt="GPL-3.0 License">
  <a href="https://github.com/LAP87/OpenDJI"><img src="https://img.shields.io/badge/Built%20on-OpenDJI%20%2F%20AnalG3N-6366F1?style=flat-square&labelColor=1B2430" alt="Built on OpenDJI / AnalG3N"></a>
</p>

**[What it is](#what-it-is)** · **[Status](#status-honest)** · **[The catch](#the-catch-read-this)** · **[Quick start](#quick-start)** · **[Controls](#in-goggles-controls)** · **[How it works](#how-it-works-the-findings)** · **[Build](#build-from-source)** · **[Credits](#credits-license--attribution)**

</div>

---

> **Heads-up on the name.** It's **Anal**og + **G3** + **N**3. The `nal` stays lowercase so your eyes land on *Analog*. That's the whole joke. Moving on.

---

## What it is

This is a community port of the **[AnalG3N](https://codeberg.org/yi5/AnalG3N)** analog-FPV mod (itself a fork of **[LAP87/OpenDJI](https://github.com/LAP87/OpenDJI)**) to the **DJI Goggles N3** on firmware **`01.00.0900`**.

AnalG3N runs a small FM/CVBS demodulator inside the goggles' existing **Sparrow2** 5.8 GHz radio — the same chip DJI uses for O4 digital — and draws the decoded analog picture natively on the goggles' screen. There is no transmit: the radio is **receive-only**. You switch to analog from an on-goggles menu and back to stock DJI O4 with one button or a reboot.

If you have a **Goggles 3** (not N3), use the upstream project directly: **[codeberg.org/yi5/AnalG3N](https://codeberg.org/yi5/AnalG3N)**. The G3 has a one-click installer and the full decoder showcase. This page is specifically the N3 (`e3t_zv300`) port.

**Full install guide, screenshots and downloads:** **[n3analog.tamairnv.co.uk](https://n3analog.tamairnv.co.uk)**

---

## Status (honest)

| | |
|---|---|
| **Works** | Live analog picture from the goggles' own radio. Switching analog → DJI digital and back. The on-goggles menu (now drawn **over** the analog video), themes and sounds. Optional start-at-power-on with no PC attached. |
| **Experimental** | This is a port. It is tested on exactly one N3 on one firmware. Picture quality and antenna combining are not as mature as the G3 build. Expect rough edges. |
| **Not yet** | DVR recording to the SD card on N3. |
| **Only on** | **Goggles N3 (`e3t_zv300`), firmware `01.00.0900` (build `29024`)**. Other firmware is untested, and `01.00.1000`+ closes the root method entirely (see below). |

This port is **not made, supported, or endorsed by DJI**, and it is not official AnalG3N. Use it on goggles you own, at your own risk.

---

## The catch (read this)

Analog on the N3 is real, but it is a hack on a locked device. Be honest with yourself about the risk before you start.

- **Firmware `01.00.0900` only.** Root relies on a bug (`dji_blackbox` DUML RCE) that DJI fixed in `01.00.1000`. On `1000`+ there is currently **no way in**. If you are on newer firmware you would have to downgrade first (DJI Assistant 2 still allows it today), and this port is only verified on `0900`.
- **Do not take DJI firmware updates** if you want to keep analog. An update will almost certainly wipe the mod from `/vendor` and may remove your way back in. It will leave the goggles working as normal DJI — just without analog.
- **Back up first.** The permanent install edits one DJI file (`/vendor/lib64/gps.default.so`). Keep a copy of the stock file. Worst case, a bad edit can stop the goggles booting normally and need a factory reset / firmware re-flash with DJI Assistant 2.
- **You still have to root it yourself.** This repo does not ship the rooting step as a one-click button for N3. Follow the upstream [OpenDJI](https://github.com/LAP87/OpenDJI) / [AnalG3N](https://codeberg.org/yi5/AnalG3N) root instructions and the guide on the website.
- **Reboot is always your undo.** Nothing is written to the radio itself. A reboot returns the radio to stock DJI digital every time.

---

## Quick start

The short version is below. The **[website guide](https://n3analog.tamairnv.co.uk)** has the full step-by-step with screenshots and the exact commands.

1. **Have root on your N3** (`01.00.0900`), a PC with `adb` and Python 3, and a USB-C cable. Rooting is covered upstream, not here.
2. **Back up both `/vendor` partitions** to your PC and check the copies open. This is your way back.
3. **Download** the N3 package from the [website](https://n3analog.tamairnv.co.uk) and check it against `SHA256SUMS.txt`.
4. **Copy the files** from `vendor/` into the root of `/vendor` (remount read-write from the `dji_services` context, write, verify md5, remount read-only), and copy `n3/` and `themes/` into `/data/local/tmp/odji/`.
5. **Start it** by hand once: run `n3/ui_vendor.sh` in the `dji_services` context, then `/vendor/s2_sdr_daemon --daemon`. Check analog works before going further.
6. **(Optional) start at power-on:** run [`n3boot/patch_gps_hook.py`](n3boot/) on your **own** copy of `gps.default.so`, write the patched file back, and reboot. The goggles then come up stock DJI digital and load the mod ~15 s later, no PC needed. **No DJI file is shipped here** — the tool only edits yours, and refuses anything that isn't the stock `0900` file.

**Kill switch:** `adb shell 'touch /data/local/tmp/odji/DISABLED'`
**Full undo:** write your stock `gps.default.so` back and delete the files you added.

---

## In-goggles controls

No PC or phone needed once it's installed.

| Action | Control |
|---|---|
| **Open the menu** | **Hold the 5D stick UP** (~1 s) anywhere, or press **OK** while watching analog video |
| **Start analog** | In the menu → **ANALOG FPV** → set band and channel → **START ANALOG FPV** |
| **Back to DJI digital** | **EXIT TO DJI O4**, a short press of **BACK** on the analog picture, or reboot |
| **Move around** | `UP` / `DOWN` move · `OK` open / toggle · `BACK` go up one level |
| **Sliders & channel grid** | `LEFT` / `RIGHT` on buzzer volume and in the channel grid |

The menu now composites **over** live analog video, so the buttons work while you're watching. (A big part of this port was fixing a bug where the menu opened invisibly *behind* the video and the goggles seemed frozen.)

---

## How it works (the findings)

Everything below is verified live on an N3 (`e3t_zv300`, fw `01.00.0900`, build `29024`). The full technical notes are in [`findings/`](findings/).

<details>
<summary><strong>Getting root: the <code>dji_blackbox</code> DUML RCE</strong></summary>

- `dji_blackbox` runs as `uid=0` in the `u:r:dji_services:s0` SELinux domain, which is allowed to execute `/system/bin/sh`.
- A DUML log-export frame (`0x0a → 0x5d`, `set 0x19`, `id 0x31`, `type 0x40`) reaches a handler that runs `busybox df | grep <client string>` through an **unquoted `system()`** — so a `;` in the client string runs an arbitrary command as root.
- From that shell, `/data/dji/boot-adb.sh` brings up `adbd` with `--root_seclabel=u:r:su:s0`, giving a root ADB shell.
- **DJI fixed this in `01.00.1000`** by adding a shell-metacharacter whitelist (`bb_misc_path_char_whitelist_check`) to all three export paths. `0900` is the last vulnerable N3 build.

Full detail and the SELinux map: [`findings/root-and-security/n3-root-and-persistence.md`](findings/root-and-security/n3-root-and-persistence.md), [`findings/firmware/zv300-firmware-matrix.md`](findings/firmware/zv300-firmware-matrix.md). This root research originates upstream with LAP87/OpenDJI; the N3-specific offsets were re-verified here.

</details>

<details>
<summary><strong>Writing to <code>/vendor</code> on a locked Android 9 device</strong></summary>

- `/system` is under `dm-verity` (mode 2, restart-on-corruption): **never touched.**
- `su:s0` can execute from `/data/local/tmp/` but **cannot** write `vendor_file`. The `dji_services` domain **can** write flat files to `/vendor` root — but can't `mkdir` there.
- So mods are installed as **flat `.so` files in `/vendor`** by staging the bytes in `/data`, remounting `/vendor` rw from `dji_services`, copying, verifying md5, and remounting ro. (`tools/root/vendor_push.py`.)

</details>

<details>
<summary><strong>Start at power-on: the <code>gps.default.so</code> boot hook</strong></summary>

- The only stock library `dji_sys` loads from `/vendor` at boot is `/vendor/lib64/gps.default.so`.
- The installer turns that library's spare `DT_SONAME` entry into a `DT_NEEDED /vendor/b.so` entry — **14 bytes changed**, file size unchanged — so the dynamic linker also loads a tiny starter library, `b.so`.
- `b.so` is freestanding (**no libc, raw AArch64 syscalls**, so it can't deadlock the linker). It does nothing unless it's inside `dji_sys`, honours a `DISABLED` kill-switch file, runs **once per boot**, then launches `/vendor/odji_boot.sh` in the background and returns.
- `odji_boot.sh` always comes up stock DJI digital first, starts the decoder idle, relaunches the DJI UI with the mods, and **restores the stock UI if the modded one ever dies** (self-healing black-screen guard).
- The patch tool ([`n3boot/patch_gps_hook.py`](n3boot/)) is firmware-md5-gated both ways and ships **no DJI file** — it only edits your own copy.

</details>

<details>
<summary><strong>Analog RX on Sparrow2</strong></summary>

- A volatile RF image is staged on the Sparrow2 radio at runtime (`sdr/s2_rf_switch.sh` with the `die_probe` / `s2_usb3_ctl` helpers). **Nothing is flashed to the radio** — a reboot restores stock DJI digital.
- The daemon (`sdr/s2_sdr_daemon.c`) streams the demodulated baseband over USB and runs the CVBS decoder, tuning the selected 5.8 GHz channel (11 bands / 88 channels). Transmit registers (`TXDFE`) are hard-blocked: **receive only.**
- N3 uses the AP-core path with `DUAL MRC (ANT2+ANT3)` combining and `AUTO 2CH` diversity (the G3-only CP-offload and 100 Hz OLED options are auto-hidden).

</details>

<details>
<summary><strong>Fixing the invisible menu (this port's main bug)</strong></summary>

- On N3 the loader `dlopen`s mods `RTLD_LOCAL` from flat `/vendor`, so the video mod's usual `dlopen(..., NOLOAD)` / `RTLD_DEFAULT` lookups never found the menu mod's compositing functions.
- The menu therefore opened **behind** the analog video and swallowed every button — the goggles looked frozen.
- Fix: the video mod now finds the menu's exported functions by walking already-loaded libraries in memory (`dl_iterate_phdr`), regardless of how they were loaded. The menu now draws over the video. (`mods/mods/sdr-view/sdr_view.c`.)

</details>

---

## Build from source

The full corresponding GPL source for the prebuilt N3 package is the `n3-analog-source.tar.gz` download on the [website](https://n3analog.tamairnv.co.uk), and it matches this repository. Build helpers for the N3 pieces are in [`n3boot/build/`](n3boot/build/) (the `/tmp`-path rewrite and the daemon build script); the shared mod loader and decoder build as in the upstream project (Android NDK + `arm-none-eabi` toolchain). The boot starter `b.so` is built `-nostdlib` from [`n3boot/n3_boot.c`](n3boot/).

Repository layout (shared with upstream):

| Directory | Contents |
|---|---|
| [`sdr/`](sdr/) | Sparrow2 hooks, the ARM64 `s2_sdr_daemon`, the CVBS decoder, and the RF-switch script |
| [`mods/`](mods/) | The `LD_PRELOAD` mod loader and the UI / display / QoL mods |
| [`n3boot/`](n3boot/) | N3 boot hook: `b.so` starter, `odji_boot.sh`, and the `gps.default.so` patch tool |
| [`tools/`](tools/) | DUML / ADB-root tooling, USB mirror, latency test, safe-restore |
| [`findings/`](findings/) | Verified notes on root, SELinux, the bootchain, the firmware matrix, and the Sparrow2 SDR |

---

## Credits, License & Attribution

This port stands entirely on other people's work:

- **[LAP87 / OpenDJI](https://github.com/LAP87/OpenDJI)** — the original Sparrow2 die research, the DUML / root tooling, and the `odji-mods` loader architecture.
- **[AnalG3N (`codeberg.org/yi5/AnalG3N`)](https://codeberg.org/yi5/AnalG3N)** — the analog-FPV mod, the Cascade UI, the CVBS decoder, themes and QoL suite. Mirrored to GitHub at [`0x796935/AnalG3N`](https://github.com/0x796935/AnalG3N). Go there for the Goggles 3 build and the full decoder showcase.
- **[tchomes / HaloG3N](https://codeberg.org/tchomes/HaloG3N)** — native-resolution SHM scaler, presenter hardening and more, adapted into AnalG3N `v9.2.0`.

The N3-specific work in this branch (boot auto-start, the menu-over-video fix, the flat-`/vendor` helper lookups, and the N3 verification in `findings/`) is contributed under the same licence.

**Licence: GNU GPL-3.0-or-later** (see [`LICENSE`](LICENSE)). Code originally from OpenDJI remains `Copyright (c) 2026 LAP87` under MIT (see [`LICENSE.MIT`](LICENSE.MIT), [`mods/LICENSE`](mods/LICENSE), [`mods/NOTICE`](mods/NOTICE)); files still marked MIT are unmodified OpenDJI code.

<br>

<div align="center">
  <sub>Built for FPV pilots. "DJI", "Goggles N3" and "O4" are trademarks of DJI. This is an independent, unofficial open-source project for personally owned hardware, not affiliated with or endorsed by DJI.</sub>
</div>
