"""Rewrite AnalG3N's shared /tmp paths to /data/local/tmp/o for Goggles N3 fw 0900.

On N3 0900 the root ADB context (u:r:su:s0) is denied all access to the tmpfs /tmp, so the SDR daemon and the
dji_glasses mods cannot share their canvas, frame buffer and popup files there. Each replacement keeps the exact
byte length, so no offsets inside the ELF files move. Only whole NUL-terminated strings that start on a string
boundary are replaced. The original file is kept as <name>.orig and the patch is idempotent.

Usage: python patch_tmp_paths.py FILE [FILE ...]
"""
import shutil
import sys
from pathlib import Path

MAP = {
    b"/tmp/odji-sdr-canvas.bin.tmp": b"/data/local/tmp/o/canvas.tmp",
    b"/tmp/odji-sdr-canvas.bin": b"/data/local/tmp/o/canvas",
    b"/tmp/odji-sdr-shm.bin": b"/data/local/tmp/o/shm",
    b"/tmp/odji-rf-popup.txt": b"/data/local/tmp/o/rfpu",
}
for old, new in MAP.items():
    assert len(old) == len(new), (old, new)


def patch(data: bytes) -> tuple[bytes, dict[bytes, int]]:
    """Return patched data and a count per replaced string."""
    buf = bytearray(data)
    counts = {}
    for old, new in MAP.items():
        needle = old + b"\x00"
        n, i = 0, 0
        while (i := buf.find(needle, i)) != -1:
            # Only replace a string that starts on a boundary (not the tail of a longer path).
            prev = buf[i - 1] if i else 0
            if not (0x21 <= prev <= 0x7E):
                buf[i:i + len(old)] = new
                n += 1
            i += len(needle)
        counts[old] = n
    return bytes(buf), counts


def main(paths: list[str]) -> int:
    for p in map(Path, paths):
        orig = p.with_name(p.name + ".orig")
        # A fresh build still holds an unpatched /tmp path: it replaces any stale .orig from an older build.
        cur = p.read_bytes()
        if not orig.exists() or any(o + b"\x00" in cur for o in MAP):
            shutil.copy2(p, orig)
        src = orig.read_bytes()
        out, counts = patch(src)
        if len(out) != len(src):
            raise SystemExit(f"{p}: size changed, aborting")
        p.write_bytes(out)
        left = [o.decode() for o in MAP if o + b"\x00" in out]
        print(f"{p.name}: " + ", ".join(f"{k.decode().split('/')[-1]}={v}" for k, v in counts.items() if v)
              + (f"  STILL PRESENT: {left}" if left else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
