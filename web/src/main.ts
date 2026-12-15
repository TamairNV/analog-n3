import {
  flashPermanent,
  flashToRam,
  inspectDevice,
  loadManifest,
  setKillSwitch,
  type DeviceInfo,
  type FlashProgress,
  type ReleaseManifest,
} from "./lib/n3.ts";
import { DemoTransport, WebAdbTransport, webUsbSupported, type GogglesTransport } from "./lib/transport.ts";

interface AppState {
  transport: GogglesTransport | null;
  device: DeviceInfo | null;
  manifest: ReleaseManifest | null;
  busy: boolean;
  banner: { kind: "ok" | "warn" | "err" | "info"; text: string } | null;
  progress: FlashProgress | null;
  logs: string[];
  vendorCmd: string;
}

const state: AppState = {
  transport: null,
  device: null,
  manifest: null,
  busy: false,
  banner: null,
  progress: null,
  logs: [],
  vendorCmd: "",
};

const root = document.getElementById("app")!;

function esc(s: string): string {
  return s.replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c] ?? c);
}

function setBanner(kind: "ok" | "warn" | "err" | "info", text: string): void {
  state.banner = { kind, text };
  render();
}

async function connect(demo: boolean): Promise<void> {
  state.busy = true;
  state.banner = null;
  state.vendorCmd = "";
  state.logs = [];
  render();
  try {
    const t: GogglesTransport = demo ? new DemoTransport() : await WebAdbTransport.connect();
    state.transport = t;
    const info = await inspectDevice(t);
    state.device = info;
    if (!info.supported) {
      setBanner("warn", `Detected ${info.product} (fw ${info.firmware}). Only DJI Goggles N3 (e3t_zv300) fw 01.00.0900 is supported.`);
    } else if (demo) {
      setBanner("info", "Demo Mode active (simulated N3 on fw 01.00.0900). Try Flash to RAM or Permanent Mode below.");
    } else {
      setBanner("ok", `Connected to ${info.product} (fw ${info.firmware}, build ${info.incremental}). Choose RAM or Permanent mode below.`);
    }
  } catch (err) {
    setBanner("err", err instanceof Error ? err.message : String(err));
  } finally {
    state.busy = false;
    render();
  }
}

async function disconnect(): Promise<void> {
  if (state.transport) await state.transport.close();
  state.transport = null;
  state.device = null;
  state.progress = null;
  state.vendorCmd = "";
  state.logs = [];
  state.banner = null;
  render();
}

async function runRamFlash(): Promise<void> {
  if (!state.transport || !state.manifest) return;
  state.busy = true;
  state.logs = [];
  state.vendorCmd = "";
  state.banner = null;
  render();
  try {
    const res = await flashToRam(state.transport, state.manifest, (p) => {
      state.progress = p;
      render();
    });
    state.logs = res.logs;
    state.vendorCmd = res.vendorCmd;
    state.device = await inspectDevice(state.transport);
    setBanner("ok", "RAM Mode staged & SHA-256 verified. No boot files were touched — reboot returns 100% stock DJI O4.");
  } catch (err) {
    const msg = err instanceof Error ? err.message : String(err);
    state.logs.push(`ERROR: ${msg}`);
    setBanner("err", msg);
  } finally {
    state.busy = false;
    render();
  }
}

async function runPermanentFlash(): Promise<void> {
  if (!state.transport || !state.manifest) return;
  state.busy = true;
  state.logs = [];
  state.vendorCmd = "";
  state.banner = null;
  render();
  try {
    const res = await flashPermanent(state.transport, state.manifest, (p) => {
      state.progress = p;
      render();
    });
    state.logs = res.logs;
    state.vendorCmd = res.vendorCmd;
    state.device = await inspectDevice(state.transport);
    setBanner(
      "ok",
      res.patchedGps
        ? "Permanent Mode staged, verified, and stock gps.default.so backed up to your PC. Run the /vendor apply command below in dji_services."
        : "Permanent Mode files staged & verified. Run the /vendor apply command below in dji_services."
    );
  } catch (err) {
    const msg = err instanceof Error ? err.message : String(err);
    state.logs.push(`ERROR: ${msg}`);
    setBanner("err", msg);
  } finally {
    state.busy = false;
    render();
  }
}

