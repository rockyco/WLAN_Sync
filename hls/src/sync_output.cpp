// wlansync, output: drop to each watermark; at the estimate, skip to the packet and derotate; the trailer.
#include "wlansync_internal.h"

static const int STATE_WIDTH = 3;

void sync_output(hls::stream<mark_tok>& drop_mark, hls::stream<sample_tok>& delayed, hls::stream<est_tok>& estimates,
        hls::stream<pkt_t>& m_axis) {
    enum {
        STATE_MARK,
        STATE_DROP,
        STATE_EST,
        STATE_SKIP,
        STATE_DEROT,
        STATE_DRAIN,
        STATE_TRAILER,
        STATE_DONE
    };
    ap_uint<STATE_WIDTH> state = STATE_MARK;
    index_t seen = 0;
    index_t target = 0;
    index_t packet = 0;
    ap_uint<INC_WIDTH> phase = 0;
    ap_uint<INC_WIDTH> phase_step = 0;
    ap_uint<WORD_WIDTH> trailer_status = 0;
    ap_uint<WORD_WIDTH> trailer_coarse = 0;
    ap_uint<WORD_WIDTH> trailer_total = 0;
    ap_uint<TRAILER_INDEX_WIDTH> trailer_idx = 0;
    bool first = true;
output_sample:
    while (state != STATE_DONE) {
        bool read_now = (state == STATE_DROP && seen < target) || state == STATE_SKIP || state == STATE_DEROT
            || state == STATE_DRAIN;
        sample_tok sample;
        sample.real = 0;
        sample.imag = 0;
        sample.last = 0;
        sample.empty = 0;
        if (read_now) {
            sample = delayed.read();
        }
        bool emit = (state == STATE_SKIP && seen == packet) || state == STATE_DEROT;
        rot_raw_t rot_re;
        rot_raw_t rot_im;
        nco_rotate(sample.real, sample.imag, phase, rot_re, rot_im);
        rot_t rot_fixed_re;
        rot_t rot_fixed_im;
        rot_fixed_re.range() = rot_re;
        rot_fixed_im.range() = rot_im;
        out_t out_re = rot_fixed_re;
        out_t out_im = rot_fixed_im;
        pkt_t pkt;
        pkt.keep = -1;
        pkt.strb = -1;
        if (state == STATE_TRAILER) {
            pkt.data = trailer_idx == TRAILER_STATUS ? trailer_status
                : (trailer_idx == TRAILER_COARSE ? trailer_coarse : trailer_total);
            pkt.user = USER_TRAILER;
            pkt.last = trailer_idx == TRAILER_TOTAL;
        } else {
            pkt.data.range(RAIL_WIDTH - 1, 0) = out_re.range();
            pkt.data.range(WORD_WIDTH - 1, RAIL_WIDTH) = out_im.range();
            pkt.user = first ? USER_FIRST : 0;
            pkt.last = 0;
        }
        if (emit || state == STATE_TRAILER) {
            m_axis.write(pkt);
        }
        if (state == STATE_MARK) {
            mark_tok mark = drop_mark.read();
            if (mark.kind == MARK_DROP) {
                target = mark.index;
                state = STATE_DROP;
            } else {
                state = STATE_EST;
            }
        } else if (state == STATE_DROP) {
            if (seen < target) {
                seen++;
            } else {
                state = STATE_MARK;
            }
        } else if (state == STATE_EST) {
            est_tok result = estimates.read();
            if (result.kind == EST_OK) {
                packet = result.packet;
                phase_step = ap_uint<INC_WIDTH>(result.inc);
                trailer_status = result.status_word;
                trailer_coarse = result.coarse_word;
                trailer_total = result.total_word;
                state = STATE_SKIP;
            } else if (result.kind == EST_NONE) {
                trailer_status = trailer_status_word(STATUS_NONE, 0, 0);
                trailer_coarse = 0;
                trailer_total = 0;
                state = STATE_DRAIN;
            } else {
                trailer_status = result.status_word;
                trailer_coarse = result.coarse_word;
                trailer_total = result.total_word;
                state = STATE_DRAIN;
            }
        } else if (state == STATE_SKIP || state == STATE_DEROT) {
            if (emit) {
                first = false;
                phase += phase_step;
                state = sample.last ? STATE_TRAILER : STATE_DEROT;
            }
            seen++;
        } else if (state == STATE_DRAIN) {
            if (sample.empty || sample.last) {
                state = STATE_TRAILER;
            }
        } else {
            if (trailer_idx == TRAILER_TOTAL) {
                state = STATE_DONE;
            }
            trailer_idx++;
        }
    }
}
