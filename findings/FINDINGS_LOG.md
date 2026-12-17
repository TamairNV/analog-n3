# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-17

| Finding | Status | Source |
|---|---|---|
| **Black ticks on bright scenes are the tail of a noise-split wrapped-white run.** N3 FM int8 wraps past +127 (~135 IRE). `unwrap_in` unwrapped a run below `tip - 0.25*sync_h` only when its immediate neighbour was bright; at noise (CNR 16–22 dB) noise splits the wrapped region, so the leading sub-run is unwrapped but the tail stays negative and renders as black horizontal ticks. Host repro: `test_cvbs bright` dark garbage at 10.24 MSPS CNR22 3.89 % (15.36 MSPS CNR22 4.98 %, CNR16 21.75 %). Once a wrapped run is found, unwrap its remaining zone below `tip` around it: dark garbage 0.000 % at 10.24/15.36 MSPS CNR22 (15.36 CNR16 1.32 %), all other modes unchanged. | ⚠️ host-verified, not yet on goggles | `sdr/cvbs/cvbs_line.c` `unwrap_in`, `test_cvbs bright` (this commit) |

## 2026-12-15

| Finding | Status | Source |
|---|---|---|
| **Root cause of the "seconds-ahead" desyncs (full-picture re-locks):** `cvbs_acquire` writes grid, levels and standard before it can still fail (no V-sync in the stretch). A failed re-lock from a lock left the new grid with the old field origin, so the decoder asked for samples tens of seconds ahead. A failed attempt now restores what it changed. Weak antenna (ANT3, about −84 dBm): before the fix, a desync within 40 s; after, 9 min with 0 desyncs. | ✅ live | `sdr/cvbs/cvbs.c` `acquire()` (775e2c5) |
| **N3 FM levels wrap:** int8 = ±π/sample at 10.24 MSPS gives tip −83, blank −34, 100 IRE white about +90. Bright camera content passes +127 and wraps to the bottom, giving zigzag garbage and magenta blotches in bright areas (flight DVR). Locked picture samples far below the tip that touch bright picture are unwrapped (+256). `test_cvbs bright`: garbage 80 % → 0–4 %. | ✅ host + DVR | `cvbs_unwrap_update`, `unwrap_in` (0a1a47d) |
| **Exact-zero runs are not erasures:** the FM stream holds about 700 runs/s of exact 0 (≥ 12 samples) on a strong link and 2000–2800/s weak, but the samples around them also sit at 0. That is the 6-bit discriminator quantising flat picture near code 0, not fades. Bridging them (901f579) raised specks on all 5 real captures and drew bright bars on weak signal; reverted in 08dff2e. | ❌ disproven (replay) | 08dff2e |
| **Phase-impulse doublets** (+d then −d between two agreeing neighbours; idea from tinkerglass FM-CLICKS.md): 10–19k/s at 0.25 span on weak captures, missed by the lone-click filter. Averaging each pair cut specks a lot on the B/W bench captures (weak2 4.41 → 1.67 %, ANT3 0.60 → 0.37 % at 0.04 span). But at 10.24 MSPS the colour carrier (2.3–2.9 samples a cycle) looks the same: PAL bars chroma 0.99 → 0.48–0.76, and the synthetic colour picture got worse (err 4.87 → 5.6) even with a quiet-surroundings check. Not shipped. It needs the IQ amplitude (CP / hook side) or a colour-scene capture to tune against. | ❌ at 10.24 MSPS (host) | not committed |
| **15.36 MSPS (CP) beats 10.24 on the same link:** `test_cvbs aa` mean err 3.00 vs 4.87 at 20 dB CNR (in 10.24 MHz), snow 0.11 % vs 1.45 %. A 15-tap input low-pass above 12 MSPS adds about 5 % (2.86). | ⚠️ host | 3933258 |
| **Fade-burst hiding:** sync-tip roughness (mean abs first difference) flags fs/3 noise bursts; runs of noisy lines are replaced by the previous field. `test_cvbs fade` snow: 3.6 → 1.1 %, 5.6 → 1.2 %, 13 → 5.5 %. | ✅ host + live | `noise_burst` (f44f57a), `set-nzhide 0\|1` |
| **N3 bandwidth / antennas:** 10 MHz RX bandwidth produced about 10× more fs/3 bursts than 20 MHz (kept at 20 MHz). ANT3 is about 19 dB below ANT2 on the bench. `set-antenna dual` does not engage on fw 0900. | ✅ live | n3-support bench notes |
| **Picture freezes (0.3–1.2 s, "[gap]"):** the picture shm (`/data/local/tmp/o/shm`) is an ext4 MAP_SHARED file. After writeback, the first store to a page sleeps in `page_mkwrite` on the jbd2 journal (t44: `prev_ren_ms` = whole gap, `nvcsw=1`, `majflt=0`). Writes to the log on `/data` also block for up to 0.5 s. tmpfs is denied to `u:r:su:s0` (/tmp, /mnt, /dev files and `mount -t tmpfs`). Remounting `/data` with `lazytime` is allowed but did not remove the gaps (2 in 10 min). The log now goes through rings drained by a CFS thread. | ✅ live | 032e1bb, a7239d4 |
| **Present thread (demod writes an anonymous shadow; a FIFO 1 thread copies it into the shm) is not safe:** demod gaps went to 0, but both soaks with it (t45, t46) died 14–29 min in. dji_sys got SIGPIPE and init SIGKILLed its process group (daemon + dji_glasses): no picture until reboot. Kernel "need push" warnings against our task for `Thread_Monitor`/`rcuc` (both FIFO 1) and `do_fault` storms came first. It is now opt-in (`$ODJI_DIR/n3_present`). A retry should use a separate process at CFS priority. | ❌ live | 8ff9e2b → a7239d4 |
| **Recording cost:** the DVR blitted 640×360 on the demod thread for every accepted field (ren_us 3–7.5 ms, fps 50) and left the clip as dirty page cache. It now records at 30 fps and calls `sync_file_range` + `FADV_DONTNEED` every MiB. Each stream "[stall]" matched exactly one radio hole: the USB reader (main thread) stopped. `[perf]` now prints `main_max_ms`/`poll_max_ms` to find out why. | ⚠️ live, not yet soaked clean | a7239d4 |

