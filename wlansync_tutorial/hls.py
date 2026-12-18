"""Generate the RTL from the HLS C++ with AMD Vitis HLS (your own installation and licence).

    python -m wlansync_tutorial.hls --out build/hls       synthesises hls/src with hls/hls_config.cfg

The RTL lands in <out>/hls/syn/verilog. Vitis is found as v++ on PATH, under $XILINX_VITIS/bin, or by --vitis. With
no Vitis the command says so and exits 127 (could not run): nothing here can stand in for the tool. The design was
built with Vitis HLS 2025.2; another version may schedule it differently.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HLS = ROOT / "hls"
COULD_NOT_RUN = 127


def find_vpp(given: str | None) -> Path | None:
    for c in (given, shutil.which("v++"),
              os.path.join(os.environ["XILINX_VITIS"], "bin", "v++") if os.environ.get("XILINX_VITIS") else None):
        if c and Path(c).is_file():
            return Path(c)
    return None


def config(out: Path) -> Path:
    """hls/hls_config.cfg with each src/ path made absolute, written into out/."""
    lines = []
    for line in (HLS / "hls_config.cfg").read_text().splitlines():
        if line.startswith(("syn.file=", "syn.file_cflags=")):
            line = line.replace("src/", f"{HLS / 'src'}/")
        lines.append(line)
    cfg = out / "hls_config.cfg"
    cfg.write_text("\n".join(lines) + "\n")
    return cfg


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", type=Path, default=Path("build/hls"))
    ap.add_argument("--vitis", help="the path of v++")
    a = ap.parse_args()
    vpp = find_vpp(a.vitis)
    if vpp is None:
        print("could not run: no Vitis HLS found (v++ on PATH, $XILINX_VITIS/bin, or --vitis)", file=sys.stderr)
        raise SystemExit(COULD_NOT_RUN)
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    cfg = config(out)
    r = subprocess.run([str(vpp), "-c", "--mode", "hls", "--config", str(cfg), "--work_dir", str(out)], cwd=out)
    if r.returncode:
        raise SystemExit(r.returncode)
    print(f"RTL: {out / 'hls' / 'syn' / 'verilog'}")


if __name__ == "__main__":
    main()
