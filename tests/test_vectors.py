"""The vectors' own structure: the training fields' periods, and the stimulus file's framing."""
import numpy as np

from wlansync_tutorial import vectors as V


def test_the_short_training_field_repeats_every_16_samples():
    s = V.lstf()
    assert s.size == 160
    assert np.allclose(s[16:], s[:-16])


def test_the_long_training_field_is_a_guard_and_two_equal_symbols():
    t = V.lltf()
    assert t.size == 160
    assert np.allclose(t[32:96], t[96:160])
    assert np.allclose(t[:32], t[-32:])


def test_the_stimulus_marks_each_capture():
    caps = V.captures()
    lines = V.stim_hex(caps).split()
    assert len(lines) == sum(len(c["words"]) for c in caps)
    words = [int(x, 16) for x in lines]
    assert sum(w >> 33 for w in words) == len(caps)              # TUSER 1 on each first sample
    assert sum((w >> 32) & 1 for w in words) == len(caps)        # TLAST on each last
