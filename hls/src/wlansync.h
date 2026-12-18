// wlansync: WLAN packet detection, symbol timing and CFO correction as a dataflow of four processes, one
// per stage of the algorithm; the types below set every word length, bit for bit.
// No pragma here: every directive is in hls_config.cfg.
//
// Interface: one packet per capture. TLAST ends a capture and the source cuts captures; the top is
// called once per capture. In: {Q16, I16} words (TUSER bit 0 on a capture's first word, ignored). Out: the derotated
// samples from the packet start ({Q16, I16} OUT words, TUSER bit 0 on the first), then three trailer words (TUSER
// bit 1): {status 2 | timing 10 | start 20}, the coarse increment, the total increment; TLAST on the last.
#pragma once
#include <ap_fixed.h>
#include <ap_int.h>
#include <ap_axi_sdata.h>
#include <hls_stream.h>

typedef ap_fixed<16, 1, AP_TRN, AP_WRAP> in_t;
typedef ap_fixed<18, 1, AP_TRN, AP_WRAP> coef_t;
typedef ap_fixed<41, 9, AP_TRN, AP_WRAP> acc_t;
typedef ap_fixed<13, 2, AP_RND, AP_WRAP> filt_t;
typedef ap_fixed<14, 3, AP_RND, AP_WRAP> rot_t;
typedef ap_fixed<16, 3, AP_RND, AP_WRAP> out_t;
typedef ap_fixed<10, 2, AP_RND, AP_WRAP> trig_t;
typedef ap_fixed<17, 0, AP_RND, AP_WRAP> ang_t;
typedef ap_fixed<23, 0, AP_TRN, AP_WRAP> inc_t;
typedef ap_ufixed<23, 0, AP_TRN, AP_WRAP> phase_t;

// TDATA 32 bits ({Q16, I16}), TUSER 2 bits (bit 0 start of samples, bit 1 trailer), TLAST, TKEEP, TSTRB.
typedef hls::axis<ap_uint<32>, 2, 0, 0> pkt_t;

// DET_DROP: the detector's sums rounded before the squares (0: exact)
#ifndef WLANSYNC_DET_DROP
#define WLANSYNC_DET_DROP 0
#endif
static const int DET_DROP = WLANSYNC_DET_DROP;

// The estimator's parallelism: CORR_PAR taps of each correlator half a cycle (2 CORR_PAR complex MACs),
// at most 16 (the half rings take one read and one write a cycle).
#ifndef WLANSYNC_CORR_PAR
#define WLANSYNC_CORR_PAR 8
#endif

void wlansync(hls::stream<pkt_t>& s_axis, hls::stream<pkt_t>& m_axis);
