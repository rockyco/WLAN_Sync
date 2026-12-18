// wlansync, estimate: sequential, once per capture: the coarse CFO, the derotation, the L-LTF correlation and its
// arg max, the fine CFO.
#include "wlansync_internal.h"
#include "wlansync_tables.h"

void sync_estimate(hls::stream<win_tok>& search_window, hls::stream<est_tok>& estimates) {
    filt_raw_t win_re[WINDOW];                  // the window, y[s .. s + WINDOW)
    filt_raw_t win_im[WINDOW];
    rot_raw_t derot_re[WINDOW];                 // the window derotated by the coarse estimate
    rot_raw_t derot_im[WINDOW];
    ap_int<HALF_SUM_WIDTH> half_odd_re[ODD_RING];       // the segments' sums, rings
    ap_int<HALF_SUM_WIDTH> half_odd_im[ODD_RING];
    ap_int<HALF_SUM_WIDTH> half_even_re[EVEN_RING];
    ap_int<HALF_SUM_WIDTH> half_even_im[EVEN_RING];
    est_tok result;
    result.packet = 0;
    result.inc = 0;
    result.status_word = 0;
    result.coarse_word = 0;
    result.total_word = 0;
    win_tok head = search_window.read();
    if (head.kind == WIN_NONE) {
        result.kind = EST_NONE;
        estimates.write(result);
        return;
    }
    index_t win_start = head.start;
    ap_int<COARSE_WIDTH> coarse_re = 0;         // coarse: sum conj(y[n]) y[n + LAG], n in [COARSE_BEGIN, COARSE_END)
    ap_int<COARSE_WIDTH> coarse_im = 0;
    bool short_win = false;
est_receive:
    for (int j = 0; j < WINDOW; ++j) {
        win_tok window_word = search_window.read();
        if (window_word.kind == WIN_SHORT) {
            short_win = true;
            break;
        }
        win_re[j] = window_word.real;
        win_im[j] = window_word.imag;
        if (j >= COARSE_BEGIN + LAG && j < COARSE_END + LAG) {
            filt_raw_t early_re = win_re[j - LAG];
            filt_raw_t early_im = win_im[j - LAG];
            coarse_re += early_re * window_word.real + early_im * window_word.imag;
            coarse_im += early_re * window_word.imag - early_im * window_word.real;
        }
    }
    if (short_win) {
        result.kind = EST_REFUSED;
        result.status_word = trailer_status_word(STATUS_SHORT, win_start, 0);
        estimates.write(result);
        return;
    }
    ap_int<ANGLE_FRAC> angle_coarse = cordic_angle(coarse_re, coarse_im);
    ap_int<INC_WIDTH> inc_coarse = ap_int<INC_WIDTH>(angle_coarse) << (INC_WIDTH - ANGLE_FRAC - COARSE_LAG_LOG2);
    ap_uint<INC_WIDTH> phase_step = ap_uint<INC_WIDTH>(inc_coarse);
    ap_uint<INC_WIDTH> phase = 0;
est_derotate:
    for (int n = 0; n < WINDOW; ++n) {
        rot_raw_t rot_re;
        rot_raw_t rot_im;
        nco_rotate(win_re[n], win_im[n], phase, rot_re, rot_im);
        derot_re[n] = rot_re;
        derot_im[n] = rot_im;
        phase += phase_step;
    }
    rot_raw_t seg_re[SEG_LEN];                  // s[pos .. pos + SEG_LEN)
    rot_raw_t seg_im[SEG_LEN];
est_corr_fill:
    for (int j = 0; j < SEG_LEN; ++j) {
        seg_re[j] = derot_re[j];
        seg_im[j] = derot_im[j];
    }
    ap_int<SEG_SUM_WIDTH> sum_odd_re = 0;
    ap_int<SEG_SUM_WIDTH> sum_odd_im = 0;
    ap_int<SEG_SUM_WIDTH> sum_even_re = 0;
    ap_int<SEG_SUM_WIDTH> sum_even_im = 0;
    ap_int<SEG_SUM_WIDTH> prev_odd_re = 0;
    ap_int<SEG_SUM_WIDTH> prev_odd_im = 0;
    ap_int<SEG_SUM_WIDTH> prev_even_re = 0;
    ap_int<SEG_SUM_WIDTH> prev_even_im = 0;
    ap_uint<MAG_WIDTH> best = 0;
    ap_int<POS_WIDTH> first_max = 0;
    ap_int<POS_WIDTH> last_max = 0;
    bool any = false;
    int pos = 0;
    int chunk = 0;
    rot_raw_t next_re = 0;
    rot_raw_t next_im = 0;
est_corr:
    for (int step = 0; step < CORR_POSITIONS * CHUNKS; ++step) {
        if (chunk == 0) {
            sum_odd_re = 0;
            sum_odd_im = 0;
            sum_even_re = 0;
            sum_even_im = 0;
        }
        if (chunk == 0) {                       // the sample the segment takes in at this position's end, read early
            int next_idx = pos + SEG_LEN < WINDOW ? pos + SEG_LEN : WINDOW - 1;
            next_re = derot_re[next_idx];
            next_im = derot_im[next_idx];
        }
        if (chunk == 0 && pos >= CORR_SPAN) {   // one read of each ring now, one at the last chunk with the write
            prev_odd_re = half_odd_re[(pos - ODD_FIRST_BACK) % ODD_RING];
            prev_odd_im = half_odd_im[(pos - ODD_FIRST_BACK) % ODD_RING];
            prev_even_re = half_even_re[(pos - EVEN_FIRST_BACK) % EVEN_RING];
            prev_even_im = half_even_im[(pos - EVEN_FIRST_BACK) % EVEN_RING];
        }
        ap_int<PART_WIDTH> part_odd_re = 0;     // this chunk's sums
        ap_int<PART_WIDTH> part_odd_im = 0;
        ap_int<PART_WIDTH> part_even_re = 0;
        ap_int<PART_WIDTH> part_even_im = 0;
est_corr_mac:
        for (int lane = 0; lane < CORR_PAR; ++lane) {
            int tap = chunk * CORR_PAR + lane;
            rot_raw_t seg_sample_re = seg_re[tap];
            rot_raw_t seg_sample_im = seg_im[tap];
            part_odd_re += TAP_ODD_RE[tap] * seg_sample_re - TAP_ODD_IM[tap] * seg_sample_im;
            part_odd_im += TAP_ODD_RE[tap] * seg_sample_im + TAP_ODD_IM[tap] * seg_sample_re;
            part_even_re += TAP_EVEN_RE[tap] * seg_sample_re - TAP_EVEN_IM[tap] * seg_sample_im;
            part_even_im += TAP_EVEN_RE[tap] * seg_sample_im + TAP_EVEN_IM[tap] * seg_sample_re;
        }
        sum_odd_re += part_odd_re;
        sum_odd_im += part_odd_im;
        sum_even_re += part_even_re;
        sum_even_im += part_even_im;
        if (chunk == CHUNKS - 1) {
            if (pos >= CORR_SPAN) {
                ap_int<SEG_SUM_WIDTH> corr_re = prev_even_re + prev_odd_re
                    + half_even_re[(pos - EVEN_SECOND_BACK) % EVEN_RING]
                    + half_odd_re[(pos - ODD_SECOND_BACK) % ODD_RING] + sum_even_re;
                ap_int<SEG_SUM_WIDTH> corr_im = prev_even_im + prev_odd_im
                    + half_even_im[(pos - EVEN_SECOND_BACK) % EVEN_RING]
                    + half_odd_im[(pos - ODD_SECOND_BACK) % ODD_RING] + sum_even_im;
                ap_int<CUT_WIDTH> cut_re = corr_re >> CORR_SHIFT;
                ap_int<CUT_WIDTH> cut_im = corr_im >> CORR_SHIFT;
                ap_uint<MAG_WIDTH> magnitude = ap_uint<MAG_WIDTH>(ap_int<MAG_WIDTH>(cut_re) * cut_re
                    + ap_int<MAG_WIDTH>(cut_im) * cut_im);
                ap_int<POS_WIDTH> lag_pos = pos - CORR_SPAN;
                if (!any || magnitude > best) {
                    best = magnitude;
                    first_max = lag_pos;
                    last_max = lag_pos;
                    any = true;
                } else if (magnitude == best && lag_pos <= first_max + TIE_SPAN) {
                    last_max = lag_pos;
                }
            }
            half_odd_re[pos % ODD_RING] = sum_odd_re;
            half_odd_im[pos % ODD_RING] = sum_odd_im;
            half_even_re[pos % EVEN_RING] = sum_even_re;
            half_even_im[pos % EVEN_RING] = sum_even_im;
est_corr_slide:
            for (int j = 0; j < SEG_LEN - 1; ++j) {
                seg_re[j] = seg_re[j + 1];
                seg_im[j] = seg_im[j + 1];
            }
            seg_re[SEG_LEN - 1] = next_re;
            seg_im[SEG_LEN - 1] = next_im;
            chunk = 0;
            pos++;
        } else {
            chunk++;
        }
    }
    ap_int<POS_WIDTH> offset = last_max - PEAK_TO_START;
    if (win_start + offset < 0) {
        result.kind = EST_REFUSED;
        result.status_word = trailer_status_word(STATUS_EARLY, win_start, ap_int<TIMING_WIDTH>(offset));
        result.coarse_word = sign_extend_word(inc_coarse);
        estimates.write(result);
        return;
    }
    // fine: sum conj(f[n]) f[n + FINE_LAG], n in [FINE_BEGIN, FINE_BEGIN + FINE_LAG), f = r3 derotated by the coarse
    // estimate from r3's start
    ap_int<FINE_WIDTH> fine_re = 0;
    ap_int<FINE_WIDTH> fine_im = 0;
    ap_uint<INC_WIDTH> phase_early = ap_uint<INC_WIDTH>(phase_step * FINE_BEGIN);
    ap_uint<INC_WIDTH> phase_late = ap_uint<INC_WIDTH>(phase_step * (FINE_BEGIN + FINE_LAG));
est_fine:
    for (int n = 0; n < FINE_LAG; ++n) {
        rot_raw_t early_re;
        rot_raw_t early_im;
        rot_raw_t late_re;
        rot_raw_t late_im;
        int early_idx = offset + FINE_BEGIN + n;
        int late_idx = early_idx + FINE_LAG;
        nco_rotate(win_re[early_idx], win_im[early_idx], phase_early, early_re, early_im);
        nco_rotate(win_re[late_idx], win_im[late_idx], phase_late, late_re, late_im);
        fine_re += early_re * late_re + early_im * late_im;
        fine_im += early_re * late_im - early_im * late_re;
        phase_early += phase_step;
        phase_late += phase_step;
    }
    ap_int<ANGLE_FRAC> angle_fine = cordic_angle(fine_re, fine_im);
    ap_int<INC_WIDTH> inc = inc_coarse + (ap_int<INC_WIDTH>(angle_fine) << (INC_WIDTH - ANGLE_FRAC - FINE_LAG_LOG2));
    result.kind = EST_OK;
    result.packet = win_start + offset;
    result.inc = inc;
    result.status_word = trailer_status_word(STATUS_OK, win_start, ap_int<TIMING_WIDTH>(offset));
    result.coarse_word = sign_extend_word(inc_coarse);
    result.total_word = sign_extend_word(inc);
    estimates.write(result);
}
