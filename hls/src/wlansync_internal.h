// wlansync: the internal interface shared by the processes: constants, the stream tokens, each process's and
// each shared helper's prototype. One file per process (sync_*.cpp, named after the function); wlansync.cpp is only
// the dataflow region that wires them (a process the top calls lives in its own file).
#ifndef WLANSYNC_INTERNAL_H
#define WLANSYNC_INTERNAL_H
#include "wlansync.h"

// ---- the AXI4-Stream word -------------------------------------------------------------------------------------------
static const int WORD_WIDTH = 32;               // TDATA: {Q16, I16}
static const int RAIL_WIDTH = 16;               // one rail of a sample in TDATA
static const int USER_FIRST = 1;                // TUSER bit 0: the first sample out
static const int USER_TRAILER = 2;              // TUSER bit 1: a trailer word
static const int KIND_WIDTH = 2;                // an internal token's kind field

// ---- the prefilter ----------------------------------------------------------------------------------------------------
static const int NUM_TAPS = 51;
static const int HALF_TAPS = NUM_TAPS / 2;      // symmetric: one product per mirrored pair, the centre apart
static const int TRIM = 50;                     // the filter's input stops 50 before the end
static const int TRIM_RING = 64;                // the outputs waiting for the trim, a power of two above TRIM

// ---- the detector -----------------------------------------------------------------------------------------------------
static const int LAG = 16;
static const int DET_WINDOW = 48;
static const int PLATEAU = 32;
static const int PROD_RING = 64;                // the lag products kept for the window's tail, above DET_WINDOW
static const int PROD_WIDTH = 27;               // a lag product or a power, exact
static const int SUM_WIDTH = 34;                // a window sum, exact
static const int SQUARE_WIDTH = 72;             // a squared sum, exact
static const int THRESHOLD_SHIFT = 2;           // the test 4 |C|^2 > P^2
static const int RUN_WIDTH = 6;                 // the plateau run so far
static const int DROP_LAG = 254;
static const int MARK_PERIOD = 32;
static const int MARK_COUNT_WIDTH = 5;          // counts to MARK_PERIOD
static const int RING = 128;                    // detect's ring: the window's head, 95 behind the input

// ---- the estimator ----------------------------------------------------------------------------------------------------
static const int WINDOW = 640;                  // the timing search buffer
static const int WIN_LEFT_WIDTH = 10;           // window samples still to send, up to WINDOW
static const int COARSE_BEGIN = 12;             // coarse: sum conj(y[n]) y[n + LAG], n in [COARSE_BEGIN, COARSE_END)
static const int COARSE_END = 140;
static const int COARSE_WIDTH = 40;
static const int COARSE_LAG_LOG2 = 4;           // the coarse angle is over LAG samples
static const int SEG_LEN = 32;                  // the L-LTF correlator's segment: one half's taps
static const int CORR_PAR = WLANSYNC_CORR_PAR;
static const int CHUNKS = SEG_LEN / CORR_PAR;   // cycles per correlator position
static const int CORR_POSITIONS = WINDOW - SEG_LEN + 1;
// corr(m) = even(m) + odd(m + SEG_LEN) + even(m + 2 SEG_LEN) + odd(m + 3 SEG_LEN) + even(m + 4 SEG_LEN), completed at
// position m + CORR_SPAN; each term was a segment's sum that many positions back
static const int CORR_SPAN = 4 * SEG_LEN;
static const int EVEN_FIRST_BACK = 4 * SEG_LEN;
static const int ODD_FIRST_BACK = 3 * SEG_LEN;
static const int EVEN_SECOND_BACK = 2 * SEG_LEN;
static const int ODD_SECOND_BACK = SEG_LEN;
static const int ODD_RING = 4 * SEG_LEN;        // the odd segments' sums, rings deep enough for the reads back
static const int EVEN_RING = 8 * SEG_LEN;
static const int HALF_SUM_WIDTH = 36;           // a segment's sum in its ring
static const int SEG_SUM_WIDTH = 37;            // a position's segment sums and the correlation
static const int PART_WIDTH = 34;               // one chunk's partial sums
static const int CORR_SHIFT = 7;                // the correlator's rounding shift
static const int CUT_WIDTH = 30;                // the correlation after CORR_SHIFT
static const int MAG_WIDTH = 61;                // |corr|^2 after the cut, exact
static const int POS_WIDTH = 12;                // a lag position
static const int TIE_SPAN = 4;                  // arg max: an equal peak within TIE_SPAN of the first moves the last
static const int PEAK_TO_START = 160;           // the packet start, before the last peak
static const int FINE_BEGIN = 184;              // fine: sum conj(f[n]) f[n + FINE_LAG], n in [FINE_BEGIN, + FINE_LAG)
static const int FINE_LAG = 64;
static const int FINE_LAG_LOG2 = 6;             // the fine angle is over FINE_LAG samples
static const int FINE_WIDTH = 40;