async function toggleKillSwitch(): Promise<void> {
  if (!state.transport || !state.device) return;
  state.busy = true;
  render();
  try {
    const next = !state.device.killSwitch;
    await setKillSwitch(state.transport, next);
    state.device = await inspectDevice(state.transport);
    setBanner(
      "ok",
      next
        ? "Kill-switch ON (/data/local/tmp/odji/DISABLED created) — goggles will boot 100% stock DJI O4."
        : "Kill-switch OFF — permanent boot hook re-enabled."
    );
  } catch (err) {
    setBanner("err", err instanceof Error ? err.message : String(err));
  } finally {
    state.busy = false;
    render();
  }
}

function render(): void {
  const connected = Boolean(state.transport && state.device);
  const dev = state.device;
  const m = state.manifest;
  const ramCount = m ? m.files.filter((f) => f.mode === "ram").length : 0;
  const permCount = m ? m.files.length : 0;
  const pct = state.progress ? Math.round((state.progress.step / Math.max(1, state.progress.total)) * 100) : 0;
  const supported = webUsbSupported();

  root.innerHTML = `
    <div class="shell">
      <header class="topbar">
        <div class="brand">
          <h1>
            N3 Analog Flasher
            ${
              connected
                ? `<span class="pill ${state.transport!.mode === "demo" ? "info" : "ok"}">${esc(state.transport!.label)}</span>`
                : `<span class="pill">Not Connected</span>`
            }
          </h1>
          <small>DJI Goggles N3 (e3t_zv300 · fw 01.00.0900) · Enforcing SELinux · 100% RX-Only</small>
        </div>
        <div class="actions">
          ${
            connected
              ? `<button id="btn-disconnect" class="danger" ${state.busy ? "disabled" : ""}>Disconnect</button>`
              : `
                <button id="btn-demo" ${state.busy ? "disabled" : ""}>Try Demo</button>
                <button id="btn-connect" class="primary" ${!supported || state.busy ? "disabled" : ""}>Connect Goggles (WebUSB)</button>`
          }
        </div>
      </header>

      ${state.banner ? `<div class="notice ${state.banner.kind}">${esc(state.banner.text)}</div>` : ""}

      ${
        !connected
          ? `
          <div class="hero-empty">
            <h2>Flash N3 Analog to your DJI Goggles N3</h2>
            <p>
              Connect your N3 (<code class="mono">fw 01.00.0900</code> with ADB enabled) over USB-C in Chrome or Edge.
              If desktop <code class="mono">adb</code> is running, run <code class="mono">adb kill-server</code> first.
            </p>
            ${
              !supported
                ? `<div class="notice warn" style="max-width:560px; margin:0 auto 16px;">WebUSB requires Chrome, Edge, or Brave. Use <strong>Try Demo</strong> to preview the flasher here.</div>`
                : ""
            }
            <div style="display:flex; justify-content:center; gap:10px; flex-wrap:wrap;">
              <button id="hero-connect" class="primary" ${!supported || state.busy ? "disabled" : ""}>Connect Goggles (WebUSB)</button>
              <button id="hero-demo" ${state.busy ? "disabled" : ""}>Try Demo Mode</button>
            </div>
          </div>`
          : `
          <div class="status-strip">
            <span>Device: <strong class="mono">${esc(dev!.product)}</strong></span>
            <span>Firmware: <strong class="mono">${esc(dev!.firmware)}</strong></span>
            <span>Boot Hook: <strong class="mono">${dev!.gpsState.toUpperCase()}</strong></span>
            <span>Kill-Switch: <strong class="mono">${dev!.killSwitch ? "ON (Stock Boot)" : "OFF"}</strong></span>
            ${m ? `<span>Package: <strong class="mono">v${esc(m.version)}</strong></span>` : ""}
          </div>

          <div class="grid-2">
            <div class="card mode-card">
              <h2>
                <span>Flash to RAM</span>
                <span class="pill info">Temporary</span>
              </h2>
              <p class="sub">
                Best for testing. Stages volatile RF hooks &amp; switcher without touching boot files.
                <strong>Rebooting returns 100% stock DJI O4.</strong>
              </p>
              <ul class="feat-list">
                <li>Zero changes to <code class="mono">gps.default.so</code></li>
                <li>Pushes 624 MHz CP DUAL 2+3 Fusion hooks (${ramCount} files)</li>
                <li>SHA-256 verified before and after transfer</li>
              </ul>
              <button id="btn-flash-ram" class="primary full-btn" ${state.busy || !ramCount ? "disabled" : ""}>
                Flash to RAM (${ramCount} files)
              </button>
            </div>

            <div class="card mode-card">
              <h2>
                <span>Permanent Mode</span>
                <span class="pill warn">Auto-Start</span>
              </h2>
              <p class="sub">
                Starts automatically ~15 s after power-on with no PC needed. Always boots stock DJI O4 first
                with a self-healing fallback and kill-switch.
              </p>
              <ul class="feat-list">
                <li>Auto-downloads backup of your stock <code class="mono">gps.default.so</code></li>
                <li>14-byte MD5-gated patch (<code class="mono">b.so</code> + <code class="mono">odji_boot.sh</code>)</li>
                <li>Includes all RAM hooks &amp; daemon (${permCount} files)</li>
              </ul>
              <button id="btn-flash-perm" class="primary full-btn" ${state.busy || !permCount ? "disabled" : ""}>
                Install Permanent Mode (${permCount} files)
              </button>
              <button id="btn-killswitch" class="full-btn ${dev!.killSwitch ? "" : "danger"}" style="margin-top:8px;" ${state.busy ? "disabled" : ""}>
                ${dev!.killSwitch ? "Disable Kill-Switch (Re-enable Boot Mod)" : "Enable Boot Kill-Switch (Boot Stock DJI)"}
              </button>
            </div>
          </div>

          ${
            state.progress
              ? `
              <div class="card" style="margin-top:16px;">
                <div class="progress-bar"><div class="progress-fill" style="width:${pct}%"></div></div>
                <div class="mono" style="font-size:0.8rem; color:var(--muted);">${esc(state.progress.detail)}</div>
              </div>`
              : ""
          }

          ${
            state.vendorCmd
              ? `
              <div class="card" style="margin-top:16px;">
                <h2>
                  <span>Final Step (Enforcing SELinux — apply staged /vendor files)</span>
                  <button id="btn-copy-cmd">Copy Command</button>
                </h2>
                <p class="sub">
                  Run this once in your <code class="mono">dji_services</code> context to copy the verified staged files into <code class="mono">/vendor</code>:
                </p>
                <pre class="logbox">${esc(state.vendorCmd)}</pre>
              </div>`
              : ""
          }

          ${
            state.logs.length > 0
              ? `
              <div class="card" style="margin-top:16px;">
                <h2><span>Transfer &amp; Verification Log</span></h2>
                <pre class="logbox">${esc(state.logs.join("\n"))}</pre>
              </div>`
              : ""
          }`
      }

      <footer class="foot">
        <span>N3 Analog · GPL-3.0-or-later · 100% RX-Only</span>
        <span>
          <a href="https://github.com/TamairNV/analog-n3" target="_blank" rel="noreferrer">GitHub</a>
          ·
          <a href="https://n3analog.tamairnv.co.uk" target="_blank" rel="noreferrer">Guide</a>
        </span>
      </footer>
    </div>
  `;

  document.getElementById("btn-connect")?.addEventListener("click", () => connect(false));
  document.getElementById("hero-connect")?.addEventListener("click", () => connect(false));
  document.getElementById("btn-demo")?.addEventListener("click", () => connect(true));
  document.getElementById("hero-demo")?.addEventListener("click", () => connect(true));
  document.getElementById("btn-disconnect")?.addEventListener("click", () => disconnect());
  document.getElementById("btn-flash-ram")?.addEventListener("click", () => runRamFlash());
  document.getElementById("btn-flash-perm")?.addEventListener("click", () => runPermanentFlash());
  document.getElementById("btn-killswitch")?.addEventListener("click", () => toggleKillSwitch());
  document.getElementById("btn-copy-cmd")?.addEventListener("click", async () => {
    await navigator.clipboard.writeText(state.vendorCmd).catch(() => {});
    setBanner("info", "Copied /vendor apply command to clipboard.");
  });
}

async function boot(): Promise<void> {
  state.manifest = await loadManifest();
  render();
}

void boot();
