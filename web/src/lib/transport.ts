import { Adb, AdbDaemonTransport } from "@yume-chan/adb";
import AdbWebCredentialStore from "@yume-chan/adb-credential-web";
import {
  AdbDaemonWebUsbDevice,
  AdbDaemonWebUsbDeviceManager,
  type AdbDaemonWebUsbConnection,
} from "@yume-chan/adb-daemon-webusb";
import { ReadableStream } from "@yume-chan/stream-extra";

export interface ShellResult {
  code: number;
  out: string;
}

export interface GogglesTransport {
  readonly mode: "webadb" | "demo";
  readonly serial: string;
  readonly label: string;
  sh(cmd: string): Promise<ShellResult>;
  push(remotePath: string, data: Uint8Array, permission?: number): Promise<void>;
  pull(remotePath: string): Promise<Uint8Array>;
  close(): Promise<void>;
}

export const DJI_USB_VID = 0x2ca3;
const RC_MARKER = "__N3RC__=";
const HANDSHAKE_MS = 5000;

class HandshakeTimeout extends Error {}

export function webUsbSupported(): boolean {
  return Boolean(AdbDaemonWebUsbDeviceManager.BROWSER);
}

function getManager(): AdbDaemonWebUsbDeviceManager {
  const m = AdbDaemonWebUsbDeviceManager.BROWSER;
  if (!m) {
    throw new Error("WebUSB is not available in this browser. Open this page in Chrome, Edge, or Brave.");
  }
  return m;
}

function wrapRc(cmd: string): string {
  return `(${cmd}); printf '\\n${RC_MARKER}%d\\n' "$?"`;
}

function parseRc(raw: string): ShellResult {
  const idx = raw.lastIndexOf(RC_MARKER);
  if (idx === -1) return { code: 0, out: raw };
  const tail = raw.slice(idx + RC_MARKER.length).trim();
  const code = Number.parseInt(tail, 10);
  const out = raw.slice(0, idx).replace(/\r?\n$/, "");
  return { code: Number.isFinite(code) ? code : 1, out };
}

async function claimDevice(dev: AdbDaemonWebUsbDevice): Promise<AdbDaemonWebUsbConnection> {
  try {
    return await dev.connect();
  } catch (err) {
    if (err instanceof AdbDaemonWebUsbDevice.DeviceBusyError) {
      throw new Error(
        "The goggles' ADB interface is already claimed by another program.\n" +
          "Run `adb kill-server` in your terminal (or close other WebADB tabs), then click Connect again."
      );
    }
    throw err;
  }
}

async function handshake(dev: AdbDaemonWebUsbDevice, connection: AdbDaemonWebUsbConnection): Promise<Adb> {
  const auth = AdbDaemonTransport.authenticate({
    serial: dev.serial,
    connection,
    credentialStore: new AdbWebCredentialStore("analog-n3-web"),
  });
  auth.catch(() => {});
  let timer: ReturnType<typeof setTimeout> | undefined;
  const timeout = new Promise<never>((_, reject) => {
    timer = setTimeout(() => reject(new HandshakeTimeout()), HANDSHAKE_MS);
  });
  try {
    return new Adb(await Promise.race([auth, timeout]));
  } finally {
    clearTimeout(timer);
  }
}

async function openWithRecovery(dev: AdbDaemonWebUsbDevice): Promise<Adb> {
  try {
    return await handshake(dev, await claimDevice(dev));
  } catch (err) {
    if (!(err instanceof HandshakeTimeout)) throw err;
  }
  // Recover from a stale adbd endpoint toggle after a previous browser tab closed.
  await dev.raw.close().catch(() => {});
  const conn = await claimDevice(dev);
  await dev.raw.clearHalt("in", conn.inEndpoint.endpointNumber).catch(() => {});
  await dev.raw.clearHalt("out", conn.outEndpoint.endpointNumber).catch(() => {});
  try {
    return await handshake(dev, conn);
  } catch (err) {
    if (err instanceof HandshakeTimeout) {
      await dev.raw.close().catch(() => {});
      throw new Error("Goggles ADB did not answer CNXN. Re-plug the USB-C cable and try Connect again.");
    }
    throw err;
  }
}

export class WebAdbTransport implements GogglesTransport {
  readonly mode = "webadb" as const;
  readonly serial: string;
  readonly label: string;
  private adb: Adb;

  private constructor(adb: Adb, serial: string) {
    this.adb = adb;
    this.serial = serial;
    this.label = `WebADB (${serial})`;
  }

  static async connect(): Promise<WebAdbTransport> {
    const mgr = getManager();
    const filters = [{ vendorId: DJI_USB_VID }];
    const dev = await mgr.requestDevice({ filters });
    if (!dev) {
      throw new Error("No DJI goggles selected (make sure ADB is enabled on your N3 and `adb kill-server` was run).");
    }
    const adb = await openWithRecovery(dev);
    return new WebAdbTransport(adb, dev.serial);
  }

  async sh(cmd: string): Promise<ShellResult> {
    const text = await this.adb.subprocess.noneProtocol.spawnWaitText(wrapRc(cmd));
    return parseRc(text);
  }