## 2026-12-07

| Finding | Status | Source |
|---|---|---|
| **Sparrow2 `IM*H` v2 container scheme documented offline (G3 radio set 5/5 `plain_cksum` match):** content key = AES-128-ECB unwrap of the per-file `scramble_key_encrypted`; payload = AES-128-CTR (zero nonce, BE counter, single cipher across chunks, 32 B chunk padding); self-verification via `plain_cksum` + SHA-256 `payload_digest`. Header key hierarchy: fourcc family tag, product-generation tag, per-file content key — G3 and N3 builds carry different generation tags for checksum-identical plaintext. | ⚠️ static | [sparrow2-container-encryption](sdr/sparrow2-container-encryption.md), [crypto-and-containers](root-and-security/crypto-and-containers.md), [sparrow2-architecture](sdr/sparrow2-architecture.md) |
| **First live over-the-air analog FPV video decode on DJI Sparrow2 (G3 `5805 MHz` NTSC) + `CMD_IQ_STREAM_RAW` (`25.52 MB/s`):** Integrated `fm_cvbs_demod.c` into freestanding `s2_sdr_daemon` (`105,768 B`, zero libc/libm); calibrated flywheel PLL acquisition (`hsync_locked`/`missed_hsync`), plateau midpoint slicing, and burst color killer (`25.02 dB` host PSNR @ `242 fps`, `ALL PASS`); proved G3 `RXDFE0..3` all receive 5.8 GHz, single-ant `bw=4` avoids 2× DMA ZOH, `tune_5g_sync` needs `35 ms` RFIC settle delay, and O4 idle scan gates 5.8 GHz on a `~51 ms ON / ~60 ms OFF` cycle; decoded live `5805 MHz` (`A4`, `-38 dBm`, `15,737.70 Hz` `corr=0.913`) NTSC video directly on G3 (`hsync=70..154 vsync=1..2 cvbs=1`). | ✅ live | [analog-fm-cvbs-and-ui](sdr/analog-fm-cvbs-and-ui.md), [rxdfe-and-iq-streaming](sdr/rxdfe-and-iq-streaming.md) |
| **Goggles 3 (`e3t_zv902`, fw `01.00.1400`, build `32055`) full live Sparrow2 SDR parity (tested on Windows `libusb-win32` + WSL2):** Fixed Windows `MI_04` enumeration (`adb_enable.py`, `duml/transport.py`) and cross-platform `LkConsole`; decrypted G3 `lk`/`ap`/`l1c`; ported `-DTARGET_G3_1400` hook (`0x00051000`, Band 4 `5470.5–5969.5 MHz`) and `CMD_RESTORE_DIGITAL` (`cmd=14`); discovered all 4 `RXDFE0..3` tick on G3 (`wa521`). Live G3 verification: `27.47 MB/s` USB 3.0 bench, `TXDFE` guard `0xe0000001`, `92–163 ms` R1/R4/R8 lock, `15.36`/`30.72 MSPS` `RXDFE2/3` I/Q capture, 47-ch `s2_sdr_daemon` scan + `OSDR` canvas, `<100 ms` digital restore, and clean stock reset (`2ca3:1020` `5000M`). | ✅ live | [g3-root-and-comparison](root-and-security/g3-root-and-comparison.md), [rxdfe-and-iq-streaming](sdr/rxdfe-and-iq-streaming.md) |
| **L1C `bw_code → MSPS` table (`0x47670`), `RXDFE_DUMP_CTRL` (`0x71202e64`), `g_link_ctx` (`0x20052a18`), zero-copy `CMD_IQ_STREAM_RAW` (`cmd=13`), and freestanding FM-CVBS demodulator (`fm_cvbs_demod.c`):** `bw_code 3` = `7.68 MSPS` (`30.72 MB/s`), `bw_code 4` = `15.36 MSPS` (`61.44 MB/s`). Host verification of `fm_cvbs_demod.c` (aarch64 `8,512 B`, 0 warnings): `24.96 dB` PSNR @ `15.36 MSPS` / `237.7 fps`, `21.90 dB` @ `10 dB` SNR, `23.77 dB` @ `7.68 MSPS` / `586.1 fps`. Live `CMD_IQ_STREAM_RAW` & physical VTX calibration pending. | ⚠️ static+host | [rxdfe-and-iq-streaming](sdr/rxdfe-and-iq-streaming.md), [analog-fm-cvbs-and-ui](sdr/analog-fm-cvbs-and-ui.md) |
| **G3 `fw 1400` & N3 `fw 0900` firmware verification:** Verified 51 `'D'` ioctls on `/dev/dji_display`, `'I'` `VIDEO_IN` (`sizeof=432`), G3 Iris6 (`iriscfg 40 1 <1\|2\|4\|6>`), identical G3/N3 input key mappings (`zv902_gui_input.json`), and corrected 10 third-party misconceptions (`18d1:d00d`, `SDRH` dual XOR + `-100` sentinel, `dm-verity` on `/system`, USB `wl_prot_vdec` transport). | ✅ static | [g3-root-and-comparison](root-and-security/g3-root-and-comparison.md), [display-compositor-and-ui](mods-and-ui/display-compositor-and-ui.md) |
| **`s2_sdr_daemon` + `mod_sdr_view.so` + `odji_analog_start.sh` live end-to-end on N3:** 47-channel 5.8 GHz scanner (~7 s), `<100 ms` `DIGITAL ↔ ANALOG` switch, `OSDR` `640×360` live FFT/waterfall/FM baseband canvas, optimized `CMD_IQ_STREAM_I8` (`6.01 MB/s` `decim=2`, `8.23 MB/s` `decim=1`), and clean `--stop` restore to stock `2ca3:1020`. | ✅ live | [analog-fm-cvbs-and-ui](sdr/analog-fm-cvbs-and-ui.md) |

