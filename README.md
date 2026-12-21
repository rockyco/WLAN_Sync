# WLAN_Sync

**Wi-Fi timing and frequency synchronization — from Python to synthesizable HLS C++.**

Find a packet, estimate and correct its carrier frequency offset (CFO), and locate its first sample. WLAN_Sync implements the synchronization front end of an 802.11 receiver using the short and long training fields.

[Explore the RadioLab replay](https://rockyco.github.io/radiolab-replay/#live) · [Build and simulate](docs/INSTALL.md) · [Measured results](docs/results.md)

![WLAN_Sync in RadioLab, recorded RTL simulation](docs/radiolab-replay.png)

*Inspect the synthetic packet, channel, synchronizer and Judge. Switch between recorded model and RTL runs, or run your own generated RTL locally in [RadioLab](https://github.com/rockyco/RadioLab).*

## Made by Python2HLS

AlgoSilicon's Python2HLS framework produced this design from the Python algorithm. The repository contains the initial generated HLS C++ implementation and its verification assets.

**Prefilter → packet detection → timing and CFO estimates → corrected samples**

| Explore | Source |
| --- | --- |
| Python synchronization algorithm | [`wlansync_tutorial/l0.py`](wlansync_tutorial/l0.py) |
| Synthetic packet and impairment recipe | [`wlansync_tutorial/vectors.py`](wlansync_tutorial/vectors.py) |
| Synthesizable C++ stages and Vitis HLS configuration | [`hls/`](hls/) |
| RTL simulation testbench | [`tb/`](tb/) |

## Hardware results

Measured on AMD Zynq UltraScale+ RFSoC **xczu67dr-fsve1156-2-i**, Vivado 2025.2, with 20 MS/s input and a 320 MHz board clock:

| Routed LUTs | Routed Fmax | Board output words matching simulation |
| ---: | ---: | ---: |
| 7,927 | 467.7 MHz | 18,466 / 18,466 |

Board testing used stored test vectors. [Full timing, area and board measurements](docs/results.md).

## Reproduce the design

[**Installation and simulation guide**](docs/INSTALL.md) — generate vectors, run the Python tests, synthesize the C++ with Vitis HLS, simulate with Verilator, route the design and use RadioLab. The guide also describes the stream interface and status words.

Apache-2.0 · [Licence](LICENSE) · [Attribution](NOTICE) · [AlgoSilicon](https://algosilicon.com)
