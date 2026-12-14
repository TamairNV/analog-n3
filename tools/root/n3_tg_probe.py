#!/usr/bin/env python3
"""
n3_tg_probe.py: what tinkerglass would need on a Goggles N3 (fw 01.00.0900).

READ-ONLY by default. Collects the facts that decide how tinkerglass can run on N3:

  1. Identity: the props tinkerglass keys firmware on (ro.dji.build.version etc.).
  2. SELinux: mode after root ADB, and whether dji_services may map /dev/mem
     (tinkerglass makes SELinux permissive by clearing the enforce byte of the
     kernel's selinux_state through /dev/mem; contract/firmware.json).
  3. selinux_state: kallsyms + /proc/iomem, to compute the N3 physical address.
  4. Boot hook: DJI's upgrade_test chain (start_upgrade_test.sh -> upgrade_test
     load_cmd) that tinkerglass uses on G3 to reach ctl.loadrc.
  5. USB gadget, input devices, /vendor layout, UI library symbol names.

Writes only two files, both under /data/dji (removed again at the end):
  /data/dji/.tgp.sh   the probe script run inside dji_services
  /data/dji/.tgp.out  its output
Nothing in /vendor, /system, /cache or the radio is touched.

--try-permissive (OFF by default): if a known or computed selinux_state address
shows a valid signature, clear the enforce byte from dji_services. RAM only, a
reboot undoes it; this is exactly what tinkerglass does on G3 at every connect.

Usage (goggles on root ADB, blackbox RCE reachable, as for vendor_push.py):
    python3 tools/root/n3_tg_probe.py [-s SERIAL] [--try-permissive] > n3-probe.txt
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vendor_push import rce_cmd, shell  # noqa: E402

# tinkerglass contract/firmware.json (G3 kernels)
TG_SELINUX_STATE = [0x17B6648, 0x17E6888]
TG_SIGNATURES = {0x01000100, 0x01000000}

SU_CMDS = [
    ("identity", "id; id -Z; for p in ro.dji.build.version ro.build.version.incremental "
                 "ro.build.display.id ro.product.device ro.product.name ro.product.model "
                 "ro.hardware ro.board.platform sys.usb.config persist.sys.usb.config; "
                 "do echo \"$p=$(getprop $p)\"; done"),
    ("selinux (su)", "getenforce; cat /sys/fs/selinux/enforce; ls -lZ /dev/mem 2>&1"),
    ("kallsyms", "cat /proc/sys/kernel/kptr_restrict; "
                 "grep -E ' (_text|_stext|selinux_state|selinux_enforcing)$' /proc/kallsyms"),
    ("iomem", "grep -iE 'kernel|system ram' /proc/iomem"),
    ("boot hook", "ls -lZ /system/bin/upgrade_test /cache /cache/upgrade_test 2>&1; "
                  "ls -l /system/bin/start_dji_system.sh /system/bin/product_config.sh "
                  "/system/bin/start_upgrade_test.sh 2>&1; "
                  "grep -n upgrade_test /system/bin/start_dji_system.sh /system/bin/product_config.sh "
                  "/system/bin/start_upgrade_test.sh 2>&1 | head -20; "
                  "grep -rln 'loadrc' /system/etc/init /vendor/etc/init /init*.rc 2>/dev/null | head"),
    ("usb gadget", "ls /sys/class/udc; ls /config/usb_gadget/*/functions 2>&1 | head -30; "
                   "ls -l /dev/usb-ffs 2>&1"),
    ("input", "ls -l /dev/input; getevent -p 2>&1 | grep -E 'add device|name:'"),
    ("vendor", "mount | grep -E ' /vendor | /cache | /data '; ls -laZ /vendor | head -60; "
               "df /vendor /cache /data"),
    ("ui libs", "for f in $(find /system/lib64 /vendor/lib64 -maxdepth 1 "
                "\\( -name 'libew_gls.so' -o -name 'libduss*.so' -o -name 'libdji_display.so' \\) 2>/dev/null); "
                "do echo \"== $f $(md5sum < $f)\"; "
                "grep -aoE 'ZV[0-9]+Resources_[A-Za-z]+|duss_hal_display_push_frame|"
                "UavSwitchDataSource|RecordManager|VstManager|EwLoadResource|buzzer_play' $f | sort -u | head -40; done"),
    ("ui procs", "ps -AZ | grep -E 'dji_glasses|dji_sys|dji_blackbox|upgrade_test|adbd'"),
]

# Runs inside dji_services through the blackbox RCE. Kept to read-only checks.
DJI_SERVICES_SCRIPT = r"""
echo "== dji_services identity"; id; cat /proc/self/attr/current; echo
echo "== /dev/mem"; ls -lZ /dev/mem 2>&1
echo "== setenforce allowed? (getenforce only)"; getenforce 2>&1
echo "== devmem reads"
for A in {addrs}; do echo "$A $(busybox devmem $A 32 2>&1)"; done
echo "== /vendor mkdir allowed? (no: dry check of dir perms only)"; ls -ldZ /vendor
echo "== /cache writable? (dir perms only)"; ls -ldZ /cache /cache/upgrade_test 2>&1
echo "== done"
"""


def section(title, text):
    print(f"\n### {title}\n{text.rstrip()}")


def kernel_candidates(kallsyms, iomem):
    """phys(selinux_state) = phys(Kernel code start) + (virt(sym) - virt(_text|_stext))."""
    syms = {}
    for line in kallsyms.splitlines():
        m = re.match(r"([0-9a-f]{16}) \S (\S+)$", line.strip())
        if m and int(m.group(1), 16):
            syms[m.group(2)] = int(m.group(1), 16)
    m = re.search(r"([0-9a-f]+)-[0-9a-f]+ : Kernel code", iomem)
    if not m or "selinux_state" not in syms:
        return [], "kallsyms hidden or no 'Kernel code' in iomem (kptr_restrict?)"
    code = int(m.group(1), 16)
    out = []
    for base in ("_text", "_stext"):
        if base in syms:
            out.append(code + syms["selinux_state"] - syms[base])
    return sorted(set(out)), f"Kernel code @0x{code:x}, selinux_state virt 0x{syms['selinux_state']:x}"


def in_ram(addr, iomem):
    for line in iomem.splitlines():
        m = re.match(r"\s*([0-9a-f]+)-([0-9a-f]+) : (System RAM|Kernel code|Kernel data)", line)
        if m and int(m.group(1), 16) <= addr <= int(m.group(2), 16):
            return True
    return False


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-s", "--serial")
    ap.add_argument("--try-permissive", action="store_true",
                    help="clear the SELinux enforce byte if a signature matches (RAM only, reboot undoes)")
    a = ap.parse_args()

    out = {}
    for title, cmd in SU_CMDS:
        r = shell(cmd, serial=a.serial, check=False, timeout=60)
        out[title] = r.stdout + r.stderr
        section(f"su: {title}", out[title])

    cands, why = kernel_candidates(out["kallsyms"], out["iomem"])
    addrs = []
    for x in TG_SELINUX_STATE + cands:
        if x not in addrs:
            addrs.append(x)
    safe = [x for x in addrs if in_ram(x, out["iomem"])]
    section("selinux_state candidates",
            f"{why}\ncomputed: {[hex(c) for c in cands]}\n"
            f"in System RAM (will be read): {[hex(x) for x in safe]}\n"
            f"skipped (not RAM per iomem): {[hex(x) for x in addrs if x not in safe]}")

    script = DJI_SERVICES_SCRIPT.replace("{addrs}", " ".join(hex(x) for x in safe) or "")
    local = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".tgp.sh")
    with open(local, "w", newline="\n") as f:
        f.write(script)
    shell("rm -f /data/dji/.tgp.out", serial=a.serial, check=False)
    from vendor_push import adb  # noqa: E402
    adb("push", local, "/data/dji/.tgp.sh", serial=a.serial, check=False)
    os.remove(local)
    rc, rout, err = rce_cmd("sh /data/dji/.tgp.sh >/data/dji/.tgp.out 2>&1", serial=a.serial, timeout=30)
    r = shell("cat /data/dji/.tgp.out", serial=a.serial, check=False)
    section(f"dji_services (RCE rc={rc} {err})", r.stdout + r.stderr)
    dji = r.stdout

    hits = []
    for line in dji.splitlines():
        m = re.match(r"(0x[0-9a-f]+) (0x[0-9A-Fa-f]+)$", line.strip())
        if m and int(m.group(2), 16) in TG_SIGNATURES:
            hits.append(int(m.group(1), 16))
    section("verdict",
            f"selinux_state signature found at: {[hex(h) for h in hits] or 'none'}\n"
            + ("-> tinkerglass's /dev/mem permissive switch can work on N3 from dji_services."
               if hits else
               "-> no permissive via /dev/mem yet: tinkerglass needs the flat-/vendor two-domain install on N3."))

    if a.try_permissive and hits:
        cmd = f"busybox devmem 0x{hits[0] + 1:x} 8 0x00"
        rc, _, err = rce_cmd(cmd, serial=a.serial, timeout=15)
        r = shell("getenforce", serial=a.serial, check=False)
        section("try-permissive", f"{cmd} -> rc={rc} {err}\ngetenforce now: {r.stdout.strip()} (reboot restores enforcing)")

    shell("rm -f /data/dji/.tgp.sh /data/dji/.tgp.out", serial=a.serial, check=False)


if __name__ == "__main__":
    main()
