"""The RTL you generated against the model, on the tutorial's vectors (needs Verilator, and the RTL from
python -m wlansync_tutorial.hls at build/hls/hls/syn/verilog or at $WLANSYNC_RTL; skipped without them).

The tolerances come from measuring this RTL on these vectors: the packet start is equal; the total CFO estimate
was within 44 Hz of the model's, held here to 200 Hz; the corrected samples, which the RTL scales by 2^-15, were
within -37 dB of the model's (error power against signal power), held here to -30 dB.
"""
import json
import os
import shutil
from pathlib import Path

import numpy as np
import pytest

from wlansync_tutorial import l0, rtl, vectors as V

RTL = Path(os.environ.get("WLANSYNC_RTL", "build/hls/hls/syn/verilog"))
pytestmark = [pytest.mark.skipif(shutil.which("verilator") is None, reason="Verilator is not installed"),
              pytest.mark.skipif(not (RTL / "wlansync.v").is_file(), reason="no generated RTL (python -m wlansync_tutorial.hls)")]


@pytest.fixture(scope="module")
def runs(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("rtl")
    caps = V.captures()
    (tmp / "v").mkdir()
    (tmp / "v" / "captures.json").write_text(json.dumps(caps))
    (tmp / "v" / "stim.hex").write_text(V.stim_hex(caps))
    return caps, rtl.run(tmp / "v", tmp / "b", RTL)


def test_the_rtl_finds_each_packet_where_the_model_does(runs):
    caps, got = runs
    assert len(got) == len(caps)
    for c, g in zip(caps, got):
        m = l0.sync(V.iq_of(c["words"]))
        assert g["status"] == 0
        assert g["packet"] == m["packet"]
        assert abs(g["cfo_hz"] - m["fine_hz"]) <= 200


def test_the_rtl_corrects_the_samples_as_the_model_does(runs):
    caps, got = runs
    for c, g in zip(caps, got):
        m = np.asarray(l0.sync(V.iq_of(c["words"]))["out"]) * 2.0 ** -15
        a = np.asarray(g["out"])
        assert a.size == m.size
        err_db = 10 * np.log10(np.mean(np.abs(a - m) ** 2) / np.mean(np.abs(m) ** 2))
        assert err_db <= -30
