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


REQ = {"captures": 2, "snr_db": 20, "cfo_hz": 50e3, "seed": 7}


def test_a_request_is_the_same_words_every_time():
    a, b = V.request_captures(REQ), V.request_captures(REQ)
    assert [c["words"] for c in a] == [c["words"] for c in b]
    assert V.request_sha256(REQ) == V.request_sha256(dict(REQ))
    assert V.request_sha256(REQ) != V.request_sha256({**REQ, "seed": 8})


def test_a_requests_capture_j_does_not_depend_on_how_many_are_asked_for():
    one = V.request_captures({**REQ, "captures": 1})
    assert one[0]["words"] == V.request_captures(REQ)[0]["words"]
    assert one[0]["start"] == V.REQUEST["lead"]


def test_the_default_start_and_packet_leave_the_words_as_they_were():
    r = {"captures": 2, "snr_db": 20, "cfo_hz": 50e3, "seed": 1}
    assert V.request_sha256(r) == "97ca0144358e5530fd997c071820d5c2677f2a0715baa4b73a4e5a87b69d3e96"
    assert V.request_sha256({**r, "start": V.REQUEST["lead"], "packet": True}) == V.request_sha256(r)


def test_every_capture_is_one_window_whatever_its_start():
    for start in (0, V.REQUEST["lead"], V.WINDOW - 1):
        c = V.request_captures({**REQ, "start": start})[0]
        assert len(c["words"]) == V.WINDOW
        assert c["start"] == start
        assert c["complete"] == (start + V.packet_len(6, 100) <= V.WINDOW)


def test_without_a_packet_the_capture_is_noise_alone():
    c = V.request_captures({**REQ, "packet": False, "snr_db": 40})[0]
    assert c["start"] is None and not c["complete"]
    iq = V.iq_of(c["words"])
    s = iq[:V.WINDOW - 16]
    rho = abs(np.vdot(s[:-16], s[16:])) / np.vdot(s, s).real      # no lag-16 repetition: no short training field
    assert rho < 0.2


def test_a_request_outside_its_bounds_is_refused():
    for bad in ({**REQ, "captures": 0}, {**REQ, "captures": V.REQUEST["max_captures"] + 1}, {**REQ, "seed": -1},
                {**REQ, "start": -1}, {**REQ, "start": V.WINDOW}):
        try:
            V.request_captures(bad)
        except ValueError:
            continue
        raise AssertionError(f"accepted {bad}")