## 2026-12-06

| Finding | Status | Source |
|---|---|---|
| **Band 4 expanded to continuous `5470.5–5969.5 MHz` (`NF 0x08ec..0x0adf`):** LK ITCM patch (`0x71047e30..b068`) tunes all 48 analog FPV channels; `CMD_SCAN_CH` separates noise floor (`rms ~3–4`) from active signals (`rms 56–88`); TXDFE (`0x52080000..0x5209ffff`) hard-blocked in `s2_ap_hook.c`. | ✅ live | [rxdfe-and-iq-streaming](sdr/rxdfe-and-iq-streaming.md) |
| **Volatile AP USB 3.0 hook (`usb0bulk10`, `27.37 MB/s`) & live 15.36/30.72/61.44 MSPS 2×2 MIMO I/Q capture:** `s2_ap_hook.bin` (`0x00051000`, MPU `R12` mapping `0x73000000..0x733fffff`) runs alongside `dji_sdrs_agent`, capturing live `RXDFE2/3` I/Q via `0x50020000` Ch1 DMA → `0x731d8000` and tuning 5.1–5.2 / 5.725–5.875 GHz (`CMD_TUNE_5G`). | ✅ live | [rxdfe-and-iq-streaming](sdr/rxdfe-and-iq-streaming.md) |
| **All 6 Sparrow2 firmware images decrypted live to plaintext (`1.77 MB`):** Using `mb 0x6110bcc9 0x57` in LK and `sparrow2_lk_dump.py`, `lk`, `scp`, `dsp`, `l1c`, `cp`, and `ap` were dumped from RAM in plaintext. | ✅ live | [sparrow2-architecture](sdr/sparrow2-architecture.md) |
| **Interactive Sparrow2 LK UART console (`] `) on `/dev/ttyS1` & `usbfs`-only `brload`:** `gpio0` `11 ms` pulse → `2ca3:0040` → `die_probe brload` → LK `18d1:d00d` (`eagle-fpga`) with 20 console commands (`dw`, `mw`, `mc`, `chain`). | ✅ live | [sparrow2-architecture](sdr/sparrow2-architecture.md) |
| **`analog-menu` v0.2/v0.3 built & host-tested:** 3-blade settings menu, pending/15s trial/armed lockout, `11×8` channel grid, 6 role-based themes, opt-in touch hit-testing. | ⚠️ host | [display-compositor-and-ui](mods-and-ui/display-compositor-and-ui.md) |
| **SELinux `unrd_flush` & `dcs_server` resolved:** `dji_services` has `blk_file:write` on `mmcblk0p2` (`su:s0` denied `-13`) and `allowx` `0x7581, 0x7584..0x7587` (`0x7582` denied); `/init.rc` shadows `djiconfigstore.rc`, so `dcs_server` runs live (`cali_raw1` AGPS sync). | ✅ live | [selinux-and-injection](root-and-security/selinux-and-injection.md) |
| **`duss_event_shell` (`00/89` → `00/8a`) live over USB & die console (`09/55 0064/0018`) scoped negative:** PC `0x2a` reaches `0x3c`/`0xbc`/`0x8e` shell (`msg_send`), proving `09/55 0064/0018` is gated inside the die on both N3 `0900` and G3 `1400`. | ✅/❌ | [duml-and-duss](protocol/duml-and-duss.md), [radio-control-and-telemetry](sdr/radio-control-and-telemetry.md) |
| **Reflective ELF64 loader (`elf_loader.c`) & `policy_assert.py`:** Loads 16/17 aarch64 N3 mods via `process:execmem` under `qemu-aarch64` `linker64`; 25/25 SELinux CIL assertions pass. | ⚠️ static+qemu | [selinux-and-injection](root-and-security/selinux-and-injection.md) |
| **External analog routes (R1–R5) rejected:** Project committed strictly to internal Sparrow2 SDR reception. | ✅ policy | [rejected-external-routes](sdr/rejected-external-routes.md) |

