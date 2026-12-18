// wlansync, detect in two processes: the metric (the products and window sums, feed-forward) and the control
// (sync_detect.cpp: the detector's run, the ring, the drop marks and the window). One stage of the algorithm; split so the
// comparison's wide products never sit in the control's loop-carried path (the firing changes what the next sample
// does).
#include "wlansync_internal.h"

void sync_metric(hls::stream<sample_tok>& filtered, hls::stream<metric_tok>& metric_test) {
    filt_raw_t lag_line_re[LAG];                // y[k - LAG .. k - 1]: the lag partner
    filt_raw_t lag_line_im[LAG];
    ap_int<PROD_WIDTH> prod_hist_re[PROD_RING]; // the lag products, for the window's tail
    ap_int<PROD_WIDTH> prod_hist_im[PROD_RING];
    ap_int<PROD_WIDTH> power_hist[PROD_RING];
    ap_int<SUM_WIDTH> corr_sum_re = 0;
    ap_int<SUM_WIDTH> corr_sum_im = 0;
    ap_int<SUM_WIDTH> power_sum = 0;
    index_t prod_idx = -LAG;                    // the product index of the sample in hand
metric_clear:
    for (int j = 0; j < LAG; ++j) {
        lag_line_re[j] = 0;
        lag_line_im[j] = 0;
    }
    bool last = false;
metric_sample:
    while (!last) {
        sample_tok sample = filtered.read();
        last = sample.empty || sample.last;
        metric_tok out;
        out.real = sample.real;
        out.imag = sample.imag;
        out.last = sample.last;
        out.empty = sample.empty;
        out.valid = 0;
        out.above = 0;
        if (!sample.empty) {
            filt_raw_t lagged_re = lag_line_re[LAG - 1];    // y[k - LAG]
            filt_raw_t lagged_im = lag_line_im[LAG - 1];
metric_lag_shift:
            for (int j = LAG - 1; j > 0; --j) {
                lag_line_re[j] = lag_line_re[j - 1];
                lag_line_im[j] = lag_line_im[j - 1];
            }
            lag_line_re[0] = sample.real;
            lag_line_im[0] = sample.imag;
            if (prod_idx >= 0) {
                ap_int<PROD_WIDTH> prod_re = sample.real * lagged_re + sample.imag * lagged_im;
                ap_int<PROD_WIDTH> prod_im = sample.imag * lagged_re - sample.real * lagged_im;
                ap_int<PROD_WIDTH> power = sample.real * sample.real + sample.imag * sample.imag;
                ap_int<PROD_WIDTH> old_re = 0;
                ap_int<PROD_WIDTH> old_im = 0;
                ap_int<PROD_WIDTH> old_power = 0;
                if (prod_idx >= DET_WINDOW) {
                    old_re = prod_hist_re[(prod_idx - DET_WINDOW) % PROD_RING];
                    old_im = prod_hist_im[(prod_idx - DET_WINDOW) % PROD_RING];
                    old_power = power_hist[(prod_idx - DET_WINDOW) % PROD_RING];
                }
                corr_sum_re = corr_sum_re + prod_re - old_re;
                corr_sum_im = corr_sum_im + prod_im - old_im;
                power_sum = power_sum + power - old_power;
                prod_hist_re[prod_idx % PROD_RING] = prod_re;
                prod_hist_im[prod_idx % PROD_RING] = prod_im;
                power_hist[prod_idx % PROD_RING] = power;
                ap_int<SUM_WIDTH - DET_DROP> corr_rnd_re = det_round<DET_DROP>(corr_sum_re);
                ap_int<SUM_WIDTH - DET_DROP> corr_rnd_im = det_round<DET_DROP>(corr_sum_im);
                ap_int<SUM_WIDTH - DET_DROP> power_rnd = det_round<DET_DROP>(power_sum);
                ap_int<SQUARE_WIDTH> corr_square = ap_int<SQUARE_WIDTH>(corr_rnd_re) * corr_rnd_re
                    + ap_int<SQUARE_WIDTH>(corr_rnd_im) * corr_rnd_im;
                ap_int<SQUARE_WIDTH> scaled_corr_square = corr_square << THRESHOLD_SHIFT;
                ap_int<SQUARE_WIDTH> power_square = ap_int<SQUARE_WIDTH>(power_rnd) * power_rnd;
                out.valid = prod_idx >= DET_WINDOW - 1;
                out.above = scaled_corr_square > power_square;
            }
            prod_idx++;
        }
        metric_test.write(out);
    }
}
