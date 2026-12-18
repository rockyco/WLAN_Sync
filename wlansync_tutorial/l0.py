"""Floating-point reference model of an IEEE 802.11 OFDM receiver front end: packet
detection, symbol timing and carrier-frequency-offset (CFO) estimation and correction.

The model follows IEEE Std 802.11-2020, clause 17 (OFDM PHY): the short and long training
fields of 17.3.3, and the timing parameters of 17.3.2.4, 17.3.2.5 and Table 17-5 (20 MHz
sampling, 16-sample short symbol, 64-sample long symbol, 32-sample double guard interval).
The receive steps are the textbook receiver for this preamble (T. M. Schmidl and D. C. Cox,
"Robust frequency and timing synchronization for OFDM", IEEE Trans. Commun. 45(12), 1997):
a lag-16 autocorrelation detects the short training field, cross-correlation with the long
training field fixes the timing, and the phase of lagged autocorrelations gives a coarse
(lag 16) and a fine (lag 64) frequency estimate.

The design was inspired by the example "WLAN HDL Time and Frequency Synchronization"
(https://www.mathworks.com/help/wireless-hdl/ug/wlanhdltimeandfrequencysynchronization.html).
Window lengths, offsets and thresholds are this design's own.
"""

import json
import math
from pathlib import Path

import numpy as np

FS = 20e6

TAPS = np.asarray(
    json.loads((Path(__file__).with_name("constants.json")).read_text())["taps"],
    dtype=float,
)

# Preamble geometry at 20 MHz (clause 17.3.2.4, Table 17-5).
SHORT_PERIOD = 16
LONG_PERIOD = 64
LONG_FIELD_LEN = 160

# Detection: a 48-sample correlation window, and the ratio must hold for 32 samples in a row.
DETECT_WINDOW = 48
DETECT_THRESHOLD = 0.5
DETECT_RUN = 32

# Timing search: 10 short symbols plus three times the long field.
SEARCH_LEN = 640
TIE_REACH = 4

# L-LTF subcarrier values for k = -26 .. 26 (clause 17.3.3).
_LTF_BINS = np.array([
    1, 1, -1, -1, 1, 1, -1, 1, -1, 1, 1, 1, 1, 1, 1, -1, -1, 1, 1, -1, 1, -1, 1, 1, 1, 1, 0,
    1, -1, -1, 1, 1, -1, 1, -1, 1, -1, -1, -1, -1, -1, 1, 1, -1, -1, 1, -1, 1, -1, 1, 1, 1, 1,
], dtype=float)


class Refused(Exception):
    """The capture cannot give an estimate."""


def long_training_field() -> np.ndarray:
    """The 160-sample time-domain L-LTF: a 32-sample guard, then two 64-sample periods."""
    spectrum = np.zeros(LONG_PERIOD, dtype=complex)
    spectrum[np.arange(-26, 27) % LONG_PERIOD] = _LTF_BINS
    period = np.fft.ifft(spectrum)
    return np.concatenate([period[-32:], period, period])


def prefilter(x: np.ndarray) -> np.ndarray:
    """Causal FIR from rest; the last len(TAPS) - 1 inputs are dropped so the output length
    matches what a streaming filter has produced when the capture ends."""
    kept = x[: max(len(x) - (len(TAPS) - 1), 0)]
    if len(kept) == 0:
        return np.zeros(0, dtype=complex)
    return np.convolve(kept, TAPS)[: len(kept)]


def _window_sum(v: np.ndarray, width: int) -> np.ndarray:
    """Sum of every run of width consecutive values (exact sums, not cumulative differences)."""
    if len(v) < width:
        return np.zeros(0, dtype=v.dtype)
    return np.convolve(v, np.ones(width), mode="valid")


