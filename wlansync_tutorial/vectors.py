"""Synthetic 802.11 packets for the synchronisation tutorial, in numpy alone.

Each packet carries the standard's legacy preamble, built from IEEE 802.11-2020 clause 17: the short training field
(L-STF, 10 short symbols), the long training field (L-LTF, a double guard interval and two long symbols) and the
SIGNAL field (L-SIG: rate and length, even parity, rate-1/2 convolutional code, interleaved, BPSK). Random QPSK data
symbols with the standard's pilots follow. It is a synchronisation test signal: the data symbols are not a coded
frame, so a full receiver would not decode a payload from them.

The channel is a delay (zeros ahead of the packet), a carrier frequency offset, and white Gaussian noise at a
given SNR. The capture is then quantised to 16 bits per rail, its RMS 20.67 dB below full scale, and packed one
word per sample: Q in bits 31..16, I in bits 15..0, both two's complement.

    python -m wlansync_tutorial.vectors --out vectors                     the tutorial's captures
    python -m wlansync_tutorial.vectors --set example --out vectors-example   the example's scenario
    python -m wlansync_tutorial.vectors --request '{"captures": 2, "snr_db": 20, "cfo_hz": 50e3, "seed": 1}' --out vectors-request

Each writes <out>/captures.json and <out>/stim.hex.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

import numpy as np

FS = 20e6
NFFT = 64
BACKOFF_DB = 20.67

# L-STF and L-LTF in the frequency domain, subcarriers -26 .. 26 (clause 17.3.3)
_LSTF = np.zeros(53, complex)
for _k, _v in {-24: 1, -20: -1, -16: 1, -12: -1, -8: -1, -4: 1, 4: -1, 8: -1, 12: 1, 16: 1, 20: 1, 24: 1}.items():
    _LSTF[_k + 26] = _v * (1 + 1j)
_LSTF *= np.sqrt(13 / 6)
_LLTF = np.array([1, 1, -1, -1, 1, 1, -1, 1, -1, 1, 1, 1, 1, 1, 1, -1, -1, 1, 1, -1, 1, -1, 1, 1, 1, 1, 0,
                  1, -1, -1, 1, 1, -1, 1, -1, 1, -1, -1, -1, -1, -1, 1, 1, -1, -1, 1, -1, 1, -1, 1, 1, 1, 1], complex)
PILOTS = (-21, -7, 7, 21)
DATA_CARRIERS = [k for k in range(-26, 27) if k != 0 and k not in PILOTS]
RATE_BITS = {6: (1, 1, 0, 1), 9: (1, 1, 1, 1), 12: (0, 1, 0, 1), 18: (0, 1, 1, 1),
             24: (1, 0, 0, 1), 36: (1, 0, 1, 1), 48: (0, 0, 0, 1), 54: (0, 0, 1, 1)}


def _ifft(bins53: np.ndarray) -> np.ndarray:
    """53 subcarriers (-26 .. 26) to one 64-sample period."""
    f = np.zeros(NFFT, complex)
    for k in range(-26, 27):
        f[k % NFFT] = bins53[k + 26]
    return np.fft.ifft(f) * NFFT / np.sqrt(52)


def lstf() -> np.ndarray:
    return np.tile(_ifft(_LSTF), 3)[:160]


def lltf() -> np.ndarray:
    t = _ifft(_LLTF)
    return np.concatenate([t[-32:], t, t])


def _polarity() -> np.ndarray:
    """The pilot polarity sequence p_0 .. p_126: the scrambler x^7 + x^4 + 1 from the all-ones state (17.3.5.10)."""
    s, out = [1] * 7, []
    for _ in range(127):
        b = s[3] ^ s[6]
        out.append(1 - 2 * b)
        s = [b] + s[:-1]
    return np.array(out)


POLARITY = _polarity()


def _symbol(data48: np.ndarray, n: int) -> np.ndarray:
    """One OFDM symbol: 48 data values, the pilots (1, 1, 1, -1) times p_n, a 16-sample cyclic prefix."""
    b = np.zeros(53, complex)
    for k, v in zip(DATA_CARRIERS, data48):
        b[k + 26] = v
    for k, p in zip(PILOTS, (1, 1, 1, -1)):
        b[k + 26] = p * POLARITY[n % 127]
    t = _ifft(b)
    return np.concatenate([t[-16:], t])


def _conv_half(bits: list[int]) -> list[int]:
    """The rate-1/2 convolutional code, generators 133 and 171 (octal), from the zero state."""
    g0, g1, s, out = 0o133, 0o171, 0, []
    for b in bits:
        s = (s >> 1) | (b << 6)                          # the newest bit at the generators' leading tap
        out += [bin(s & g0).count("1") & 1, bin(s & g1).count("1") & 1]
    return out


def _interleave_bpsk(bits: list[int]) -> list[int]:
    """The interleaver at 48 coded bits a symbol, one bit a subcarrier (17.3.5.7)."""
    out = [0] * 48
    for k, b in enumerate(bits):
        out[3 * (k % 16) + k // 16] = b
    return out


def lsig(mbps: int, length: int) -> np.ndarray:
    """The SIGNAL field's symbol: RATE, a reserved bit, LENGTH (LSB first), even parity, six tail bits."""
    bits = list(RATE_BITS[mbps]) + [0] + [(length >> i) & 1 for i in range(12)]
    bits += [sum(bits) & 1] + [0] * 6
    coded = _interleave_bpsk(_conv_half(bits))
    return _symbol(np.array([2 * b - 1 for b in coded], complex), 0)