## 2026-12-05

| Finding | Status | Source |
|---|---|---|
| **`UNR0` dual-copy format & A/B slot switcher decoded:** Head/items CRC-32 verified live on `env` (`@0x0`/`@0x800000`, `generation` = commit ordinal); `dji_update_engine` switches slots via `unrd` + `MMC_IOC_CMD` (`EXT_CSD[179]`). | ✅ live+static | [bootchain-ab-and-recovery](root-and-security/bootchain-ab-and-recovery.md) |
| **`libew_gls.so`, `CompositorPriv` & `disp_agent` mapped:** `1,820` debug symbols, `664` `__ew_mw_pushes` slots, `PrivThread` 20 ms `doComposing`, display-thread postprocess callbacks. | ✅ static | [display-compositor-and-ui](mods-and-ui/display-compositor-and-ui.md) |

## 2026-12-04

| Finding | Status | Source |
|---|---|---|
| **PC → goggles 1080p60 H.264 OMX tunnel visually confirmed:** `vc8000d -> extra_blending` over TCP `5572` with `ODJI_PC_DISPLAY_RELEASE=1`. | ✅ live | [display-compositor-and-ui](mods-and-ui/display-compositor-and-ui.md) |
| **Button beep mute confirmed:** Interposing `buzzer_play`/`buzzer_stop` in `libapp_util.so` silences the PWM buzzer (menu WAV redirect ineffective). | ✅ live | [display-compositor-and-ui](mods-and-ui/display-compositor-and-ui.md) |