def find_packet_start(y: np.ndarray) -> int:
    """First index where the normalised lag-16 autocorrelation stays above threshold for a
    full run: the short training field repeats every 16 samples, noise does not."""
    lagged = y[SHORT_PERIOD:] * np.conj(y[: len(y) - SHORT_PERIOD]) if len(y) > SHORT_PERIOD else np.zeros(0, complex)
    corr = _window_sum(lagged, DETECT_WINDOW)
    power = _window_sum(np.abs(y[SHORT_PERIOD:]) ** 2, DETECT_WINDOW)
    # Keep only n with n + 16 + 48 <= len(y).
    count = max(len(y) - SHORT_PERIOD - DETECT_WINDOW + 1, 0)
    corr, power = corr[:count], power[:count]
    peak_power = power.max() if count else 0.0
    # Floor relative to the strongest window so silence cannot divide by zero.
    ratio = np.abs(corr) / np.maximum(power, 1e-9 * peak_power + 1e-30)
    above = (ratio > DETECT_THRESHOLD).astype(float)
    runs = _window_sum(above, DETECT_RUN)
    hits = np.flatnonzero(runs >= DETECT_RUN - 0.5)
    if hits.size == 0:
        raise Refused("no packet detected")
    return int(hits[0])


def _lagged_phase(s: np.ndarray, lag: int) -> float:
    """Angle of sum conj(s[i]) s[i + lag] over whole periods of s (the tail beyond a
    multiple of lag is dropped)."""
    usable = len(s) - len(s) % lag
    q = np.sum(np.conj(s[: usable - lag]) * s[lag:usable])
    return math.atan2(q.imag, q.real)


def _derotate(v: np.ndarray, hz: float) -> np.ndarray:
    """Remove a frequency offset of hz, with the phase reference at v[0]."""
    return v * np.exp(-2j * np.pi * hz * np.arange(len(v)) / FS)


def estimate_coarse_offset(a: np.ndarray) -> float:
    """CFO from the short field, starting three quarters into a 16-sample guard to skip the
    detection edge: lag 16 gives an unambiguous range of +/- FS / 32."""
    m = min(144, min(LONG_FIELD_LEN, len(a)) - 12)
    s = a[12: 12 + max(m, 0)]
    if len(s) < 2 * SHORT_PERIOD:
        raise Refused("too little short training field for a coarse estimate")
    return _lagged_phase(s, SHORT_PERIOD) / (2 * np.pi) * FS / SHORT_PERIOD


def locate_long_field(b: np.ndarray) -> int:
    """Offset of the packet start relative to the detection point, from the peak of the
    cross-correlation of the coarse-corrected signal with the known L-LTF."""
    if len(b) < SEARCH_LEN:
        raise Refused("the packet ends inside the timing search")
    w = b[:SEARCH_LEN]
    # np.correlate(w, t) gives sum_i w[m + i] conj(t[i]) for m = 0 .. 480.
    g = np.abs(np.correlate(w, long_training_field(), mode="valid")) ** 2
    m0 = int(np.argmax(g))
    last = len(g) - 1
    # A repeated maximum moves the timing to the latest tie within reach.
    ties = [j for j in range(TIE_REACH + 1) if m0 + j <= last and g[m0 + j] >= g[m0]]
    return m0 + ties[-1] - LONG_FIELD_LEN


def estimate_fine_offset(v: np.ndarray, coarse_hz: float) -> float:
    """Total CFO: the coarse value plus the residual measured on the two long symbols (lag 64,
    from three quarters into the 32-sample guard), which is finer but spans only +/- FS / 128."""
    f = v[LONG_FIELD_LEN: 2 * LONG_FIELD_LEN]
    s = f[24: 24 + max(min(128, len(f) - 24), 0)]
    if len(s) < 2 * LONG_PERIOD:
        raise Refused("too little long training field for a fine estimate")
    return coarse_hz + _lagged_phase(s, LONG_PERIOD) / (2 * np.pi) * FS / LONG_PERIOD


def sync(x) -> dict:
    """Detect, time and frequency-correct one capture; out starts at the packet."""
    x = np.asarray(x, dtype=complex).ravel()
    y = prefilter(x)
    start = find_packet_start(y)
    a = y[start:]
    coarse_hz = estimate_coarse_offset(a)
    timing = locate_long_field(_derotate(a, coarse_hz))
    if start + timing < 0:
        raise Refused("the timing lands before the capture")
    packet = start + timing
    z = y[packet:]
    fine_hz = estimate_fine_offset(_derotate(z, coarse_hz), coarse_hz)
    out = _derotate(z, fine_hz)
    return {
        "start": int(start),
        "timing": int(timing),
        "packet": int(packet),
        "coarse_hz": float(coarse_hz),
        "fine_hz": float(fine_hz),
        "out": out,
    }
