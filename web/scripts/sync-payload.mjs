#!/usr/bin/env node
/**
 * Syncs compiled N3 RAM + Permanent release files into web/public/payload/
 * and writes manifest.json with real SHA-256 digests and sizes.
 */
import { createHash } from "node:crypto";
import { copyFileSync, existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const webDir = resolve(here, "..");
const repoDir = resolve(webDir, "..");
const outDir = join(webDir, "public", "payload");
mkdirSync(outDir, { recursive: true });

const versionPath = join(repoDir, "mods", "analg3n_version.h");
let version = "9.2.0";
if (existsSync(versionPath)) {
  const m = readFileSync(versionPath, "utf8").match(/#define\s+ANALG3N_VERSION\s+"([^"]+)"/);
  if (m) version = m[1];
}

const candidates = [
  {
    name: "s2_ap_hook_cp.bin",
    sources: [join(repoDir, "sdr", "s2_ap_hook_cp.bin")],
    remotePath: "/data/local/tmp/odji/s2_ap_hook_cp.bin",
    mode: "ram",
    targetType: "odji",
    permission: 0o644,
    description: "Volatile Sparrow2 AP hook (CP-enabled, 9.3 ms ring)",
  },
  {
    name: "s2_cp_hook_n3.bin",
    sources: [join(repoDir, "sdr", "s2_cp_hook_n3.bin")],
    remotePath: "/data/local/tmp/odji/s2_cp_hook_n3.bin",
    mode: "ram",
    targetType: "odji",
    permission: 0o644,
    description: "Volatile Sparrow2 CP 624 MHz DSP hook (DUAL 2+3 Fusion)",
  },
  {
    name: "s2_rf_switch.sh",
    sources: [join(repoDir, "sdr", "s2_rf_switch.sh")],
    remotePath: "/data/local/tmp/odji/s2_rf_switch.sh",
    mode: "ram",
    targetType: "odji",
    permission: 0o755,
    description: "Volatile Sparrow2 RF switcher (100% RX-only)",
  },
  {
    name: "s2_sdr_daemon",
    sources: [
      join(repoDir, "sdr", "s2_sdr_daemon"),
      join(repoDir, "..", "build", "daemon.t37p"),
      join(repoDir, "installer", "payload", "s2_sdr_daemon"),
    ],
    remotePath: "/data/local/tmp/odji/stage/s2_sdr_daemon",
    mode: "ram",
    targetType: "vendor-stage",
    permission: 0o755,
    description: "ARM64 SDR, CVBS & Hardware H.264 MP4 DVR daemon (staged for /vendor)",
  },
  {
    name: "mod_analog_menu.so",
    sources: [
      join(repoDir, "mods", "build", "mod_analog_menu.so"),
      join(repoDir, "installer", "payload", "mods", "mod_analog_menu.so"),
    ],
    remotePath: "/data/local/tmp/odji/mods/mod_analog_menu.so",
    mode: "ram",
    targetType: "vendor-stage",
    permission: 0o644,
    description: "In-goggles Cascade UI menu mod (auto-closes on DVR REC for 60 FPS live view)",
  },
  {
    name: "b.so",
    sources: [join(repoDir, "installer", "payload", "b.so")],
    remotePath: "/data/local/tmp/odji/stage/b.so",
    mode: "permanent",
    targetType: "vendor-stage",
    permission: 0o755,
    description: "Freestanding boot starter (loads odji_boot.sh once per boot)",
  },
  {
    name: "odji_boot.sh",
    sources: [join(repoDir, "n3boot", "odji_boot.sh")],
    remotePath: "/data/local/tmp/odji/stage/odji_boot.sh",
    mode: "permanent",
    targetType: "vendor-stage",
    permission: 0o755,
    description: "N3 boot launcher with stock-UI fallback & kill-switch",
  },
];

const files = [];
for (const c of candidates) {
  const src = c.sources.find((p) => existsSync(p));
  if (!src) {
    console.warn(`skip (not found): ${c.name}`);
    continue;
  }
  const dst = join(outDir, c.name);
  copyFileSync(src, dst);
  const bytes = readFileSync(dst);
  const sha256 = createHash("sha256").update(bytes).digest("hex");
  files.push({
    name: c.name,
    url: `./payload/${c.name}`,
    remotePath: c.remotePath,
    mode: c.mode,
    targetType: c.targetType,
    permission: c.permission,
    size: bytes.byteLength,
    sha256,
    description: c.description,
  });
  console.log(`staged [${c.mode}] ${c.name} (${bytes.byteLength} B, sha256=${sha256.slice(0, 12)}...)`);
}

const manifest = {
  version,
  generatedAt: new Date().toISOString(),
  targetDevice: "e3t_zv300",
  targetFirmware: "01.00.0900",
  files,
};

writeFileSync(join(outDir, "manifest.json"), JSON.stringify(manifest, null, 2) + "\n");
console.log(`wrote ${join(outDir, "manifest.json")} (${files.length} files, v${version})`);
