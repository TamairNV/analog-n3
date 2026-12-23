> [!IMPORTANT]
> **This project is deprecated. Please use [tinkerglass](https://github.com/tinkerglass-org/tinkerglass) instead.**
>
> N3 Analog was the base of tinkerglass's Goggles N3 port. Goggles N3 support is now part of
> [tinkerglass](https://github.com/tinkerglass-org/tinkerglass), and analog FPV is its
> [analog mod](https://github.com/tinkerglass-org/tinkerglass-mod-analog). I now contribute there
> instead, so this repo won't get new features or fixes.
>
> - **Install:** [tinkerglass.org](https://tinkerglass.org) (Goggles N3 firmware `01.00.0900` only).
>   If N3 Analog is on your goggles, [remove it first](https://n3analog.tamairnv.co.uk).
> - **Bugs and ideas:** open an issue on [tinkerglass](https://github.com/tinkerglass-org/tinkerglass/issues)
>   or the [analog mod](https://github.com/tinkerglass-org/tinkerglass-mod-analog/issues).
>
> The code and findings stay here for reference. Everything below describes the project as it was.

<div align="center">

# N3 Analog

### Analog 5.8 GHz FPV, dual-antenna Fusion and hardware H.264 DVR on the DJI Goggles N3

No analog bay, no AV-in dongle, no soldering, no external receiver.
Your N3 boots as stock DJI O4 digital. One menu inside the goggles switches it to live
60 FPS analog video, received on the goggles' own **Sparrow2** radio, and back again.

<p>
  <a href="https://n3analog.tamairnv.co.uk"><img src="https://img.shields.io/badge/Guide%20%26%20Downloads-n3analog.tamairnv.co.uk-0284C7?style=flat-square&labelColor=1B2430" alt="Guide and downloads"></a>
  <img src="https://img.shields.io/badge/Goggles-DJI%20N3%20(e3t__zv300)-0284C7?style=flat-square&labelColor=1B2430" alt="DJI Goggles N3">
  <img src="https://img.shields.io/badge/Firmware-01.00.0900%20only-D97706?style=flat-square&labelColor=1B2430" alt="Firmware 01.00.0900">
  <img src="https://img.shields.io/badge/RF%20Mode-100%25%20RX--Only-16A34A?style=flat-square&labelColor=1B2430" alt="100% RX-Only">
  <img src="https://img.shields.io/badge/License-GPL--3.0-D97706?style=flat-square&labelColor=1B2430" alt="GPL-3.0 License">
</p>

**[Website: install guide, flight video and downloads](https://n3analog.tamairnv.co.uk)**

**[Features](#features)** | **[Status](#status)** | **[Before you start](#before-you-start)** | **[Install](#install)** | **[Controls](#in-goggles-controls)** | **[How it works](#how-it-works)** | **[Build](#build-from-source)** | **[Credits](#credits-and-licence)**

</div>

---

## What it is

N3 Analog turns the **DJI Goggles N3** (`e3t_zv300`, firmware `01.00.0900`) into an analog FPV
receiver as well as a DJI O4 digital one. A small FM/CVBS receiver and decoder runs on the radio chip
the goggles already have, and the decoded picture is drawn natively on the goggles' screen.

It began as an N3 port of [AnalG3N](https://codeberg.org/yi5/AnalG3N) (itself built on
[LAP87/OpenDJI](https://github.com/LAP87/OpenDJI)), but it has since grown into its own project:
the N3 root and boot chain, dual-antenna Fusion on the radio's co-processor, hardware H.264
recording, the menu-over-video fix and a browser installer were all built and verified for the N3 here.

Have a **Goggles 3** instead? Use upstream [AnalG3N](https://codeberg.org/yi5/AnalG3N).

**See it flying, and get the install guide and prebuilt package, at
[n3analog.tamairnv.co.uk](https://n3analog.tamairnv.co.uk).**

---

## Features

- **Live 60 FPS analog video** (NTSC and PAL) on the goggles' OLEDs, with about 6 ms display latency.
- **Dual-antenna Fusion (`DUAL 2+3`)**: both antennas combined on the Sparrow2's 624 MHz
  co-processor at 15.36 MSPS, for a cleaner picture than either antenna alone.
- **Hardware H.264 DVR**: 640x480 at 60 FPS, 8 Mbps, encoded by the goggles' own video encoder
  (`/dev/venc`) into standard `.mp4` files with real-time timestamps. Recording does not drop
  live-view frames.
- **Menu inside DJI's own interface**, drawn over the live video: band and channel picker, antenna
  mode, DVR, themes, sounds and display options. It closes itself when you start recording.
- **One-button switching** between analog and stock DJI O4 digital. A reboot always returns to stock.
- **Optional start at power-on**: the goggles boot stock DJI, then bring analog online about
  15 seconds later with no PC attached. A kill switch turns it off without uninstalling.
- **Browser installer** (WebUSB, Chrome or Edge) with a RAM-only test mode and a permanent mode.
- **Receive-only**: the transmit registers are blocked, and nothing is ever flashed to the radio.

---

## Status

| | |
|---|---|
| **Works** | Live analog video, `DUAL 2+3` Fusion, hardware `.mp4` DVR to the microSD card, the in-goggles menu over video, analog/digital switching and boot auto-start. |
| **Rough edges** | Occasional small horizontal black ticks on some scenes; weak-signal range is still being tuned. An experimental DSP offload lives in `sdr/dsp/` (`set-dsp 1`, off by default). |
| **Only on** | **Goggles N3 (`e3t_zv300`), firmware `01.00.0900` (build `29024`)**. Other firmware is untested, and `01.00.1000` and later close the root method. |

This project is **not made, supported or endorsed by DJI**, and it is not official AnalG3N. Use it on
goggles you own, at your own risk.

---

## Before you start

- **Firmware `01.00.0900` only.** Root relies on a `dji_blackbox` bug that DJI fixed in `01.00.1000`.
- **Don't take DJI firmware updates** if you want to keep analog. An update will probably remove the
  mod and may remove your way back in.
- **Back up first.** The permanent install edits one DJI file (`/vendor/lib64/gps.default.so`). Keep a
  copy of the stock file. A bad edit can stop normal booting and need a re-flash with DJI Assistant 2.
- **You root it yourself.** See the guide on the [website](https://n3analog.tamairnv.co.uk) and the
  root notes in [`findings/`](findings/).
- **A reboot is always your undo** for the radio: nothing is written to it.

---

## Install

The full step-by-step guide is on the **[website](https://n3analog.tamairnv.co.uk)**. In short:

**Option A: browser installer.** Connect your rooted N3 over USB-C and use the flasher on the website,
or run it locally:

```bash
cd web && npm install && npm run dev
```

Run `adb kill-server` first so the browser can claim the USB connection. Try **RAM-only** first, then
**Permanent** once you're happy.

**Option B: manual ADB install.**

1. Back up `/vendor` (at least `/vendor/lib64/gps.default.so`) to your PC.
2. Stage the radio files in `/data/local/tmp/odji/`: `s2_ap_hook_cp.bin`, `s2_cp_hook_n3.bin` and
   `s2_rf_switch.sh` (`chmod 755`).
3. Copy `s2_sdr_daemon`, `mod_analog_menu.so` and the other `mods/*.so` files into `/vendor/` from the
   `u:r:dji_services:s0` context (the `adb shell` `su` context can't write `/vendor`). Check the MD5s
   and always remount `/vendor` read-only afterwards.
4. Test from RAM: start the UI mods and `/vendor/s2_sdr_daemon --daemon`, and check video, Fusion and DVR.
5. Optional auto-start: patch **your own** stock `gps.default.so` with
   [`n3boot/patch_gps_hook.py`](n3boot/patch_gps_hook.py) (14 bytes; no DJI files are shipped here),
   install it with `/vendor/b.so` and `/vendor/odji_boot.sh`, then reboot.

**Recordings** are saved to `DCIM/AnalG3N/AnalG3N_XXXX.mp4` on the microSD card (exFAT), or to
`/data/local/tmp/odji/dvr/` if there's no card.

**Kill switch:** `adb shell 'touch /data/local/tmp/odji/DISABLED'` (remove the file to re-enable).
**Full undo:** restore your stock `gps.default.so` and delete the added files in `/vendor` and
`/data/local/tmp/odji/`.

---

## In-goggles controls

| Action | Control |
|---|---|
| **Open the menu** | Hold the 5D stick **UP** for about 1 s, or press **OK** while watching analog |
| **Start analog** | **ANALOG FPV**, choose band/channel and antenna (**DUAL 2+3** recommended), then **START ANALOG FPV** |
| **Start / stop DVR** | **DVR REC** (the menu closes itself) |
| **Back to DJI digital** | **EXIT TO DJI O4**, a short press of **BACK** on the analog picture, or reboot |
| **Navigate** | `UP` / `DOWN` move, `OK` opens or toggles, `BACK` goes up a level; `LEFT` / `RIGHT` for sliders and the channel grid |

---

## How it works

Verified live on an N3 (`e3t_zv300`, fw `01.00.0900`, build `29024`). Full notes are in [`findings/`](findings/).

<details>
<summary><strong>Root: the <code>dji_blackbox</code> DUML bug</strong></summary>

`dji_blackbox` runs as root in the `dji_services` SELinux domain. One of its DUML log-export handlers
passes a client string to an unquoted `system()` call, so a `;` runs a command as root. From there,
`adbd` is restarted with a root SELinux label. DJI fixed this in `01.00.1000`. The research comes from
LAP87/OpenDJI; the N3 offsets were re-verified here. See
[`findings/root-and-security/n3-root-and-persistence.md`](findings/root-and-security/n3-root-and-persistence.md).

</details>

<details>
<summary><strong>Writing to <code>/vendor</code> and starting at power-on</strong></summary>

`/system` is protected by dm-verity and is never touched. The `dji_services` domain can write flat
files to `/vendor`, so everything is installed there (`tools/root/vendor_push.py`). For auto-start, a
spare entry in `/vendor/lib64/gps.default.so` is changed to load a tiny freestanding starter, `b.so`,
which runs once per boot inside `dji_sys`, honours the kill switch and launches `odji_boot.sh`. That
script boots stock first, starts the decoder idle, relaunches the DJI UI with the mods, and puts the
stock UI back if the modded one ever dies.

</details>

<details>
<summary><strong>Analog receive on Sparrow2</strong></summary>

A volatile receive image is loaded onto the Sparrow2 radio at runtime (`sdr/s2_rf_switch.sh`). The
radio's 624 MHz co-processor (`sdr/s2_cp_hook_n3.c`) combines both antennas, and the ARM64 daemon
(`sdr/s2_sdr_daemon.c`) decodes the CVBS video at 60 FPS and feeds the hardware H.264 encoder for the
DVR (`sdr/dvr_mp4.h`). Transmit is blocked.

</details>

<details>
<summary><strong>The menu over the video</strong></summary>

On the N3 the mods are loaded privately from flat `/vendor`, so the video mod couldn't find the menu's
drawing functions and the menu opened invisibly behind the video. The video mod now finds them by
walking the loaded libraries (`dl_iterate_phdr`), so the menu draws on top
(`mods/mods/sdr-view/sdr_view.c`).

</details>

---

## Build from source

N3 build helpers live in [`n3boot/build/`](n3boot/build/). `patch_tmp_paths.py` rewrites `/tmp/odji-*`
paths to `/data/local/tmp/o/*` for the N3's SELinux rules.

**Daemon (`s2_sdr_daemon`)**, needs the Android NDK and Python 3:

```bash
cd sdr
aarch64-linux-android28-clang -mcpu=cortex-a53 -mno-outline-atomics -O3 \
  -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static \
  -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096 \
  -o s2_sdr_daemon s2_sdr_daemon.c cvbs/cvbs.c cvbs/cvbs_sync.c cvbs/cvbs_line.c cvbs/cvbs_field.c
python3 ../n3boot/build/patch_tmp_paths.py s2_sdr_daemon
```

**Menu mod (`mod_analog_menu.so`):**

```bash
cd mods/mods/analog-menu
aarch64-linux-android28-clang -O2 -Wall -Wextra -fPIC -fvisibility=hidden \
  -I../.. -shared -o ../../build/mod_analog_menu.so analog_menu.c
python3 ../../../n3boot/build/patch_tmp_paths.py ../../build/mod_analog_menu.so
```

**Radio hooks and boot starter:** the Sparrow2 hooks build with `arm-none-eabi-gcc` (see
`sdr/Makefile`); `b.so` builds `-nostdlib` from [`n3boot/n3_boot.c`](n3boot/n3_boot.c).

**Host tests:**

```bash
cd mods/mods/analog-menu && sh test_host.sh
cd sdr/cvbs && cc -O2 test_cvbs.c cvbs.c cvbs_sync.c cvbs_line.c cvbs_field.c -lm -o test_cvbs && ./test_cvbs
```

| Directory | Contents |
|---|---|
| [`sdr/`](sdr/) | Sparrow2 hooks, the ARM64 daemon, CVBS decoder, H.264 MP4 muxer and RF-switch script |
| [`mods/`](mods/) | The mod loader and the UI, display and video mods |
| [`n3boot/`](n3boot/) | Boot starter `b.so`, `odji_boot.sh`, `patch_gps_hook.py` and the path patcher |
| [`web/`](web/) | WebUSB browser installer |
| [`tools/`](tools/) | DUML and root tooling, USB mirror, latency test, safe restore |
| [`findings/`](findings/) | Verified notes on root, SELinux, the boot chain, firmware and the radio |

---

## Credits and licence

This project builds on other people's work:

- **[LAP87/OpenDJI](https://github.com/LAP87/OpenDJI)**: the original Sparrow2 research, DUML and root
  tooling, and the mod loader.
- **[AnalG3N](https://codeberg.org/yi5/AnalG3N)** (mirror: [`0x796935/AnalG3N`](https://github.com/0x796935/AnalG3N)):
  the analog FPV mod this started from, including the UI, CVBS decoder, themes and QoL features.
- **[tchomes/HaloG3N](https://codeberg.org/tchomes/HaloG3N)**: the native-resolution scaler and
  presenter work adapted into AnalG3N `v9.2.0`.

**Licence: GNU GPL-3.0-or-later** (see [`LICENSE`](LICENSE)). Code originally from OpenDJI remains
`Copyright (c) 2026 LAP87` under MIT (see [`LICENSE.MIT`](LICENSE.MIT), [`mods/LICENSE`](mods/LICENSE),
[`mods/NOTICE`](mods/NOTICE)); files still marked MIT are unmodified OpenDJI code.

<br>

<div align="center">
  <sub>Built for FPV pilots. "DJI", "Goggles N3" and "O4" are trademarks of DJI. This is an independent, unofficial open-source project for personally owned hardware, not affiliated with or endorsed by DJI.</sub>
</div>