  async push(remotePath: string, data: Uint8Array, permission = 0o644): Promise<void> {
    const sync = await this.adb.sync();
    try {
      await sync.write({
        filename: remotePath,
        file: new ReadableStream<Uint8Array>({
          start(controller) {
            controller.enqueue(data);
            controller.close();
          },
        }),
        permission,
      });
    } finally {
      await sync.dispose();
    }
  }

  async pull(remotePath: string): Promise<Uint8Array> {
    const sync = await this.adb.sync();
    try {
      const reader = sync.read(remotePath).getReader();
      const chunks: Uint8Array[] = [];
      let total = 0;
      for (;;) {
        const { done, value } = await reader.read();
        if (done) break;
        chunks.push(value);
        total += value.byteLength;
      }
      const out = new Uint8Array(total);
      let off = 0;
      for (const c of chunks) {
        out.set(c, off);
        off += c.byteLength;
      }
      return out;
    } finally {
      await sync.dispose();
    }
  }

  async close(): Promise<void> {
    await this.adb.close().catch(() => {});
  }
}

/** Interactive in-browser simulator so visitors without goggles plugged in can explore every panel. */
export class DemoTransport implements GogglesTransport {
  readonly mode = "demo" as const;
  readonly serial = "DEMO-E3T-ZV300";
  readonly label = "Demo Mode (Simulated N3)";

  private bandIdx = 4; // Raceband
  private chNum = 4;   // R4 5769 MHz
  private antActive = "DUAL2+3";
  private rxBw = 20;
  private isAnalog = true;
  private disabled = false;
  private frames = 14820;
  private uptime = 312;
  private stagedFiles = new Map<string, Uint8Array>();
  private logs: string[] = [
    "[sdr] N3 Analog v9.2.0 s2_sdr_daemon (DEMO SIMULATION)",
    "[rf-switch] profile=Goggles N3 (e3t_zv300) hook=/data/local/tmp/odji/s2_ap_hook_cp.bin (22772B -> 0x6000)",
    "[rf-switch] N3CP staged OK (6875B -> 0x7006e500)",
    "s2_sdr_daemon: Sparrow2 CP 624MHz DSP offload ACTIVE (15.36 MSPS 360-MRC + IF filter)",
    "[ch0gain] r25 0026 -> r25/r2d 0012/0011",
    "s2_sdr_daemon: analog RX streaming active on R4 5769MHz (nf=0x0a17)",
  ];

  private tick(): void {
    this.frames += 60;
    this.uptime += 1;
  }

  private currentDbm(): number {
    if (!this.isAnalog) return -115;
    const onR4 = this.bandIdx === 4 && this.chNum === 4;
    const base = onR4 ? -44 : -94;
    const antOff = this.antActive === "ANT3" ? -4 : this.antActive === "DUAL2+3" ? 1 : 0;
    const jitter = Math.round(Math.sin(Date.now() / 700) * 1.5);
    return base + antOff + jitter;
  }