def packet(mbps: int, length: int, rng: np.random.Generator) -> np.ndarray:
    """The legacy preamble, L-SIG and enough random QPSK symbols for length octets at mbps."""
    ndbps = {6: 24, 9: 36, 12: 48, 18: 72, 24: 96, 36: 144, 48: 192, 54: 216}[mbps]
    nsym = -(-(16 + 8 * length + 6) // ndbps)
    qpsk = (2 * rng.integers(0, 2, (nsym, 48)) - 1 + 1j * (2 * rng.integers(0, 2, (nsym, 48)) - 1)) / np.sqrt(2)
    data = [_symbol(qpsk[n], n + 1) for n in range(nsym)]
    return np.concatenate([lstf(), lltf(), lsig(mbps, length), *data])


def channel(x: np.ndarray, lead: int, tail: int, snr_db: float, cfo_hz: float, rng: np.random.Generator,
            power: float | None = None) -> np.ndarray:
    """Delay by lead zeros, rotate by cfo_hz, add noise at snr_db (against the packet's own power, or power)."""
    y = np.concatenate([np.zeros(lead, complex), x, np.zeros(tail, complex)])
    y = y * np.exp(2j * np.pi * cfo_hz * np.arange(y.size) / FS)
    p = np.mean(np.abs(x) ** 2) if power is None else power
    s = np.sqrt(p / 10 ** (snr_db / 10) / 2)
    return y + s * (rng.standard_normal(y.size) + 1j * rng.standard_normal(y.size))


def quantise(y: np.ndarray) -> np.ndarray:
    """(N, 2) int16 [I, Q]: the RMS BACKOFF_DB below full scale, rounded half away from zero, saturated."""
    g = 2.0 ** 15 * 10 ** (-BACKOFF_DB / 20) / np.sqrt(np.mean(np.abs(y) ** 2))
    iq = np.stack([y.real, y.imag], axis=1) * g
    return np.clip(np.sign(iq) * np.floor(np.abs(iq) + 0.5), -32768, 32767).astype(np.int16)


def words(iq: np.ndarray) -> list[int]:
    u = iq.astype(np.int16).astype(np.uint16).astype(np.uint32)
    return [int(w) for w in (u[:, 1] << np.uint32(16)) | u[:, 0]]


# the tutorial's captures: (SNR dB, CFO Hz, lead samples, rate Mb/s, length octets)
CAPTURES = [(20, 60e3, 400, 6, 100), (10, -150e3, 250, 24, 100), (6, 230e3, 300, 6, 100),
            (20, -20e3, 300, 54, 200), (15, 120e3, 350, 12, 60)]
SEED = 20261218


def captures(seed: int = SEED) -> list[dict]:
    """Each capture's words and its truth: the first L-STF sample's index, and the CFO."""
    out = []
    for j, (snr, cfo, lead, mbps, length) in enumerate(CAPTURES):
        rng = np.random.default_rng([seed, j])
        y = channel(packet(mbps, length, rng), lead, 200, snr, cfo, rng)
        out.append({"snr_db": snr, "cfo_hz": cfo, "start": lead, "mbps": mbps, "length": length,
                    "words": words(quantise(y))})
    return out


# MathWorks' example "WLAN HDL Time and Frequency Synchronization" (R2026b) reports one simulation: a VHT 20 MHz
# frame through a TGac Model A channel at 30 dB SNR, with a 10 kHz CFO and a timing offset of 25 samples; its
# estimated CFO is 9.695 kHz. The example set repeats that setting with this script's own packet (the same legacy
# preamble a VHT frame begins with) on a single-path channel, over several noise draws.
EXAMPLE = {"snr_db": 30, "cfo_hz": 10e3, "lead": 25, "mbps": 6, "length": 100, "draws": 10}


def example_captures(seed: int = SEED) -> list[dict]:
    e, out = EXAMPLE, []
    for j in range(e["draws"]):
        rng = np.random.default_rng([seed, 100 + j])
        y = channel(packet(e["mbps"], e["length"], rng), e["lead"], 200, e["snr_db"], e["cfo_hz"], rng)
        out.append({"snr_db": e["snr_db"], "cfo_hz": e["cfo_hz"], "start": e["lead"], "mbps": e["mbps"],
                    "length": e["length"], "words": words(quantise(y))})
    return out


# One request of the hosted demo, {captures, snr_db, cfo_hz, seed[, start][, packet]}: the ONE recipe the demo's page
# and its server share. Every capture is WINDOW samples. Capture j is this script's packet (6 Mb/s, 100 octets) drawn
# with the generator [seed, 1000 + j], its first sample at start (default 300; a late start cuts the packet at the
# window's end), through channel() at the request's SNR and CFO, quantised and packed as above. With packet false the
# capture is the same channel's noise alone (at the power a packet would set), so the design should find no packet.
REQUEST = {"lead": 300, "tail": 200, "mbps": 6, "length": 100, "max_captures": 8}


def packet_len(mbps: int, length: int) -> int:
    ndbps = {6: 24, 9: 36, 12: 48, 18: 72, 24: 96, 36: 144, 48: 192, 54: 216}[mbps]
    return 400 + 80 * -(-(16 + 8 * length + 6) // ndbps)


WINDOW = REQUEST["lead"] + packet_len(REQUEST["mbps"], REQUEST["length"]) + REQUEST["tail"]


def request_captures(req: dict) -> list[dict]:
    """The request's captures, in order, each with its truth: the packet's first sample (None without a packet),
    whether the whole packet is inside the window, and the CFO."""
    r, n = REQUEST, int(req["captures"])
    start, has = int(req.get("start", r["lead"])), bool(req.get("packet", True))
    if not 1 <= n <= r["max_captures"]:
        raise ValueError(f"captures is 1 to {r['max_captures']}")
    if int(req["seed"]) < 0:
        raise ValueError("seed is not negative")
    if not 0 <= start < WINDOW:
        raise ValueError(f"start is 0 to {WINDOW - 1}")
    out = []
    for j in range(n):
        rng = np.random.default_rng([int(req["seed"]), 1000 + j])
        x = packet(r["mbps"], r["length"], rng)
        y = channel(x if has else np.zeros_like(x), start, max(WINDOW - start - x.size, 0), float(req["snr_db"]),
                    float(req["cfo_hz"]), rng, power=float(np.mean(np.abs(x) ** 2)))[:WINDOW]
        out.append({"snr_db": float(req["snr_db"]), "cfo_hz": float(req["cfo_hz"]), "start": start if has else None,
                    "complete": has and start + x.size <= WINDOW, "mbps": r["mbps"], "length": r["length"],
                    "words": words(quantise(y))})
    return out


def request_sha256(req: dict) -> str:
    """sha256 of the request's words, little-endian uint32, every capture in order: equal digests, equal input."""
    h = hashlib.sha256()
    for c in request_captures(req):
        h.update(np.asarray(c["words"], dtype="<u4").tobytes())
    return h.hexdigest()


def iq_of(words_: list[int]) -> np.ndarray:
    """The words back to complex samples (I + jQ)."""
    w = np.asarray(words_, np.uint32)
    i = (w & 0xFFFF).astype(np.uint16).view(np.int16).astype(float)
    q = (w >> 16).astype(np.uint16).view(np.int16).astype(float)
    return i + 1j * q


def stim_hex(caps: list[dict]) -> str:
    """The RTL testbench's input: one line a sample, {TUSER[1:0], TLAST, TDATA[31:0]} in hex; TUSER 1 on a
    capture's first sample, TLAST on its last."""
    lines = []
    for c in caps:
        n = len(c["words"])
        for k, w in enumerate(c["words"]):
            lines.append(f"{(int(k == 0) << 33) | (int(k == n - 1) << 32) | w:09x}")
    return "\n".join(lines) + "\n"


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", type=Path, default=Path("vectors"))
    ap.add_argument("--set", choices=("tutorial", "example"), default="tutorial")
    ap.add_argument("--request", type=json.loads, help="a request {captures, snr_db, cfo_hz, seed}, in place of --set")
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    caps = (request_captures(a.request) if a.request is not None
            else captures() if a.set == "tutorial" else example_captures())
    (a.out / "captures.json").write_text(json.dumps(caps))
    (a.out / "stim.hex").write_text(stim_hex(caps))
    print(f"{len(caps)} captures, {sum(len(c['words']) for c in caps)} samples -> {a.out}")


if __name__ == "__main__":
    main()
