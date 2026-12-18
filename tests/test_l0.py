"""The model on the tutorial's vectors: every packet found at its true start, its CFO close to the truth."""
import numpy as np
import pytest

from wlansync_tutorial import l0, vectors as V

DELAY = (len(l0.TAPS) - 1) // 2          # the prefilter's delay: the model's packet index is in its output's frame


@pytest.mark.parametrize("k", range(len(V.CAPTURES)))
def test_the_model_finds_each_packet(k):
    c = V.captures()[k]
    r = l0.sync(V.iq_of(c["words"]))
    assert r["packet"] == c["start"] + DELAY
    assert abs(r["fine_hz"] - c["cfo_hz"]) <= 5e3       # a test threshold, not a performance claim


def test_noise_alone_is_refused():
    rng = np.random.default_rng(1)
    x = rng.standard_normal(2000) + 1j * rng.standard_normal(2000)
    with pytest.raises(l0.Refused):
        l0.sync(x)


def test_the_model_on_the_examples_scenario():
    for c in V.example_captures():
        r = l0.sync(V.iq_of(c["words"]))
        assert r["packet"] == c["start"] + DELAY
        assert abs(r["fine_hz"] - c["cfo_hz"]) <= 2e3        # a test threshold, not a performance claim