// ---- the CORDIC and the NCO -------------------------------------------------------------------------------------------
static const int CORDIC_STEPS = 12;
static const int CORDIC_WIDTH = 18;
static const int CORDIC_HEADROOM = 2;           // the normalised vector's bits below CORDIC_WIDTH
static const int CORDIC_IN_WIDTH = 48;
static const int CORDIC_VEC_WIDTH = 24;
static const int ANGLE_ACC_WIDTH = 20;
static const int ANGLE_FRAC = 17;               // ang_t's fraction: an angle in turns
static const int INC_WIDTH = 23;                // a phase increment, inc_t raw
static const int NCO_BITS = 10;                 // the sin / cos table's address
static const int ROT_PROD_WIDTH = 24;           // the NCO product, filt_t x trig_t, exact
static const int ROT_PROD_INT = 5;

// ---- the trailer ------------------------------------------------------------------------------------------------------
static const int TIMING_WIDTH = 10;
static const int STATUS_LSB = 30;               // {status 2 | timing 10 | start 20}
static const int TIMING_LSB = 20;
static const int TRAILER_INDEX_WIDTH = 2;
enum {
    STATUS_OK = 0,
    STATUS_NONE = 1,
    STATUS_SHORT = 2,
    STATUS_EARLY = 3
};
enum {
    TRAILER_STATUS = 0,
    TRAILER_COARSE = 1,
    TRAILER_TOTAL = 2
};

typedef ap_int<13> filt_raw_t;                  // filt_t raw
typedef ap_int<14> rot_raw_t;                   // rot_t raw
typedef ap_int<10> trig_raw_t;                  // trig_t raw
typedef ap_int<20> index_t;                     // a sample index

// ---- the internal streams' tokens -------------------------------------------------------------------------------------
struct sample_tok {                             // filtered, delayed: a sample, or empty
    filt_raw_t real;
    filt_raw_t imag;
    ap_uint<1> last;
    ap_uint<1> empty;
};
enum {
    MARK_DROP = 0,
    MARK_KEEP = 1,
    MARK_END = 2
};
struct mark_tok {                               // drop up to index, keep from, end
    ap_uint<KIND_WIDTH> kind;
    index_t index;
};
enum {
    WIN_BEGIN = 0,
    WIN_SAMPLE = 1,
    WIN_SHORT = 2,
    WIN_NONE = 3
};
struct win_tok {
    ap_uint<KIND_WIDTH> kind;
    filt_raw_t real;
    filt_raw_t imag;
    index_t start;
};
enum {
    EST_OK = 0,
    EST_REFUSED = 1,
    EST_NONE = 2
};
struct est_tok {
    ap_uint<KIND_WIDTH> kind;
    index_t packet;
    ap_int<INC_WIDTH> inc;
    ap_uint<WORD_WIDTH> status_word;
    ap_uint<WORD_WIDTH> coarse_word;
    ap_uint<WORD_WIDTH> total_word;
};
struct metric_tok {                             // the sample, and the test at m = k - 17
    filt_raw_t real;
    filt_raw_t imag;
    ap_uint<1> last;
    ap_uint<1> empty;
    ap_uint<1> valid;
    ap_uint<1> above;
};

// ---- shared helpers (sync_dsp.cpp) ------------------------------------------------------------------------------------
ap_uint<WORD_WIDTH> trailer_status_word(int status, index_t start, ap_int<TIMING_WIDTH> timing);
ap_uint<WORD_WIDTH> sign_extend_word(ap_int<INC_WIDTH> value);
ap_int<ANGLE_FRAC> cordic_angle(ap_int<CORDIC_IN_WIDTH> value_re, ap_int<CORDIC_IN_WIDTH> value_im);
void nco_rotate(filt_raw_t src_re, filt_raw_t src_im, ap_uint<INC_WIDTH> phase, rot_raw_t& out_re, rot_raw_t& out_im);

// the detector's sums rounded by DROP LSBs (AP_RND) before the squares: DET_DROP (a format lever)
template <int DROP>
static ap_int<SUM_WIDTH - DROP> det_round(ap_int<SUM_WIDTH> value) {
    if (DROP == 0) {
        return ap_int<SUM_WIDTH - DROP>(value);
    }
    ap_int<SUM_WIDTH + 1> half = ap_int<SUM_WIDTH + 1>(1) << (DROP ? DROP - 1 : 0);
    return ap_int<SUM_WIDTH - DROP>((ap_int<SUM_WIDTH + 1>(value) + half) >> DROP);
}

// ---- the processes (one file each) ------------------------------------------------------------------------------------
void sync_prefilter(hls::stream<pkt_t>& s_axis, hls::stream<sample_tok>& filtered);
void sync_metric(hls::stream<sample_tok>& filtered, hls::stream<metric_tok>& metric_test);
void sync_detect(hls::stream<metric_tok>& metric_test, hls::stream<sample_tok>& delayed,
        hls::stream<mark_tok>& drop_mark, hls::stream<win_tok>& search_window);
void sync_estimate(hls::stream<win_tok>& search_window, hls::stream<est_tok>& estimates);
void sync_output(hls::stream<mark_tok>& drop_mark, hls::stream<sample_tok>& delayed, hls::stream<est_tok>& estimates,
        hls::stream<pkt_t>& m_axis);

#endif
