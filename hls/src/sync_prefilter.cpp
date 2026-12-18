// wlansync, prefilter: the 51-tap filter, exact sum, one rounding to filt_t; out TRIM samples behind, the last
// TRIM dropped.
#include "wlansync_internal.h"
#include "wlansync_tables.h"

void sync_prefilter(hls::stream<pkt_t>& s_axis, hls::stream<sample_tok>& filtered) {
    in_t tap_line_re[NUM_TAPS];
    in_t tap_line_im[NUM_TAPS];
    filt_raw_t trim_buf_re[TRIM_RING];          // the outputs waiting for the trim
    filt_raw_t trim_buf_im[TRIM_RING];
prefilter_clear:
    for (int k = 0; k < NUM_TAPS; ++k) {
        tap_line_re[k] = 0;
        tap_line_im[k] = 0;
    }
    index_t count = 0;
    ap_uint<1> last = 0;
prefilter_sample:
    while (!last) {
        pkt_t pkt = s_axis.read();
        last = pkt.last;
prefilter_shift:
        for (int k = NUM_TAPS - 1; k > 0; --k) {
            tap_line_re[k] = tap_line_re[k - 1];
            tap_line_im[k] = tap_line_im[k - 1];
        }
        tap_line_re[0].range() = pkt.data.range(RAIL_WIDTH - 1, 0);
        tap_line_im[0].range() = pkt.data.range(WORD_WIDTH - 1, RAIL_WIDTH);
        acc_t acc_re = 0;
        acc_t acc_im = 0;
prefilter_mac:
        for (int k = 0; k < HALF_TAPS; ++k) {
            coef_t coef;
            coef.range() = PREFILTER_COEF[k];
            acc_re += (tap_line_re[k] + tap_line_re[NUM_TAPS - 1 - k]) * coef;
            acc_im += (tap_line_im[k] + tap_line_im[NUM_TAPS - 1 - k]) * coef;
        }
        coef_t centre;
        centre.range() = PREFILTER_COEF[HALF_TAPS];
        acc_re += tap_line_re[HALF_TAPS] * centre;
        acc_im += tap_line_im[HALF_TAPS] * centre;
        filt_t filt_re = acc_re;
        filt_t filt_im = acc_im;
        trim_buf_re[count % TRIM_RING] = filt_re.range();
        trim_buf_im[count % TRIM_RING] = filt_im.range();
        count++;
        if (count > TRIM) {
            sample_tok out;
            out.real = trim_buf_re[(count - 1 - TRIM) % TRIM_RING];
            out.imag = trim_buf_im[(count - 1 - TRIM) % TRIM_RING];
            out.last = last;
            out.empty = 0;
            filtered.write(out);
        } else if (last) {
            sample_tok out;
            out.real = 0;
            out.imag = 0;
            out.last = 1;
            out.empty = 1;
            filtered.write(out);
        }
    }
}
