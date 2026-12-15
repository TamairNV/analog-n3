# N3 Analog — Web Flasher

Simple static browser flasher for **DJI Goggles N3 (`e3t_zv300`, fw `01.00.0900`)** over WebUSB / WebADB (`@yume-chan/adb`).

## Modes
- **Flash to RAM (Temporary):** Stages volatile Sparrow2 RF hooks (`s2_ap_hook_cp.bin`, `s2_cp_hook_n3.bin`, `s2_rf_switch.sh`) + `s2_sdr_daemon` with SHA-256 verification. Zero changes to boot files — a reboot returns 100% stock DJI O4.
- **Permanent Mode (Auto-Start):** Pulls and downloads a local backup of stock `/vendor/lib64/gps.default.so`, applies the MD5-gated 14-byte `DT_NEEDED /vendor/b.so` patch in-browser (same logic as `n3boot/patch_gps_hook.py`), stages `b.so` + `odji_boot.sh` + daemon + hooks, and includes a one-click boot kill-switch (`DISABLED`).
- **Demo Mode:** Lets visitors preview both modes without goggles plugged in.

## Run & Build
```bash
cd web
npm install
npm run sync-payload   # copies latest N3 files into public/payload/ + SHA-256 manifest.json
npm run dev            # local preview (http://localhost:5173)
npm run build          # static site -> web/dist/
```

> Run `adb kill-server` before clicking **Connect Goggles (WebUSB)** so Chrome/Edge can claim the USB interface.