## 2026-12-03

| Finding | Status | Source |
|---|---|---|
| **G3 (`ZV902`, `fw 1400`) session root & shared C5 Sparrow2 die:** Toolya `07/60..65` grants `u:r:su:s0` ADB; identical C5 die, 11-iface map, and `09/45`/`09/0d` gating as N3. | ✅ live | [g3-root-and-comparison](root-and-security/g3-root-and-comparison.md) |
| **`09/0d` channel select is link- and UI-gated, ignored by UI:** Acked `00` with linked drone in Transmission menu, but UI channel remains authoritative. | ✅ live | [radio-control-and-telemetry](sdr/radio-control-and-telemetry.md) |

## 2026-12-02

| Finding | Status | Source |
|---|---|---|
| **`odji-mods` live injection & bionic `LD_PRELOAD` deadlock rule:** `stdio`/`pthread`/`dirent` in `LD_PRELOAD` deadlocks bionic API 28; `flock` crash guard fixes re-exec false trips; `aw99703-bl` backlight dim verified; boot `boot-adb.sh` injection (M2) rejected due to SELinux `system_data_file` no-exec. | ✅/❌ | [mod-framework-and-bionic](mods-and-ui/mod-framework-and-bionic.md) |
| **All 601 ELFs in ZV300 `0900` decompiled (`335,189` functions) & `0112`–`1300` audited:** `0900 -> 1000` adds `bb_misc_path_char_whitelist_check`; `1100+` enables `UFIE` encryption while keeping `antirollback=0`. | ✅ static | [zv300-firmware-matrix](firmware/zv300-firmware-matrix.md), [decompilation-map](firmware/decompilation-map.md) |
| **`dji_sdrs_agent` (`0x8e`) & `hdvt_gnd` (`0x0e`) DUML addresses live-verified.** | ✅ live | [radio-control-and-telemetry](sdr/radio-control-and-telemetry.md) |

## 2026-12-01 & Earlier (Nov 2026)

| Date | Finding | Status | Source |
|---|---|---|---|
| 12-01 | WLM (`0xee`) logs `freq_band_5_8G=1` with link, but lacks manual frequency setters (`wlm_lk_ctrl_set_sdr_param` derives band from Wi-Fi). | ✅/❌ | [radio-control-and-telemetry](sdr/radio-control-and-telemetry.md) |
| 11-30 | `sys_perf` 4-dir hook chain & `S2Whole` (`0x64f6`, 64 opcodes) / `/dev/ttyS1` telemetry parser; `rf_nvram` & `S2Whole` contain no frequency tuning. | ✅/❌ | [n3-root-and-persistence](root-and-security/n3-root-and-persistence.md), [radio-control-and-telemetry](sdr/radio-control-and-telemetry.md) |
| 11-29 | **First N3 root (`fw 0900`):** `dji_blackbox` `19/31` RCE → `boot-adb.sh` → `u:r:su:s0` ADB; `flight_record` v14 XOR container decoded offline. | ✅ live | [n3-root-and-persistence](root-and-security/n3-root-and-persistence.md), [crypto-and-containers](root-and-security/crypto-and-containers.md) |
| 11-26 | `0x00/0x4f` identity XML pull (`3,360 B`) & USB composition switching mapped. | ✅ live | [duml-and-duss](protocol/duml-and-duss.md) |
| 11-04..07 | GUI `0x53` 52-node tree read, unprivileged UVC-in/0x53 write gates, SD Album H.264 playback. | ✅/❌ | [duml-and-duss](protocol/duml-and-duss.md) |
| 10-31..11-03 | PC-mode DUML (`IF4` `ff/43/01`) & AOA protocol decoded. | ✅ live | [duml-and-duss](protocol/duml-and-duss.md) |
