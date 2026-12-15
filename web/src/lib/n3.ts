import { GPS_PATCHED_MD5, GPS_STOCK_MD5, patchGpsDefaultSo } from "./gps_patch.ts";
import type { GogglesTransport } from "./transport.ts";

export interface DeviceInfo {
  product: string;
  firmware: string;
  incremental: string;
  supported: boolean;
  freeKb: number;
  killSwitch: boolean;
  gpsState: "stock" | "patched" | "unknown";
  gpsMd5: string;
  installedDaemonMd5: string;
}

export interface ManifestEntry {
  name: string;
  url: string;
  remotePath: string;
  mode: "ram" | "permanent";
  targetType: "odji" | "vendor-stage";
  permission: number;
  size: number;
  sha256: string;
  description: string;
}

export interface ReleaseManifest {
  version: string;
  generatedAt: string;
  targetDevice: string;
  targetFirmware: string;
  files: ManifestEntry[];
}

export interface FlashProgress {
  step: number;
  total: number;
  detail: string;
}

export const ODJI_DIR = "/data/local/tmp/odji";
export const STAGE_DIR = "/data/local/tmp/odji/stage";

export async function sha256Hex(data: Uint8Array): Promise<string> {
  const copy = new Uint8Array(data.byteLength);
  copy.set(data);
  const digest = await crypto.subtle.digest("SHA-256", copy);
  return Array.from(new Uint8Array(digest), (b) => b.toString(16).padStart(2, "0")).join("");
}

export async function inspectDevice(t: GogglesTransport): Promise<DeviceInfo> {
  const [prod, fw, inc, df, dis, md5s] = await Promise.all([
    t.sh("getprop ro.product.device"),
    t.sh("getprop ro.dji.build.version"),
    t.sh("getprop ro.build.version.incremental"),
    t.sh("df -k /data/local/tmp 2>/dev/null | tail -n 1"),
    t.sh(`test -f ${ODJI_DIR}/DISABLED && echo 1 || echo 0`),
    t.sh(`md5sum /vendor/lib64/gps.default.so /vendor/s2_sdr_daemon 2>/dev/null || true`),
  ]);

  const product = prod.out.trim() || "unknown";
  const firmware = fw.out.trim() || "unknown";
  const incremental = inc.out.trim() || "unknown";
  const supported = product === "e3t_zv300" && firmware.startsWith("01.00.0900");

  let freeKb = 0;
  const cols = df.out.trim().split(/\s+/);
  if (cols.length >= 4) {
    const parsed = Number.parseInt(cols[3], 10);
    if (Number.isFinite(parsed)) freeKb = parsed;
  }

  let gpsMd5 = "";
  let installedDaemonMd5 = "";
  for (const line of md5s.out.split(/\r?\n/)) {
    const m = line.trim().match(/^([0-9a-fA-F]{32})\s+(.+)$/);
    if (!m) continue;
    if (m[2] === "/vendor/lib64/gps.default.so") gpsMd5 = m[1].toLowerCase();
    if (m[2] === "/vendor/s2_sdr_daemon") installedDaemonMd5 = m[1].toLowerCase();
  }

  const gpsState: DeviceInfo["gpsState"] =
    gpsMd5 === GPS_STOCK_MD5 ? "stock" : gpsMd5 === GPS_PATCHED_MD5 ? "patched" : "unknown";

  return {
    product,
    firmware,
    incremental,
    supported,
    freeKb,
    killSwitch: dis.out.trim() === "1",
    gpsState,
    gpsMd5,
    installedDaemonMd5,
  };
}

export async function loadManifest(): Promise<ReleaseManifest | null> {
  try {
    const res = await fetch("./payload/manifest.json", { cache: "no-store" });
    if (!res.ok) return null;
    return (await res.json()) as ReleaseManifest;
  } catch {
    return null;
  }
}

export async function setKillSwitch(t: GogglesTransport, enable: boolean): Promise<void> {
  await t.sh(enable ? `touch ${ODJI_DIR}/DISABLED` : `rm -f ${ODJI_DIR}/DISABLED`);
}

export function triggerDownload(filename: string, bytes: Uint8Array): void {
  const copy = new Uint8Array(bytes.byteLength);
  copy.set(bytes);
  const blob = new Blob([copy], { type: "application/octet-stream" });
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 4000);
}

/**
 * Push a set of manifest files over WebADB, verifying SHA-256 in the browser and byte count on device.
 */
async function pushEntries(
  t: GogglesTransport,
  entries: ManifestEntry[],
  offset: number,
  total: number,
  onProgress: (p: FlashProgress) => void
): Promise<string[]> {
  await t.sh(`mkdir -p ${ODJI_DIR} ${ODJI_DIR}/mods ${STAGE_DIR}`);
  const log: string[] = [];

  for (let i = 0; i < entries.length; i++) {
    const e = entries[i];
    onProgress({ step: offset + i, total, detail: `Fetching & verifying ${e.name}...` });
    const res = await fetch(e.url, { cache: "no-store" });
    if (!res.ok) throw new Error(`Could not fetch ${e.url} (HTTP ${res.status})`);
    const bytes = new Uint8Array(await res.arrayBuffer());

    const hash = await sha256Hex(bytes);
    if (e.sha256 && hash !== e.sha256.toLowerCase()) {
      throw new Error(`SHA-256 mismatch for ${e.name}`);
    }

    onProgress({ step: offset + i, total, detail: `Pushing ${e.name} -> ${e.remotePath}...` });
    await t.push(e.remotePath, bytes, e.permission);

    if (t.mode === "webadb") {
      const chk = await t.sh(`wc -c < '${e.remotePath}' 2>/dev/null || echo 0`);
      const got = Number.parseInt(chk.out.trim(), 10);
      if (got !== bytes.byteLength) {
        throw new Error(`On-device size mismatch for ${e.remotePath} (${got} != ${bytes.byteLength})`);
      }
    }
    log.push(`OK  ${e.remotePath} (${(bytes.byteLength / 1024).toFixed(1)} KB, sha256=${hash.slice(0, 10)})`);
  }
  return log;
}

