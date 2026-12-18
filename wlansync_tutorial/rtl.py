"""Run the RTL you generated (python -m wlansync_tutorial.hls) on the tutorial's vectors in Verilator, and read its
estimates back.

    python -m wlansync_tutorial.rtl --vectors vectors --build build     build, simulate, print each capture's estimates

With no RTL at --rtl (default build/hls/hls/syn/verilog) it says so and exits 127 (could not run).

The RTL closes every capture's output with three words (TUSER 2, TLAST on the last): {status 2 | timing 10 signed |
start 20}, the coarse CFO increment and the total CFO increment, each a signed 32-bit count of 2^-23 turns a sample.
Before them come the CFO-corrected samples from the estimated packet start (TUSER 1 on the first). A capture the
design refuses (status 1 no packet, 2 the packet ends inside the timing search, 3 the timing lands before the
capture) is the three words alone.
"""
from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_RTL = Path("build/hls/hls/syn/verilog")
COULD_NOT_RUN = 127
TB = ROOT / "tb" / "tb_wlansync.sv"
TB_MAIN = ROOT / "tb" / "tb_main.cpp"
FS = 20e6
CLOCK_HZ = 320e6                                         # the clock the testbench's 16 clocks a sample assumes
INC_FRAC = 23
OUT_FRAC = 13                                            # the corrected samples: 16 bits, 13 of them fractional
STATUS = {0: "ok", 1: "no packet detected", 2: "the packet ends inside the timing search", 3: "the timing lands before the capture"}


def _signed(v: int, bits: int) -> int:
    return v - (1 << bits) if v >> (bits - 1) & 1 else v


def decode(log: str, lengths: list[int] | None = None) -> list[dict]:
    """out.log to one dict a capture: status, start, timing, packet, the CFO estimates (Hz), the sample count, and
    the clocks of its first output sample and its last word. Given the captures' lengths, also the delay: the
    clocks from the input sample at the packet start entering to its corrected sample leaving."""
    caps, cur, ins = [], [], []
    for line in log.splitlines():
        f = line.split()
        if f[0] == "end":
            continue
        if f[0] == "i":
            ins.append(int(f[1]))
            continue
        user, last, data, cyc = int(f[0]), int(f[1]), int(f[2], 16), int(f[3])
        cur.append((user, data, cyc))
        if last:
            samples = [c for u, d, c in cur if u != 2]
            iq = [complex(_signed(d & 0xFFFF, 16), _signed(d >> 16, 16)) / 2 ** OUT_FRAC for u, d, c in cur if u != 2]
            w0, inc_c, inc = [d for u, d, c in cur if u == 2][-3:]
            st, timing, start = w0 >> 30, _signed((w0 >> 20) & 0x3FF, 10), w0 & 0xFFFFF
            caps.append({"status": st, "status_text": STATUS[st], "start": start, "timing": timing,
                         "packet": start + timing if st == 0 else None,
                         "coarse_cfo_hz": _signed(inc_c, 32) * FS / 2 ** INC_FRAC,
                         "cfo_hz": _signed(inc, 32) * FS / 2 ** INC_FRAC, "samples": len(samples), "out": iq,
                         "first_sample_clock": samples[0] if samples else None, "last_word_clock": cur[-1][2]})
            cur = []
    if lengths is not None:
        base = 0
        for c, n in zip(caps, lengths):
            ok = c["status"] == 0 and c["first_sample_clock"] is not None
            c["delay_clocks"] = c["first_sample_clock"] - ins[base + c["packet"]] if ok else None
            base += n
    return caps


def run(vectors: Path, build: Path, rtl: Path = DEFAULT_RTL) -> list[dict]:
    vectors, build, rtl = vectors.resolve(), build.resolve(), rtl.resolve()
    if not (rtl / "wlansync.v").is_file():
        raise FileNotFoundError(f"no generated RTL at {rtl}: run python -m wlansync_tutorial.hls first")
    caps = json.loads((vectors / "captures.json").read_text())
    n_words = sum(len(c["words"]) for c in caps)
    build.mkdir(parents=True, exist_ok=True)
    for f in rtl.glob("*.dat"):
        shutil.copy2(f, build / f.name)
    shutil.copy2(vectors / "stim.hex", build / "stim.hex")
    cmd = ["verilator", "--cc", "--exe", "--build", "-j", "0", "--no-timing", "-Wno-fatal", "-Wno-lint", "-Wno-style", "--top-module", "tb",
           f"-GN_WORDS={n_words}", f"-GN_FRAMES={len(caps)}", "-I" + str(rtl), "--Mdir", str(build / "obj"),
           "-o", "sim", str(TB), str(TB_MAIN), *sorted(str(p) for p in rtl.glob("*.v"))]
    b = subprocess.run(cmd, capture_output=True, text=True)
    if b.returncode:
        raise RuntimeError("verilator build failed:\n" + (b.stdout + b.stderr)[-3000:])
    subprocess.run([str(build / "obj" / "sim")], check=True, cwd=build, capture_output=True)
    return decode((build / "out.log").read_text(), [len(c["words"]) for c in caps])


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--vectors", type=Path, default=Path("vectors"))
    ap.add_argument("--build", type=Path, default=Path("build"))
    ap.add_argument("--rtl", type=Path, default=DEFAULT_RTL)
    a = ap.parse_args()
    try:
        caps = run(a.vectors, a.build, a.rtl)
    except FileNotFoundError as e:
        print(f"could not run: {e}", file=sys.stderr)
        raise SystemExit(COULD_NOT_RUN)
    for k, c in enumerate(caps):
        cfo = f"{c['cfo_hz'] / 1e3:+.2f} kHz" if c["status"] == 0 else "-"
        delay = f", first sample out {c['delay_clocks'] / CLOCK_HZ * 1e6:.1f} us after it went in" if c.get("delay_clocks") else ""
        print(f"capture {k}: {c['status_text']}, packet {c['packet']}, CFO {cfo}, {c['samples']} samples out{delay}")


if __name__ == "__main__":
    main()
