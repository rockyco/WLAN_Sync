// wlansync, detect's control: the detector's run, the window ring, the drop marks and the window. The
// loop-carried state is kept as flags and counters so the firing's effect on the next sample is one gate deep:
// run_len (the plateau so far), fired, win_left (window samples still to send), mark_count (to the next drop mark).
#include "wlansync_internal.h"

void sync_detect(hls::stream<metric_tok>& metric_test, hls::stream<sample_tok>& delayed,
        hls::stream<mark_tok>& drop_mark, hls::stream<win_tok>& search_window) {
    filt_raw_t ring_re[RING];                   // y, for the window
    filt_raw_t ring_im[RING];
    index_t seen = 0;
    index_t win_start = 0;
    index_t next_out = 0;
    ap_uint<RUN_WIDTH> run_len = 0;
    ap_uint<WIN_LEFT_WIDTH> win_left = 0;       // window samples to send from the ring (0: none, or the window is out)
    ap_uint<MARK_COUNT_WIDTH> mark_count = 0;   // a drop mark when seen reaches DROP_LAG + 1 + j MARK_PERIOD
    bool fired = false;
    bool last = false;
detect_sample:
    while (!last) {
        metric_tok metric = metric_test.read();
        sample_tok forward;
        forward.real = metric.real;
        forward.imag = metric.imag;
        forward.last = metric.last;
        forward.empty = metric.empty;
        delayed.write(forward);
        last = metric.empty || metric.last;
        bool is_sample = !metric.empty;
        bool fire = is_sample && !fired && metric.valid && metric.above && run_len == PLATEAU - 1;
        bool send = is_sample && fired && win_left != 0;
        bool drop = is_sample && !fired && !fire && seen >= DROP_LAG && mark_count == MARK_PERIOD - 1;
        index_t seen_next = seen + 1;           // samples seen, this one included
        mark_tok mark;
        mark.kind = fire ? MARK_KEEP : MARK_DROP;
        mark.index = seen_next - DROP_LAG;
        win_tok window_word;
        window_word.kind = fire ? WIN_BEGIN : WIN_SAMPLE;
        window_word.real = ring_re[next_out % RING];
        window_word.imag = ring_im[next_out % RING];
        window_word.start = seen_next - 1 - (LAG + DET_WINDOW - 1 + PLATEAU - 1);
        if (fire || drop) {
            drop_mark.write(mark);
        }
        if (fire || send) {
            search_window.write(window_word);
        }
        if (is_sample) {
            ring_re[seen % RING] = metric.real;
            ring_im[seen % RING] = metric.imag;
            seen = seen_next;
            if (seen >= DROP_LAG) {
                mark_count = mark_count == MARK_PERIOD - 1 ? ap_uint<MARK_COUNT_WIDTH>(0)
                    : ap_uint<MARK_COUNT_WIDTH>(mark_count + 1);
            }
            if (!fired && metric.valid) {
                run_len = metric.above ? ap_uint<RUN_WIDTH>(run_len + 1) : ap_uint<RUN_WIDTH>(0);
            }
        }
        if (fire) {
            fired = true;
            win_start = window_word.start;
            next_out = window_word.start;
            win_left = WINDOW;
        }
        if (send) {
            next_out++;
            win_left--;
        }
    }
    if (fired) {
        index_t win_end = win_start + WINDOW < seen ? index_t(win_start + WINDOW) : seen;
detect_window_tail:
        while (next_out < win_end) {
            win_tok tail_word;
            tail_word.kind = WIN_SAMPLE;
            tail_word.real = ring_re[next_out % RING];
            tail_word.imag = ring_im[next_out % RING];
            tail_word.start = 0;
            search_window.write(tail_word);
            next_out++;
        }
        if (next_out < win_start + WINDOW) {
            win_tok short_word;
            short_word.kind = WIN_SHORT;
            short_word.real = 0;
            short_word.imag = 0;
            short_word.start = 0;
            search_window.write(short_word);
        }
    } else {
        mark_tok end_mark;
        end_mark.kind = MARK_END;
        end_mark.index = 0;
        drop_mark.write(end_mark);
        win_tok none_word;
        none_word.kind = WIN_NONE;
        none_word.real = 0;
        none_word.imag = 0;
        none_word.start = 0;
        search_window.write(none_word);
    }
}
