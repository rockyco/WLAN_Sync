# WLAN_Sync: Wi-Fi time and frequency synchronisation, from a Python model to hardware

wlansync is the synchronisation front of an 802.11 (Wi-Fi) receiver: it finds a packet, estimates and removes its
carrier frequency offset (CFO), and finds where the packet starts. This repository carries the design at two levels,
and the measurements that connect them:

| Level | Here | What it is |
|---|---|---|
| Model | `wlansync_tutorial/l0.py` | the algorithm in floating point, numpy only |
| Vectors | `wlansync_tutorial/vectors.py` | synthetic 802.11 packets with known start and CFO, numpy only |
| HLS C++ | `hls/src/`, `hls/hls_config.cfg` | the design for an AMD Zynq UltraScale+ RFSoC (xczu67dr) at 320 MHz |
| Testbench | `tb/`, `wlansync_tutorial/rtl.py` | runs the vectors through the RTL you generate, in Verilator |
| Results | `docs/results.md` | routed area and timing, the board run, the delay, and the reference example's results beside ours |
| Example | `example/hdlcoder_example.m`, `wlansync_tutorial/route.py` | regenerate the reference example's HDL in your MATLAB, and route either design |

The model follows IEEE Std 802.11-2020, clause 17: detection by the lag-16 autocorrelation of the short training
field, timing by cross-correlation with the long training field, and coarse and fine CFO from the phase of lagged
autocorrelations (Schmidl and Cox, 1997). It was written from the standard alone. The design was inspired by
MathWorks' example
[WLAN HDL Time and Frequency Synchronization](https://www.mathworks.com/help/wireless-hdl/ug/wlanhdltimeandfrequencysynchronization.html);
this repository contains no MathWorks code, and only the comparison with the example's HDL needs MATLAB.

## Made by Python2HLS

This design was produced by **Python2HLS**, AlgoSilicon's framework that takes an algorithm written in Python to HLS
C++ for AMD FPGAs, with its testbench and its measured results. Here it started from the floating-point model in
`wlansync_tutorial/l0.py`, a device (an AMD Zynq UltraScale+ RFSoC, xczu67dr) and a rate (20 MS/s at 320 MHz), and
produced:

- the HLS C++ in `hls/src`, with its Vitis configuration in `hls/hls_config.cfg`;
- after place and route, 7,927 LUT, 12,002 FF, 103 DSP and 15 BRAM18, closing timing up to 467.7 MHz;
- RTL that ran on a ZU67DR board at 320 MHz, every output word equal to the simulation's (18,466 of 18,466 over four
  runs, test vectors from the board's memory).

`docs/results.md` gives every number, with the HDL Coder version of MathWorks' example routed beside it by the same
flow. Python2HLS itself is not open source: this repository shows what it produces, not how. To have your own
algorithm taken to hardware, see [algosilicon.com](https://algosilicon.com) or write to hello@algosilicon.com.

## See it in RadioLab

[RadioLab's replay page](https://rockyco.github.io/radiolab-replay/#declared) plays saved runs of this design: choose
a recording and step through its plots, stage views and output bytes in your browser.

## Quick start: the model and the vectors

You need Python 3.10 or later.

```sh
python3 -m venv .venv
. .venv/bin/activate
pip install -e '.[test]'
python -m pytest -q
python -m wlansync_tutorial.vectors --out vectors
python -m wlansync_tutorial.vectors --set example --out vectors-example
```

The second set repeats the one result the reference example publishes (a 30 dB SNR, a 10 kHz CFO, the packet 25
samples in); `docs/results.md` sets the model's and the RTL's estimates beside it.

## The hardware step: generate the RTL, then run the testbench

You need AMD Vitis HLS (2025.2, under your own licence) and [Verilator](https://verilator.org) 5. The first command
synthesises `hls/src` with `hls/hls_config.cfg` (about two minutes) and writes the RTL to
`build/hls/hls/syn/verilog`. The second builds that RTL with the testbench and prints, for each capture, the RTL's
packet start, its CFO estimate and the delay to its first corrected sample. Both say "could not run" and exit 127
when their tool or the RTL is missing.

```sh
python -m wlansync_tutorial.hls --out build/hls
python -m wlansync_tutorial.rtl --vectors vectors --build build
```

With the RTL in place, `python -m pytest -q` also runs `tests/test_rtl.py`: the packet start equal to the
model's, the CFO within 200 Hz, the corrected samples within -30 dB (the RTL computes in fixed point; the test's
docstring gives the measured margins). With Vitis HLS 2025.2 the generated RTL is byte-identical to the build that
ran on the board.

## Beside the reference example's HDL

`docs/results.md` sets wlansync's routed results beside those of the reference example's HDL on the same device.
This repository contains none of the example's files; you regenerate its HDL in your own MATLAB (with Simulink,
Wireless HDL Toolbox, WLAN Toolbox and HDL Coder, under your licence), then place and route both designs with AMD
Vivado (2025.2, under your licence). The route command says "could not run" and exits 127 without Vivado or the RTL.

```sh
matlab -batch "run('example/hdlcoder_example.m')"
python -m wlansync_tutorial.route --rtl build/example/hdlsrc/wlanhdlTimeAndFrequencySynchronization --top WLANTimeAndFrequencySynchronization --clock clk --period 2.727 --out build/route-example
python -m wlansync_tutorial.route --rtl build/hls/hls/syn/verilog --top wlansync --clock ap_clk --period 2.138 --out build/route-wlansync
```

Each route prints the design's routed LUT, FF, DSP and BRAM18 counts and its worst setup slack at that period (one
design takes about fifteen minutes).

## The design's interface

The top function `wlansync` (`hls/src/wlansync.cpp`) has one AXI4-Stream input and one output.

- **Input**, `s_axis`: one complex sample a word, I in `TDATA[15:0]` and Q in `TDATA[31:16]`, two's complement.
  A capture is a frame: `TUSER` 1 on its first sample, `TLAST` on its last. The design was built for one sample
  every 16 clocks (20 MS/s at 320 MHz).
- **Output**, `m_axis`: per capture, the CFO-corrected samples from the estimated packet start (`TUSER` 1 on the
  first), then three side words (`TUSER` 2, `TLAST` on the last):
  1. `{status[31:30], timing[29:20] signed, start[19:0]}`;
  2. the coarse CFO estimate;
  3. the total CFO estimate.

  The two estimates are signed 32-bit counts of 2^-23 turns per sample: Hz = value x 20e6 / 2^23. The packet start,
  counted in filtered samples, is start + timing; it lies 25 samples (the prefilter's delay) after the first sample
  of the short training field.
- **Status**: 0 for a packet, 1 for no packet detected, 2 when the packet ends inside the timing search, 3 when the
  timing lands before the capture. A refused capture is the three side words alone.

## Licence

Apache License 2.0 (`LICENSE`). See `NOTICE`.
