// wlansync: the top, only the dataflow region: the algorithm's stages as processes, one file each (sync_*.cpp).
#include "wlansync_internal.h"

void wlansync(hls::stream<pkt_t>& s_axis, hls::stream<pkt_t>& m_axis) {
    hls::stream<sample_tok> filtered;
    hls::stream<sample_tok> delayed;
    hls::stream<metric_tok> metric_test;
    hls::stream<mark_tok> drop_mark;
    hls::stream<win_tok> search_window;
    hls::stream<est_tok> estimates;
    sync_prefilter(s_axis, filtered);
    sync_metric(filtered, metric_test);
    sync_detect(metric_test, delayed, drop_mark, search_window);
    sync_estimate(search_window, estimates);
    sync_output(drop_mark, delayed, estimates, m_axis);
}