/**
 * Flash to RAM (Temporary): pushes volatile RF hooks & switcher to /data/local/tmp/odji/
 * and stages s2_sdr_daemon without modifying any boot files. Reboot = 100% stock DJI O4.
 */
export async function flashToRam(
  t: GogglesTransport,
  manifest: ReleaseManifest,
  onProgress: (p: FlashProgress) => void
): Promise<{ logs: string[]; vendorCmd: string }> {
  const entries = manifest.files.filter((f) => f.mode === "ram");
  if (entries.length === 0) throw new Error("No RAM-mode files in manifest.json");
  const logs = await pushEntries(t, entries, 0, entries.length, onProgress);
  onProgress({ step: entries.length, total: entries.length, detail: "RAM-mode files staged and verified." });

  const vendorCmd = [
    "mount -o remount,rw /vendor",
    `cp ${STAGE_DIR}/s2_sdr_daemon /vendor/s2_sdr_daemon && chmod 755 /vendor/s2_sdr_daemon`,
    `cp ${ODJI_DIR}/mods/mod_analog_menu.so /vendor/mod_analog_menu.so && chmod 644 /vendor/mod_analog_menu.so`,
    "mount -o remount,ro /vendor",
    "/vendor/s2_sdr_daemon --daemon > /data/local/tmp/odji/sdr-daemon.log 2>&1 < /dev/null &",
  ].join(" && ");

  return { logs, vendorCmd };
}

/**
 * Permanent Mode:
 * 1. Pulls /vendor/lib64/gps.default.so from the goggles & downloads a local backup.
 * 2. If stock (01.00.0900 MD5 verified), patches 14 bytes in-browser -> gps.default.so.patched.
 * 3. Pushes all RAM + Permanent files (b.so, odji_boot.sh, s2_sdr_daemon, hooks) & verifies.
 */
export async function flashPermanent(
  t: GogglesTransport,
  manifest: ReleaseManifest,
  onProgress: (p: FlashProgress) => void
): Promise<{ logs: string[]; vendorCmd: string; patchedGps: boolean }> {
  const entries = manifest.files;
  const total = entries.length + 2;
  const logs: string[] = [];
  let patchedGps = false;

  onProgress({ step: 0, total, detail: "Backing up /vendor/lib64/gps.default.so..." });
  if (t.mode === "demo") {
    const demoBytes = new TextEncoder().encode("DEMO_STOCK_GPS_DEFAULT_SO_01.00.0900\n");
    triggerDownload("gps.default.so.stock.bak", demoBytes);
    logs.push("OK  Demo backup downloaded (gps.default.so.stock.bak)");
    logs.push(`OK  Demo gps.default.so patched in-browser (md5 ${GPS_PATCHED_MD5})`);
    patchedGps = true;
  } else {
    try {
      const stockGps = await t.pull("/vendor/lib64/gps.default.so");
      triggerDownload("gps.default.so.stock.bak", stockGps);
      logs.push(`OK  Backup downloaded: gps.default.so.stock.bak (${stockGps.byteLength} B)`);

      onProgress({ step: 1, total, detail: "Verifying MD5 and patching gps.default.so (14 bytes)..." });
      const { out, md5 } = patchGpsDefaultSo(stockGps, "add");
      await t.sh(`mkdir -p ${STAGE_DIR}`);
      await t.push(`${STAGE_DIR}/gps.default.so`, out, 0o644);
      logs.push(`OK  Patched gps.default.so staged (md5=${md5})`);
      patchedGps = true;
    } catch (err) {
      const msg = err instanceof Error ? err.message : String(err);
      logs.push(`NOTE gps.default.so auto-patch skipped: ${msg}`);
    }
  }

  const pushed = await pushEntries(t, entries, 2, total, onProgress);
  logs.push(...pushed);
  await setKillSwitch(t, false);
  onProgress({ step: total, total, detail: "Permanent-mode package staged and verified." });

  const vendorSteps = [
    "mount -o remount,rw /vendor",
    `cp ${STAGE_DIR}/s2_sdr_daemon /vendor/s2_sdr_daemon && chmod 755 /vendor/s2_sdr_daemon`,
    `cp ${ODJI_DIR}/mods/mod_analog_menu.so /vendor/mod_analog_menu.so && chmod 644 /vendor/mod_analog_menu.so`,
    `cp ${STAGE_DIR}/b.so /vendor/b.so && chmod 755 /vendor/b.so`,
    `cp ${STAGE_DIR}/odji_boot.sh /vendor/odji_boot.sh && chmod 755 /vendor/odji_boot.sh`,
    ...(patchedGps
      ? [`cp ${STAGE_DIR}/gps.default.so /vendor/lib64/gps.default.so && chmod 644 /vendor/lib64/gps.default.so`]
      : []),
    "mount -o remount,ro /vendor",
  ];

  return { logs, vendorCmd: vendorSteps.join(" && "), patchedGps };
}
