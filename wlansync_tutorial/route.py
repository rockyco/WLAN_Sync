"""Place and route an RTL folder out of context with AMD Vivado (your licence), and print its area and timing.

    python -m wlansync_tutorial.route --rtl DIR --top NAME --clock PORT --period NS --out DIR

Every .v file in DIR is read; synthesis runs out of context for the part (xczu67dr-fsve1156-2-i by default) with one
clock of the given period on the given port; then opt_design, place_design and route_design with their default
settings. DIR is copied to <out>/rtl and Vivado runs there, so a ROM's ./<name>.dat initial file is found and DIR
is left as it was. The reports go to --out; the summary
line gives the routed LUT, FF, DSP and BRAM counts and the worst setup slack. Vivado is found through --vivado, PATH
or $XILINX_VIVADO/bin; without it the command says "could not run" and exits 127.
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

COULD_NOT_RUN = 127
PART = "xczu67dr-fsve1156-2-i"

TCL = r"""set rtl_dir [lindex $argv 0]
set top_name [lindex $argv 1]
set clock_port [lindex $argv 2]
set period_ns [lindex $argv 3]
set part_name [lindex $argv 4]
set report_dir [lindex $argv 5]
cd $rtl_dir
foreach source_file [lsort [glob *.v]] { read_verilog -sv $source_file }
set constraint_file [file join $report_dir clock.xdc]
set fh [open $constraint_file w]
puts $fh "create_clock -period $period_ns -name clk \[get_ports $clock_port\]"
close $fh
read_xdc $constraint_file
synth_design -top $top_name -part $part_name -mode out_of_context
opt_design
place_design
route_design
report_utilization -file [file join $report_dir utilization.rpt]
report_timing_summary -file [file join $report_dir timing.rpt]
set worst_path [lindex [get_timing_paths -max_paths 1 -nworst 1 -setup] 0]
puts "ROUTED wns_ns=[get_property SLACK $worst_path]"
"""


def find_vivado(given: str | None) -> str | None:
    if given:
        return given if Path(given).exists() else None
    on_path = shutil.which("vivado")
    if on_path:
        return on_path
    home = os.environ.get("XILINX_VIVADO")
    if home and (Path(home) / "bin" / "vivado").exists():
        return str(Path(home) / "bin" / "vivado")
    return None


def utilization(report: Path) -> dict:
    rows = {"LUT": r"CLB LUTs\*?", "FF": r"CLB Registers", "DSP": r"DSPs", "RAMB36": r"RAMB36/FIFO\*?", "RAMB18": r"RAMB18"}
    text = report.read_text()
    found = {}
    for name, label in rows.items():
        m = re.search(r"^\|\s*" + label + r"\s*\|\s*([0-9.]+)", text, re.M)
        found[name] = float(m.group(1)) if m else 0.0
    found["BRAM18"] = 2 * found.pop("RAMB36") + found.pop("RAMB18")
    return {k: int(v) if float(v).is_integer() else v for k, v in found.items()}


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--rtl", type=Path, required=True)
    ap.add_argument("--top", required=True)
    ap.add_argument("--clock", required=True)
    ap.add_argument("--period", type=float, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--part", default=PART)
    ap.add_argument("--vivado")
    a = ap.parse_args(argv)
    rtl = a.rtl.resolve()
    if not any(rtl.glob("*.v")):
        print(f"could not run: no Verilog in {rtl}", file=sys.stderr)
        return COULD_NOT_RUN
    vivado = find_vivado(a.vivado)
    if vivado is None:
        print("could not run: no Vivado found (give --vivado, or put it on PATH, or set XILINX_VIVADO)", file=sys.stderr)
        return COULD_NOT_RUN
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    staged = out / "rtl"
    if staged.exists():
        shutil.rmtree(staged)
    shutil.copytree(rtl, staged, ignore=shutil.ignore_patterns(".Xil", "clockInfo.txt"))
    script = out / "route.tcl"
    script.write_text(TCL)
    log = out / "vivado.log"
    with log.open("w") as fh:
        r = subprocess.run([vivado, "-mode", "batch", "-nojournal", "-nolog", "-notrace", "-source", str(script),
                            "-tclargs", str(staged), a.top, a.clock, str(a.period), a.part, str(out)],
                           stdout=fh, stderr=subprocess.STDOUT, cwd=out)
    m = re.search(r"ROUTED wns_ns=(-?[0-9.]+)", log.read_text())
    if r.returncode != 0 or m is None:
        print(f"Vivado failed (exit {r.returncode}); see {log}", file=sys.stderr)
        return 1
    wns = float(m.group(1))
    area = utilization(out / "utilization.rpt")
    state = "met" if wns >= 0 else "not met"
    print(f"{a.top}: LUT {area['LUT']}, FF {area['FF']}, DSP {area['DSP']}, BRAM18 {area['BRAM18']}; "
          f"{a.period} ns {state}, worst setup slack {wns:+.3f} ns")
    return 0


if __name__ == "__main__":
    sys.exit(main())