  async sh(cmd: string): Promise<ShellResult> {
    await new Promise((r) => setTimeout(r, 45));

    if (cmd.includes("getprop ro.product.device")) {
      return { code: 0, out: "e3t_zv300" };
    }
    if (cmd.includes("getprop ro.dji.build.version")) {
      return { code: 0, out: "01.00.0900" };
    }
    if (cmd.includes("getprop ro.build.version.incremental")) {
      return { code: 0, out: "29024" };
    }
    if (cmd.includes("df -k /data/local/tmp")) {
      return { code: 0, out: "Filesystem 1K-blocks Used Available Use% Mounted on\n/dev/block/dm-1 2841600 412300 2429300 15% /data" };
    }
    if (cmd.includes("test -f /data/local/tmp/odji/DISABLED")) {
      return { code: 0, out: this.disabled ? "1" : "0" };
    }
    if (cmd.includes("touch /data/local/tmp/odji/DISABLED")) {
      this.disabled = true;
      this.logs.push("[web] Kill-switch enabled (/data/local/tmp/odji/DISABLED created)");
      return { code: 0, out: "" };
    }
    if (cmd.includes("rm -f /data/local/tmp/odji/DISABLED")) {
      this.disabled = false;
      this.logs.push("[web] Kill-switch cleared (/data/local/tmp/odji/DISABLED removed)");
      return { code: 0, out: "" };
    }
    if (cmd.includes("cat /data/local/tmp/odji/analog.status")) {
      this.tick();
      const dbm = this.currentDbm();
      const decUs = this.antActive === "DUAL2+3" ? 7940 : 6620;
      const onR4 = this.bandIdx === 4 && this.chNum === 4;
      const lines = [
        `link=${this.isAnalog && onR4 ? 1 : 0}`,
        "armed=0",
        `signal_db=${dbm}`,
        "temp_c=42",
        `frames=${this.frames}`,
        `uptime_s=${this.uptime}`,
        "recording=0",
        "die=Sparrow2-Analog-RX",
        "air_model=Sparrow2-Internal-SDR",
        "air_sw=s2-volatile-rx",
        "air_hw=Sparrow2-RXDFE",
        "scan_mask=0000000000000000010000",
        `tuned_band=${this.bandIdx}`,
        `tuned_ch=${this.chNum}`,
        "version=9.2.0",
        `fps=${this.isAnalog ? 60 : 0}`,
        `dec_us=${decUs}`,
        `conc_pct=${onR4 ? 0 : 12}`,
        "fp16=1",
        `ant_active=${this.antActive}`,
        "dual_fallback=0",
      ];
      return { code: 0, out: lines.join("\n") };
    }
    if (cmd.includes("tail -n") && cmd.includes("sdr-daemon.log")) {
      const dbm = this.currentDbm();
      const perf = `[perf] mode=V10 vm=0 fp16=1 std=NTSC il=1 clr=1 di=0 ant=${this.antActive} fps=${this.isAnalog ? 60 : 0} dec_us=${this.antActive === "DUAL2+3" ? 7940 : 6620} rtdrop=0 conc%=0 clk=0 burst%=1 slips=0 holes=0 dup=0 cp=1 bw=${this.rxBw}MHz sig=${dbm}dBm`;
      return { code: 0, out: [...this.logs.slice(-24), perf].join("\n") };
    }
    if (cmd.includes(">> /data/local/tmp/odji/analog.cmd")) {
      const m = cmd.match(/printf '%s\\n' '([^']+)'/);
      const line = m ? m[1] : cmd;
      if (line.startsWith("set-mode digital")) {
        this.isAnalog = false;
        this.logs.push("[cmd] set-mode digital -> returned to stock DJI O4");
      } else if (line.startsWith("set-mode analog")) {
        this.isAnalog = true;
        const bm = line.match(/band ([ABEFRLDUOHX])/);
        const cm = line.match(/ch (\d+)/);
        const names = ["A", "B", "E", "F", "R", "L", "D", "U", "O", "H", "X"];
        if (bm) this.bandIdx = Math.max(0, names.indexOf(bm[1]));
        if (cm) this.chNum = Math.min(8, Math.max(1, Number.parseInt(cm[1], 10)));
        this.logs.push(`[cmd] ${line}`);
      } else if (line.startsWith("set-antenna ")) {
        const v = line.slice("set-antenna ".length).trim();
        const map: Record<string, string> = {
          dual: "DUAL2+3",
          "5": "DUAL2+3",
          ant2: "ANT2",
          "1": "ANT2",
          ant3: "ANT3",
          "2": "ANT3",
          auto: "AUTO",
          "0": "AUTO",
          hybrid: "HYBRID",
        };
        this.antActive = map[v] ?? v.toUpperCase();
        this.logs.push(`[cmd] ${line} -> ant_active=${this.antActive}`);
      } else if (line.startsWith("set-rxbw ")) {
        this.rxBw = line.includes("10") ? 10 : 20;
        this.logs.push(`[cmd] ${line}`);
      } else {
        this.logs.push(`[cmd] ${line}`);
      }
      return { code: 0, out: "" };
    }
    if (cmd.includes("md5sum")) {
      const entries = [
        "3d16501de7a4ed0d7232eb4611dccd03  /vendor/lib64/gps.default.so",
        "66ebdffe3b3aea6455c218b4b0bbba34  /vendor/s2_sdr_daemon",
      ];
      for (const [p, bytes] of this.stagedFiles) {
        entries.push(`${pseudoHex32(bytes)}  ${p}`);
      }
      return { code: 0, out: entries.join("\n") };
    }
    if (cmd.includes("mkdir -p")) {
      return { code: 0, out: "" };
    }
    return { code: 0, out: "" };
  }

  async push(remotePath: string, data: Uint8Array): Promise<void> {
    await new Promise((r) => setTimeout(r, 90));
    this.stagedFiles.set(remotePath, data);
    this.logs.push(`[stage] pushed ${remotePath} (${data.byteLength} B)`);
  }

  async pull(remotePath: string): Promise<Uint8Array> {
    await new Promise((r) => setTimeout(r, 80));
    const existing = this.stagedFiles.get(remotePath);
    if (existing) return existing;
    const text =
      remotePath.endsWith("analog.conf")
        ? "band=R\nchannel=4\nantenna=5\nrx_bw=20\ncp=1\n"
        : remotePath.endsWith("sdr-daemon.log")
          ? this.logs.join("\n") + "\n"
          : `DEMO_BACKUP_PLACEHOLDER:${remotePath}\n`;
    return new TextEncoder().encode(text);
  }

  async close(): Promise<void> {
    // nothing to close in demo mode
  }
}

function pseudoHex32(bytes: Uint8Array): string {
  let h1 = 0x811c9dc5;
  let h2 = 0x1000193;
  for (let i = 0; i < bytes.length; i++) {
    h1 = Math.imul(h1 ^ bytes[i], 0x01000193) >>> 0;
    h2 = Math.imul(h2 ^ (bytes[i] + i), 0x85ebca6b) >>> 0;
  }
  return (
    h1.toString(16).padStart(8, "0") +
    h2.toString(16).padStart(8, "0") +
    (bytes.length >>> 0).toString(16).padStart(8, "0") +
    (h1 ^ h2).toString(16).padStart(8, "0")
  );
}
